#pragma once

#include "core/filesystem/media_types.h"

#include <windows.h>

#include <array>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace uf::media {

struct ThumbnailImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    /// Premultiplied BGRA, ready for ID2D1Bitmap upload.
    std::vector<std::uint8_t> pixels;

    [[nodiscard]] bool valid() const noexcept {
        return width > 0 && height > 0 &&
               pixels.size() >= static_cast<std::size_t>(width) * height * 4;
    }
};

/// Decodes a thumbnail without ever blocking the UI thread. Images go through
/// WIC; video and animated formats go through FFmpeg (seeking to `seconds`).
bool decode_media_thumbnail(const std::wstring& path, core::MediaKind kind, double seconds,
                            int max_width, int max_height, ThumbnailImage& out);

struct ThumbnailRequest {
    std::wstring key;
    std::wstring path;
    core::MediaKind kind = core::MediaKind::None;
    double seconds = 0.0;
    int max_width = 320;
    int max_height = 180;
};

struct ThumbnailResult {
    std::wstring key;
    ThumbnailImage image;
};

/// FIFO background queue decoded by a small worker pool. The window
/// deduplicates by key before requesting, so the workers only ever decode
/// thumbnails somebody still wants.
class ThumbnailLoader {
public:
    ThumbnailLoader() = default;
    ~ThumbnailLoader();

    ThumbnailLoader(const ThumbnailLoader&) = delete;
    ThumbnailLoader& operator=(const ThumbnailLoader&) = delete;

    bool Start(HWND window, UINT completion_message);
    void Stop();
    void Request(ThumbnailRequest request);

private:
    static constexpr std::size_t kWorkerCount = 2;

    void ThreadMain();

    HWND window_ = nullptr;
    UINT completion_message_ = 0;
    std::array<std::thread, kWorkerCount> threads_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<ThumbnailRequest> queue_;
    bool stopping_ = false;
};

} // namespace uf::media
