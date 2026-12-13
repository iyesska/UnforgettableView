#pragma once

#include <windows.h>

#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

struct mpv_handle;

namespace uf::media {

struct PlayerTrack {
    std::int64_t id = 0;
    std::wstring title;
    std::wstring language;
    std::wstring codec;
    bool selected = false;
    bool external = false;
};

struct PlayerChapter {
    std::wstring title;
    double time = 0.0;
};

struct PlayerSnapshot {
    bool ready = false;
    bool loaded = false;
    bool playing = false;
    bool paused = true;
    bool eof = false;
    bool seeking = false;
    bool buffering = false;
    bool has_video = false;
    bool has_audio = false;
    bool loop = false;
    bool muted = false;
    std::uint32_t video_width = 0;
    std::uint32_t video_height = 0;
    double position = 0.0;
    double duration = 0.0;
    double speed = 1.0;
    double volume = 100.0;
    double ab_a = -1.0;
    double ab_b = -1.0;
    std::wstring error;
    std::vector<PlayerTrack> audio_tracks;
    std::vector<PlayerTrack> subtitle_tracks;
    std::vector<PlayerChapter> chapters;
};

/// Thin wrapper around the libmpv client API. All calls happen on the window
/// thread: mpv is driven by property polling from a UI timer, never by a
/// second event thread.
class Player {
public:
    Player();
    ~Player();

    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    bool Initialize(HWND video_window, std::wstring& error);
    void Shutdown();

    [[nodiscard]] bool ready() const noexcept;
    [[nodiscard]] const PlayerSnapshot& state() const noexcept;
    [[nodiscard]] std::wstring mpv_version() const;

    void Load(const std::wstring& path, double start_seconds = 0.0, double speed = 1.0);
    void Stop();
    void Pump();

    void Play();
    void Pause();
    void SetPaused(bool paused);
    void TogglePause();
    void FrameStep(bool forward);
    void SeekAbsolute(double seconds, bool exact = true);
    void SeekRelative(double delta);
    void SetSpeed(double speed);
    void SetVolume(double volume);
    void ToggleMute();
    void SetMuted(bool muted);

    void SetLoop(bool loop);
    void SetAbLoop(double start, double end);
    void ClearAbLoop();

    void SetAudioTrack(std::int64_t id);
    void SetSubtitleTrack(std::int64_t id);
    void DisableSubtitles();
    /// Adds a sidecar subtitle to the open time-based file and selects it.
    bool AddSubtitle(const std::wstring& path);

private:
    struct Api;

    [[nodiscard]] bool get_double(const char* name, double& value) const;
    [[nodiscard]] bool get_flag(const char* name, bool& value) const;
    [[nodiscard]] bool get_int64(const char* name, std::int64_t& value) const;
    [[nodiscard]] std::string get_utf8(const char* name) const;
    [[nodiscard]] std::wstring get_string(const char* name) const;
    [[nodiscard]] std::vector<PlayerTrack> read_tracks(const char* type) const;
    [[nodiscard]] std::vector<PlayerChapter> read_chapters() const;
    void refresh_tracks();
    void set_property_flag(const char* name, bool value);
    void set_property_double(const char* name, double value);
    void set_property_string(const char* name, const char* value);
    [[nodiscard]] int command(std::initializer_list<const char*> arguments);
    void update_snapshot();

    Api* api_ = nullptr;
    mpv_handle* handle_ = nullptr;
    HWND video_window_ = nullptr;
    PlayerSnapshot snapshot_;
    std::wstring error_;
    std::vector<PlayerTrack> audio_tracks_;
    std::vector<PlayerTrack> subtitle_tracks_;
    std::vector<PlayerChapter> chapters_;
    bool tracks_dirty_ = true;
    bool chapters_dirty_ = true;
    bool loaded_ = false;
    bool eof_ = false;
    bool loop_ = false;
    std::wstring current_path_;
    std::string client_version_;
};

} // namespace uf::media
