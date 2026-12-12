#pragma once

#include <windows.h>

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace uf::media {

struct WaveformData {
    std::uint64_t request = 0;
    double duration = 0.0;
    std::vector<float> peaks; // normalized 0..1
    bool valid = false;
};

/// Decodes the audio stream with FFmpeg and reduces it to `buckets` peaks.
/// Never call on the UI thread.
WaveformData decode_waveform(const std::wstring& path, std::uint32_t buckets,
                             std::uint64_t request);

/// Single background worker for waveforms; the newest request wins.
class WaveformLoader {
public:
    WaveformLoader() = default;
    ~WaveformLoader();

    WaveformLoader(const WaveformLoader&) = delete;
    WaveformLoader& operator=(const WaveformLoader&) = delete;

    bool Start(HWND window, UINT completion_message);
    void Stop();
    void Request(std::wstring path, std::uint32_t buckets, std::uint64_t request);

private:
    void ThreadMain();

    HWND window_ = nullptr;
    UINT completion_message_ = 0;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::wstring pending_path_;
    std::uint32_t pending_buckets_ = 0;
    std::uint64_t pending_request_ = 0;
    bool has_pending_ = false;
    bool stopping_ = false;
};

} // namespace uf::media
