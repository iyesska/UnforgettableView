#pragma once

#include "ui/rendering/icons.h"
#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"
#include "ui/ui_geometry.h"

#include <functional>
#include <string>
#include <vector>

namespace uf::ui {

enum class ToolbarAction {
    Open,
    Previous,
    Next,
    ToggleGrid,
    Fit,
    ActualSize,
    Rotate,
    ToggleSlideshow,
    ToggleInfo,
    More,
    Reveal,
};

struct ToolbarState {
    bool has_media = false;
    bool has_previous = false;
    bool has_next = false;
    bool grid = false;
    bool info = false;
    bool slideshow = false;
    bool fit = true;
    bool time_based = false;
};

class Toolbar {
public:
    struct Callbacks {
        std::function<void(ToolbarAction)> action;
    };

    void SetCallbacks(Callbacks callbacks);
    void Layout(D2D1_RECT_F bounds);
    void Paint(Renderer& renderer, const Theme& theme, const ToolbarState& state,
               const std::wstring& location);
    void SetLocation(std::wstring location);

    bool OnMouseMove(float x, float y);
    bool OnMouseDown(float x, float y);
    bool OnMouseUp(float x, float y);
    void OnMouseLeave();

    [[nodiscard]] D2D1_RECT_F bounds() const noexcept;
    [[nodiscard]] D2D1_RECT_F action_rect(ToolbarAction action) const noexcept;
    [[nodiscard]] D2D1_RECT_F action_bounds(ToolbarAction action,
                                             bool* enabled = nullptr) const noexcept;
    [[nodiscard]] std::wstring tooltip_for(float x, float y) const;

private:
    struct Button {
        ToolbarAction action = ToolbarAction::Open;
        D2D1_RECT_F rect{};
        Icon icon = Icon::None;
        std::wstring label;
        std::wstring tooltip;
        bool separator_before = false;
        bool enabled = true;
        bool active = false;
    };

    void BuildButtons(const ToolbarState& state);
    [[nodiscard]] std::size_t HitTest(float x, float y) const;

    D2D1_RECT_F bounds_{};
    std::wstring location_;
    ToolbarState state_{};
    std::vector<Button> buttons_;
    D2D1_RECT_F location_rect_{};
    std::size_t hovered_ = static_cast<std::size_t>(-1);
    std::size_t pressed_ = static_cast<std::size_t>(-1);
    bool hovered_location_ = false;
    bool pressed_location_ = false;
    Callbacks callbacks_;
};

} // namespace uf::ui
