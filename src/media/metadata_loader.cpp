#include "media/metadata_loader.h"

#include <utility>

namespace uf::media {

MetadataLoader::~MetadataLoader() {
    Stop();
}

bool MetadataLoader::Start(HWND window, UINT completion_message) {
    if (thread_.joinable()) {
        return false;
    }
    window_ = window;
    completion_message_ = completion_message;
    stopping_ = false;
    thread_ = std::thread(&MetadataLoader::ThreadMain, this);
    return thread_.joinable();
}

void MetadataLoader::Stop() {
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

void MetadataLoader::Request(std::wstring path, std::uint64_t request) {
    {
        std::lock_guard lock(mutex_);
        pending_path_ = std::move(path);
        pending_request_ = request;
        has_pending_ = true;
    }
    wake_.notify_one();
}

void MetadataLoader::ThreadMain() {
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

        auto* result = new Metadata(read_metadata(path, request));
        if (window_ != nullptr && completion_message_ != 0) {
            PostMessageW(window_, completion_message_, static_cast<WPARAM>(request),
                         reinterpret_cast<LPARAM>(result));
        } else {
            delete result;
        }
    }
}

} // namespace uf::media
