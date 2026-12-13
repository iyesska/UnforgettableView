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
    ThemeDark,
    ThemeLight,
    ThemeSystem,
    LanguageEnglish,
    LanguageSpanish,
    LanguageSystem,
    ToggleRememberPosition,
};

} // namespace uf::app
