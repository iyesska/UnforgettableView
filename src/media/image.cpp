#include "media/image.h"

#include "core/text/localization.h"
#include "core/text/utf8.h"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <memory>
#include <string>

#if UF_HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}
#endif

using Microsoft::WRL::ComPtr;

namespace uf::media {
namespace {

bool ensure_com() {
    const HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE;
}

ComPtr<IWICImagingFactory> create_factory() {
    ComPtr<IWICImagingFactory> factory;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(factory.GetAddressOf()));
    return factory;
}

int read_orientation_value(IWICMetadataQueryReader* reader, const wchar_t* query) {
    PROPVARIANT value;
    PropVariantInit(&value);
    int orientation = 0;
    if (reader != nullptr && SUCCEEDED(reader->GetMetadataByName(query, &value))) {
        if (value.vt == VT_UI2) {
            orientation = value.uiVal;
        } else if (value.vt == VT_I2) {
            orientation = value.iVal;
        } else if (value.vt == VT_UI4) {
            orientation = static_cast<int>(value.ulVal);
        }
    }
    PropVariantClear(&value);
    return orientation;
}

int query_orientation(IWICBitmapFrameDecode* frame) {
    if (frame == nullptr) {
        return 1;
    }
    ComPtr<IWICMetadataQueryReader> reader;
    if (FAILED(frame->GetMetadataQueryReader(reader.GetAddressOf())) || !reader) {
        return 1;
    }

    for (const wchar_t* query : { L"System.Photo.Orientation", L"/app1/ifd/{ushort=274}",
                                  L"/ifd/{ushort=274}", L"/app1/{ushort=0}/{ushort=274}" }) {
        const int orientation = read_orientation_value(reader.Get(), query);
        if (orientation >= 1 && orientation <= 8) {
            return orientation;
        }
    }
    return 1;
}

ComPtr<IWICBitmapSource> apply_orientation(IWICImagingFactory* factory,
                                           IWICBitmapSource* source, int orientation) {
    if (orientation <= 1 || orientation > 8) {
        ComPtr<IWICBitmapSource> unchanged;
        unchanged.Attach(source);
        source->AddRef();
        return unchanged;
    }

    const auto rotate = [&](IWICBitmapSource* input,
                             WICBitmapTransformOptions options) -> ComPtr<IWICBitmapSource> {
        ComPtr<IWICBitmapFlipRotator> rotator;
        if (FAILED(factory->CreateBitmapFlipRotator(rotator.GetAddressOf())) ||
            FAILED(rotator->Initialize(input, options))) {
            return {};
        }
        ComPtr<IWICBitmapSource> result;
        rotator.As(&result);
        return result;
    };

    switch (orientation) {
    case 2:
        return rotate(source, WICBitmapTransformFlipHorizontal);
    case 3:
        return rotate(source, WICBitmapTransformRotate180);
    case 4:
        return rotate(source, WICBitmapTransformFlipVertical);
    case 5: {
        ComPtr<IWICBitmapSource> rotated = rotate(source, WICBitmapTransformRotate270);
        if (!rotated) {
            return {};
        }
        return rotate(rotated.Get(), WICBitmapTransformFlipHorizontal);
    }
    case 6:
        return rotate(source, WICBitmapTransformRotate90);
    case 7: {
        ComPtr<IWICBitmapSource> rotated = rotate(source, WICBitmapTransformRotate90);
        if (!rotated) {
            return {};
        }
        return rotate(rotated.Get(), WICBitmapTransformFlipHorizontal);
    }
    case 8:
        return rotate(source, WICBitmapTransformRotate270);
    default:
        break;
    }
    return {};
}

bool has_alpha_for_extension(const std::wstring& path) {
    const std::size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) {
        return false;
    }
    std::wstring extension = path.substr(dot + 1);
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](wchar_t character) { return static_cast<wchar_t>(std::towlower(character)); });
    return extension == L"png" || extension == L"gif" || extension == L"webp" ||
           extension == L"avif" || extension == L"heic" || extension == L"heif" ||
           extension == L"tif" || extension == L"tiff" || extension == L"ico" ||
           extension == L"svg";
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

