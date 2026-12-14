#include "ui/components/transport_bar.h"

#include "core/text/format.h"
#include "core/text/localization.h"
#include "ui/rendering/icons.h"
#include "ui/rendering/surfaces.h"
#include "ui/ui_geometry.h"

#include <d2d1helper.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <utility>

namespace uf::ui {
namespace {

constexpr float kPopupPadding = 8.0f;
constexpr float kPopupRowHeight = 30.0f;
constexpr float kPopupHeaderHeight = 26.0f;
constexpr float kPopupSpeedWidth = 188.0f;
constexpr float kPopupTrackWidth = 224.0f;
constexpr float kPopupGap = 8.0f;
constexpr float kPopupActionGap = 6.0f;

constexpr std::array<double, 9> kReverseSpeeds{
    -8.0, -4.0, -2.0, -1.5, -1.0, -0.75, -0.5, -0.25, -0.1,
};
constexpr std::array<double, 9> kForwardSpeeds{
    0.1, 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 4.0, 8.0,
};

std::wstring speed_text(double speed) {
    const double magnitude = std::abs(speed);
    const int decimals = std::abs(magnitude * 10.0 - std::round(magnitude * 10.0)) > 0.001
                             ? 2
                             : 1;
    std::wstring text;
    if (speed < 0.0) {
        text = L"-";
    }
    text += core::format_decimal(magnitude, decimals);
    text += L"x";
    return text;
}

bool track_selected(const std::vector<TransportTrack>& tracks) {
    return std::any_of(tracks.begin(), tracks.end(),
                       [](const TransportTrack& track) { return track.selected; });
}

D2D1_RECT_F icon_rect(D2D1_RECT_F button, float size) {
    const float center_x = (button.left + button.right) * 0.5f;
    const float center_y = (button.top + button.bottom) * 0.5f;
    return D2D1::RectF(center_x - size * 0.5f, center_y - size * 0.5f,
                       center_x + size * 0.5f, center_y + size * 0.5f);
}

} // namespace

void TransportBar::SetCallbacks(Callbacks callbacks) {
    callbacks_ = std::move(callbacks);
}

void TransportBar::Layout(D2D1_RECT_F bounds) {
    bounds_ = bounds;
    layout_controls();
    if (popup_ != Popup::None) {
        layout_popup();
    }
}

void TransportBar::layout_controls() {
    const float center_y = bounds_.top + ui::kTransportTimelineRow +
                           ui::kTransportControlRow * 0.5f;
    float x = bounds_.left + ui::kTransportSidePadding;
    step_back_rect_ = D2D1::RectF(x, center_y - 15.0f, x + 30.0f, center_y + 15.0f);
    x += 34.0f;
    play_rect_ = D2D1::RectF(x, center_y - 17.0f, x + 34.0f, center_y + 17.0f);
    x += 38.0f;
    step_forward_rect_ = D2D1::RectF(x, center_y - 15.0f, x + 30.0f, center_y + 15.0f);
    x += 38.0f;
    timecode_rect_ = D2D1::RectF(x, bounds_.top + ui::kTransportTimelineRow,
                                 x + ui::kTransportTimecodeWidth, bounds_.bottom);

    float right = bounds_.right - ui::kTransportSidePadding;
    fullscreen_rect_ = D2D1::RectF(right - 30.0f, center_y - 15.0f, right, center_y + 15.0f);
    right -= 34.0f;
    subtitles_rect_ = D2D1::RectF(right - 30.0f, center_y - 15.0f, right, center_y + 15.0f);
    right -= 34.0f;
    audio_rect_ = D2D1::RectF(right - 30.0f, center_y - 15.0f, right, center_y + 15.0f);
    right -= 34.0f;
    chapters_rect_ = D2D1::RectF(right - 30.0f, center_y - 15.0f, right, center_y + 15.0f);
    right -= 34.0f;
    loop_rect_ = D2D1::RectF(right - 30.0f, center_y - 15.0f, right, center_y + 15.0f);
    right -= 34.0f;
    marker_rect_ = D2D1::RectF(right - 30.0f, center_y - 15.0f, right, center_y + 15.0f);
    right -= 34.0f;
    volume_rect_ = D2D1::RectF(right - ui::kTransportVolumeWidth, center_y - 15.0f, right,
                               center_y + 15.0f);
    right -= ui::kTransportVolumeWidth + 8.0f;
    mute_rect_ = D2D1::RectF(right - 30.0f, center_y - 15.0f, right, center_y + 15.0f);
    right -= 34.0f;
    speed_rect_ = D2D1::RectF(right - ui::kTransportSpeedWidth, center_y - 15.0f, right,
                              center_y + 15.0f);
}

void TransportBar::Paint(Renderer& renderer, const Theme& theme, const TransportState& state) {
    state_ = state;
    ID2D1HwndRenderTarget* target = renderer.target();
    if (target == nullptr) {
        return;
    }
    layout_controls();

    if (ID2D1SolidColorBrush* background = renderer.brush(theme.chrome)) {
        target->FillRectangle(bounds_, background);
    }
    if (ID2D1SolidColorBrush* border = renderer.brush(theme.border)) {
        target->DrawLine(D2D1::Point2F(bounds_.left, bounds_.top + 0.5f),
                         D2D1::Point2F(bounds_.right, bounds_.top + 0.5f), border, 1.0f);
    }

    const D2D1_RECT_F timeline = timeline_hit_rect();
    const float track_left = timeline.left;
    const float track_right = timeline.right;
    timeline_track_left_ = track_left;
    timeline_track_right_ = track_right;
    const float track_y = bounds_.top + 12.0f;
    const D2D1_RECT_F rail = D2D1::RectF(track_left, track_y - ui::kTimelineTrack * 0.5f,
                                         track_right, track_y + ui::kTimelineTrack * 0.5f);
    if (ID2D1SolidColorBrush* brush = renderer.brush(theme.border)) {
        target->FillRoundedRectangle(D2D1::RoundedRect(rail, 2.0f, 2.0f), brush);
    }

    const double duration = state.loaded ? state.duration : 0.0;
    const double position = effective_position();
    const float fraction =
        duration > 0.0 ? static_cast<float>(std::clamp(position / duration, 0.0, 1.0)) : 0.0f;
    const float progress_x = rail.left + rect_width(rail) * fraction;

    if (duration > 0.0 && state.loaded && state.ab_a >= 0.0 &&
        state.ab_a < duration) {
        const float a = rail.left +
                        rect_width(rail) *
                            static_cast<float>(std::clamp(state.ab_a / duration, 0.0, 1.0));
        const double b = state.ab_b > state.ab_a ? std::min(state.ab_b, duration) : duration;
        const float b_x = rail.left +
                          rect_width(rail) *
                              static_cast<float>(std::clamp(b / duration, 0.0, 1.0));
        if (b_x > a) {
            if (ID2D1SolidColorBrush* brush = renderer.brush(theme.selection)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(a, rail.top - 1.0f, b_x, rail.bottom + 1.0f),
                                      2.0f, 2.0f),
                    brush);
            }
        }
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.accent)) {
            target->FillRectangle(D2D1::RectF(a - 1.0f, rail.top - 3.0f, a + 1.0f,
                                              rail.bottom + 3.0f),
                                  brush);
            if (state.ab_b > state.ab_a) {
                target->FillRectangle(D2D1::RectF(b_x - 1.0f, rail.top - 3.0f, b_x + 1.0f,
                                                  rail.bottom + 3.0f),
                                      brush);
            }
        }
    }

    if (progress_x > rail.left) {
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.accent)) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(rail.left, rail.top, progress_x, rail.bottom), 2.0f,
                                  2.0f),
                brush);
        }
    }

    if (duration > 0.0 && !state.chapters.empty()) {
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.text_muted)) {
            for (const TransportChapter& chapter : state.chapters) {
                if (chapter.time <= 0.0 || chapter.time >= duration) {
                    continue;
                }
                const float chapter_x =
                    rail.left +
                    rect_width(rail) * static_cast<float>(chapter.time / duration);
                target->FillRectangle(
                    D2D1::RectF(chapter_x - 0.5f, rail.top - 4.0f, chapter_x + 0.5f,
                                rail.bottom + 4.0f),
                    brush);
            }
        }
    }

    if ((timeline_hovered_ || dragging_timeline_) && duration > 0.0) {
        const float radius = dragging_timeline_ ? ui::kTimelineThumb * 0.5f
                                                : ui::kTimelineThumbHover * 0.5f;
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.accent)) {
            target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(progress_x, track_y), radius, radius),
                                brush);
        }
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.on_accent)) {
            target->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(progress_x, track_y), radius, radius),
                                brush, 1.0f);
        }
    }

    const std::wstring current = core::format_timecode(position);
    const std::wstring total = duration > 0.0 ? core::format_timecode(duration) : L"--:--";
    renderer.draw_text(current + L" / " + total,
                       D2D1::RectF(timecode_rect_.left, timecode_rect_.top, timecode_rect_.right,
                                   timecode_rect_.bottom),
                       10.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme.text_muted);

    const auto paint_control = [&](D2D1_RECT_F rect, Icon icon, bool toggled, bool enabled,
                                   Control control) {
        const bool hovered = enabled && hovered_ == control;
        const bool pressed = enabled && pressed_ == control;
        if (pressed || hovered || toggled) {
            const D2D1_COLOR_F fill = pressed ? theme.active : (toggled ? theme.accent_soft
                                                                      : theme.hover);
            if (ID2D1SolidColorBrush* brush = renderer.brush(fill)) {
                target->FillRoundedRectangle(D2D1::RoundedRect(rect, 7.0f, 7.0f), brush);
            }
        }
        D2D1_COLOR_F color = theme.text_secondary;
        if (!enabled) {
            color = theme.text_muted;
        } else if (toggled) {
            color = theme.accent;
        } else if (hovered || pressed) {
            color = theme.text;
        }
        draw_icon(renderer, icon, icon_rect(rect, 16.0f), color, 1.25f);
    };

    const bool loaded = state.loaded;
    const bool has_audio = loaded && (state.has_audio || !state.audio_tracks.empty());

    // Play/pause is the primary transport control: a 34 px circular soft-accent
    // button with an accent glyph.
    {
        const bool hovered = loaded && hovered_ == Control::PlayPause;
        const bool pressed = loaded && pressed_ == Control::PlayPause;
        const D2D1_COLOR_F fill =
            pressed ? theme.accent_hover : (hovered ? theme.accent : theme.accent_soft);
        if (ID2D1SolidColorBrush* brush = renderer.brush(fill)) {
            target->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F((play_rect_.left + play_rect_.right) * 0.5f,
                                            (play_rect_.top + play_rect_.bottom) * 0.5f),
                              17.0f, 17.0f),
                brush);
        }
        const D2D1_COLOR_F glyph =
            !loaded ? theme.text_muted : (hovered || pressed ? theme.on_accent : theme.accent);
        draw_icon(renderer, state.playing ? Icon::Pause : Icon::Play,
                  icon_rect(play_rect_, 15.0f), glyph, 1.3f);
    }

    paint_control(step_back_rect_, Icon::StepBack, false, loaded, Control::StepBack);
    paint_control(step_forward_rect_, Icon::StepForward, false, loaded, Control::StepForward);

    {
        const bool hovered = loaded && hovered_ == Control::Speed;
        if (hovered || popup_ == Popup::Speed) {
            if (ID2D1SolidColorBrush* brush = renderer.brush(theme.hover)) {
                target->FillRoundedRectangle(D2D1::RoundedRect(speed_rect_, 7.0f, 7.0f), brush);
            }
        }
        const D2D1_COLOR_F color =
            !loaded ? theme.text_muted
                   : (std::abs(state.speed - 1.0) > 0.001 ? theme.accent
                                                          : (hovered ? theme.text
                                                                     : theme.text_secondary));
        renderer.draw_text(speed_text(state.speed), speed_rect_, 11.5f,
                           DWRITE_FONT_WEIGHT_MEDIUM, color, DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    paint_control(mute_rect_, state.muted ? Icon::VolumeMuted : Icon::Volume,
                  state.muted && has_audio, has_audio, Control::Mute);

    {
        const float center_y = (volume_rect_.top + volume_rect_.bottom) * 0.5f;
        const float left = volume_rect_.left;
        const float right = volume_rect_.right;
        const D2D1_RECT_F volume_rail =
            D2D1::RectF(left, center_y - 2.0f, right, center_y + 2.0f);
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.border)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(volume_rail, 2.0f, 2.0f), brush);
        }
        const float volume = static_cast<float>(std::clamp(state.volume, 0.0, 100.0));
        const float handle_x = left + rect_width(volume_rail) * volume / 100.0f;
        if (has_audio && handle_x > left) {
            if (ID2D1SolidColorBrush* brush = renderer.brush(theme.accent)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(
                        D2D1::RectF(left, volume_rail.top, handle_x, volume_rail.bottom), 2.0f, 2.0f),
                    brush);
            }
        }
        const float radius = (dragging_volume_ || volume_hovered_) && has_audio ? 6.0f : 5.0f;
        if (ID2D1SolidColorBrush* brush =
                renderer.brush(has_audio ? theme.accent : theme.text_muted)) {
            target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(handle_x, center_y), radius, radius),
                                brush);
        }
    }

    paint_control(marker_rect_, Icon::Marker, state.ab_a >= 0.0, loaded && duration > 0.0,
                  Control::Marker);
    paint_control(chapters_rect_, Icon::Chapters, popup_ == Popup::Chapters,
                  loaded && !state.chapters.empty(), Control::Chapters);
    paint_control(loop_rect_, Icon::Loop, state.loop, loaded, Control::Loop);
    paint_control(audio_rect_, Icon::AudioTrack,
                  has_audio && track_selected(state.audio_tracks), has_audio, Control::Audio);
    paint_control(subtitles_rect_, Icon::Subtitles, track_selected(state.subtitle_tracks),
                  loaded, Control::Subtitles);
    paint_control(fullscreen_rect_, state.fullscreen ? Icon::ExitFullscreen : Icon::Fullscreen,
                  state.fullscreen, true, Control::Fullscreen);

    if (popup_ != Popup::None) {
        layout_popup();
        paint_popup(renderer, theme);
    }
}

