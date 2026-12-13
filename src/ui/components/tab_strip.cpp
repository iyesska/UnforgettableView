#include "ui/components/tab_strip.h"

#include "core/text/localization.h"
#include "ui/rendering/icons.h"

#include <algorithm>
#include <utility>

namespace uf::ui {
namespace {

constexpr float kNewTabSize = 28.0f;
constexpr float kCloseSize = 18.0f;
constexpr float kTabIconSize = 14.0f;
constexpr float kTabSidePadding = 10.0f;

Icon icon_for_kind(core::MediaKind kind) {
    switch (kind) {
    case core::MediaKind::Video:
        return Icon::Videos;
    case core::MediaKind::Audio:
        return Icon::Music;
    case core::MediaKind::Animation:
    case core::MediaKind::Image:
        return Icon::Pictures;
    case core::MediaKind::None:
    default:
        return Icon::File;
    }
}

} // namespace

void TabStrip::SetCallbacks(Callbacks callbacks) {
    callbacks_ = std::move(callbacks);
}

void TabStrip::SetTabs(std::vector<Tab> tabs, std::size_t active) {
    tabs_ = std::move(tabs);
    active_ = tabs_.empty() ? 0 : std::min(active, tabs_.size() - 1);
    hovered_ = {};
    pressed_ = {};
    if (keyboard_focus_ >= tabs_.size()) {
        keyboard_focus_ = active_;
    }
    EnsureActiveVisible();
}

void TabStrip::Layout(D2D1_RECT_F bounds) {
    bounds_ = bounds;
    EnsureActiveVisible();
}

void TabStrip::Paint(Renderer& renderer, const Theme& theme, bool window_active) {
    ID2D1HwndRenderTarget* target = renderer.target();
    if (target == nullptr || bounds_.right <= bounds_.left) {
        return;
    }

    const D2D1_RECT_F new_rect = NewTabRect();

    target->PushAxisAlignedClip(
        D2D1::RectF(bounds_.left, bounds_.top, bounds_.left + TabRegionWidth(), bounds_.bottom),
        D2D1_ANTIALIAS_MODE_ALIASED);
    for (std::size_t index = 0; index < tabs_.size(); ++index) {
        const D2D1_RECT_F rect = TabRect(index);
        if (rect.left >= bounds_.right || rect.right <= bounds_.left) {
            continue;
        }
        const bool is_active = index == active_;
        const bool is_hovered = hovered_.hit == Hit::Tab && hovered_.index == index;
        const bool is_pressed = pressed_.hit == Hit::Tab && pressed_.index == index;
        const bool close_hovered = hovered_.hit == Hit::Close && hovered_.index == index;
        const bool close_pressed = pressed_.hit == Hit::Close && pressed_.index == index;

        D2D1_COLOR_F fill = theme.chrome;
        if (is_active) {
            fill = theme.content;
        } else if (is_pressed) {
            fill = theme.active;
        } else if (is_hovered || close_hovered) {
            fill = theme.hover;
        }
        if (ID2D1SolidColorBrush* brush = renderer.brush(fill)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(rect, kTabRadius, kTabRadius), brush);
            if (is_active) {
                const D2D1_RECT_F neck = D2D1::RectF(rect.left, rect.bottom - kTabRadius,
                                                     rect.right, bounds_.bottom);
                target->FillRectangle(neck, brush);
            }
        }

        if (is_active) {
            const float underline_width = std::min(32.0f, std::max(0.0f, rect_width(rect) - 24.0f));
            const float center = (rect.left + rect.right) * 0.5f;
            const D2D1_RECT_F underline = D2D1::RectF(center - underline_width * 0.5f,
                                                       bounds_.bottom - 2.0f,
                                                       center + underline_width * 0.5f,
                                                       bounds_.bottom);
            if (ID2D1SolidColorBrush* brush = renderer.brush(theme.accent)) {
                target->FillRectangle(underline, brush);
            }
        }

        const bool show_close = is_active || is_hovered || close_hovered;
        const float text_left = rect.left + kTabSidePadding + kTabIconSize + 8.0f;
        const float text_right = show_close ? CloseRect(index).left - 2.0f : rect.right - 8.0f;
        const D2D1_RECT_F icon_rect = D2D1::RectF(
            rect.left + kTabSidePadding, rect.top + (kTabHeight - kTabIconSize) * 0.5f,
            rect.left + kTabSidePadding + kTabIconSize,
            rect.top + (kTabHeight + kTabIconSize) * 0.5f);
        const D2D1_COLOR_F icon_color = is_active ? theme.text_secondary : theme.text_muted;
        draw_icon(renderer, icon_for_kind(tabs_[index].kind), icon_rect, icon_color, 1.2f);

        const D2D1_RECT_F text_rect = D2D1::RectF(text_left, rect.top, std::max(text_left, text_right),
                                                   rect.bottom);
        const D2D1_COLOR_F text_color = is_active ? theme.text
                                                  : (is_hovered ? theme.text : theme.text_secondary);
        renderer.draw_text(tabs_[index].title, text_rect, 12.0f,
                           is_active ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM,
                           window_active ? text_color : theme.text_muted);

        if (show_close) {
            const D2D1_RECT_F close = CloseRect(index);
            if (close_hovered || close_pressed) {
                if (ID2D1SolidColorBrush* brush = renderer.brush(theme.hover)) {
                    target->FillRoundedRectangle(D2D1::RoundedRect(close, 5.0f, 5.0f), brush);
                }
            }
            const D2D1_COLOR_F close_color =
                close_hovered ? (close_pressed ? theme.active : theme.text) : theme.text_muted;
            const D2D1_RECT_F glyph = inset(close, 5.0f);
            draw_icon(renderer, Icon::Close, glyph, close_color, 1.15f);
        }

        if (has_keyboard_focus_ && keyboard_focus_ == index) {
            const D2D1_RECT_F focus = inset(rect, 1.5f);
            if (ID2D1SolidColorBrush* brush = renderer.brush(theme.accent)) {
                target->DrawRoundedRectangle(D2D1::RoundedRect(focus, kTabRadius - 1.5f,
                                                               kTabRadius - 1.5f),
                                             brush, 1.5f);
            }
        }
    }
    target->PopAxisAlignedClip();

