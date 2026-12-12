#pragma once

#include "media/image.h"

#include <windows.h>

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace uf::media {

/// Single background worker for still images. The newest request wins; stale
/// results are posted with their request id and discarded by the window.
class ImageLoader {
public:
    ImageLoader() = default;
    ~ImageLoader();

    ImageLoader(const ImageLoader&) = delete;
    ImageLoader& operator=(const ImageLoader&) = delete;

    bool Start(HWND window, UINT completion_message);
    void Stop();
    void Request(std::wstring path, std::uint64_t request);

private:
    void ThreadMain();

    HWND window_ = nullptr;
    UINT completion_message_ = 0;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::wstring pending_path_;
    std::uint64_t pending_request_ = 0;
    bool has_pending_ = false;
    bool stopping_ = false;
};

} // namespace uf::media
