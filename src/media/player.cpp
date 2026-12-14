#include "media/player.h"

#include "core/text/localization.h"
#include "core/text/utf8.h"

#include <mpv/client.h>

#include <windows.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <string>
#include <string_view>
#include <vector>

namespace uf::media {
namespace {

std::wstring executable_directory() {
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(),
                                            static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) {
        return {};
    }
    path.resize(length);
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return {};
    }
    return path.substr(0, slash + 1);
}

template <typename T>
T resolve_symbol(HMODULE module, const char* name) {
    return std::bit_cast<T>(GetProcAddress(module, name));
}

const mpv_node* map_value(const mpv_node* map, const char* key) {
    if (map == nullptr || map->format != MPV_FORMAT_NODE_MAP || map->u.list == nullptr) {
        return nullptr;
    }
    const mpv_node_list* list = map->u.list;
    for (int index = 0; index < list->num; ++index) {
        if (list->keys != nullptr && list->keys[index] != nullptr &&
            std::strcmp(list->keys[index], key) == 0) {
            return &list->values[index];
        }
    }
    return nullptr;
}

std::string map_string(const mpv_node* map, const char* key) {
    const mpv_node* value = map_value(map, key);
    if (value == nullptr || value->format != MPV_FORMAT_STRING || value->u.string == nullptr) {
        return {};
    }
    return value->u.string;
}

bool map_flag(const mpv_node* map, const char* key) {
    const mpv_node* value = map_value(map, key);
    return value != nullptr && value->format == MPV_FORMAT_FLAG && value->u.flag != 0;
}

std::int64_t map_int64(const mpv_node* map, const char* key) {
    const mpv_node* value = map_value(map, key);
    if (value == nullptr || value->format != MPV_FORMAT_INT64) {
        return 0;
    }
    return value->u.int64;
}

double map_double(const mpv_node* map, const char* key) {
    const mpv_node* value = map_value(map, key);
    if (value == nullptr || value->format != MPV_FORMAT_DOUBLE) {
        return 0.0;
    }
    return value->u.double_;
}

std::string track_label(const std::string& title, const std::string& language,
                        const std::string& codec, std::int64_t id) {
    if (!title.empty()) {
        return title;
    }
    if (!language.empty()) {
        return language;
    }
    if (!codec.empty()) {
        return codec;
    }
    return "#" + std::to_string(id);
}

} // namespace

struct Player::Api {
    HMODULE module = nullptr;

    decltype(&::mpv_create) create = nullptr;
    decltype(&::mpv_initialize) initialize = nullptr;
    decltype(&::mpv_terminate_destroy) terminate_destroy = nullptr;
    decltype(&::mpv_set_option_string) set_option_string = nullptr;
    decltype(&::mpv_set_property) set_property = nullptr;
    decltype(&::mpv_set_property_string) set_property_string = nullptr;
    decltype(&::mpv_get_property) get_property = nullptr;
    decltype(&::mpv_get_property_string) get_property_string = nullptr;
    decltype(&::mpv_free) free = nullptr;
    decltype(&::mpv_command) command = nullptr;
    decltype(&::mpv_wait_event) wait_event = nullptr;
    decltype(&::mpv_error_string) error_string = nullptr;
    decltype(&::mpv_free_node_contents) free_node_contents = nullptr;
    decltype(&::mpv_client_api_version) client_api_version = nullptr;

    ~Api() {
        if (module != nullptr) {
            FreeLibrary(module);
        }
    }

