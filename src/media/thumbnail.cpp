#include "media/thumbnail.h"

#include "core/text/utf8.h"

#include <d2d1.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <utility>

#if UF_HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}
#endif

using Microsoft::WRL::ComPtr;

namespace uf::media {
namespace {

bool decode_image_wic(const std::wstring& path, int max_width, int max_height,
                      ThumbnailImage& out) {
    if (path.empty() || max_width <= 0 || max_height <= 0) {
        return false;
    }
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(factory.GetAddressOf()))) ||
        !factory) {
        return false;
    }
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(
            path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
            decoder.GetAddressOf()))) {
        return false;
    }
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) {
        return false;
    }
    UINT width = 0;
    UINT height = 0;
    if (FAILED(frame->GetSize(&width, &height)) || width == 0 || height == 0) {
        return false;
    }
    const double scale =
        std::min({ static_cast<double>(max_width) / static_cast<double>(width),
                   static_cast<double>(max_height) / static_cast<double>(height), 1.0 });
    const UINT target_width =
        std::max(1u, static_cast<UINT>(std::lround(static_cast<double>(width) * scale)));
    const UINT target_height =
        std::max(1u, static_cast<UINT>(std::lround(static_cast<double>(height) * scale)));

    ComPtr<IWICBitmapScaler> scaler;
    if (FAILED(factory->CreateBitmapScaler(scaler.GetAddressOf())) ||
        FAILED(scaler->Initialize(frame.Get(), target_width, target_height,
                                  WICBitmapInterpolationModeFant))) {
        return false;
    }
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(converter.GetAddressOf())) ||
        FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom))) {
        return false;
    }
    out.width = target_width;
    out.height = target_height;
    out.pixels.resize(static_cast<std::size_t>(target_width) * target_height * 4);
    const UINT stride = target_width * 4;
    if (FAILED(converter->CopyPixels(nullptr, stride,
                                     static_cast<UINT>(out.pixels.size()),
                                     out.pixels.data()))) {
        out = {};
        return false;
    }
    return true;
}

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

bool decode_first_frame(AVFormatContext* format, AVStream* stream, double seconds,
                        ThumbnailImage& out, int max_width, int max_height) {
    const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
    if (decoder == nullptr) {
        return false;
    }
    std::unique_ptr<AVCodecContext, CodecCloser> codec(avcodec_alloc_context3(decoder));
    if (!codec ||
        avcodec_parameters_to_context(codec.get(), stream->codecpar) < 0 ||
        avcodec_open2(codec.get(), decoder, nullptr) < 0) {
        return false;
    }

    const bool attached_pic = (stream->disposition & AV_DISPOSITION_ATTACHED_PIC) != 0;
    std::unique_ptr<AVFrame, FrameCloser> frame(av_frame_alloc());
    std::unique_ptr<AVPacket, PacketCloser> packet(av_packet_alloc());
    if (!frame || !packet) {
        return false;
    }

    bool got_frame = false;
    if (attached_pic) {
        if (avcodec_send_packet(codec.get(), &stream->attached_pic) >= 0 &&
            avcodec_receive_frame(codec.get(), frame.get()) >= 0) {
            got_frame = true;
        }
    } else {
        if (seconds > 0.05 && stream->time_base.den > 0) {
            const std::int64_t timestamp =
                static_cast<std::int64_t>(seconds / av_q2d(stream->time_base));
            if (av_seek_frame(format, stream->index, timestamp, AVSEEK_FLAG_BACKWARD) >= 0) {
                avcodec_flush_buffers(codec.get());
            }
        }

        int attempts = 0;
        while (!got_frame && attempts < 600) {
            const int read = av_read_frame(format, packet.get());
            if (read < 0) {
                avcodec_send_packet(codec.get(), nullptr);
                if (avcodec_receive_frame(codec.get(), frame.get()) >= 0) {
                    got_frame = true;
                }
                break;
            }
            ++attempts;
            if (packet->stream_index != stream->index) {
                av_packet_unref(packet.get());
                continue;
            }
            const int sent = avcodec_send_packet(codec.get(), packet.get());
            av_packet_unref(packet.get());
            if (sent >= 0 || sent == AVERROR(EAGAIN)) {
                if (avcodec_receive_frame(codec.get(), frame.get()) >= 0) {
                    got_frame = true;
                }
            }
        }
    }

    if (!got_frame || frame->width <= 0 || frame->height <= 0 || frame->format < 0) {
        return false;
    }

    const auto source_format = static_cast<AVPixelFormat>(frame->format);
    const double scale = std::min(
        { static_cast<double>(max_width) / frame->width,
          static_cast<double>(max_height) / frame->height, 1.0 });
    const int target_width =
        std::max(1, static_cast<int>(std::lround(frame->width * scale)));
    const int target_height =
        std::max(1, static_cast<int>(std::lround(frame->height * scale)));

    SwsContext* sws = sws_getContext(frame->width, frame->height, source_format, target_width,
                                     target_height, AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr,
                                     nullptr, nullptr);
    if (sws == nullptr) {
        return false;
    }
    out.width = static_cast<std::uint32_t>(target_width);
    out.height = static_cast<std::uint32_t>(target_height);
    out.pixels.resize(static_cast<std::size_t>(target_width) * target_height * 4);
    std::uint8_t* destination[4] = { out.pixels.data(), nullptr, nullptr, nullptr };
    const int destination_stride[4] = { target_width * 4, 0, 0, 0 };
    sws_scale(sws, frame->data, frame->linesize, 0, frame->height, destination,
              destination_stride);
    sws_freeContext(sws);

    const AVPixFmtDescriptor* descriptor = av_pix_fmt_desc_get(source_format);
    const bool has_alpha =
        descriptor != nullptr && (descriptor->flags & AV_PIX_FMT_FLAG_ALPHA) != 0;
    if (has_alpha) {
        for (std::size_t index = 0; index < out.pixels.size(); index += 4) {
            const std::uint32_t alpha = out.pixels[index + 3];
            if (alpha == 0) {
                out.pixels[index + 0] = 0;
                out.pixels[index + 1] = 0;
                out.pixels[index + 2] = 0;
            } else if (alpha < 255) {
                out.pixels[index + 0] =
                    static_cast<std::uint8_t>(out.pixels[index + 0] * alpha / 255);
                out.pixels[index + 1] =
                    static_cast<std::uint8_t>(out.pixels[index + 1] * alpha / 255);
                out.pixels[index + 2] =
                    static_cast<std::uint8_t>(out.pixels[index + 2] * alpha / 255);
            }
        }
    } else {
        for (std::size_t index = 3; index < out.pixels.size(); index += 4) {
            out.pixels[index] = 255;
        }
    }
    return true;
}

