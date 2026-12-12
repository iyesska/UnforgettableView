#pragma once

#include "core/text/localization.h"

#include <string>
#include <vector>

namespace uf::core {

enum class ThemeMode {
    System,
    Dark,
    Light,
};

struct Settings {
    Language language = Language::System;
    ThemeMode theme = ThemeMode::System;

    bool info_visible = false;
    bool grid_visible = false;
    bool slideshow = false;
    bool loop = false;
    bool remember_position = true;
    int slideshow_seconds = 5;

    double volume = 100.0;
    double speed = 1.0;

    bool maximized = false;
    bool has_window_position = false;
    int window_x = 0;
    int window_y = 0;
    int window_width = 1280;
    int window_height = 820;

    std::vector<std::wstring> tabs;
    int active_tab = 0;
    std::wstring last_folder;
};

[[nodiscard]] std::wstring default_settings_path();
[[nodiscard]] Settings load_settings(const std::wstring& path);
void save_settings(const std::wstring& path, const Settings& settings);

} // namespace uf::core
