#include "core/storage/settings.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <filesystem>

namespace uf::core {
namespace {

constexpr std::size_t kMaxSavedPositions = 60;

std::wstring read_string(const std::wstring& path, const wchar_t* section,
                         const wchar_t* key, const wchar_t* fallback = L"") {
    std::wstring buffer(2048, L'\0');
    const DWORD length = GetPrivateProfileStringW(section, key, fallback, buffer.data(),
                                                  static_cast<DWORD>(buffer.size()),
                                                  path.c_str());
    buffer.resize(length);
    return buffer;
}

int read_int(const std::wstring& path, const wchar_t* section, const wchar_t* key,
             int fallback) {
    return static_cast<int>(GetPrivateProfileIntW(section, key, fallback, path.c_str()));
}

double read_double(const std::wstring& path, const wchar_t* section, const wchar_t* key,
                   double fallback) {
    const std::wstring text = read_string(path, section, key, L"");
    if (text.empty()) {
        return fallback;
    }
    try {
        return std::stod(text);
    } catch (...) {
        return fallback;
    }
}

bool read_bool(const std::wstring& path, const wchar_t* section, const wchar_t* key,
               bool fallback) {
    return read_int(path, section, key, fallback ? 1 : 0) != 0;
}

void write_value(const std::wstring& path, const wchar_t* section, const wchar_t* key,
                 const std::wstring& value) {
    WritePrivateProfileStringW(section, key, value.c_str(), path.c_str());
}

void write_bool(const std::wstring& path, const wchar_t* section, const wchar_t* key,
                bool value) {
    write_value(path, section, key, value ? L"1" : L"0");
}

std::wstring theme_id(ThemeMode mode) {
    switch (mode) {
    case ThemeMode::Dark:
        return L"dark";
    case ThemeMode::Light:
        return L"light";
    case ThemeMode::System:
    default:
        return L"system";
    }
}

ThemeMode theme_from_id(std::wstring_view id) {
    if (id == L"dark") {
        return ThemeMode::Dark;
    }
    if (id == L"light") {
        return ThemeMode::Light;
    }
    return ThemeMode::System;
}

void load_positions(const std::wstring& path, Settings& settings) {
    std::vector<wchar_t> buffer(32767, L'\0');
    const DWORD length = GetPrivateProfileSectionW(
        L"Positions", buffer.data(), static_cast<DWORD>(buffer.size()), path.c_str());
    if (length == 0) {
        return;
    }
    const wchar_t* cursor = buffer.data();
    const wchar_t* end = buffer.data() + length;
    while (cursor < end && *cursor != L'\0') {
        const std::wstring_view entry(cursor);
        cursor += entry.size() + 1;
        const std::size_t split = entry.find(L'=');
        if (split == std::wstring_view::npos || split == 0) {
            continue;
        }
        try {
            const double seconds = std::stod(std::wstring(entry.substr(split + 1)));
            if (!std::isfinite(seconds) || seconds <= 0.0) {
                continue;
            }
            PlaybackPosition position;
            position.path = std::wstring(entry.substr(0, split));
            position.seconds = seconds;
            settings.positions.push_back(std::move(position));
        } catch (...) {
            continue;
        }
    }
    if (settings.positions.size() > kMaxSavedPositions) {
        settings.positions.erase(
            settings.positions.begin(),
            settings.positions.begin() +
                static_cast<std::ptrdiff_t>(settings.positions.size() - kMaxSavedPositions));
    }
}

void save_positions(const std::wstring& path, const Settings& settings) {
    WritePrivateProfileStringW(L"Positions", nullptr, nullptr, path.c_str());
    const std::size_t start = settings.positions.size() > kMaxSavedPositions
                                  ? settings.positions.size() - kMaxSavedPositions
                                  : 0;
    for (std::size_t index = start; index < settings.positions.size(); ++index) {
        const PlaybackPosition& position = settings.positions[index];
        if (position.path.empty() || position.path.find(L'=') != std::wstring::npos) {
            continue;
        }
        wchar_t value[64] = {};
        swprintf_s(value, L"%.3f", position.seconds);
        WritePrivateProfileStringW(L"Positions", position.path.c_str(), value, path.c_str());
    }
}

} // namespace

std::wstring default_settings_path() {
    PWSTR known = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &known)) &&
        known != nullptr) {
        std::wstring path(known);
        CoTaskMemFree(known);
        path += L"\\UnforgettableView";
        std::error_code error;
        std::filesystem::create_directories(path, error);
        return path + L"\\settings.ini";
    }
    return L"settings.ini";
}

