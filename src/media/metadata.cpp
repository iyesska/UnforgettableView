#include "media/metadata.h"

#include "core/filesystem/media_types.h"
#include "core/text/format.h"
#include "core/text/localization.h"

#include <windows.h>
#include <propsys.h>
#include <propkey.h>
#include <propvarutil.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdio>

using Microsoft::WRL::ComPtr;

namespace uf::media {
namespace {

bool ensure_com() {
    const HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE;
}

template <typename T>
bool read_number(IPropertyStore* store, REFPROPERTYKEY key, T& value) {
    PROPVARIANT variant;
    PropVariantInit(&variant);
    bool ok = false;
    if (store != nullptr && SUCCEEDED(store->GetValue(key, &variant))) {
        if (variant.vt == VT_UI8) {
            value = static_cast<T>(variant.uhVal.QuadPart);
            ok = true;
        } else if (variant.vt == VT_UI4) {
            value = static_cast<T>(variant.ulVal);
            ok = true;
        } else if (variant.vt == VT_UI2) {
            value = static_cast<T>(variant.uiVal);
            ok = true;
        } else if (variant.vt == VT_I4) {
            value = static_cast<T>(variant.lVal);
            ok = true;
        } else if (variant.vt == VT_R8) {
            value = static_cast<T>(variant.dblVal);
            ok = true;
        }
    }
    PropVariantClear(&variant);
    return ok;
}

bool read_double(IPropertyStore* store, REFPROPERTYKEY key, double& value) {
    PROPVARIANT variant;
    PropVariantInit(&variant);
    bool ok = false;
    if (store != nullptr && SUCCEEDED(store->GetValue(key, &variant))) {
        if (variant.vt == VT_R8) {
            value = variant.dblVal;
            ok = true;
        } else if (variant.vt == VT_UI4) {
            value = static_cast<double>(variant.ulVal);
            ok = true;
        } else if (variant.vt == VT_I4) {
            value = static_cast<double>(variant.lVal);
            ok = true;
        }
    }
    PropVariantClear(&variant);
    return ok;
}

std::wstring read_text(IPropertyStore* store, REFPROPERTYKEY key) {
    PROPVARIANT variant;
    PropVariantInit(&variant);
    std::wstring result;
    if (store != nullptr && SUCCEEDED(store->GetValue(key, &variant))) {
        PWSTR text = nullptr;
        if (SUCCEEDED(PropVariantToStringAlloc(variant, &text)) && text != nullptr) {
            result = text;
            CoTaskMemFree(text);
        }
    }
    PropVariantClear(&variant);
    return result;
}

bool read_filetime(IPropertyStore* store, REFPROPERTYKEY key, FILETIME& value) {
    PROPVARIANT variant;
    PropVariantInit(&variant);
    bool ok = false;
    if (store != nullptr && SUCCEEDED(store->GetValue(key, &variant)) &&
        variant.vt == VT_FILETIME) {
        value = variant.filetime;
        ok = true;
    }
    PropVariantClear(&variant);
    return ok;
}

void add_item(Metadata& metadata, const wchar_t* label, std::wstring value) {
    if (!value.empty()) {
        metadata.items.push_back({ core::tr(label), std::move(value) });
    }
}

std::wstring format_bitrate(std::uint64_t bits_per_second) {
    if (bits_per_second == 0) {
        return {};
    }
    if (bits_per_second >= 1000000) {
        return core::format_decimal(static_cast<double>(bits_per_second) / 1000000.0, 1) + L" Mbps";
    }
    return core::format_decimal(static_cast<double>(bits_per_second) / 1000.0, 0) + L" kbps";
}

std::wstring format_sample_rate(std::uint32_t hertz) {
    if (hertz == 0) {
        return {};
    }
    return core::format_decimal(static_cast<double>(hertz) / 1000.0, 1) + L" kHz";
}

std::wstring format_exposure(double seconds) {
    if (seconds <= 0.0) {
        return {};
    }
    if (seconds >= 1.0) {
        return core::format_decimal(seconds, 1) + L" s";
    }
    const long denominator = std::lround(1.0 / seconds);
    return L"1/" + std::to_wstring(denominator) + L" s";
}

std::wstring format_aperture(double f_number) {
    if (f_number <= 0.0) {
        return {};
    }
    return L"f/" + core::format_decimal(f_number, 1);
}

std::wstring format_focal_length(double millimeters) {
    if (millimeters <= 0.0) {
        return {};
    }
    return core::format_decimal(millimeters, 0) + L" mm";
}

} // namespace

Metadata read_metadata(const std::wstring& path, std::uint64_t request) {
    Metadata metadata;
    metadata.request = request;
    metadata.title = core::file_name(path);
    metadata.kind = core::friendly_type_name(path);
    if (path.empty() || !ensure_com()) {
        metadata.error = core::tr(L"The file could not be found");
        return metadata;
    }

    ComPtr<IPropertyStore> store;
    const HRESULT status =
        SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_DEFAULT,
                                          IID_PPV_ARGS(store.GetAddressOf()));
    if (FAILED(status) || !store) {
        metadata.error = core::tr(L"This file can't be opened");
        return metadata;
    }

