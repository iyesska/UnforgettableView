#pragma once

#include "ui/accessibility/uia_provider.h"
#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"

#include <windows.h>

#include <string>
#include <string_view>
#include <vector>

namespace uf::app {

/// Borderless modal dialog for the read-only Help surface: the keyboard
/// shortcut reference and the About page. Both share the same header, footer
/// and scrolling body; no file is ever modified from here.
class HelpDialog {
public:
    HelpDialog() = default;
    ~HelpDialog();

    HelpDialog(const HelpDialog&) = delete;
    HelpDialog& operator=(const HelpDialog&) = delete;

    bool Initialize(HINSTANCE instance, HWND owner, std::wstring& error);
    void Shutdown();
    void SetTheme(const ui::Theme& theme);

    void ShowShortcuts();
    void ShowAbout(std::wstring version);
    void Close();

    [[nodiscard]] bool open() const noexcept;

private:
    enum class Mode { None, Shortcuts, About };

    struct Row {
        std::wstring label;
        std::wstring keys;
        bool heading = false;
        bool paragraph = false;
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam,
                                       LPARAM lparam);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    void ResetContent();
    void BuildShortcutRows();
    void BuildAboutRows(std::wstring_view version);
    void Layout();
    void Paint();
    void PositionWindow();
    void ScrollBy(float delta);
    [[nodiscard]] float RowHeight(const Row& row) const;
    [[nodiscard]] float RowGap(const Row& row) const;
    [[nodiscard]] D2D1_RECT_F RowRect(std::size_t index) const;
    [[nodiscard]] float ContentHeight() const;
    [[nodiscard]] float MaxScroll() const;
    [[nodiscard]] float Scale() const;
    [[nodiscard]] int ButtonHitTest(float x, float y) const;
    [[nodiscard]] RECT ScreenBounds(D2D1_RECT_F rect) const;
    [[nodiscard]] std::vector<ui::UiaElement> BuildUiaElements();
    void InvokeUia(std::wstring_view key);
    void FocusUia(std::wstring_view key);
    void SetUiaValue(std::wstring_view key, double value);

    HWND window_ = nullptr;
    HWND owner_ = nullptr;
    HINSTANCE instance_ = nullptr;
    ui::Renderer renderer_;
    ui::UiaProvider uia_;
    ui::Theme theme_;
    Mode mode_ = Mode::None;
    bool open_ = false;
    int hovered_button_ = 0;
    int pressed_button_ = 0;
    float scroll_ = 0.0f;
    std::wstring title_;
    std::wstring lead_;
    std::vector<Row> rows_;
    D2D1_RECT_F body_rect_{};
    D2D1_RECT_F close_rect_{};
    float width_dip_ = 560.0f;
    float height_dip_ = 600.0f;
};

} // namespace uf::app
