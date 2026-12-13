#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace uf::core {

enum class MediaKind {
    None,
    Image,
    Animation,
    Video,
    Audio,
};

/// Classifies a path by its extension. The extension list is the set the
/// bundled decoders are expected to handle; a real probe decides whether a
/// specific file opens.
[[nodiscard]] MediaKind media_kind_for_path(std::wstring_view path);

[[nodiscard]] bool is_supported_media(std::wstring_view path);
[[nodiscard]] bool is_subtitle_path(std::wstring_view path);
[[nodiscard]] bool is_image_kind(MediaKind kind);
[[nodiscard]] bool is_time_based(MediaKind kind);

[[nodiscard]] std::wstring_view extension_lower(std::wstring_view path);
[[nodiscard]] std::wstring file_name(std::wstring_view path);
[[nodiscard]] std::wstring parent_path(std::wstring_view path);
[[nodiscard]] std::wstring strip_extension(std::wstring_view path);

/// Localized human name of the file type, e.g. "MP4 video".
[[nodiscard]] std::wstring friendly_type_name(std::wstring_view path);

/// Every extension accepted by the open dialog, without the leading dot.
[[nodiscard]] const std::vector<std::wstring>& supported_extensions();
[[nodiscard]] std::wstring open_dialog_filter();
[[nodiscard]] std::wstring subtitle_dialog_filter();

/// Natural, case-insensitive filename ordering used by the folder walker.
[[nodiscard]] bool natural_less(std::wstring_view left, std::wstring_view right);

} // namespace uf::core
