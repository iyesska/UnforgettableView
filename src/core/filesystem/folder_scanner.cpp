#include "core/filesystem/folder_scanner.h"

#include <utility>

namespace uf::core {

FolderScanner::~FolderScanner() {
    Stop();
}

bool FolderScanner::Start(HWND window, UINT completion_message) {
    if (thread_.joinable()) {
        return false;
    }
    window_ = window;
    completion_message_ = completion_message;
    stopping_ = false;
    thread_ = std::thread(&FolderScanner::ThreadMain, this);
    return thread_.joinable();
}

void FolderScanner::Stop() {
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

void FolderScanner::Request(std::wstring folder, std::uint64_t request) {
    {
        std::lock_guard lock(mutex_);
        pending_folder_ = std::move(folder);
        pending_request_ = request;
        has_pending_ = true;
    }
    wake_.notify_one();
}

void FolderScanner::ThreadMain() {
    for (;;) {
        std::wstring folder;
        std::uint64_t request = 0;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [&] { return stopping_ || has_pending_; });
            if (stopping_) {
                return;
            }
            folder = pending_folder_;
            request = pending_request_;
            has_pending_ = false;
        }

        auto* result = new FolderScanResult(scan_media_folder(folder, request));
        if (window_ != nullptr && completion_message_ != 0) {
            PostMessageW(window_, completion_message_, static_cast<WPARAM>(request),
                         reinterpret_cast<LPARAM>(result));
        } else {
            delete result;
        }
    }
}

} // namespace uf::core
