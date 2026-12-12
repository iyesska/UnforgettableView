#include "ui/components/toolbar.h"

#include "core/text/format.h"
#include "core/text/localization.h"
#include "ui/rendering/icons.h"
#include <algorithm>
#include <utility>

namespace uf::ui {
namespace {

constexpr float kSeparatorMargin = 8.0f;
constexpr float kLocationGap = 12.0f;
constexpr float kLocationMinWidth = 120.0f;

struct ButtonSpec {
    ToolbarAction action;
    Icon icon;
    std::wstring label;
    std::wstring tooltip;
    bool separator_before;
    bool enabled;
    bool active;
};

} // namespace

void Toolbar::SetCallbacks(Callbacks callbacks) {
    callbacks_ = std::move(callbacks);
}

void Toolbar::Layout(D2D1_RECT_F bounds) {
    bounds_ = bounds;
    BuildButtons(state_);
}

void Toolbar::SetLocation(std::wstring location) {
    location_ = std::move(location);
}

void Toolbar::BuildButtons(const ToolbarState& state) {
    buttons_.clear();
    const std::vector<ButtonSpec> specs{
        { ToolbarAction::Open, Icon::Folder, {}, core::tr(L"Open file"), false, true, false },
        { ToolbarAction::Previous, Icon::ChevronLeft, {}, core::tr(L"Previous file"), false,
          state.has_previous, false },
        { ToolbarAction::Next, Icon::ChevronRight, {}, core::tr(L"Next file"), false,
          state.has_next, false },
        { ToolbarAction::ToggleGrid, Icon::Grid, {}, core::tr(L"Grid"), true, state.has_media,
          state.grid },
        { ToolbarAction::Fit, Icon::Fit, {}, core::tr(L"Fit"), true, state.has_media && !state.time_based,
          state.fit },
        { ToolbarAction::ActualSize, Icon::None, L"100%", core::tr(L"Actual size"), false,
          state.has_media && !state.time_based, !state.fit },
        { ToolbarAction::Rotate, Icon::Rotate, {}, core::tr(L"Rotate"), false,
          state.has_media && !state.time_based, false },
        { ToolbarAction::ToggleSlideshow, Icon::Slideshow, {}, core::tr(L"Slideshow"), true,
          state.has_media && !state.time_based, state.slideshow },
        { ToolbarAction::ToggleInfo, Icon::Info, {}, core::tr(L"Info"), false, state.has_media,
          state.info },
        { ToolbarAction::More, Icon::More, {}, core::tr(L"More"), true, true, false },
    };

    float x = bounds_.left + kToolbarSidePadding;
    const float center_y = bounds_.top + rect_height(bounds_) * 0.5f;
    for (const ButtonSpec& spec : specs) {
        if (spec.separator_before) {
            x += kSeparatorMargin;
        }
        Button button;
        button.action = spec.action;
        button.icon = spec.icon;
        button.label = spec.label;
        button.tooltip = spec.tooltip;
        button.separator_before = spec.separator_before;
        button.enabled = spec.enabled;
        button.active = spec.active;
        const float width = spec.label.empty() ? kToolbarButton : std::max(44.0f, 36.0f);
        button.rect = D2D1::RectF(x, center_y - kToolbarButton * 0.5f, x + width,
                                  center_y + kToolbarButton * 0.5f);
        buttons_.push_back(button);
        x += width + kToolbarGap;
    }

    const float location_left = x + kLocationGap;
    const float location_right = bounds_.right - kToolbarSidePadding;
    if (location_right - location_left >= kLocationMinWidth) {
        location_rect_ = D2D1::RectF(location_left, center_y - 15.0f, location_right,
                                     center_y + 15.0f);
    } else {
        location_rect_ = {};
    }
}

void Toolbar::Paint(Renderer& renderer, const Theme& theme, const ToolbarState& state,
                    const std::wstring& location) {
    ID2D1HwndRenderTarget* target = renderer.target();
    if (target == nullptr) {
        return;
    }
    location_ = location;
    state_ = state;
    BuildButtons(state);

    if (ID2D1SolidColorBrush* background = renderer.brush(theme.chrome)) {
        target->FillRectangle(bounds_, background);
    }
    if (ID2D1SolidColorBrush* border = renderer.brush(theme.border)) {
        target->DrawLine(D2D1::Point2F(bounds_.left, bounds_.bottom - 0.5f),
                         D2D1::Point2F(bounds_.right, bounds_.bottom - 0.5f), border, 1.0f);
    }

    for (std::size_t index = 0; index < buttons_.size(); ++index) {
        const Button& button = buttons_[index];
        if (button.separator_before) {
            const float x = button.rect.left - kSeparatorMargin * 0.5f;
            const D2D1_RECT_F sep = D2D1::RectF(x, button.rect.top + 7.0f, x + 1.0f,
                                                 button.rect.bottom - 7.0f);
            if (ID2D1SolidColorBrush* brush = renderer.brush(theme.border)) {
                target->FillRectangle(sep, brush);
            }
        }

        const bool hovered = index == hovered_ && button.enabled;
        const bool pressed = index == pressed_ && button.enabled;
        if (button.active) {
            if (ID2D1SolidColorBrush* brush = renderer.brush(theme.accent_soft)) {
                target->FillRoundedRectangle(D2D1::RoundedRect(button.rect, 7.0f, 7.0f), brush);
            }
        } else if (pressed) {
            if (ID2D1SolidColorBrush* brush = renderer.brush(theme.active)) {
                target->FillRoundedRectangle(D2D1::RoundedRect(button.rect, 7.0f, 7.0f), brush);
            }
        } else if (hovered) {
            if (ID2D1SolidColorBrush* brush = renderer.brush(theme.hover)) {
                target->FillRoundedRectangle(D2D1::RoundedRect(button.rect, 7.0f, 7.0f), brush);
            }
        }

        D2D1_COLOR_F color = theme.text_secondary;
        if (!button.enabled) {
            color = theme.text_muted;
        } else if (button.active) {
            color = theme.accent;
        } else if (hovered || pressed) {
            color = theme.text;
        }

        if (button.icon != Icon::None) {
            const D2D1_RECT_F glyph = D2D1::RectF(
                button.rect.left + (rect_width(button.rect) - 16.0f) * 0.5f,
                button.rect.top + (rect_height(button.rect) - 16.0f) * 0.5f,
                button.rect.left + (rect_width(button.rect) + 16.0f) * 0.5f,
                button.rect.top + (rect_height(button.rect) + 16.0f) * 0.5f);
            draw_icon(renderer, button.icon, glyph, color, 1.25f);
        } else {
            renderer.draw_text(button.label, button.rect, 10.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                               color, DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    }

    if (rect_width(location_rect_) > 0.0f) {
        const bool hovered = hovered_location_;
        const bool pressed = pressed_location_;
        D2D1_COLOR_F fill = theme.raised;
        if (pressed) {
            fill = theme.active;
        } else if (hovered) {
            fill = theme.hover;
        }
        if (ID2D1SolidColorBrush* brush = renderer.brush(fill)) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(location_rect_, 8.0f, 8.0f), brush);
        }
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.border)) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(inset(location_rect_, 0.5f), 8.0f, 8.0f), brush, 1.0f);
        }
        const D2D1_RECT_F icon_rect = D2D1::RectF(
            location_rect_.left + 10.0f, location_rect_.top + 8.0f,
            location_rect_.left + 24.0f, location_rect_.top + 22.0f);
        draw_icon(renderer, Icon::Folder, icon_rect, hovered ? theme.text_secondary
                                                             : theme.text_muted, 1.15f);
        renderer.draw_text(location_, inset(location_rect_, 32.0f, 0.0f), 11.5f,
                           DWRITE_FONT_WEIGHT_MEDIUM,
                           hovered ? theme.text : theme.text_secondary);
    }
}

