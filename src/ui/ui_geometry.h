#pragma once

#include <d2d1.h>

#include <algorithm>

namespace uf::ui {

struct Modifiers {
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
};

inline bool contains(D2D1_RECT_F rect, float x, float y) {
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}

inline bool contains(D2D1_RECT_F rect, D2D1_POINT_2F point) {
    return contains(rect, point.x, point.y);
}

inline D2D1_RECT_F inset(D2D1_RECT_F rect, float amount) {
    return D2D1::RectF(rect.left + amount, rect.top + amount, rect.right - amount,
                       rect.bottom - amount);
}

inline D2D1_RECT_F inset(D2D1_RECT_F rect, float horizontal, float vertical) {
    return D2D1::RectF(rect.left + horizontal, rect.top + vertical, rect.right - horizontal,
                       rect.bottom - vertical);
}

inline float rect_width(D2D1_RECT_F rect) {
    return std::max(0.0f, rect.right - rect.left);
}

inline float rect_height(D2D1_RECT_F rect) {
    return std::max(0.0f, rect.bottom - rect.top);
}

inline D2D1_RECT_F translated(D2D1_RECT_F rect, float dx, float dy) {
    return D2D1::RectF(rect.left + dx, rect.top + dy, rect.right + dx, rect.bottom + dy);
}

// Chrome.
constexpr float kTitleBarHeight = 46.0f;
constexpr float kTitleBarTabsLeft = 200.0f;
constexpr float kTitleBarControlsWidth = 138.0f;
constexpr float kToolbarHeight = 52.0f;
constexpr float kStatusBarHeight = 28.0f;
constexpr float kTransportHeight = 64.0f;
constexpr float kInfoPanelWidth = 300.0f;
constexpr float kInfoPanelMinWidth = 260.0f;
constexpr float kInfoPanelMaxWidth = 360.0f;

// Tabs.
constexpr float kTabHeight = 32.0f;
constexpr float kTabTop = 7.0f;
constexpr float kTabGap = 4.0f;
constexpr float kTabMinWidth = 112.0f;
constexpr float kTabMaxWidth = 210.0f;
constexpr float kTabRadius = 8.0f;

// Toolbar and transport controls.
constexpr float kToolbarSidePadding = 16.0f;
constexpr float kToolbarButton = 30.0f;
constexpr float kToolbarGap = 4.0f;
constexpr float kTransportSidePadding = 16.0f;
constexpr float kTransportButton = 30.0f;
constexpr float kTransportPlayButton = 34.0f;
constexpr float kTransportGap = 4.0f;
constexpr float kTransportTimelineRow = 20.0f;
constexpr float kTransportControlRow = 40.0f;
constexpr float kTimelineTrack = 4.0f;
constexpr float kTimelineThumb = 10.0f;
constexpr float kTimelineThumbHover = 12.0f;
constexpr float kTransportSpeedWidth = 46.0f;
constexpr float kTransportVolumeWidth = 72.0f;
constexpr float kTransportTimecodeWidth = 116.0f;

// Grid.
constexpr float kGridTileWidth = 176.0f;
constexpr float kGridTileHeight = 150.0f;
constexpr float kGridImageHeight = 112.0f;
constexpr float kGridGutter = 12.0f;
constexpr float kGridSidePadding = 20.0f;
constexpr float kGridTileRadius = 8.0f;

// Window minima.
constexpr float kMinWindowWidth = 720.0f;
constexpr float kMinWindowHeight = 520.0f;
constexpr float kMinMediaWidth = 320.0f;
constexpr float kMinMediaHeight = 240.0f;

} // namespace uf::ui
