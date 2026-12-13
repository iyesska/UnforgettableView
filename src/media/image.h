#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace uf::media {

/// Upper bound on the pixels kept in memory for one still image. Larger
/// pictures are downscaled while decoding so a huge scan can never exhaust
/// memory; zooming past this resolution interpolates instead.
inline constexpr std::uint64_t kMaxDecodedPixels = 40'000'000;

struct DecodeSize {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

/// Size to decode at, honoring a longest-side cap and the pixel budget.
/// Never upscales and keeps at least one pixel per side.
[[nodiscard]] inline DecodeSize compute_decode_size(std::uint32_t width,
                                                    std::uint32_t height,
                                                    std::uint32_t max_dimension,
                                                    std::uint64_t max_pixels =
                                                        kMaxDecodedPixels) {
    if (width == 0 || height == 0) {
        return {};
    }
    double scale = 1.0;
    const double longest = static_cast<double>(std::max(width, height));
    if (max_dimension > 0 && longest > static_cast<double>(max_dimension)) {
        scale = static_cast<double>(max_dimension) / longest;
    }
    if (max_pixels > 0) {
        const double pixels = static_cast<double>(width) * static_cast<double>(height);
        if (pixels * scale * scale > static_cast<double>(max_pixels)) {
            scale = std::min(scale, std::sqrt(static_cast<double>(max_pixels) / pixels));
        }
    }
    scale = std::min(scale, 1.0);
    return { std::max<std::uint32_t>(
                 1, static_cast<std::uint32_t>(std::lround(static_cast<double>(width) * scale))),
             std::max<std::uint32_t>(
                 1, static_cast<std::uint32_t>(std::lround(static_cast<double>(height) * scale))) };
}

struct ImageData {
    std::uint64_t request = 0;
    bool ok = false;
    std::wstring error;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t stride = 0;
    /// Dimensions of the source image before the decode budget downscales it.
    std::uint32_t source_width = 0;
    std::uint32_t source_height = 0;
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