    const std::wstring title = read_text(store.Get(), PKEY_Title);
    if (!title.empty()) {
        metadata.title = title;
    }

    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes) != FALSE) {
        const ULARGE_INTEGER size{
            { attributes.nFileSizeLow, attributes.nFileSizeHigh }
        };
        add_item(metadata, L"Size", core::format_file_size(size.QuadPart));
        add_item(metadata, L"Modified", core::format_file_time(attributes.ftLastWriteTime));
    }

    const core::MediaKind kind = core::media_kind_for_path(path);
    if (core::is_image_kind(kind)) {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        if (read_number(store.Get(), PKEY_Image_HorizontalSize, width) &&
            read_number(store.Get(), PKEY_Image_VerticalSize, height) && width > 0 && height > 0) {
            add_item(metadata, L"Dimensions",
                     std::to_wstring(width) + L" × " + std::to_wstring(height));
        }
        std::uint32_t depth = 0;
        if (read_number(store.Get(), PKEY_Image_BitDepth, depth) && depth > 0) {
            add_item(metadata, L"Bit depth", std::to_wstring(depth) + L"-bit");
        }

        FILETIME taken{};
        if (read_filetime(store.Get(), PKEY_Photo_DateTaken, taken)) {
            add_item(metadata, L"Taken", core::format_file_time(taken));
        }
        const std::wstring camera_make = read_text(store.Get(), PKEY_Photo_CameraManufacturer);
        const std::wstring camera_model = read_text(store.Get(), PKEY_Photo_CameraModel);
        std::wstring camera = camera_make;
        if (!camera_model.empty()) {
            if (!camera.empty()) {
                camera += L" ";
            }
            camera += camera_model;
        }
        add_item(metadata, L"Camera", camera);
        add_item(metadata, L"Lens", read_text(store.Get(), PKEY_Photo_LensModel));

        double exposure = 0.0;
        if (read_double(store.Get(), PKEY_Photo_ExposureTime, exposure)) {
            add_item(metadata, L"Exposure", format_exposure(exposure));
        }
        double aperture = 0.0;
        if (read_double(store.Get(), PKEY_Photo_FNumber, aperture)) {
            add_item(metadata, L"Aperture", format_aperture(aperture));
        }
        std::uint32_t iso = 0;
        if (read_number(store.Get(), PKEY_Photo_ISOSpeed, iso) && iso > 0) {
            add_item(metadata, L"ISO", std::to_wstring(iso));
        }
        double focal = 0.0;
        if (read_double(store.Get(), PKEY_Photo_FocalLength, focal)) {
            add_item(metadata, L"Focal length", format_focal_length(focal));
        }
    } else {
        std::uint64_t duration = 0;
        if (read_number(store.Get(), PKEY_Media_Duration, duration) && duration > 0) {
            add_item(metadata, L"Duration", core::format_duration(
                                                  static_cast<double>(duration) / 10000000.0));
        }
        const std::wstring artist = read_text(store.Get(), PKEY_Music_Artist);
        add_item(metadata, L"Artist", artist);
        add_item(metadata, L"Album", read_text(store.Get(), PKEY_Music_AlbumTitle));
        std::uint64_t bitrate = 0;
        if (!read_number(store.Get(), PKEY_Video_EncodingBitrate, bitrate) ||
            bitrate == 0) {
            read_number(store.Get(), PKEY_Audio_EncodingBitrate, bitrate);
        }
        add_item(metadata, L"Bitrate", format_bitrate(bitrate));
        std::uint32_t sample_rate = 0;
        if (read_number(store.Get(), PKEY_Audio_SampleRate, sample_rate)) {
            add_item(metadata, L"Sample rate", format_sample_rate(sample_rate));
        }
        std::uint32_t channels = 0;
        if (read_number(store.Get(), PKEY_Audio_ChannelCount, channels) && channels > 0) {
            add_item(metadata, L"Channels", std::to_wstring(channels));
        }
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        if (read_number(store.Get(), PKEY_Video_FrameWidth, width) &&
            read_number(store.Get(), PKEY_Video_FrameHeight, height) && width > 0 && height > 0) {
            add_item(metadata, L"Dimensions",
                     std::to_wstring(width) + L" × " + std::to_wstring(height));
        }
    }

    add_item(metadata, L"Format", metadata.kind);
    add_item(metadata, L"Path", path);
    metadata.ok = true;
    return metadata;
}

} // namespace uf::media
