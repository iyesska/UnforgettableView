#include "media/waveform.h"

#include "core/text/utf8.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#if UF_HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}
#endif

namespace uf::media {
namespace {

#if UF_HAVE_FFMPEG

struct FormatCloser {
    void operator()(AVFormatContext* format) const {
        if (format != nullptr) {
            avformat_close_input(&format);
        }
    }
};

struct CodecCloser {
    void operator()(AVCodecContext* codec) const { avcodec_free_context(&codec); }
};

struct FrameCloser {
    void operator()(AVFrame* frame) const { av_frame_free(&frame); }
};

struct PacketCloser {
    void operator()(AVPacket* packet) const { av_packet_free(&packet); }
};

struct SwrCloser {
    void operator()(SwrContext* context) const { swr_free(&context); }
};

std::unique_ptr<AVFormatContext, FormatCloser> open_format(const std::wstring& path) {
    const std::string utf8 = core::wide_to_utf8(path);
    if (utf8.empty()) {
        return {};
    }
    AVFormatContext* format = nullptr;
    if (avformat_open_input(&format, utf8.c_str(), nullptr, nullptr) < 0) {
        return {};
    }
    std::unique_ptr<AVFormatContext, FormatCloser> result(format);
    if (avformat_find_stream_info(format, nullptr) < 0) {
        return {};
    }
    return result;
}

double media_duration(const AVFormatContext* format, const AVStream* stream) {
    if (stream != nullptr && stream->duration > 0 && stream->time_base.den > 0) {
        return static_cast<double>(stream->duration) * av_q2d(stream->time_base);
    }
    if (format != nullptr && format->duration > 0 && format->duration != AV_NOPTS_VALUE) {
        return static_cast<double>(format->duration) / AV_TIME_BASE;
    }
    return 0.0;
}

#endif // UF_HAVE_FFMPEG

} // namespace

WaveformData decode_waveform(const std::wstring& path, std::uint32_t buckets,
                             std::uint64_t request) {
    WaveformData result;
    result.request = request;
#if UF_HAVE_FFMPEG
    if (path.empty() || buckets == 0) {
        return result;
    }
    auto format = open_format(path);
    if (!format) {
        return result;
    }
    const int stream_index =
        av_find_best_stream(format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (stream_index < 0) {
        return result;
    }
    AVStream* stream = format->streams[stream_index];
    const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
    if (decoder == nullptr) {
        return result;
    }
    std::unique_ptr<AVCodecContext, CodecCloser> codec(avcodec_alloc_context3(decoder));
    if (!codec || avcodec_parameters_to_context(codec.get(), stream->codecpar) < 0 ||
        avcodec_open2(codec.get(), decoder, nullptr) < 0) {
        return result;
    }
    if (codec->sample_fmt == AV_SAMPLE_FMT_NONE || codec->sample_rate <= 0) {
        return result;
    }

    AVChannelLayout input_layout{};
    av_channel_layout_copy(&input_layout, &codec->ch_layout);
    if (input_layout.nb_channels <= 0) {
        av_channel_layout_default(&input_layout, 2);
    }
    AVChannelLayout mono_layout{};
    av_channel_layout_default(&mono_layout, 1);

    SwrContext* raw_swr = nullptr;
    if (swr_alloc_set_opts2(&raw_swr, &mono_layout, AV_SAMPLE_FMT_FLT, codec->sample_rate,
                            &input_layout, codec->sample_fmt, codec->sample_rate, 0,
                            nullptr) < 0 ||
        raw_swr == nullptr || swr_init(raw_swr) < 0) {
        swr_free(&raw_swr);
        av_channel_layout_uninit(&input_layout);
        av_channel_layout_uninit(&mono_layout);
        return result;
    }
    std::unique_ptr<SwrContext, SwrCloser> swr(raw_swr);

    std::unique_ptr<AVFrame, FrameCloser> frame(av_frame_alloc());
    std::unique_ptr<AVPacket, PacketCloser> packet(av_packet_alloc());
    if (!frame || !packet) {
        av_channel_layout_uninit(&input_layout);
        av_channel_layout_uninit(&mono_layout);
        return result;
    }

    constexpr std::uint32_t kSpan = 1024;
    std::vector<float> raw_peaks;
    raw_peaks.reserve(4096);
    float sum_squares = 0.0f;
    std::uint32_t span_count = 0;
    std::uint64_t total_samples = 0;
    const auto consume = [&](const float* samples, int count) {
        for (int index = 0; index < count; ++index) {
            const float value = samples[index];
            sum_squares += value * value;
            ++span_count;
            ++total_samples;
            if (span_count == kSpan) {
                raw_peaks.push_back(std::sqrt(sum_squares / static_cast<float>(kSpan)));
                sum_squares = 0.0f;
                span_count = 0;
            }
        }
    };

    const std::uint64_t maximum_samples =
        static_cast<std::uint64_t>(codec->sample_rate) * 6ull * 60ull * 60ull;
    std::vector<float> converted;

    bool decoding = true;
    while (decoding) {
        const int read = av_read_frame(format.get(), packet.get());
        if (read < 0) {
            avcodec_send_packet(codec.get(), nullptr);
        } else if (packet->stream_index != stream_index) {
            av_packet_unref(packet.get());
            continue;
        } else {
            const int sent = avcodec_send_packet(codec.get(), packet.get());
            av_packet_unref(packet.get());
            if (sent < 0 && sent != AVERROR(EAGAIN)) {
                break;
            }
        }

        while (true) {
            const int received = avcodec_receive_frame(codec.get(), frame.get());
            if (received == AVERROR(EAGAIN)) {
                break;
            }
            if (received < 0) {
                decoding = false;
                break;
            }
            const int capacity = static_cast<int>(av_rescale_rnd(
                swr_get_delay(swr.get(), codec->sample_rate) + frame->nb_samples,
                codec->sample_rate, codec->sample_rate, AV_ROUND_UP));
            if (capacity > 0) {
                converted.resize(static_cast<std::size_t>(capacity));
                std::uint8_t* output =
                    reinterpret_cast<std::uint8_t*>(converted.data());
                const int written = swr_convert(swr.get(), &output, capacity,
                                                const_cast<const std::uint8_t**>(
                                                    frame->extended_data),
                                                frame->nb_samples);
                if (written > 0) {
                    consume(converted.data(), written);
                }
            }
            av_frame_unref(frame.get());
            if (total_samples >= maximum_samples) {
                decoding = false;
                break;
            }
        }
        if (read < 0) {
            break;
        }
    }

    if (span_count > 0) {
        raw_peaks.push_back(std::sqrt(sum_squares / static_cast<float>(span_count)));
    }
    av_channel_layout_uninit(&input_layout);
    av_channel_layout_uninit(&mono_layout);

    if (raw_peaks.empty()) {
        return result;
    }

    float loudest = 0.0f;
    for (const float peak : raw_peaks) {
        loudest = std::max(loudest, peak);
    }
    const float gain = loudest > 0.001f ? 1.0f / loudest : 0.0f;

    result.peaks.resize(buckets, 0.0f);
    const std::size_t raw_count = raw_peaks.size();
    for (std::uint32_t bucket = 0; bucket < buckets; ++bucket) {
        const std::size_t begin =
            raw_count * static_cast<std::size_t>(bucket) / buckets;
        std::size_t end = raw_count * (static_cast<std::size_t>(bucket) + 1) / buckets;
        if (end <= begin) {
            end = begin + 1;
        }
        float peak = 0.0f;
        for (std::size_t index = begin; index < end && index < raw_count; ++index) {
            peak = std::max(peak, raw_peaks[index]);
        }
        result.peaks[bucket] = std::clamp(peak * gain, 0.0f, 1.0f);
    }

    result.duration = media_duration(format.get(), stream);
    if (result.duration <= 0.0 && codec->sample_rate > 0) {
        result.duration = static_cast<double>(total_samples) / codec->sample_rate;
    }
    result.valid = true;
#endif
    return result;
}

WaveformLoader::~WaveformLoader() {
    Stop();
}

bool WaveformLoader::Start(HWND window, UINT completion_message) {
    if (thread_.joinable()) {
        return false;
    }
    window_ = window;
    completion_message_ = completion_message;
    stopping_ = false;
    thread_ = std::thread(&WaveformLoader::ThreadMain, this);
    return thread_.joinable();
}

void WaveformLoader::Stop() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        has_pending_ = false;
    }
    wake_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
    window_ = nullptr;
}

void WaveformLoader::Request(std::wstring path, std::uint32_t buckets,
                             std::uint64_t request) {
    {
        std::lock_guard lock(mutex_);
        if (stopping_) {
            return;
        }
        pending_path_ = std::move(path);
        pending_buckets_ = buckets;
        pending_request_ = request;
        has_pending_ = true;
    }
    wake_.notify_one();
}

void WaveformLoader::ThreadMain() {
    for (;;) {
        std::wstring path;
        std::uint32_t buckets = 0;
        std::uint64_t request = 0;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [&] { return stopping_ || has_pending_; });
            if (stopping_) {
                return;
            }
            path = pending_path_;
            buckets = pending_buckets_;
            request = pending_request_;
            has_pending_ = false;
        }

        auto* result = new WaveformData(decode_waveform(path, buckets, request));
        if (window_ != nullptr && completion_message_ != 0) {
            PostMessageW(window_, completion_message_, static_cast<WPARAM>(request),
                         reinterpret_cast<LPARAM>(result));
        } else {
            delete result;
        }
    }
}

} // namespace uf::media
