#pragma once

#include "ui/rendering/renderer.h"
#include "ui/accessibility/uia_provider.h"
#include "ui/theme/theme.h"

#include <windows.h>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace uf::app {

/// Borderless modal dialog rendered with Direct2D. It covers rename, the
/// Recycle Bin confirmation and the one-time default-viewer guide.
class InputDialog {
public:
    /// Returns an empty string when the rename succeeded, otherwise a localized
    /// error shown under the field.
    using RenameHandler = std::function<std::wstring(const std::wstring& name)>;
    using ConfirmHandler = std::function<void()>;

    InputDialog() = default;
    ~InputDialog();

    InputDialog(const InputDialog&) = delete;
    InputDialog& operator=(const InputDialog&) = delete;

    bool Initialize(HINSTANCE instance, HWND owner, std::wstring& error);
    void Shutdown();
    void SetTheme(const ui::Theme& theme);

    void ShowRename(std::wstring current_name, RenameHandler on_rename);
    void ShowConfirm(std::wstring title, std::wstring message, std::wstring confirm_label,
                     bool danger, ConfirmHandler on_confirm,
                     std::wstring cancel_label = {}, std::wstring footnote = {});
    void Close();

    [[nodiscard]] bool open() const noexcept;

private:
    enum class Mode { None, Rename, Confirm };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam,
                                       LPARAM lparam);
    static LRESULT CALLBACK EditProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam,
                                     UINT_PTR subclass, DWORD_PTR ref);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    void ResetContent();
    void Layout();
    void Paint();
    void Submit();
    void Cancel();
    void PositionWindow();
    void UpdateEditBounds();
    void MoveFocus(int delta);
    void FocusButton(int button);
    [[nodiscard]] float Scale() const;
    [[nodiscard]] int ButtonHitTest(float x, float y) const;
    [[nodiscard]] float ButtonWidth(const std::wstring& label, float minimum) const;
    [[nodiscard]] std::vector<ui::UiaElement> BuildUiaElements();
    void InvokeUia(std::wstring_view key);
    void FocusUia(std::wstring_view key);
    void SetUiaText(std::wstring_view key, std::wstring_view value);
    [[nodiscard]] RECT ScreenBounds(D2D1_RECT_F rect) const;
    [[nodiscard]] std::wstring CurrentEditText() const;

    HWND window_ = nullptr;
    HWND owner_ = nullptr;
    HWND edit_ = nullptr;
    HINSTANCE instance_ = nullptr;
    HFONT edit_font_ = nullptr;
    HBRUSH edit_brush_ = nullptr;
    ui::Renderer renderer_;
    ui::UiaProvider uia_;
    ui::Theme theme_;
    Mode mode_ = Mode::None;
    bool open_ = false;
    bool danger_ = false;
    int focus_button_ = 0; // 0 = edit/none, 1 = cancel, 2 = primary
    int hovered_button_ = 0;
    int pressed_button_ = 0;
    std::wstring title_;
    std::wstring message_;
    std::wstring confirm_label_;
    std::wstring cancel_label_;
    std::wstring footnote_;
    std::wstring error_;
    D2D1_RECT_F field_rect_{};
    D2D1_RECT_F cancel_rect_{};
    D2D1_RECT_F primary_rect_{};
    float width_dip_ = 440.0f;
    float height_dip_ = 196.0f;
    RenameHandler rename_;
    ConfirmHandler confirm_;
};

} // namespace uf::app
