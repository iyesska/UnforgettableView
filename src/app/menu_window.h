#pragma once

#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

namespace uf::app {

struct MenuItem {
    int command = 0;
    std::wstring label;
    std::wstring shortcut;
    bool danger = false;
    bool separator_before = false;
    bool enabled = true;
    bool checked = false;
    /// A non-interactive group label inside the menu.
    bool header = false;
};

/// A no-activate popup menu rendered with Direct2D above the media surface.
/// The owner window forwards keyboard navigation while the menu is open.
class MenuWindow {
public:
    using CommandCallback = std::function<void(int command)>;

    MenuWindow() = default;
    ~MenuWindow();

    MenuWindow(const MenuWindow&) = delete;
    MenuWindow& operator=(const MenuWindow&) = delete;

    bool Initialize(HINSTANCE instance, HWND owner, std::wstring& error);
    void Shutdown();

    void SetCallback(CommandCallback callback);
    void SetTheme(const ui::Theme& theme);

    /// Opens the menu with its top-left corner at `top_left` in the owner's
    /// client coordinates (DIPs). The position is clamped to the work area.
    void Open(std::vector<MenuItem> items, D2D1_POINT_2F top_left);
    void Close();

    [[nodiscard]] bool open() const noexcept;
    /// Handles Up/Down/Home/End/Enter/Escape. Returns true when consumed.
    bool HandleKey(UINT key);

    /// The rows of the open menu, for the owner's UI Automation snapshot.
    [[nodiscard]] std::size_t item_count() const noexcept;
    [[nodiscard]] const MenuItem& item(std::size_t index) const;
    /// Bounds of a row in physical screen pixels.
    [[nodiscard]] D2D1_RECT_F item_screen_rect(std::size_t index) const;
    /// The row highlighted with the keyboard, or -1.
    [[nodiscard]] int selected_index() const noexcept;
    /// Activates a row as a mouse click would. Returns false when the menu is
    /// closed, the index is out of range or the row is disabled.
    bool ActivateItem(std::size_t index);
    /// Highlights a row as the keyboard would, without activating it.
    void SelectItem(std::size_t index);

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam,
                                       LPARAM lparam);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    void Paint();
    void MoveSelection(int delta);
    void Invoke(int index);
    [[nodiscard]] int HitTest(float x, float y) const;
    [[nodiscard]] D2D1_RECT_F ItemRect(std::size_t index) const;
    [[nodiscard]] float Scale() const;

    HWND window_ = nullptr;
    HWND owner_ = nullptr;
    ui::Renderer renderer_;
    ui::Theme theme_;
    std::vector<MenuItem> items_;
    CommandCallback callback_;
    bool open_ = false;
    bool painting_ready_ = false;
    float width_dip_ = 0.0f;
    float height_dip_ = 0.0f;
    int hovered_ = -1;
    int selected_ = -1;
};

} // namespace uf::app