void TransportBar::PaintPopup(Renderer& renderer, const Theme& theme,
                              const TransportState& state) {
    state_ = state;
    if (popup_ == Popup::None) {
        return;
    }
    layout_popup();
    if (popup_rows_.empty()) {
        return;
    }
    const D2D1_RECT_F absolute = popup_rect_;
    const std::vector<PopupRow> absolute_rows = popup_rows_;
    const float offset_x = absolute.left;
    const float offset_y = absolute.top;
    popup_rect_ = D2D1::RectF(0.0f, 0.0f, rect_width(absolute), rect_height(absolute));
    for (PopupRow& row : popup_rows_) {
        row.rect = D2D1::RectF(row.rect.left - offset_x, row.rect.top - offset_y,
                               row.rect.right - offset_x, row.rect.bottom - offset_y);
    }
    paint_popup(renderer, theme);
    popup_rect_ = absolute;
    popup_rows_ = absolute_rows;
}

void TransportBar::paint_popup(Renderer& renderer, const Theme& theme) {
    ID2D1HwndRenderTarget* target = renderer.target();
    if (target == nullptr || popup_ == Popup::None) {
        return;
    }
    paint_floating_surface(renderer, popup_rect_, 6, theme, 9.0f);

    std::wstring header;
    switch (popup_) {
    case Popup::Speed:
        header = core::tr(L"Speed");
        break;
    case Popup::Audio:
        header = core::tr(L"Audio track");
        break;
    case Popup::Subtitles:
        header = core::tr(L"Subtitles");
        break;
    case Popup::Chapters:
        header = core::tr(L"Chapters");
        break;
    case Popup::None:
        return;
    }
    renderer.draw_tracked_text(
        header,
        D2D1::RectF(popup_rect_.left + 10.0f, popup_rect_.top + 8.0f, popup_rect_.right - 10.0f,
                    popup_rect_.top + kPopupHeaderHeight),
        9.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme.text_muted, 1.4f);

    for (std::size_t index = 0; index < popup_rows_.size(); ++index) {
        const PopupRow& row = popup_rows_[index];
        if (row.action) {
            paint_popup_row(renderer, theme, row, core::tr(L"Load subtitle…"), L"",
                            hovered_row_ == static_cast<int>(index));
            continue;
        }
        std::wstring text;
        if (popup_ == Popup::Speed) {
            text = speed_text(row.speed);
        } else if (popup_ == Popup::Audio) {
            text = row.track_id < 0 ? core::tr(L"Off") : L"";
        } else if (popup_ == Popup::Subtitles) {
            text = row.track_id < 0 ? core::tr(L"No subtitles") : L"";
        } else if (popup_ == Popup::Chapters) {
            paint_popup_row(renderer, theme, row, row.label, row.detail,
                            hovered_row_ == static_cast<int>(index));
            continue;
        }
        if (!text.empty()) {
            paint_popup_row(renderer, theme, row, text, L"",
                            hovered_row_ == static_cast<int>(index));
            continue;
        }
        const std::vector<TransportTrack>& tracks =
            popup_ == Popup::Audio ? state_.audio_tracks : state_.subtitle_tracks;
        for (const TransportTrack& track : tracks) {
            if (track.id == row.track_id) {
                paint_popup_row(renderer, theme, row, track.label, L"",
                                hovered_row_ == static_cast<int>(index));
                break;
            }
        }
    }
}

