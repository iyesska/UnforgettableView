#include "core/filesystem/media_types.h"

#include "core/text/localization.h"

#include <windows.h>
#include <shlwapi.h>

#include <algorithm>
#include <cwctype>
#include <unordered_map>

namespace uf::core {
namespace {

const std::vector<std::wstring> kExtensions{
    // Images.
    L"jpg", L"jpeg", L"jpe", L"jfif", L"png", L"bmp", L"dib", L"tif", L"tiff", L"ico",
    L"webp", L"avif", L"heic", L"heif", L"jxl", L"tga", L"exr", L"hdr", L"svg",
    L"raw", L"cr2", L"cr3", L"nef", L"nrw", L"arw", L"srf", L"sr2", L"dng", L"orf",
    L"rw2", L"pef", L"raf", L"erf", L"kdc", L"mrw", L"x3f",
    // Animation and video.
    L"gif", L"mp4", L"m4v", L"mkv", L"webm", L"mov", L"avi", L"wmv", L"flv", L"f4v",
    L"ts", L"m2ts", L"mts", L"mpg", L"mpeg", L"vob", L"3gp", L"ogv", L"rm", L"rmvb",
    L"asf", L"divx", L"mxf", L"m2v",
    // Audio.
    L"mp3", L"wav", L"flac", L"m4a", L"aac", L"ogg", L"oga", L"opus", L"wma", L"aiff",
    L"aif", L"ape", L"wv",
};

const std::vector<std::wstring> kVideoExtensions{
    L"mp4", L"m4v", L"mkv", L"webm", L"mov", L"avi", L"wmv", L"flv", L"f4v", L"ts",
    L"m2ts", L"mts", L"mpg", L"mpeg", L"vob", L"3gp", L"ogv", L"rm", L"rmvb", L"asf",
    L"divx", L"mxf", L"m2v",
};

const std::vector<std::wstring> kAudioExtensions{
    L"mp3", L"wav", L"flac", L"m4a", L"aac", L"ogg", L"oga", L"opus", L"wma", L"aiff",
    L"aif", L"ape", L"wv",
};

const std::vector<std::wstring> kImageExtensions{
    L"jpg", L"jpeg", L"jpe", L"jfif", L"png", L"bmp", L"dib", L"tif", L"tiff", L"ico",
    L"webp", L"avif", L"heic", L"heif", L"jxl", L"tga", L"exr", L"hdr", L"svg",
    L"raw", L"cr2", L"cr3", L"nef", L"nrw", L"arw", L"srf", L"sr2", L"dng", L"orf",
    L"rw2", L"pef", L"raf", L"erf", L"kdc", L"mrw", L"x3f",
};

// Sidecar subtitles libmpv can add to the open time-based file.
const std::vector<std::wstring> kSubtitleExtensions{
    L"srt", L"ass", L"ssa", L"vtt", L"sub", L"sup", L"idx", L"lrc",
    L"smi", L"ttml", L"dfxp", L"sbv",
};

bool is_in(std::wstring_view extension, const std::vector<std::wstring>& list) {
    return std::find(list.begin(), list.end(), extension) != list.end();
}

std::wstring_view trim_extension(std::wstring_view extension) {
    while (!extension.empty() && extension.front() == L'.') {
        extension.remove_prefix(1);
    }
    return extension;
}

} // namespace

std::wstring_view extension_lower(std::wstring_view path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    const std::size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring_view::npos ||
        (slash != std::wstring_view::npos && dot < slash)) {
        return {};
    }
    return path.substr(dot + 1);
}

std::wstring file_name(std::wstring_view path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring_view::npos) {
        return std::wstring(path);
    }
    return std::wstring(path.substr(slash + 1));
}

std::wstring parent_path(std::wstring_view path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring_view::npos) {
        return {};
    }
    if (slash == 2 && path.size() >= 3 && path[1] == L':') {
        return std::wstring(path.substr(0, 3));
    }
    return std::wstring(path.substr(0, slash));
}

std::wstring strip_extension(std::wstring_view path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    const std::size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring_view::npos ||
        (slash != std::wstring_view::npos && dot < slash)) {
        return std::wstring(path);
    }
    return std::wstring(path.substr(0, dot));
}

