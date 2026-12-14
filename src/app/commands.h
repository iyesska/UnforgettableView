#pragma once

namespace uf::app {

/// Commands offered by the toolbar overflow menu and the media context menu.
enum class ViewCommand : int {
    Rename = 1,
    MoveToRecycleBin,
    ShowInExplorer,
    OpenWith,
    CopyPath,
    SetDefaultViewer,
    OpenDefaultApps,
    RestorePreviousDefaults,
    ThemeDark,
    ThemeLight,
    ThemeSystem,
    LanguageEnglish,
    LanguageSpanish,
    LanguageSystem,
    ToggleRememberPosition,
    SlideshowInterval,
    Slideshow3s,
    Slideshow5s,
    Slideshow10s,
    Slideshow15s,
    Slideshow30s,
    KeyboardShortcuts,
    About,
};

} // namespace uf::app
