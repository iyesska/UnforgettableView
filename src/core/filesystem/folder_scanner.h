#pragma once

#include "core/filesystem/folder_scan.h"

#include <windows.h>

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace uf::core {

class FolderScanner {
public:
    FolderScanner() = default;
    ~FolderScanner();

    FolderScanner(const FolderScanner&) = delete;
    FolderScanner& operator=(const FolderScanner&) = delete;

    bool Start(HWND window, UINT completion_message);
    void Stop();
    void Request(std::wstring folder, std::uint64_t request);

private:
    void ThreadMain();

    HWND window_ = nullptr;
    UINT completion_message_ = 0;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::wstring pending_folder_;
    std::uint64_t pending_request_ = 0;
    bool has_pending_ = false;
    bool stopping_ = false;
};

} // namespace uf::core