MediaKind media_kind_for_path(std::wstring_view path) {
    std::wstring extension(extension_lower(path));
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](wchar_t character) { return static_cast<wchar_t>(std::towlower(character)); });
    if (extension.empty()) {
        return MediaKind::None;
    }
    if (extension == L"gif") {
        return MediaKind::Animation;
    }
    if (is_in(extension, kVideoExtensions)) {
        return MediaKind::Video;
    }
    if (is_in(extension, kAudioExtensions)) {
        return MediaKind::Audio;
    }
    if (is_in(extension, kImageExtensions)) {
        return MediaKind::Image;
    }
    return MediaKind::None;
}

bool is_supported_media(std::wstring_view path) {
    return media_kind_for_path(path) != MediaKind::None;
}

bool is_subtitle_path(std::wstring_view path) {
    std::wstring extension(extension_lower(path));
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](wchar_t character) { return static_cast<wchar_t>(std::towlower(character)); });
    return !extension.empty() && is_in(extension, kSubtitleExtensions);
}

bool is_image_kind(MediaKind kind) {
    return kind == MediaKind::Image || kind == MediaKind::Animation;
}

bool is_time_based(MediaKind kind) {
    return kind == MediaKind::Animation || kind == MediaKind::Video || kind == MediaKind::Audio;
}

const std::vector<std::wstring>& supported_extensions() {
    return kExtensions;
}

std::wstring open_dialog_filter() {
    std::wstring filter = tr(L"All supported media");
    filter.push_back(L'\0');
    for (const std::wstring& extension : kExtensions) {
        filter += L"*." + extension + L";";
    }
    filter.pop_back();
    filter.push_back(L'\0');
    filter += tr(L"All files");
    filter += L'\0';
    filter += L"*.*";
    filter.push_back(L'\0');
    return filter;
}

std::wstring subtitle_dialog_filter() {
    std::wstring filter = tr(L"Subtitle files");
    filter.push_back(L'\0');
    for (const std::wstring& extension : kSubtitleExtensions) {
        filter += L"*." + extension + L";";
    }
    filter.pop_back();
    filter.push_back(L'\0');
    filter += tr(L"All files");
    filter += L'\0';
    filter += L"*.*";
    filter.push_back(L'\0');
    return filter;
}

std::wstring friendly_type_name(std::wstring_view path) {
    std::wstring extension(extension_lower(path));
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](wchar_t character) { return static_cast<wchar_t>(std::towlower(character)); });
    if (extension == L"jpg" || extension == L"jpeg" || extension == L"jpe" ||
        extension == L"jfif") {
        return tr(L"JPEG image");
    }
    if (extension == L"png") {
        return tr(L"PNG image");
    }
    if (extension == L"gif") {
        return tr(L"GIF image");
    }
    if (extension == L"webp") {
        return tr(L"WebP image");
    }
    if (extension == L"avif") {
        return tr(L"AVIF image");
    }
    if (extension == L"heic" || extension == L"heif") {
        return tr(L"HEIC image");
    }
    if (extension == L"svg") {
        return tr(L"SVG image");
    }
    if (extension == L"bmp" || extension == L"dib") {
        return tr(L"BMP image");
    }
    if (extension == L"tif" || extension == L"tiff") {
        return tr(L"TIFF image");
    }
    if (is_in(extension, kAudioExtensions)) {
        if (extension == L"mp3") {
            return tr(L"MP3 audio");
        }
        if (extension == L"wav") {
            return tr(L"WAV audio");
        }
        if (extension == L"flac") {
            return tr(L"FLAC audio");
        }
        if (extension == L"ogg" || extension == L"oga") {
            return tr(L"OGG audio");
        }
        if (extension == L"m4a") {
            return tr(L"M4A audio");
        }
        return tr(L"Audio");
    }
    if (is_in(extension, kVideoExtensions)) {
        if (extension == L"mp4" || extension == L"m4v") {
            return tr(L"MP4 video");
        }
        if (extension == L"mkv") {
            return tr(L"MKV video");
        }
        if (extension == L"avi") {
            return tr(L"AVI video");
        }
        if (extension == L"mov") {
            return tr(L"QuickTime video");
        }
        if (extension == L"webm") {
            return tr(L"WebM video");
        }
        if (extension == L"wmv") {
            return tr(L"WMV video");
        }
        if (extension == L"ts" || extension == L"m2ts" || extension == L"mts") {
            return tr(L"MPEG transport stream");
        }
        return tr(L"Video");
    }
    if (is_in(extension, kImageExtensions)) {
        return tr(L"Image");
    }
    return tr(L"Unknown");
}

bool natural_less(std::wstring_view left, std::wstring_view right) {
    const int result = StrCmpLogicalW(std::wstring(left).c_str(), std::wstring(right).c_str());
    return result < 0;
}

} // namespace uf::core
