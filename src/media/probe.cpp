#include "media/probe.h"

#include "core/text/format.h"
#include "core/text/utf8.h"

#include <cwctype>
#include <utility>

#if UF_HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/dict.h>
#include <libavutil/error.h>
}
#endif

namespace uf::media {
namespace {

#if UF_HAVE_FFMPEG

std::wstring codec_name(AVCodecID id) {
    const char* name = avcodec_get_name(id);
    if (name == nullptr || name[0] == '\0') {
        return {};
    }
    std::wstring display = core::utf8_to_wide(name);
    if (display == L"h264") {
        return L"H.264";
    }
    if (display == L"hevc" || display == L"h265") {
        return L"HEVC";
    }
    if (display == L"mpeg4") {
        return L"MPEG-4";
    }
    if (display == L"av1") {
        return L"AV1";
    }
    if (display == L"vp9" || display == L"vp8") {
        for (wchar_t& c : display) {
            c = static_cast<wchar_t>(std::towupper(c));
        }
        return display;
    }
    if (id == AV_CODEC_ID_AAC || id == AV_CODEC_ID_MP3 || id == AV_CODEC_ID_FLAC ||
        id == AV_CODEC_ID_OPUS || id == AV_CODEC_ID_VORBIS) {
        for (wchar_t& c : display) {
            c = static_cast<wchar_t>(std::towupper(c));
        }
        return display;
    }
    if (id == AV_CODEC_ID_PCM_S16LE || id == AV_CODEC_ID_PCM_S24LE ||
        id == AV_CODEC_ID_PCM_S32LE || id == AV_CODEC_ID_PCM_F32LE) {
        return L"PCM";
    }
    if (id == AV_CODEC_ID_MJPEG) {
        return L"MJPEG";
    }
    if (id == AV_CODEC_ID_GIF) {
        return L"GIF";
    }
    if (id == AV_CODEC_ID_PNG) {
        return L"PNG";
    }
    return display;
}

std::wstring stream_language(const AVStream* stream) {
    if (stream == nullptr) {
        return {};
    }
    const AVDictionaryEntry* entry =
        av_dict_get(stream->metadata, "language", nullptr, 0);
    if (entry == nullptr || entry->value == nullptr) {
        return {};
    }
    std::wstring language = core::utf8_to_wide(entry->value);
    if (language == L"und" || language == L"unknown") {
        return {};
    }
    return language;
}

double stream_duration_seconds(const AVFormatContext* format, const AVStream* stream) {
    if (stream != nullptr && stream->duration > 0 && stream->time_base.den > 0) {
        return static_cast<double>(stream->duration) * av_q2d(stream->time_base);
    }
    if (format != nullptr && format->duration > 0 &&
        format->duration != AV_NOPTS_VALUE) {
        return static_cast<double>(format->duration) / AV_TIME_BASE;
    }
    return 0.0;
}

double stream_frame_rate(const AVFormatContext* format, AVStream* stream) {
    if (stream == nullptr) {
        return 0.0;
    }
    AVRational rate = av_guess_frame_rate(const_cast<AVFormatContext*>(format), stream, nullptr);
    if (rate.num <= 0 || rate.den <= 0) {
        rate = stream->avg_frame_rate;
    }
    if (rate.num <= 0 || rate.den <= 0) {
        rate = stream->r_frame_rate;
    }
    if (rate.num <= 0 || rate.den <= 0) {
        return 0.0;
    }
    const double value = av_q2d(rate);
    return value > 0.0 && value < 1000.0 ? value : 0.0;
}

std::wstring container_name(const AVFormatContext* format) {
    if (format == nullptr || format->iformat == nullptr) {
        return {};
    }
    if (format->iformat->long_name != nullptr && format->iformat->long_name[0] != '\0') {
        return core::utf8_to_wide(format->iformat->long_name);
    }
    return core::utf8_to_wide(format->iformat->name != nullptr ? format->iformat->name : "");
}

MediaStreamInfo read_stream(const AVFormatContext* format, AVStream* stream) {
    MediaStreamInfo info;
    info.index = stream->index;
    if (stream->codecpar != nullptr) {
        info.codec = codec_name(stream->codecpar->codec_id);
        info.bitrate = stream->codecpar->bit_rate;
        info.width = stream->codecpar->width;
        info.height = stream->codecpar->height;
        info.channels = stream->codecpar->ch_layout.nb_channels;
        info.sample_rate = stream->codecpar->sample_rate;
        info.attached_pic = (stream->disposition & AV_DISPOSITION_ATTACHED_PIC) != 0;
    }
    info.language = stream_language(stream);
    if (stream->codecpar != nullptr &&
        stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
        info.frame_rate = stream_frame_rate(format, stream);
    }
    return info;
}

#endif // UF_HAVE_FFMPEG

} // namespace

MediaProbe probe_media(const std::wstring& path) {
    MediaProbe probe;
#if UF_HAVE_FFMPEG
    if (path.empty()) {
        probe.error = L"empty path";
        return probe;
    }
    const std::string utf8 = core::wide_to_utf8(path);
    if (utf8.empty()) {
        probe.error = L"invalid path";
        return probe;
    }

    AVFormatContext* format = nullptr;
    const int open_status = avformat_open_input(&format, utf8.c_str(), nullptr, nullptr);
    if (open_status < 0) {
        char message[AV_ERROR_MAX_STRING_SIZE] = {};
        av_strerror(open_status, message, sizeof(message));
        probe.error = core::utf8_to_wide(message);
        return probe;
    }
    if (format == nullptr) {
        return probe;
    }
    if (avformat_find_stream_info(format, nullptr) < 0) {
        avformat_close_input(&format);
        return probe;
    }

    probe.valid = true;
    probe.container = container_name(format);
    probe.bitrate = format->bit_rate;
    probe.duration = stream_duration_seconds(format, nullptr);

    for (unsigned int index = 0; index < format->nb_streams; ++index) {
        AVStream* stream = format->streams[index];
        if (stream == nullptr || stream->codecpar == nullptr) {
            continue;
        }
        MediaStreamInfo info = read_stream(format, stream);
        switch (stream->codecpar->codec_type) {
        case AVMEDIA_TYPE_VIDEO:
            probe.video_streams.push_back(info);
            if (!info.attached_pic) {
                if (probe.video_codec.empty()) {
                    probe.video_codec = info.codec;
                    probe.video_width = info.width;
                    probe.video_height = info.height;
                    probe.frame_rate = info.frame_rate;
                }
            }
            break;
        case AVMEDIA_TYPE_AUDIO:
            probe.audio_streams.push_back(info);
            if (probe.audio_codec.empty()) {
                probe.audio_codec = info.codec;
                probe.audio_channels = info.channels;
                probe.audio_sample_rate = info.sample_rate;
            }
            break;
        case AVMEDIA_TYPE_SUBTITLE:
            probe.subtitle_streams.push_back(info);
            break;
        default:
            break;
        }
    }

    for (const MediaStreamInfo& stream : probe.video_streams) {
        if (!stream.attached_pic) {
            probe.video_codec = stream.codec;
            probe.video_width = stream.width;
            probe.video_height = stream.height;
            probe.frame_rate = stream.frame_rate;
            break;
        }
    }
    for (const MediaStreamInfo& stream : probe.audio_streams) {
        probe.audio_codec = stream.codec;
        probe.audio_channels = stream.channels;
        probe.audio_sample_rate = stream.sample_rate;
        break;
    }

    avformat_close_input(&format);
#endif
    return probe;
}

ProbeLoader::~ProbeLoader() {
    Stop();
}

bool ProbeLoader::Start(HWND window, UINT completion_message) {
    if (thread_.joinable()) {
        return false;
    }
    window_ = window;
    completion_message_ = completion_message;
    stopping_ = false;
    thread_ = std::thread(&ProbeLoader::ThreadMain, this);
    return thread_.joinable();
}

void ProbeLoader::Stop() {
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

void ProbeLoader::Request(std::wstring path, std::uint64_t request) {
    {
        std::lock_guard lock(mutex_);
        pending_path_ = std::move(path);
        pending_request_ = request;
        has_pending_ = true;
    }
    wake_.notify_one();
}

void ProbeLoader::ThreadMain() {
    for (;;) {
        std::wstring path;
        std::uint64_t request = 0;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [&] { return stopping_ || has_pending_; });
            if (stopping_) {
                return;
            }
            path = pending_path_;
            request = pending_request_;
            has_pending_ = false;
        }

        auto* result = new MediaProbe(probe_media(path));
        if (window_ != nullptr && completion_message_ != 0) {
            PostMessageW(window_, completion_message_, static_cast<WPARAM>(request),
                         reinterpret_cast<LPARAM>(result));
        } else {
            delete result;
        }
    }
}

} // namespace uf::media