Settings load_settings(const std::wstring& path) {
    Settings settings;
    settings.language = Language::System;
    Language parsed = Language::System;
    if (language_from_id(read_string(path, L"General", L"language", L"system"), parsed)) {
        settings.language = parsed;
    }
    settings.theme = theme_from_id(read_string(path, L"General", L"theme", L"system"));
    settings.welcome_seen = read_bool(path, L"General", L"welcome", false);
    settings.info_visible = read_bool(path, L"View", L"info", false);
    settings.grid_visible = read_bool(path, L"View", L"grid", false);
    settings.slideshow = read_bool(path, L"View", L"slideshow", false);
    settings.remember_position = read_bool(path, L"Playback", L"remember_position", true);
    settings.loop = read_bool(path, L"Playback", L"loop", false);
    settings.slideshow_seconds = std::clamp(
        read_int(path, L"View", L"slideshow_seconds", 5), 2, 60);
    settings.volume = std::clamp(read_double(path, L"Playback", L"volume", 100.0), 0.0, 100.0);
    settings.speed = std::clamp(read_double(path, L"Playback", L"speed", 1.0), 0.1, 8.0);
    settings.maximized = read_bool(path, L"Window", L"maximized", false);
    settings.has_window_position = read_bool(path, L"Window", L"has_position", false);
    settings.window_x = read_int(path, L"Window", L"x", 0);
    settings.window_y = read_int(path, L"Window", L"y", 0);
    settings.window_width = std::clamp(read_int(path, L"Window", L"width", 1280), 720, 10000);
    settings.window_height = std::clamp(read_int(path, L"Window", L"height", 820), 520, 10000);
    settings.last_folder = read_string(path, L"Session", L"last_folder", L"");
    settings.active_tab = std::max(0, read_int(path, L"Session", L"active_tab", 0));
    const int tab_count = std::clamp(read_int(path, L"Session", L"tab_count", 0), 0, 64);
    for (int index = 0; index < tab_count; ++index) {
        const std::wstring key = L"tab_" + std::to_wstring(index);
        const std::wstring value = read_string(path, L"Session", key.c_str(), L"");
        if (!value.empty()) {
            settings.tabs.push_back(value);
        }
    }
    load_positions(path, settings);
    return settings;
}

void save_settings(const std::wstring& path, const Settings& settings) {
    write_value(path, L"General", L"language", std::wstring(language_id(settings.language)));
    write_value(path, L"General", L"theme", theme_id(settings.theme));
    write_bool(path, L"General", L"welcome", settings.welcome_seen);
    write_bool(path, L"View", L"info", settings.info_visible);
    write_bool(path, L"View", L"grid", settings.grid_visible);
    write_value(path, L"View", L"slideshow_seconds", std::to_wstring(settings.slideshow_seconds));
    write_bool(path, L"Playback", L"remember_position", settings.remember_position);
    write_bool(path, L"Playback", L"loop", settings.loop);
    write_value(path, L"Playback", L"volume", std::to_wstring(settings.volume));
    write_value(path, L"Playback", L"speed", std::to_wstring(settings.speed));
    write_bool(path, L"Window", L"maximized", settings.maximized);
    write_bool(path, L"Window", L"has_position", settings.has_window_position);
    write_value(path, L"Window", L"x", std::to_wstring(settings.window_x));
    write_value(path, L"Window", L"y", std::to_wstring(settings.window_y));
    write_value(path, L"Window", L"width", std::to_wstring(settings.window_width));
    write_value(path, L"Window", L"height", std::to_wstring(settings.window_height));
    write_value(path, L"Session", L"last_folder", settings.last_folder);
    write_value(path, L"Session", L"active_tab", std::to_wstring(settings.active_tab));
    write_value(path, L"Session", L"tab_count", std::to_wstring(settings.tabs.size()));
    for (std::size_t index = 0; index < settings.tabs.size(); ++index) {
        const std::wstring key = L"tab_" + std::to_wstring(index);
        write_value(path, L"Session", key.c_str(), settings.tabs[index]);
    }
    save_positions(path, settings);
}

} // namespace uf::core
