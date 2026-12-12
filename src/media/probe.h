#pragma once

#include <windows.h>

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace uf::media {

struct MediaStreamInfo {
    int index = -1;
    std::wstring codec;
    std::wstring language;
    std::int64_t bitrate = 0;
    bool attached_pic = false;
    // Video.
    int width = 0;
    int height = 0;
    double frame_rate = 0.0;
    // Audio.
    int channels = 0;
    int sample_rate = 0;
};

struct MediaProbe {
    std::uint64_t request = 0;
    bool valid = false;
    std::wstring error;
    std::wstring container;
    double duration = 0.0;
    std::int64_t bitrate = 0;
    std::wstring video_codec;
    std::wstring audio_codec;
    int video_width = 0;
    int video_height = 0;
    double frame_rate = 0.0;
    int audio_channels = 0;
    int audio_sample_rate = 0;
    std::vector<MediaStreamInfo> video_streams;
    std::vector<MediaStreamInfo> audio_streams;
    std::vector<MediaStreamInfo> subtitle_streams;
};

/// Probes container and stream metadata with FFmpeg (libavformat). Never call
/// on the UI thread: opening some containers can touch the disk for a while.
MediaProbe probe_media(const std::wstring& path);

/// Single background worker for probes; the newest request wins.
class ProbeLoader {
public:
    ProbeLoader() = default;
    ~ProbeLoader();

    ProbeLoader(const ProbeLoader&) = delete;
    ProbeLoader& operator=(const ProbeLoader&) = delete;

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