void TransportBar::paint_popup_row(Renderer& renderer, const Theme& theme, const PopupRow& row,
                                   const std::wstring& text, const std::wstring& detail,
                                   bool hovered) {
    ID2D1HwndRenderTarget* target = renderer.target();
    if (target == nullptr) {
        return;
    }
    const D2D1_RECT_F fill_rect = inset(row.rect, 2.0f, 1.0f);
    if (row.selected) {
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.accent_soft)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(fill_rect, 6.0f, 6.0f), brush);
        }
    } else if (hovered) {
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.hover)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(fill_rect, 6.0f, 6.0f), brush);
        }
    }
    if (row.action) {
        if (ID2D1SolidColorBrush* brush = renderer.brush(theme.border)) {
            const float rule_y = row.rect.top - kPopupActionGap * 0.5f - 0.5f;
            target->FillRectangle(
                D2D1::RectF(row.rect.left + 2.0f, rule_y, row.rect.right - 2.0f, rule_y + 1.0f),
                brush);
        }
        const float center_y = (row.rect.top + row.rect.bottom) * 0.5f;
        draw_icon(renderer, Icon::Plus,
                  D2D1::RectF(row.rect.left + 10.0f, center_y - 7.0f,
                              row.rect.left + 24.0f, center_y + 7.0f),
                  theme.text_secondary);
    }
    const D2D1_COLOR_F color = row.selected ? theme.accent : theme.text;
    const float label_left = row.rect.left + (row.action ? 34.0f : 10.0f);
    const float label_right = detail.empty() ? row.rect.right - 8.0f : row.rect.right - 60.0f;
    renderer.draw_text(text, D2D1::RectF(label_left, row.rect.top,
                                        label_right, row.rect.bottom),
                       12.0f, DWRITE_FONT_WEIGHT_MEDIUM, color);
    if (!detail.empty()) {
        renderer.draw_text(detail, D2D1::RectF(row.rect.right - 56.0f, row.rect.top,
                                              row.rect.right - 10.0f, row.rect.bottom),
                           10.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme.text_muted,
                           DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
}

void TransportBar::layout_popup() {
    popup_rows_.clear();
    const float width = popup_ == Popup::Speed ? kPopupSpeedWidth : kPopupTrackWidth;
    float height = 0.0f;
    popup_rect_ = D2D1::RectF(0.0f, 0.0f, width, 0.0f);

    if (popup_ == Popup::Speed) {
        const int rows = static_cast<int>(kForwardSpeeds.size());
        height = kPopupHeaderHeight + kPopupRowHeight * static_cast<float>(rows) +
                 kPopupPadding;
        const float cell_width = (width - kPopupPadding * 2.0f - 4.0f) * 0.5f;
        const float left = popup_rect_.left + kPopupPadding;
        const float top = popup_rect_.top + kPopupHeaderHeight;
        for (int row = 0; row < rows; ++row) {
            PopupRow reverse;
            reverse.speed = kReverseSpeeds[static_cast<std::size_t>(row)];
            reverse.selected = std::abs(state_.speed - reverse.speed) < 0.001;
            popup_rows_.push_back(reverse);
            PopupRow forward;
            forward.speed = kForwardSpeeds[static_cast<std::size_t>(row)];
            forward.selected = std::abs(state_.speed - forward.speed) < 0.001;
            popup_rows_.push_back(forward);
        }
        // Rewrite row rects once the final popup origin is known below.
        for (std::size_t index = 0; index < popup_rows_.size(); ++index) {
            const int row = static_cast<int>(index / 2);
            const int column = static_cast<int>(index % 2);
            const float x = left + static_cast<float>(column) * (cell_width + 4.0f);
            const float y = top + static_cast<float>(row) * kPopupRowHeight;
            popup_rows_[index].rect =
                D2D1::RectF(x, y, x + cell_width, y + kPopupRowHeight);
        }
    } else if (popup_ == Popup::Chapters) {
        const std::size_t count = state_.chapters.size();
        height = kPopupHeaderHeight + kPopupRowHeight * static_cast<float>(count) +
                 kPopupPadding;
        const float left = popup_rect_.left + kPopupPadding;
        const float top = popup_rect_.top + kPopupHeaderHeight;
        for (std::size_t index = 0; index < count; ++index) {
            const TransportChapter& chapter = state_.chapters[index];
            PopupRow row;
            row.chapter_time = chapter.time;
            row.label = chapter.label;
            row.detail = core::format_timecode(chapter.time);
            row.selected = chapter.selected;
            const float y = top + kPopupRowHeight * static_cast<float>(index);
            row.rect = D2D1::RectF(left, y, left + width - kPopupPadding * 2.0f,
                                   y + kPopupRowHeight);
            popup_rows_.push_back(std::move(row));
        }
    } else {
        const std::vector<TransportTrack>& tracks =
            popup_ == Popup::Audio ? state_.audio_tracks : state_.subtitle_tracks;
        const bool has_action = popup_ == Popup::Subtitles;
        const std::size_t count = 1 + tracks.size() + (has_action ? 1 : 0);
        height = kPopupHeaderHeight + kPopupRowHeight * static_cast<float>(count) +
                 kPopupPadding + (has_action ? kPopupActionGap : 0.0f);
        const float left = popup_rect_.left + kPopupPadding;
        const float top = popup_rect_.top + kPopupHeaderHeight;
        PopupRow off;
        off.track_id = -1;
        off.selected = !track_selected(tracks);
        off.rect = D2D1::RectF(left, top, left + width - kPopupPadding * 2.0f,
                               top + kPopupRowHeight);
        popup_rows_.push_back(off);
        for (std::size_t index = 0; index < tracks.size(); ++index) {
            PopupRow row;
            row.track_id = tracks[index].id;
            row.selected = tracks[index].selected;
            const float y = top + kPopupRowHeight * static_cast<float>(index + 1);
            row.rect = D2D1::RectF(left, y, left + width - kPopupPadding * 2.0f,
                                   y + kPopupRowHeight);
            popup_rows_.push_back(row);
        }
        if (has_action) {
            PopupRow action;
            action.action = true;
            const float y = top + kPopupRowHeight * static_cast<float>(tracks.size() + 1) +
                            kPopupActionGap;
            action.rect = D2D1::RectF(left, y, left + width - kPopupPadding * 2.0f,
                                      y + kPopupRowHeight);
            popup_rows_.push_back(std::move(action));
        }
    }

    const D2D1_RECT_F anchor = popup_ == Popup::Speed    ? speed_rect_
                               : popup_ == Popup::Audio  ? audio_rect_
                               : popup_ == Popup::Chapters ? chapters_rect_
                                                          : subtitles_rect_;
    float left = anchor.left;
    left = std::clamp(left, bounds_.left + 8.0f, bounds_.right - width - 8.0f);
    float top = bounds_.top - height - kPopupGap;
    if (top < 8.0f) {
        top = 8.0f;
    }
    popup_rect_ = D2D1::RectF(left, top, left + width, top + height);

    // Re-position rows that were laid out at the popup origin.
    for (PopupRow& row : popup_rows_) {
        row.rect = D2D1::RectF(row.rect.left + left, row.rect.top + top,
                               row.rect.right + left, row.rect.bottom + top);
    }
}

bool TransportBar::OnMouseMove(float x, float y) {
    bool changed = false;
    if (dragging_timeline_) {
        const double fraction = timeline_fraction(x);
        if (std::abs(fraction - last_scrub_fraction_) > 0.0005) {
            last_scrub_fraction_ = fraction;
            scrub_fraction_ = fraction;
            hover_fraction_ = static_cast<float>(fraction);
            if (callbacks_.seek && state_.duration > 0.0) {
                callbacks_.seek(state_.duration * fraction, false);
            }
            changed = true;
        }
        return changed;
    }
    if (dragging_volume_) {
        const float width = std::max(1.0f, rect_width(volume_rect_));
        const double volume =
            std::clamp(static_cast<double>((x - volume_rect_.left) / width) * 100.0, 0.0, 100.0);
        if (callbacks_.set_volume && std::abs(volume - state_.volume) > 0.5) {
            callbacks_.set_volume(volume);
            changed = true;
        }
        return changed;
    }

    if (popup_ != Popup::None && hits_popup(x, y)) {
        int row = -1;
        for (std::size_t index = 0; index < popup_rows_.size(); ++index) {
            if (contains(popup_rows_[index].rect, x, y)) {
                row = static_cast<int>(index);
                break;
            }
        }
        if (row != hovered_row_) {
            hovered_row_ = row;
            changed = true;
        }
        if (hovered_ != Control::None) {
            hovered_ = Control::None;
            changed = true;
        }
        if (timeline_hovered_) {
            timeline_hovered_ = false;
            changed = true;
        }
        if (volume_hovered_) {
            volume_hovered_ = false;
            changed = true;
        }
        return changed;
    }

    const bool on_timeline = contains(timeline_hit_rect(), x, y) && state_.loaded &&
                             state_.duration > 0.0;
    const bool on_volume = contains(volume_rect_, x, y) &&
                           state_.loaded &&
                           (state_.has_audio || !state_.audio_tracks.empty());
    Control hovered = Control::None;
    if (on_timeline) {
        hovered = Control::None;
    } else if (on_volume) {
        hovered = Control::None;
    } else {
        hovered = control_at(x, y);
    }

    if (hovered != hovered_) {
        hovered_ = hovered;
        changed = true;
    }
    if (on_timeline != timeline_hovered_) {
        timeline_hovered_ = on_timeline;
        changed = true;
    }
    if (on_timeline) {
        const float fraction = timeline_fraction(x);
        if (std::abs(fraction - hover_fraction_) > 0.0005f) {
            hover_fraction_ = fraction;
            changed = true;
        }
    }
    if (on_volume != volume_hovered_) {
        volume_hovered_ = on_volume;
        changed = true;
    }
    if (hovered_row_ != -1) {
        hovered_row_ = -1;
        changed = true;
    }
    return changed;
}

bool TransportBar::OnMouseDown(float x, float y) {
    if (popup_ != Popup::None) {
        if (hits_popup(x, y)) {
            for (std::size_t index = 0; index < popup_rows_.size(); ++index) {
                if (contains(popup_rows_[index].rect, x, y)) {
                    ActivatePopupItem(index);
                    return true;
                }
            }
            return true;
        }
        ClosePopups();
    }

    if (state_.loaded && state_.duration > 0.0 && contains(timeline_hit_rect(), x, y)) {
        dragging_timeline_ = true;
        scrubbing_ = true;
        scrub_fraction_ = timeline_fraction(x);
        hover_fraction_ = static_cast<float>(scrub_fraction_);
        last_scrub_fraction_ = scrub_fraction_;
        timeline_hovered_ = true;
        if (callbacks_.seek) {
            callbacks_.seek(state_.duration * scrub_fraction_, false);
        }
        return true;
    }

    const bool has_audio = state_.loaded && (state_.has_audio || !state_.audio_tracks.empty());
    if (has_audio && contains(volume_rect_, x, y)) {
        dragging_volume_ = true;
        const float width = std::max(1.0f, rect_width(volume_rect_));
        if (callbacks_.set_volume) {
            callbacks_.set_volume(std::clamp(
                static_cast<double>((x - volume_rect_.left) / width) * 100.0, 0.0, 100.0));
        }
        return true;
    }

    const Control control = control_at(x, y);
    if (control == Control::None) {
        return false;
    }
    if (control == Control::Speed || control == Control::Audio ||
        control == Control::Subtitles || control == Control::Chapters) {
        if (control == Control::Speed) {
            open_popup(popup_ == Popup::Speed ? Popup::None : Popup::Speed);
        } else if (control == Control::Audio) {
            open_popup(popup_ == Popup::Audio ? Popup::None : Popup::Audio);
        } else if (control == Control::Chapters) {
            open_popup(popup_ == Popup::Chapters ? Popup::None : Popup::Chapters);
        } else {
            open_popup(popup_ == Popup::Subtitles ? Popup::None : Popup::Subtitles);
        }
        return true;
    }
    pressed_ = control;
    return true;
}

bool TransportBar::OnMouseUp(float x, float y) {
    if (dragging_timeline_) {
        dragging_timeline_ = false;
        scrubbing_ = false;
        if (callbacks_.seek && state_.duration > 0.0) {
            callbacks_.seek(state_.duration * timeline_fraction(x), true);
        }
        return true;
    }
    if (dragging_volume_) {
        dragging_volume_ = false;
        return true;
    }
    const Control control = control_at(x, y);
    const Control pressed = pressed_;
    pressed_ = Control::None;
    if (pressed != Control::None && control == pressed) {
        invoke(pressed);
        return true;
    }
    return false;
}

bool TransportBar::OnMouseLeave() {
    bool changed = false;
    if (hovered_ != Control::None) {
        hovered_ = Control::None;
        changed = true;
    }
    if (hovered_row_ != -1) {
        hovered_row_ = -1;
        changed = true;
    }
    if (timeline_hovered_) {
        timeline_hovered_ = false;
        changed = true;
    }
    if (volume_hovered_) {
        volume_hovered_ = false;
        changed = true;
    }
    return changed;
}

void TransportBar::invoke(Control control) {
    switch (control) {
    case Control::PlayPause:
        if (callbacks_.toggle_play) {
            callbacks_.toggle_play();
        }
        break;
    case Control::StepBack:
        if (callbacks_.step_frame) {
            callbacks_.step_frame(false);
        }
        break;
    case Control::StepForward:
        if (callbacks_.step_frame) {
            callbacks_.step_frame(true);
        }
        break;
    case Control::Mute:
        if (callbacks_.set_muted) {
            callbacks_.set_muted(!state_.muted);
        }
        break;
    case Control::Marker:
        if (callbacks_.cycle_ab) {
            callbacks_.cycle_ab();
        }
        break;
    case Control::Loop:
        if (callbacks_.set_loop) {
            callbacks_.set_loop(!state_.loop);
        }
        break;
    case Control::Fullscreen:
        if (callbacks_.toggle_fullscreen) {
            callbacks_.toggle_fullscreen();
        }
        break;
    case Control::Speed:
    case Control::Audio:
    case Control::Chapters:
    case Control::Subtitles:
    case Control::None:
        break;
    }
}

void TransportBar::ClosePopups() {
    popup_ = Popup::None;
    popup_rows_.clear();
    hovered_row_ = -1;
}

bool TransportBar::HandleKey(unsigned key) {
    if (popup_ == Popup::None) {
        return false;
    }
    if (key == VK_ESCAPE) {
        ClosePopups();
        return true;
    }
    if (popup_rows_.empty()) {
        return false;
    }
    const int count = static_cast<int>(popup_rows_.size());
    const int stride = popup_ == Popup::Speed ? 2 : 1;
    int row = hovered_row_;
    switch (key) {
    case VK_DOWN:
        row = row < 0 ? 0 : std::min(row + stride, count - 1);
        break;
    case VK_UP:
        row = row < 0 ? count - 1 : std::max(row - stride, 0);
        break;
    case VK_RIGHT:
        if (popup_ != Popup::Speed) {
            return false;
        }
        row = row < 0 ? 0 : std::min(row + 1, count - 1);
        break;
    case VK_LEFT:
        if (popup_ != Popup::Speed) {
            return false;
        }
        row = row < 0 ? 0 : std::max(row - 1, 0);
        break;
    case VK_HOME:
        row = 0;
        break;
    case VK_END:
        row = count - 1;
        break;
    case VK_RETURN:
    case VK_SPACE:
        if (hovered_row_ >= 0 && hovered_row_ < count) {
            ActivatePopupItem(static_cast<std::size_t>(hovered_row_));
        }
        return true;
    default:
        return false;
    }
    hovered_row_ = row;
    return true;
}

double TransportBar::StepSpeed(double speed, int direction) {
    const auto& steps = speed < 0.0 ? kReverseSpeeds : kForwardSpeeds;
    const auto exact = std::find_if(steps.begin(), steps.end(), [speed](double step) {
        return std::abs(step - speed) < 0.001;
    });
    if (exact != steps.end()) {
        const auto index = static_cast<int>(std::distance(steps.begin(), exact));
        const int next = std::clamp(index + direction, 0,
                                    static_cast<int>(steps.size()) - 1);
        return steps[static_cast<std::size_t>(next)];
    }
    // Pick the nearest preset in the same direction so an unusual speed lands on
    // the grid on the first press.
    if (direction > 0) {
        for (double step : steps) {
            if (step > speed) {
                return step;
            }
        }
        return steps.back();
    }
    for (auto it = steps.rbegin(); it != steps.rend(); ++it) {
        if (*it < speed) {
            return *it;
        }
    }
    return steps.front();
}

void TransportBar::open_popup(Popup popup) {
    popup_ = popup;
    popup_rows_.clear();
    hovered_row_ = -1;
    if (popup_ != Popup::None) {
        layout_popup();
        if (popup_ != Popup::Chapters) {
            for (std::size_t index = 0; index < popup_rows_.size(); ++index) {
                if (popup_rows_[index].selected) {
                    hovered_row_ = static_cast<int>(index);
                    break;
                }
            }
        }
    }
}

std::wstring TransportBar::tooltip_for(float x, float y) const {
    if (popup_ != Popup::None) {
        return {};
    }
    if (contains(timeline_hit_rect(), x, y) && state_.loaded && state_.duration > 0.0) {
        return core::tr(L"Timeline");
    }
    const bool has_audio = state_.loaded && (state_.has_audio || !state_.audio_tracks.empty());
    if (contains(volume_rect_, x, y) && has_audio) {
        return core::tr(L"Volume");
    }
    switch (control_at(x, y)) {
    case Control::PlayPause:
        return core::tr(state_.playing ? L"Pause" : L"Play");
    case Control::StepBack:
        return core::tr(L"Step back");
    case Control::StepForward:
        return core::tr(L"Step forward");
    case Control::Speed:
        return core::tr(L"Speed");
    case Control::Mute:
        return core::tr(state_.muted ? L"Unmute" : L"Mute");
    case Control::Marker:
        if (state_.ab_a < 0.0) {
            return core::tr(L"Mark A");
        }
        if (state_.ab_b <= state_.ab_a) {
            return core::tr(L"Mark B");
        }
        return core::tr(L"Clear loop");
    case Control::Loop:
        return core::tr(L"Loop");
    case Control::Audio:
        return core::tr(L"Audio track");
    case Control::Chapters:
        return core::tr(L"Chapters");
    case Control::Subtitles:
        return core::tr(L"Subtitles");
    case Control::Fullscreen:
        return core::tr(state_.fullscreen ? L"Exit fullscreen" : L"Fullscreen");
    case Control::None:
        return {};
    }
    return {};
}

TransportBar::Control TransportBar::control_at(float x, float y) const {
    const bool loaded = state_.loaded;
    const bool has_audio = loaded && (state_.has_audio || !state_.audio_tracks.empty());
    if (loaded && contains(play_rect_, x, y)) {
        return Control::PlayPause;
    }
    if (loaded && contains(step_back_rect_, x, y)) {
        return Control::StepBack;
    }
    if (loaded && contains(step_forward_rect_, x, y)) {
        return Control::StepForward;
    }
    if (loaded && contains(speed_rect_, x, y)) {
        return Control::Speed;
    }
    if (has_audio && contains(mute_rect_, x, y)) {
        return Control::Mute;
    }
    if (loaded && state_.duration > 0.0 && contains(marker_rect_, x, y)) {
        return Control::Marker;
    }
    if (loaded && contains(loop_rect_, x, y)) {
        return Control::Loop;
    }
    if (has_audio && contains(audio_rect_, x, y)) {
        return Control::Audio;
    }
    if (loaded && !state_.chapters.empty() && contains(chapters_rect_, x, y)) {
        return Control::Chapters;
    }
    if (loaded && contains(subtitles_rect_, x, y)) {
        return Control::Subtitles;
    }
    if (contains(fullscreen_rect_, x, y)) {
        return Control::Fullscreen;
    }
    return Control::None;
}

D2D1_RECT_F TransportBar::timeline_hit_rect() const {
    return D2D1::RectF(bounds_.left + ui::kTransportSidePadding, bounds_.top + 4.0f,
                       bounds_.right - ui::kTransportSidePadding, bounds_.top + 20.0f);
}

float TransportBar::timeline_fraction(float x) const {
    const D2D1_RECT_F timeline = timeline_hit_rect();
    const float width = std::max(1.0f, rect_width(timeline));
    return std::clamp((x - timeline.left) / width, 0.0f, 1.0f);
}

double TransportBar::effective_position() const {
    if (dragging_timeline_ && state_.duration > 0.0) {
        return state_.duration * scrub_fraction_;
    }
    return state_.position;
}

bool TransportBar::hits_popup(float x, float y) const {
    return popup_ != Popup::None && contains(popup_rect_, x, y);
}

bool TransportBar::scrubbing() const noexcept {
    return scrubbing_;
}

bool TransportBar::capturing() const noexcept {
    return dragging_timeline_ || dragging_volume_;
}

bool TransportBar::popup_open() const noexcept {
    return popup_ != Popup::None;
}

bool TransportBar::timeline_hover_active() const noexcept {
    return (timeline_hovered_ || dragging_timeline_) && state_.loaded &&
           state_.duration > 0.0;
}

double TransportBar::timeline_hover_seconds() const noexcept {
    if (!timeline_hover_active()) {
        return 0.0;
    }
    const double fraction =
        dragging_timeline_ ? scrub_fraction_ : static_cast<double>(hover_fraction_);
    return state_.duration * fraction;
}

float TransportBar::timeline_hover_x() const noexcept {
    const D2D1_RECT_F timeline = timeline_hit_rect();
    const double fraction =
        dragging_timeline_ ? scrub_fraction_ : static_cast<double>(hover_fraction_);
    return timeline.left + static_cast<float>(fraction) * rect_width(timeline);
}

D2D1_RECT_F TransportBar::bounds() const noexcept {
    return bounds_;
}

D2D1_RECT_F TransportBar::popup_rect() const noexcept {
    return popup_rect_;
}

D2D1_RECT_F TransportBar::play_rect() const noexcept {
    return play_rect_;
}

D2D1_RECT_F TransportBar::step_back_rect() const noexcept {
    return step_back_rect_;
}

D2D1_RECT_F TransportBar::step_forward_rect() const noexcept {
    return step_forward_rect_;
}

D2D1_RECT_F TransportBar::timeline_rect() const noexcept {
    const float y = bounds_.top + 12.0f;
    return D2D1::RectF(timeline_track_left_, y - 9.0f, timeline_track_right_, y + 9.0f);
}

D2D1_RECT_F TransportBar::speed_rect() const noexcept {
    return speed_rect_;
}

D2D1_RECT_F TransportBar::mute_rect() const noexcept {
    return mute_rect_;
}

D2D1_RECT_F TransportBar::volume_rect() const noexcept {
    return volume_rect_;
}

D2D1_RECT_F TransportBar::marker_rect() const noexcept {
    return marker_rect_;
}

D2D1_RECT_F TransportBar::loop_rect() const noexcept {
    return loop_rect_;
}

D2D1_RECT_F TransportBar::audio_rect() const noexcept {
    return audio_rect_;
}

D2D1_RECT_F TransportBar::chapters_rect() const noexcept {
    return chapters_rect_;
}

D2D1_RECT_F TransportBar::subtitles_rect() const noexcept {
    return subtitles_rect_;
}

D2D1_RECT_F TransportBar::fullscreen_rect() const noexcept {
    return fullscreen_rect_;
}

void TransportBar::OpenAudioPopup() {
    open_popup(Popup::Audio);
}

void TransportBar::OpenSubtitlePopup() {
    open_popup(Popup::Subtitles);
}

void TransportBar::OpenChapterPopup() {
    if (!state_.chapters.empty()) {
        open_popup(Popup::Chapters);
    }
}

int TransportBar::popup_hovered_index() const noexcept {
    return hovered_row_;
}

std::vector<TransportPopupItem> TransportBar::popup_items() const {
    std::vector<TransportPopupItem> items;
    if (popup_ == Popup::None) {
        return items;
    }
    items.reserve(popup_rows_.size());
    for (const PopupRow& row : popup_rows_) {
        TransportPopupItem item;
        item.rect = row.rect;
        item.selected = row.selected;
        if (row.action) {
            item.label = core::tr(L"Load subtitle…");
            items.push_back(std::move(item));
            continue;
        }
        switch (popup_) {
        case Popup::Speed:
            item.label = speed_text(row.speed);
            break;
        case Popup::Audio:
            if (row.track_id < 0) {
                item.label = core::tr(L"Off");
            } else {
                for (const TransportTrack& track : state_.audio_tracks) {
                    if (track.id == row.track_id) {
                        item.label = track.label;
                        break;
                    }
                }
            }
            break;
        case Popup::Subtitles:
            if (row.track_id < 0) {
                item.label = core::tr(L"No subtitles");
            } else {
                for (const TransportTrack& track : state_.subtitle_tracks) {
                    if (track.id == row.track_id) {
                        item.label = track.label;
                        break;
                    }
                }
            }
            break;
        case Popup::Chapters:
            item.label = row.label;
            item.detail = row.detail;
            break;
        case Popup::None:
            break;
        }
        if (!item.label.empty()) {
            items.push_back(std::move(item));
        }
    }
    return items;
}

bool TransportBar::ActivatePopupItem(std::size_t index) {
    if (index >= popup_rows_.size()) {
        return false;
    }
    const PopupRow row = popup_rows_[index];
    const Popup popup = popup_;
    ClosePopups();
    if (row.action) {
        if (callbacks_.load_subtitle) {
            callbacks_.load_subtitle();
        }
        return true;
    }
    switch (popup) {
    case Popup::Speed:
        if (callbacks_.set_speed) {
            callbacks_.set_speed(row.speed);
        }
        break;
    case Popup::Audio:
        if (callbacks_.set_audio_track) {
            callbacks_.set_audio_track(row.track_id);
        }
        break;
    case Popup::Subtitles:
        if (callbacks_.set_subtitle_track) {
            callbacks_.set_subtitle_track(row.track_id);
        }
        break;
    case Popup::Chapters:
        if (callbacks_.seek_chapter) {
            callbacks_.seek_chapter(row.chapter_time);
        }
        break;
    case Popup::None:
        return false;
    }
    return true;
}

} // namespace uf::ui