bool Toolbar::OnMouseMove(float x, float y) {
    const std::size_t previous = hovered_;
    const bool previous_location = hovered_location_;
    hovered_ = HitTest(x, y);
    hovered_location_ = hovered_ == static_cast<std::size_t>(-1) &&
                        rect_width(location_rect_) > 0.0f && contains(location_rect_, x, y);
    return previous != hovered_ || previous_location != hovered_location_;
}

bool Toolbar::OnMouseDown(float x, float y) {
    pressed_ = HitTest(x, y);
    pressed_location_ = pressed_ == static_cast<std::size_t>(-1) &&
                        rect_width(location_rect_) > 0.0f && contains(location_rect_, x, y);
    return pressed_ != static_cast<std::size_t>(-1) || pressed_location_;
}

bool Toolbar::OnMouseUp(float x, float y) {
    const std::size_t hit = HitTest(x, y);
    const bool location_hit = rect_width(location_rect_) > 0.0f && contains(location_rect_, x, y);
    const std::size_t pressed = pressed_;
    const bool pressed_location = pressed_location_;
    pressed_ = static_cast<std::size_t>(-1);
    pressed_location_ = false;
    if (location_hit && pressed_location) {
        if (callbacks_.action) {
            callbacks_.action(ToolbarAction::Reveal);
        }
        return true;
    }
    if (hit == static_cast<std::size_t>(-1) || hit != pressed) {
        return false;
    }
    const Button& button = buttons_[hit];
    if (!button.enabled) {
        return true;
    }
    if (callbacks_.action) {
        callbacks_.action(button.action);
    }
    return true;
}

void Toolbar::OnMouseLeave() {
    hovered_ = static_cast<std::size_t>(-1);
    pressed_ = static_cast<std::size_t>(-1);
    hovered_location_ = false;
    pressed_location_ = false;
}

D2D1_RECT_F Toolbar::bounds() const noexcept {
    return bounds_;
}

D2D1_RECT_F Toolbar::action_rect(ToolbarAction action) const noexcept {
    for (const Button& button : buttons_) {
        if (button.action == action && button.enabled) {
            return button.rect;
        }
    }
    return {};
}

D2D1_RECT_F Toolbar::action_bounds(ToolbarAction action, bool* enabled) const noexcept {
    for (const Button& button : buttons_) {
        if (button.action == action) {
            if (enabled != nullptr) {
                *enabled = button.enabled;
            }
            return button.rect;
        }
    }
    if (enabled != nullptr) {
        *enabled = false;
    }
    return {};
}

std::wstring Toolbar::tooltip_for(float x, float y) const {
    const std::size_t hit = HitTest(x, y);
    if (hit != static_cast<std::size_t>(-1)) {
        return buttons_[hit].tooltip;
    }
    if (rect_width(location_rect_) > 0.0f && contains(location_rect_, x, y)) {
        return core::tr(L"Show in Explorer");
    }
    return {};
}

std::size_t Toolbar::HitTest(float x, float y) const {
    if (!contains(bounds_, x, y)) {
        return static_cast<std::size_t>(-1);
    }
    for (std::size_t index = 0; index < buttons_.size(); ++index) {
        if (contains(buttons_[index].rect, x, y)) {
            return index;
        }
    }
    return static_cast<std::size_t>(-1);
}

} // namespace uf::ui