/// Decodes still images WIC has no codec for (RAW, HEIC, AVIF, JXL...) through
/// the FFmpeg build we already ship. Uses the same premultiplied BGRA layout as
/// the WIC path so the renderer does not care which decoder produced it.
bool decode_image_ffmpeg(const std::wstring& path, std::uint32_t max_dimension,
                         ImageData& result) {
    const std::string utf8 = core::wide_to_utf8(path);
    if (utf8.empty()) {
        return false;
    }

    AVFormatContext* raw_format = nullptr;
    if (avformat_open_input(&raw_format, utf8.c_str(), nullptr, nullptr) < 0) {
        return false;
    }
    std::unique_ptr<AVFormatContext, FormatCloser> format(raw_format);
    if (avformat_find_stream_info(format.get(), nullptr) < 0) {
        return false;
    }
    const int stream_index =
        av_find_best_stream(format.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (stream_index < 0) {
        return false;
    }
    AVStream* stream = format->streams[stream_index];
    const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
    if (decoder == nullptr) {
        return false;
    }
    std::unique_ptr<AVCodecContext, CodecCloser> codec(avcodec_alloc_context3(decoder));
    if (!codec || avcodec_parameters_to_context(codec.get(), stream->codecpar) < 0 ||
        avcodec_open2(codec.get(), decoder, nullptr) < 0) {
        return false;
    }

    std::unique_ptr<AVFrame, FrameCloser> frame(av_frame_alloc());
    std::unique_ptr<AVPacket, PacketCloser> packet(av_packet_alloc());
    if (!frame || !packet) {
        return false;
    }

    bool got_frame = false;
    while (!got_frame) {
        const int read = av_read_frame(format.get(), packet.get());
        if (read < 0) {
            break;
        }
        if (packet->stream_index == stream_index) {
            if (avcodec_send_packet(codec.get(), packet.get()) >= 0 &&
                avcodec_receive_frame(codec.get(), frame.get()) >= 0) {
                got_frame = true;
            }
        }
        av_packet_unref(packet.get());
    }
    if (!got_frame) {
        avcodec_send_packet(codec.get(), nullptr);
        if (avcodec_receive_frame(codec.get(), frame.get()) < 0) {
            return false;
        }
    }
    if (frame->width <= 0 || frame->height <= 0 || frame->format < 0) {
        return false;
    }

    const auto source_format = static_cast<AVPixelFormat>(frame->format);
    int width = frame->width;
    int height = frame->height;
    if (max_dimension > 0 &&
        (static_cast<std::uint32_t>(width) > max_dimension ||
         static_cast<std::uint32_t>(height) > max_dimension)) {
        const double scale = static_cast<double>(max_dimension) /
                             static_cast<double>(std::max(width, height));
        width = std::max(1, static_cast<int>(std::lround(width * scale)));
        height = std::max(1, static_cast<int>(std::lround(height * scale)));
    }

    SwsContext* sws = sws_getContext(frame->width, frame->height, source_format, width, height,
                                     AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (sws == nullptr) {
        return false;
    }

    result.width = static_cast<std::uint32_t>(width);
    result.height = static_cast<std::uint32_t>(height);
    result.stride = result.width * 4;
    result.pixels.resize(static_cast<std::size_t>(result.stride) * result.height);
    std::uint8_t* destination[4] = { result.pixels.data(), nullptr, nullptr, nullptr };
    const int destination_stride[4] = { static_cast<int>(result.stride), 0, 0, 0 };
    sws_scale(sws, frame->data, frame->linesize, 0, frame->height, destination,
              destination_stride);
    sws_freeContext(sws);

    const AVPixFmtDescriptor* descriptor = av_pix_fmt_desc_get(source_format);
    const bool has_alpha =
        descriptor != nullptr && (descriptor->flags & AV_PIX_FMT_FLAG_ALPHA) != 0;
    result.has_alpha = has_alpha;
    for (std::size_t index = 0; index < result.pixels.size(); index += 4) {
        const std::uint32_t alpha = result.pixels[index + 3];
        if (!has_alpha) {
            result.pixels[index + 3] = 255;
        } else if (alpha == 0) {
            result.pixels[index + 0] = 0;
            result.pixels[index + 1] = 0;
            result.pixels[index + 2] = 0;
        } else if (alpha < 255) {
            result.pixels[index + 0] =
                static_cast<std::uint8_t>(result.pixels[index + 0] * alpha / 255);
            result.pixels[index + 1] =
                static_cast<std::uint8_t>(result.pixels[index + 1] * alpha / 255);
            result.pixels[index + 2] =
                static_cast<std::uint8_t>(result.pixels[index + 2] * alpha / 255);
        }
    }
    return true;
}

#endif // UF_HAVE_FFMPEG

} // namespace

ImageData decode_image(const std::wstring& path, std::uint32_t max_dimension) {
    ImageData result;
    if (path.empty()) {
        result.error = core::tr(L"The file is empty.");
        return result;
    }
    if (!ensure_com()) {
        result.error = core::tr(L"This file can't be opened");
        return result;
    }
    ComPtr<IWICImagingFactory> factory = create_factory();
    if (!factory) {
        result.error = core::tr(L"Windows Imaging Component could not be initialized.");
        return result;
    }

    ComPtr<IWICBitmapDecoder> decoder;
    HRESULT status = factory->CreateDecoderFromFilename(
        path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
        decoder.GetAddressOf());
    if (FAILED(status) || !decoder) {
#if UF_HAVE_FFMPEG
        if (decode_image_ffmpeg(path, max_dimension, result)) {
            result.ok = true;
            result.error.clear();
            return result;
        }
#endif
        result.error = core::tr(L"Unsupported format.");
        return result;
    }

    ComPtr<IWICBitmapFrameDecode> frame;
    status = decoder->GetFrame(0, frame.GetAddressOf());
    if (FAILED(status) || !frame) {
        result.error = core::tr(L"This file can't be opened");
        return result;
    }

    result.orientation = query_orientation(frame.Get());

    ComPtr<IWICBitmapSource> source;
    frame.As(&source);
    if (!source) {
        result.error = core::tr(L"This file can't be opened");
        return result;
    }

    ComPtr<IWICBitmapSource> oriented = apply_orientation(factory.Get(), source.Get(),
                                                          result.orientation);
    if (oriented) {
        source = std::move(oriented);
    }

    UINT width = 0;
    UINT height = 0;
    if (FAILED(source->GetSize(&width, &height)) || width == 0 || height == 0) {
        result.error = core::tr(L"The file is empty.");
        return result;
    }

    if (max_dimension > 0 && (width > max_dimension || height > max_dimension)) {
        const double scale = static_cast<double>(max_dimension) /
                             static_cast<double>(std::max(width, height));
        const UINT scaled_width = std::max<UINT>(1, static_cast<UINT>(std::lround(width * scale)));
        const UINT scaled_height = std::max<UINT>(1, static_cast<UINT>(std::lround(height * scale)));
        ComPtr<IWICBitmapScaler> scaler;
        if (SUCCEEDED(factory->CreateBitmapScaler(scaler.GetAddressOf())) &&
            SUCCEEDED(scaler->Initialize(source.Get(), scaled_width, scaled_height,
                                         WICBitmapInterpolationModeFant))) {
            ComPtr<IWICBitmapSource> scaled;
            scaler.As(&scaled);
            source = std::move(scaled);
        }
        width = scaled_width;
        height = scaled_height;
    }

    ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(converter.GetAddressOf())) ||
        FAILED(converter->Initialize(source.Get(), GUID_WICPixelFormat32bppPBGRA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom))) {
        result.error = core::tr(L"Unsupported format.");
        return result;
    }

    result.width = width;
    result.height = height;
    result.stride = width * 4;
    result.has_alpha = has_alpha_for_extension(path);
    result.pixels.resize(static_cast<std::size_t>(result.stride) * height);
    if (result.pixels.empty()) {
        result.error = core::tr(L"The file is empty.");
        return result;
    }

    status = converter->CopyPixels(nullptr, result.stride, static_cast<UINT>(result.pixels.size()),
                                   result.pixels.data());
    if (FAILED(status)) {
        result.error = core::tr(L"This file can't be opened");
        result.pixels.clear();
        return result;
    }
    result.ok = true;
    return result;
}

int read_exif_orientation(const std::wstring& path) {
    if (!ensure_com()) {
        return 1;
    }
    ComPtr<IWICImagingFactory> factory = create_factory();
    if (!factory) {
        return 1;
    }
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnDemand,
                                                  decoder.GetAddressOf())) ||
        !decoder) {
        return 1;
    }
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.GetAddressOf())) || !frame) {
        return 1;
    }
    return query_orientation(frame.Get());
}

} // namespace uf::media