    const bool new_hovered = hover_new_tab_ || (hovered_.hit == Hit::NewTab);
    const bool new_pressed = pressed_new_tab_ || (pressed_.hit == Hit::NewTab);
    if (new_hovered || new_pressed) {
        const D2D1_COLOR_F fill = new_pressed ? theme.active : theme.hover;
        if (ID2D1SolidColorBrush* brush = renderer.brush(fill)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(new_rect, 7.0f, 7.0f), brush);
        }
    }
    const D2D1_RECT_F plus_glyph = inset(new_rect, 8.0f);
    draw_icon(renderer, Icon::Plus, plus_glyph,
              new_hovered ? theme.text : theme.text_muted, 1.2f);
}

bool TabStrip::OnMouseMove(float x, float y) {
    const HitResult previous = hovered_;
    hovered_ = HitTest(x, y);
    hover_new_tab_ = hovered_.hit == Hit::NewTab;
    return previous.hit != hovered_.hit || previous.index != hovered_.index;
}

bool TabStrip::OnMouseDown(float x, float y) {
    const HitResult hit = HitTest(x, y);
    pressed_ = hit;
    pressed_new_tab_ = hit.hit == Hit::NewTab;
    return hit.hit != Hit::None;
}

bool TabStrip::OnMouseUp(float x, float y) {
    const HitResult hit = HitTest(x, y);
    const HitResult pressed = pressed_;
    pressed_ = {};
    pressed_new_tab_ = false;
    if (hit.hit == Hit::None || hit.hit != pressed.hit || hit.index != pressed.index) {
        return false;
    }

    switch (hit.hit) {
    case Hit::Tab:
        if (callbacks_.select) {
            callbacks_.select(hit.index);
        }
        break;
    case Hit::Close:
        if (callbacks_.close) {
            callbacks_.close(hit.index);
        }
        break;
    case Hit::NewTab:
        if (callbacks_.new_tab) {
            callbacks_.new_tab();
        }
        break;
    case Hit::None:
        break;
    }
    return true;
}

void TabStrip::OnMouseLeave() {
    hovered_ = {};
    pressed_ = {};
    hover_new_tab_ = false;
    pressed_new_tab_ = false;
}

bool TabStrip::ScrollBy(float delta) {
    const float max = MaxScroll();
    if (max <= 0.0f) {
        return false;
    }
    const float next = std::clamp(scroll_ + delta, 0.0f, max);
    if (next == scroll_) {
        return true;
    }
    scroll_ = next;
    hovered_ = {};
    return true;
}

void TabStrip::SetKeyboardFocus(std::size_t index) {
    has_keyboard_focus_ = true;
    keyboard_focus_ = index;
}