    bool load(std::wstring& error) {
        if (module != nullptr) {
            return true;
        }

        const std::wstring directory = executable_directory();
        constexpr std::array<const wchar_t*, 4> kNames{
            L"libmpv-2.dll",
            L"libmpv.dll",
            L"mpv-2.dll",
            L"mpv-1.dll",
        };
        for (const wchar_t* name : kNames) {
            const std::wstring path = directory + name;
            module = LoadLibraryExW(path.c_str(), nullptr,
                                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                        LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
            if (module != nullptr) {
                break;
            }
        }
        if (module == nullptr) {
            module = LoadLibraryW(L"libmpv-2.dll");
        }
        if (module == nullptr) {
            error = core::tr(L"The playback engine (libmpv) is not available.");
            return false;
        }

        create = resolve_symbol<decltype(create)>(module, "mpv_create");
        initialize = resolve_symbol<decltype(initialize)>(module, "mpv_initialize");
        terminate_destroy =
            resolve_symbol<decltype(terminate_destroy)>(module, "mpv_terminate_destroy");
        set_option_string =
            resolve_symbol<decltype(set_option_string)>(module, "mpv_set_option_string");
        set_property = resolve_symbol<decltype(set_property)>(module, "mpv_set_property");
        set_property_string = resolve_symbol<decltype(set_property_string)>(
            module, "mpv_set_property_string");
        get_property = resolve_symbol<decltype(get_property)>(module, "mpv_get_property");
        get_property_string = resolve_symbol<decltype(get_property_string)>(
            module, "mpv_get_property_string");
        free = resolve_symbol<decltype(free)>(module, "mpv_free");
        command = resolve_symbol<decltype(command)>(module, "mpv_command");
        wait_event = resolve_symbol<decltype(wait_event)>(module, "mpv_wait_event");
        error_string = resolve_symbol<decltype(error_string)>(module, "mpv_error_string");
        free_node_contents = resolve_symbol<decltype(free_node_contents)>(
            module, "mpv_free_node_contents");
        client_api_version = resolve_symbol<decltype(client_api_version)>(
            module, "mpv_client_api_version");

        if (create == nullptr || initialize == nullptr || terminate_destroy == nullptr ||
            set_option_string == nullptr || set_property == nullptr ||
            set_property_string == nullptr || get_property == nullptr ||
            get_property_string == nullptr || free == nullptr || command == nullptr ||
            wait_event == nullptr || error_string == nullptr ||
            free_node_contents == nullptr) {
            error = core::tr(L"The playback engine (libmpv) is incomplete.");
            FreeLibrary(module);
            module = nullptr;
            return false;
        }
        return true;
    }
};

Player::Player() : api_(new Api()) {}

Player::~Player() {
    Shutdown();
    delete api_;
    api_ = nullptr;
}

bool Player::Initialize(HWND video_window, std::wstring& error) {
    if (handle_ != nullptr) {
        return true;
    }
    video_window_ = video_window;
    if (!api_->load(error)) {
        return false;
    }

    handle_ = api_->create();
    if (handle_ == nullptr) {
        error = core::tr(L"The playback engine could not be created.");
        return false;
    }

    const auto option = [&](const char* name, const char* value) {
        api_->set_option_string(handle_, name, value);
    };
    option("config", "no");
    option("load-scripts", "no");
    option("terminal", "no");
    option("input-default-bindings", "no");
    option("input-vo-keyboard", "no");
    option("osc", "no");
    option("osd-level", "0");
    option("idle", "yes");
    option("keep-open", "yes");
    option("force-window", "yes");
    option("hwdec", "auto-safe");
    option("vo", "gpu-next");
    option("gpu-api", "d3d11");
    option("audio-client-name", "UnforgettableView");
    option("resume-playback", "no");
    option("save-position-on-quit", "no");
    // Local files do not need a read-ahead cache; leaving it on lets libmpv
    // reserve over a hundred megabytes for a file the OS already caches.
    option("cache", "no");
    option("sub-auto", "fuzzy");
    option("audio-file-auto", "fuzzy");
    option("volume-max", "100");
    option("volume", "100");
    option("speed", "1.0");
    option("background-color", "#000000");
    if (video_window != nullptr) {
        const std::string wid = std::to_string(reinterpret_cast<std::uintptr_t>(video_window));
        option("wid", wid.c_str());
    }

    const int result = api_->initialize(handle_);
    if (result < 0) {
        error = core::tr(L"The playback engine could not start: {}",
                         { core::utf8_to_wide(api_->error_string(result)) });
        api_->terminate_destroy(handle_);
        handle_ = nullptr;
        return false;
    }

    if (auto* version = api_->get_property_string(handle_, "mpv-version"); version != nullptr) {
        client_version_ = version;
        api_->free(version);
    }
    api_->set_property_string(handle_, "pause", "no");
    snapshot_.ready = true;
    return true;
}

void Player::Shutdown() {
    if (handle_ != nullptr) {
        api_->terminate_destroy(handle_);
        handle_ = nullptr;
    }
    snapshot_ = {};
    audio_tracks_.clear();
    subtitle_tracks_.clear();
    chapters_.clear();
    loaded_ = false;
    eof_ = false;
}

bool Player::ready() const noexcept {
    return handle_ != nullptr;
}

const PlayerSnapshot& Player::state() const noexcept {
    return snapshot_;
}

std::wstring Player::mpv_version() const {
    return core::utf8_to_wide(client_version_);
}

void Player::Load(const std::wstring& path, double start_seconds, double speed) {
    if (handle_ == nullptr) {
        return;
    }
    const std::string utf8 = core::wide_to_utf8(path);
    if (utf8.empty()) {
        return;
    }

    if (speed > -0.01 && speed < 0.01) {
        speed = 1.0;
    }
    const bool backward = speed < 0.0;
    const double magnitude = std::clamp(std::abs(speed), 0.01, 100.0);
    // Reverse playback must start with software decoding: with a hardware
    // decoder mpv resumes near the previous keyframe instead of the requested
    // position, and the reverse pipeline can stall.
    api_->set_property_string(handle_, "hwdec", backward ? "no" : "auto-safe");
    api_->set_property_string(handle_, "play-direction", backward ? "backward" : "forward");
    set_property_double("speed", magnitude);

    loaded_ = false;
    eof_ = false;
    // mpv applies --start to the next file; never leave a stale value behind.
    wchar_t buffer[64]{};
    if (start_seconds > 0.0) {
        std::swprintf(buffer, std::size(buffer), L"%.3f", start_seconds);
        const std::string start_text = core::wide_to_utf8(buffer);
        api_->set_property_string(handle_, "start", start_text.c_str());
    } else {
        // In reverse, an unset start begins at the end of the file.
        api_->set_property_string(handle_, "start", backward ? "none" : "0");
    }
    current_path_ = path;
    snapshot_.speed = backward ? -magnitude : magnitude;
    snapshot_.error.clear();
    snapshot_.position = std::max(0.0, start_seconds);
    snapshot_.duration = 0.0;
    audio_tracks_.clear();
    subtitle_tracks_.clear();
    chapters_.clear();
    tracks_dirty_ = true;
    chapters_dirty_ = true;

    const char* arguments[] = { "loadfile", utf8.c_str(), "replace", nullptr };
    const int result = api_->command(handle_, arguments);
    if (result < 0) {
        snapshot_.error = core::utf8_to_wide(api_->error_string(result));
    }
}

void Player::Stop() {
    if (handle_ == nullptr) {
        return;
    }
    const char* arguments[] = { "stop", nullptr };
    api_->command(handle_, arguments);
    loaded_ = false;
    eof_ = false;
    snapshot_.position = 0.0;
    snapshot_.duration = 0.0;
    snapshot_.error.clear();
}

void Player::Pump() {
    if (handle_ == nullptr) {
        return;
    }

    for (int guard = 0; guard < 128; ++guard) {
        mpv_event* event = api_->wait_event(handle_, 0.0);
        if (event == nullptr || event->event_id == MPV_EVENT_NONE) {
            break;
        }
        switch (event->event_id) {
        case MPV_EVENT_FILE_LOADED:
            loaded_ = true;
            eof_ = false;
            tracks_dirty_ = true;
            chapters_dirty_ = true;
            break;
        case MPV_EVENT_END_FILE: {
            const auto* end = static_cast<const mpv_event_end_file*>(event->data);
            if (end != nullptr && end->reason == MPV_END_FILE_REASON_ERROR) {
                loaded_ = false;
                eof_ = false;
                std::wstring message = core::utf8_to_wide(api_->error_string(end->error));
                if (message.empty()) {
                    message = core::tr(L"The file could not be played.");
                }
                snapshot_.error = std::move(message);
            } else if (end != nullptr && end->reason == MPV_END_FILE_REASON_EOF) {
                eof_ = true;
            }
            tracks_dirty_ = true;
            chapters_dirty_ = true;
            break;
        }
        case MPV_EVENT_VIDEO_RECONFIG:
        case MPV_EVENT_AUDIO_RECONFIG:
            tracks_dirty_ = true;
            break;
        default:
            break;
        }
    }

    if (tracks_dirty_) {
        refresh_tracks();
        tracks_dirty_ = false;
    }
    if (chapters_dirty_) {
        chapters_ = read_chapters();
        chapters_dirty_ = false;
    }
    update_snapshot();
}

void Player::Play() {
    SetPaused(false);
}

void Player::Pause() {
    SetPaused(true);
}

void Player::SetPaused(bool paused) {
    if (handle_ == nullptr) {
        return;
    }
    set_property_flag("pause", paused);
    snapshot_.paused = paused;
    snapshot_.playing = loaded_ && !paused && !snapshot_.eof;
}

void Player::TogglePause() {
    if (handle_ == nullptr) {
        return;
    }
    bool paused = true;
    (void)get_flag("pause", paused);
    SetPaused(!paused);
}

void Player::FrameStep(bool forward) {
    if (handle_ == nullptr) {
        return;
    }
    set_property_flag("pause", true);
    snapshot_.paused = true;
    const char* arguments[] = { forward ? "frame-step" : "frame-back-step", nullptr };
    api_->command(handle_, arguments);
}

void Player::SeekAbsolute(double seconds, bool exact) {
    if (handle_ == nullptr) {
        return;
    }
    double duration = 0.0;
    (void)get_double("duration", duration);
    if (duration > 0.0) {
        seconds = std::clamp(seconds, 0.0, duration);
    } else {
        seconds = std::max(0.0, seconds);
    }
    wchar_t buffer[64]{};
    std::swprintf(buffer, std::size(buffer), L"%.3f", seconds);
    const std::string text = core::wide_to_utf8(buffer);
    // Backward playback needs an explicit hr-seek, otherwise mpv's demuxer
    // rounds the seek the wrong way and playback stalls at the target.
    std::string flags = exact ? "absolute+exact" : "absolute+keyframes";
    const std::string direction = get_utf8("play-direction");
    if (exact && (direction == "backward" || direction == "-")) {
        flags += "+hr-seek";
    }
    const char* arguments[] = { "seek", text.c_str(), flags.c_str(), nullptr };
    api_->command(handle_, arguments);
    snapshot_.position = seconds;
}

void Player::SeekRelative(double delta) {
    if (handle_ == nullptr || delta == 0.0) {
        return;
    }
    wchar_t buffer[64]{};
    std::swprintf(buffer, std::size(buffer), L"%.3f", delta);
    const std::string text = core::wide_to_utf8(buffer);
    std::string flags = "relative+exact";
    const std::string direction = get_utf8("play-direction");
    if (direction == "backward" || direction == "-") {
        flags += "+hr-seek";
    }
    const char* arguments[] = { "seek", text.c_str(), flags.c_str(), nullptr };
    api_->command(handle_, arguments);
}

void Player::SetSpeed(double speed) {
    if (handle_ == nullptr) {
        return;
    }
    if (speed > -0.01 && speed < 0.01) {
        speed = 1.0;
    }
    const bool backward = speed < 0.0;
    const double magnitude = std::clamp(std::abs(speed), 0.01, 100.0);
    const std::string previous = get_utf8("play-direction");
    const bool was_backward = previous == "backward" || previous == "-";
    double position = 0.0;
    (void)get_double("time-pos", position);
    // Modern mpv keeps speed positive and reverses direction separately.
    api_->set_property_string(handle_, "play-direction", backward ? "backward" : "forward");
    set_property_double("speed", magnitude);
    if (backward != was_backward) {
        double target = position;
        if (backward) {
            double duration = 0.0;
            const bool has_duration = get_double("duration", duration);
            // Reversing at the very start or at the end has no useful range to
            // play; use mpv's own "start at the end" behavior in both cases.
            if (target < 0.05 || (has_duration && target >= duration - 0.05)) {
                target = 0.0;
            }
        }
        if (snapshot_.has_video && !current_path_.empty()) {
            // mpv cannot switch video direction in place: the pipeline stalls
            // after the internal hr-seek. Reloading with the direction already
            // set starts a clean reverse pipeline.
            Load(current_path_, target, speed);
        } else if (target > 0.0) {
            SeekAbsolute(target, true);
        }
    }
    snapshot_.speed = backward ? -magnitude : magnitude;
}

void Player::SetVolume(double volume) {
    if (handle_ == nullptr) {
        return;
    }
    volume = std::clamp(volume, 0.0, 100.0);
    set_property_double("volume", volume);
    snapshot_.volume = volume;
}

void Player::ToggleMute() {
    if (handle_ == nullptr) {
        return;
    }
    bool muted = false;
    (void)get_flag("mute", muted);
    SetMuted(!muted);
}

void Player::SetMuted(bool muted) {
    if (handle_ == nullptr) {
        return;
    }
    set_property_flag("mute", muted);
    snapshot_.muted = muted;
}

void Player::SetLoop(bool loop) {
    if (handle_ == nullptr) {
        return;
    }
    loop_ = loop;
    set_property_string("loop-file", loop ? "inf" : "no");
    snapshot_.loop = loop;
}

void Player::SetAbLoop(double start, double end) {
    if (handle_ == nullptr) {
        return;
    }
    if (start < 0.0) {
        ClearAbLoop();
        return;
    }
    set_property_double("ab-loop-a", start);
    if (end > start) {
        set_property_double("ab-loop-b", end);
        snapshot_.ab_a = start;
        snapshot_.ab_b = end;
    } else {
        set_property_string("ab-loop-b", "no");
        snapshot_.ab_a = start;
        snapshot_.ab_b = -1.0;
    }
}

void Player::ClearAbLoop() {
    if (handle_ == nullptr) {
        return;
    }
    set_property_string("ab-loop-a", "no");
    set_property_string("ab-loop-b", "no");
    snapshot_.ab_a = -1.0;
    snapshot_.ab_b = -1.0;
}

void Player::SetAudioTrack(std::int64_t id) {
    if (handle_ == nullptr) {
        return;
    }
    if (id < 0) {
        set_property_string("aid", "no");
        return;
    }
    api_->set_property(handle_, "aid", MPV_FORMAT_INT64, &id);
}

void Player::SetSubtitleTrack(std::int64_t id) {
    if (handle_ == nullptr) {
        return;
    }
    if (id < 0) {
        DisableSubtitles();
        return;
    }
    api_->set_property(handle_, "sid", MPV_FORMAT_INT64, &id);
}

void Player::DisableSubtitles() {
    if (handle_ == nullptr) {
        return;
    }
    set_property_string("sid", "no");
}

bool Player::AddSubtitle(const std::wstring& path) {
    if (handle_ == nullptr) {
        return false;
    }
    const std::string utf8 = core::wide_to_utf8(path);
    if (utf8.empty()) {
        return false;
    }
    const char* arguments[] = { "sub-add", utf8.c_str(), "select", nullptr };
    if (api_->command(handle_, arguments) < 0) {
        return false;
    }
    tracks_dirty_ = true;
    return true;
}

bool Player::get_double(const char* name, double& value) const {
    if (handle_ == nullptr) {
        return false;
    }
    double result = 0.0;
    if (api_->get_property(handle_, name, MPV_FORMAT_DOUBLE, &result) < 0) {
        return false;
    }
    value = result;
    return true;
}

bool Player::get_flag(const char* name, bool& value) const {
    if (handle_ == nullptr) {
        return false;
    }
    int result = 0;
    if (api_->get_property(handle_, name, MPV_FORMAT_FLAG, &result) < 0) {
        return false;
    }
    value = result != 0;
    return true;
}

bool Player::get_int64(const char* name, std::int64_t& value) const {
    if (handle_ == nullptr) {
        return false;
    }
    std::int64_t result = 0;
    if (api_->get_property(handle_, name, MPV_FORMAT_INT64, &result) < 0) {
        return false;
    }
    value = result;
    return true;
}

std::string Player::get_utf8(const char* name) const {
    if (handle_ == nullptr) {
        return {};
    }
    char* result = api_->get_property_string(handle_, name);
    if (result == nullptr) {
        return {};
    }
    std::string value(result);
    api_->free(result);
    return value;
}

std::wstring Player::get_string(const char* name) const {
    return core::utf8_to_wide(get_utf8(name));
}

std::vector<PlayerTrack> Player::read_tracks(const char* type) const {
    std::vector<PlayerTrack> tracks;
    if (handle_ == nullptr) {
        return tracks;
    }
    mpv_node node{};
    if (api_->get_property(handle_, "track-list", MPV_FORMAT_NODE, &node) < 0) {
        return tracks;
    }
    if (node.format == MPV_FORMAT_NODE_ARRAY && node.u.list != nullptr) {
        const mpv_node_list* list = node.u.list;
        for (int index = 0; index < list->num; ++index) {
            const mpv_node* item = &list->values[index];
            const std::string item_type = map_string(item, "type");
            if (item_type != type) {
                continue;
            }
            PlayerTrack track;
            track.id = map_int64(item, "id");
            track.title = core::utf8_to_wide(map_string(item, "title"));
            track.language = core::utf8_to_wide(map_string(item, "lang"));
            track.codec = core::utf8_to_wide(map_string(item, "codec"));
            track.selected = map_flag(item, "selected");
            track.external = map_flag(item, "external");
            if (track.title.empty()) {
                track.title = core::utf8_to_wide(
                    track_label({}, map_string(item, "lang"), map_string(item, "codec"),
                                track.id));
            }
            tracks.push_back(std::move(track));
        }
    }
    api_->free_node_contents(&node);
    return tracks;
}

std::vector<PlayerChapter> Player::read_chapters() const {
    std::vector<PlayerChapter> chapters;
    if (handle_ == nullptr) {
        return chapters;
    }
    mpv_node node{};
    if (api_->get_property(handle_, "chapter-list", MPV_FORMAT_NODE, &node) < 0) {
        return chapters;
    }
    if (node.format == MPV_FORMAT_NODE_ARRAY && node.u.list != nullptr) {
        const mpv_node_list* list = node.u.list;
        for (int index = 0; index < list->num; ++index) {
            const mpv_node* item = &list->values[index];
            PlayerChapter chapter;
            chapter.time = map_double(item, "time");
            chapter.title = core::utf8_to_wide(map_string(item, "title"));
            chapters.push_back(std::move(chapter));
        }
    }
    api_->free_node_contents(&node);
    return chapters;
}

void Player::refresh_tracks() {
    audio_tracks_ = read_tracks("audio");
    subtitle_tracks_ = read_tracks("sub");
    snapshot_.audio_tracks = audio_tracks_;
    snapshot_.subtitle_tracks = subtitle_tracks_;
    snapshot_.chapters = chapters_;
}

void Player::set_property_flag(const char* name, bool value) {
    if (handle_ == nullptr) {
        return;
    }
    int flag = value ? 1 : 0;
    api_->set_property(handle_, name, MPV_FORMAT_FLAG, &flag);
}

void Player::set_property_double(const char* name, double value) {
    if (handle_ == nullptr) {
        return;
    }
    api_->set_property(handle_, name, MPV_FORMAT_DOUBLE, &value);
}

void Player::set_property_string(const char* name, const char* value) {
    if (handle_ == nullptr) {
        return;
    }
    api_->set_property_string(handle_, name, value);
}

int Player::command(std::initializer_list<const char*> arguments) {
    if (handle_ == nullptr) {
        return -1;
    }
    std::vector<const char*> list(arguments);
    list.push_back(nullptr);
    return api_->command(handle_, list.data());
}

void Player::update_snapshot() {
    if (handle_ == nullptr) {
        return;
    }

    bool paused = true;
    (void)get_flag("pause", paused);
    snapshot_.paused = paused;

    bool eof = false;
    if (get_flag("eof-reached", eof)) {
        eof_ = eof;
    }
    snapshot_.eof = eof_ || eof;

    bool seeking = false;
    (void)get_flag("seeking", seeking);
    snapshot_.seeking = seeking;

    bool buffering = false;
    (void)get_flag("paused-for-cache", buffering);
    snapshot_.buffering = buffering;

    bool muted = false;
    (void)get_flag("mute", muted);
    snapshot_.muted = muted;

    double value = 0.0;
    if (get_double("time-pos", value)) {
        snapshot_.position = value;
    }
    if (get_double("duration", value)) {
        snapshot_.duration = value;
    }
    const std::string direction = get_utf8("play-direction");
    const bool backward = direction == "backward" || direction == "-";
    if (get_double("speed", value)) {
        snapshot_.speed = backward ? -value : value;
    }
    if (get_double("volume", value)) {
        snapshot_.volume = value;
    }

    std::int64_t integer = 0;
    if (get_int64("width", integer)) {
        snapshot_.video_width = static_cast<std::uint32_t>(std::max<std::int64_t>(0, integer));
    }
    if (get_int64("height", integer)) {
        snapshot_.video_height = static_cast<std::uint32_t>(std::max<std::int64_t>(0, integer));
    }

    const std::string video = get_utf8("video");
    snapshot_.has_video = !video.empty() && video != "no";
    const std::string audio = get_utf8("audio");
    snapshot_.has_audio = !audio.empty() && audio != "no";

    const std::string loop = get_utf8("loop-file");
    snapshot_.loop = loop == "inf" || loop == "yes";

    double ab = 0.0;
    snapshot_.ab_a = get_double("ab-loop-a", ab) ? ab : -1.0;
    snapshot_.ab_b = get_double("ab-loop-b", ab) ? ab : -1.0;

    snapshot_.loaded = loaded_;
    snapshot_.playing = loaded_ && !paused && !snapshot_.eof;
    snapshot_.ready = true;
    if (loaded_) {
        snapshot_.chapters = chapters_;
    }
}

} // namespace uf::media
