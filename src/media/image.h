#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace uf::media {

struct ImageData {
    std::uint64_t request = 0;
    bool ok = false;
    std::wstring error;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t stride = 0;
    bool has_alpha = false;
    int orientation = 1;
    std::vector<std::uint8_t> pixels;
};

/// Decodes one still image to premultiplied BGRA. Safe on a worker thread;
/// initializes COM per call if needed.
[[nodiscard]] ImageData decode_image(const std::wstring& path, std::uint32_t max_dimension);

/// Reads EXIF orientation without decoding pixels. Returns 1 when unknown.
[[nodiscard]] int read_exif_orientation(const std::wstring& path);

} // namespace uf::media