void TabStrip::ClearKeyboardFocus() {
    has_keyboard_focus_ = false;
}

std::size_t TabStrip::count() const noexcept {
    return tabs_.size();
}

std::size_t TabStrip::active() const noexcept {
    return active_;
}

D2D1_RECT_F TabStrip::bounds() const noexcept {
    return bounds_;
}

bool TabStrip::contains_point(float x, float y) const {
    return contains(bounds_, x, y);
}

D2D1_RECT_F TabStrip::tab_rect(std::size_t index) const {
    return TabRect(index);
}

D2D1_RECT_F TabStrip::close_rect(std::size_t index) const {
    return CloseRect(index);
}

D2D1_RECT_F TabStrip::new_tab_rect() const {
    return NewTabRect();
}

bool TabStrip::tab_visible(std::size_t index) const {
    if (index >= tabs_.size()) {
        return false;
    }
    const D2D1_RECT_F rect = TabRect(index);
    return rect.right > bounds_.left && rect.left < bounds_.left + TabRegionWidth();
}

TabStrip::HitResult TabStrip::HitTest(float x, float y) const {
    if (!contains(bounds_, x, y)) {
        return {};
    }
    if (contains(NewTabRect(), x, y)) {
        return { Hit::NewTab, 0 };
    }
    const float region_right = bounds_.left + TabRegionWidth();
    if (x > region_right) {
        return {};
    }
    for (std::size_t index = 0; index < tabs_.size(); ++index) {
        const D2D1_RECT_F rect = TabRect(index);
        if (rect.left >= region_right) {
            break;
        }
        if (rect.right <= bounds_.left) {
            continue;
        }
        if (contains(CloseRect(index), x, y)) {
            return { Hit::Close, index };
        }
        if (contains(rect, x, y)) {
            return { Hit::Tab, index };
        }
    }
    return {};
}

D2D1_RECT_F TabStrip::TabRect(std::size_t index) const {
    const float width = TabWidth();
    const float left =
        bounds_.left + static_cast<float>(index) * (width + kTabGap) - scroll_;
    return D2D1::RectF(left, bounds_.top + kTabTop, left + width,
                       bounds_.top + kTabTop + kTabHeight);
}

D2D1_RECT_F TabStrip::CloseRect(std::size_t index) const {
    const D2D1_RECT_F rect = TabRect(index);
    return D2D1::RectF(rect.right - 6.0f - kCloseSize,
                       rect.top + (kTabHeight - kCloseSize) * 0.5f,
                       rect.right - 6.0f,
                       rect.top + (kTabHeight + kCloseSize) * 0.5f);
}

D2D1_RECT_F TabStrip::NewTabRect() const {
    const float after_tabs =
        bounds_.left + static_cast<float>(tabs_.size()) * (TabWidth() + kTabGap) - scroll_;
    const float left = std::min(after_tabs, bounds_.right - kNewTabSize);
    return D2D1::RectF(left, bounds_.top + kTabTop + 2.0f, left + kNewTabSize,
                       bounds_.top + kTabTop + 2.0f + kNewTabSize);
}

float TabStrip::TabWidth() const {
    const float available = TabRegionWidth();
    if (tabs_.empty()) {
        return kTabMinWidth;
    }
    const float gaps = static_cast<float>(tabs_.size() - 1) * kTabGap;
    return std::clamp((available - gaps) / static_cast<float>(tabs_.size()), kTabMinWidth,
                      kTabMaxWidth);
}

float TabStrip::TabRegionWidth() const {
    return std::max(0.0f, rect_width(bounds_) - kNewTabSize - kTabGap);
}

float TabStrip::MaxScroll() const {
    if (tabs_.empty()) {
        return 0.0f;
    }
    const float content = static_cast<float>(tabs_.size()) * (TabWidth() + kTabGap) - kTabGap;
    return std::max(0.0f, content - TabRegionWidth());
}

void TabStrip::EnsureActiveVisible() {
    if (tabs_.empty()) {
        scroll_ = 0.0f;
        return;
    }
    const float width = TabWidth();
    const float raw_left = static_cast<float>(active_) * (width + kTabGap);
    const float region = TabRegionWidth();
    float target = scroll_;
    if (raw_left - target < 0.0f) {
        target = raw_left;
    } else if (raw_left - target + width > region) {
        target = raw_left + width - region;
    }
    scroll_ = std::clamp(target, 0.0f, MaxScroll());
}

} // namespace uf::ui
