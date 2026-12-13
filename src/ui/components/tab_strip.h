#pragma once

#include "core/filesystem/media_types.h"
#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"
#include "ui/ui_geometry.h"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace uf::ui {

class TabStrip {
public:
    struct Tab {
        std::wstring path;
        std::wstring title;
        core::MediaKind kind = core::MediaKind::None;
    };

    struct Callbacks {
        std::function<void(std::size_t)> select;
        std::function<void(std::size_t)> close;
        std::function<void()> new_tab;
    };

    void SetCallbacks(Callbacks callbacks);
    void SetTabs(std::vector<Tab> tabs, std::size_t active);
    void Layout(D2D1_RECT_F bounds);
    void Paint(Renderer& renderer, const Theme& theme, bool window_active);

    bool OnMouseMove(float x, float y);
    bool OnMouseDown(float x, float y);
    bool OnMouseUp(float x, float y);
    void OnMouseLeave();
    /// Scrolls the tab row horizontally when it overflows. Returns true when the
    /// strip can scroll.
    bool ScrollBy(float delta);
    void SetKeyboardFocus(std::size_t index);
    void ClearKeyboardFocus();

    [[nodiscard]] std::size_t count() const noexcept;
    [[nodiscard]] std::size_t active() const noexcept;
    [[nodiscard]] D2D1_RECT_F bounds() const noexcept;
    [[nodiscard]] bool contains_point(float x, float y) const;
    [[nodiscard]] D2D1_RECT_F tab_rect(std::size_t index) const;
    [[nodiscard]] D2D1_RECT_F close_rect(std::size_t index) const;
    [[nodiscard]] D2D1_RECT_F new_tab_rect() const;
    /// True when any part of the tab falls inside the visible tab row.
    [[nodiscard]] bool tab_visible(std::size_t index) const;

private:
    enum class Hit {
        None,
        Tab,
        Close,
        NewTab,
    };

    struct HitResult {
        Hit hit = Hit::None;
        std::size_t index = 0;
    };

    [[nodiscard]] HitResult HitTest(float x, float y) const;
    [[nodiscard]] D2D1_RECT_F TabRect(std::size_t index) const;
    [[nodiscard]] D2D1_RECT_F CloseRect(std::size_t index) const;
    [[nodiscard]] D2D1_RECT_F NewTabRect() const;
    [[nodiscard]] float TabWidth() const;
    [[nodiscard]] float TabRegionWidth() const;
    [[nodiscard]] float MaxScroll() const;
    void EnsureActiveVisible();

    std::vector<Tab> tabs_;
    std::size_t active_ = 0;
    D2D1_RECT_F bounds_{};
    float scroll_ = 0.0f;
    HitResult hovered_{};
    HitResult pressed_{};
    bool hover_new_tab_ = false;
    bool pressed_new_tab_ = false;
    bool has_keyboard_focus_ = false;
    std::size_t keyboard_focus_ = 0;
    Callbacks callbacks_;
};

} // namespace uf::ui