bool decode_video_ffmpeg(const std::wstring& path, double seconds, int max_width,
                         int max_height, ThumbnailImage& out) {
    auto format = open_format(path);
    if (!format) {
        return false;
    }
    int stream_index =
        av_find_best_stream(format.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (stream_index < 0) {
        return false;
    }
    return decode_first_frame(format.get(), format->streams[stream_index], seconds, out,
                              max_width, max_height);
}

#endif // UF_HAVE_FFMPEG

} // namespace

bool decode_media_thumbnail(const std::wstring& path, core::MediaKind kind, double seconds,
                            int max_width, int max_height, ThumbnailImage& out) {
    out = {};
    if (path.empty() || max_width <= 0 || max_height <= 0) {
        return false;
    }
    if (core::is_image_kind(kind)) {
        if (decode_image_wic(path, max_width, max_height, out)) {
            return true;
        }
    }
#if UF_HAVE_FFMPEG
    return decode_video_ffmpeg(path, seconds, max_width, max_height, out);
#else
    return false;
#endif
}

ThumbnailLoader::~ThumbnailLoader() {
    Stop();
}

bool ThumbnailLoader::Start(HWND window, UINT completion_message) {
    if (threads_[0].joinable()) {
        return false;
    }
    window_ = window;
    completion_message_ = completion_message;
    stopping_ = false;
    for (std::thread& thread : threads_) {
        thread = std::thread(&ThumbnailLoader::ThreadMain, this);
    }
    return threads_[0].joinable();
}

void ThumbnailLoader::Stop() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        queue_.clear();
    }
    wake_.notify_all();
    for (std::thread& thread : threads_) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    window_ = nullptr;
}

void ThumbnailLoader::Request(ThumbnailRequest request) {
    {
        std::lock_guard lock(mutex_);
        if (stopping_ || queue_.size() >= 128) {
            return;
        }
        queue_.push_back(std::move(request));
    }
    wake_.notify_one();
}

void ThumbnailLoader::ThreadMain() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (;;) {
        ThumbnailRequest request;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [&] { return stopping_ || !queue_.empty(); });
            if (stopping_) {
                break;
            }
            request = std::move(queue_.front());
            queue_.pop_front();
        }

        auto* result = new ThumbnailResult;
        result->key = request.key;
        decode_media_thumbnail(request.path, request.kind, request.seconds, request.max_width,
                               request.max_height, result->image);

        if (window_ != nullptr && completion_message_ != 0) {
            PostMessageW(window_, completion_message_, 0, reinterpret_cast<LPARAM>(result));
        } else {
            delete result;
        }
    }
    if (SUCCEEDED(com) || com == RPC_E_CHANGED_MODE) {
        CoUninitialize();
    }
}

} // namespace uf::media
