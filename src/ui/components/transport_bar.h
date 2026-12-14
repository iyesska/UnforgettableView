#pragma once

#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"

#include <d2d1.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace uf::ui {

struct TransportTrack {
    std::int64_t id = 0;
    std::wstring label;
    bool selected = false;
};

struct TransportChapter {
    double time = 0.0;
    std::wstring label;
    bool selected = false;
};

/// One row of the open transport popup, in window DIPs. The main window mirrors
/// these rows into the UI Automation snapshot so every row has a real action.
struct TransportPopupItem {
    std::wstring label;
    std::wstring detail;
    D2D1_RECT_F rect{};
    bool selected = false;
};

struct TransportState {
    bool loaded = false;
    bool playing = false;
    bool paused = true;
    bool seeking = false;
    bool has_video = false;
    bool has_audio = false;
    bool muted = false;
    bool loop = false;
    bool fullscreen = false;
    double position = 0.0;
    double duration = 0.0;
    double speed = 1.0;
    double volume = 100.0;
    double ab_a = -1.0;
    double ab_b = -1.0;
    std::wstring error;
    std::vector<TransportTrack> audio_tracks;
    std::vector<TransportTrack> subtitle_tracks;
    std::vector<TransportChapter> chapters;
};

/// Docked transport bar: a timeline row above a control row, drawn between the
/// media surface and the status bar. Popups (speed, audio, subtitles) float
/// above the bar with the layered shadow.
class TransportBar {
public:
    struct Callbacks {
        std::function<void()> toggle_play;
        std::function<void(bool forward)> step_frame;
        std::function<void(double seconds, bool committed)> seek;
        std::function<void(double speed)> set_speed;
        std::function<void(bool loop)> set_loop;
        std::function<void()> cycle_ab;
        std::function<void(bool muted)> set_muted;
        std::function<void(double volume)> set_volume;
        std::function<void(std::int64_t id)> set_audio_track;
        std::function<void(std::int64_t id)> set_subtitle_track;
        std::function<void()> load_subtitle;
        std::function<void(double seconds)> seek_chapter;
        std::function<void()> toggle_fullscreen;
    };

    void SetCallbacks(Callbacks callbacks);
    void Layout(D2D1_RECT_F bounds);

    void Paint(Renderer& renderer, const Theme& theme, const TransportState& state);
    /// Paints only the open popup with its top-left at the renderer origin. Used
    /// by the overlay window that keeps popups above the native video surface.
    void PaintPopup(Renderer& renderer, const Theme& theme, const TransportState& state);

    bool OnMouseMove(float x, float y);
    bool OnMouseDown(float x, float y);
    bool OnMouseUp(float x, float y);
    bool OnMouseLeave();
    void ClosePopups();
    /// Routes a key while a popup is open. Returns false for keys the popup does
    /// not handle, so the caller can close it and run the command.
    bool HandleKey(unsigned key);
    /// Next or previous speed preset within the current direction.
    static double StepSpeed(double speed, int direction);

    [[nodiscard]] std::wstring tooltip_for(float x, float y) const;
    [[nodiscard]] bool scrubbing() const noexcept;
    [[nodiscard]] bool capturing() const noexcept;
    [[nodiscard]] bool popup_open() const noexcept;
    [[nodiscard]] bool timeline_hover_active() const noexcept;
    [[nodiscard]] double timeline_hover_seconds() const noexcept;
    [[nodiscard]] float timeline_hover_x() const noexcept;
    [[nodiscard]] D2D1_RECT_F bounds() const noexcept;
    [[nodiscard]] D2D1_RECT_F popup_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F play_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F step_back_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F step_forward_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F timeline_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F speed_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F mute_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F volume_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F marker_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F loop_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F audio_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F chapters_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F subtitles_rect() const noexcept;
    [[nodiscard]] D2D1_RECT_F fullscreen_rect() const noexcept;
    [[nodiscard]] std::vector<TransportPopupItem> popup_items() const;
    /// The row highlighted by the keyboard or mouse, or -1.
    [[nodiscard]] int popup_hovered_index() const noexcept;
    bool ActivatePopupItem(std::size_t index);
    void OpenAudioPopup();
    void OpenSubtitlePopup();
    void OpenChapterPopup();

private:
    enum class Control {
        None,
        PlayPause,
        StepBack,
        StepForward,
        Speed,
        Mute,
        Marker,
        Loop,
        Audio,
        Chapters,
        Subtitles,
        Fullscreen,
    };

    enum class Popup {
        None,
        Speed,
        Audio,
        Subtitles,
        Chapters,
    };

    struct PopupRow {
        D2D1_RECT_F rect{};
        double speed = 0.0;
        std::int64_t track_id = -1000;
        double chapter_time = -1.0;
        std::wstring label;
        std::wstring detail;
        bool selected = false;
        bool action = false;
    };

    void invoke(Control control);
    void layout_controls();
    void layout_popup();
    void paint_popup(Renderer& renderer, const Theme& theme);
    void paint_popup_row(Renderer& renderer, const Theme& theme, const PopupRow& row,
                         const std::wstring& text, const std::wstring& detail, bool hovered);
    bool hits_popup(float x, float y) const;
    [[nodiscard]] Control control_at(float x, float y) const;
    [[nodiscard]] D2D1_RECT_F timeline_hit_rect() const;
    [[nodiscard]] float timeline_fraction(float x) const;
    [[nodiscard]] double effective_position() const;
    void open_popup(Popup popup);

    D2D1_RECT_F bounds_{};
    D2D1_RECT_F play_rect_{};
    D2D1_RECT_F step_back_rect_{};
    D2D1_RECT_F step_forward_rect_{};
    D2D1_RECT_F timecode_rect_{};
    D2D1_RECT_F speed_rect_{};
    D2D1_RECT_F mute_rect_{};
    D2D1_RECT_F volume_rect_{};
    D2D1_RECT_F marker_rect_{};
    D2D1_RECT_F loop_rect_{};
    D2D1_RECT_F audio_rect_{};
    D2D1_RECT_F chapters_rect_{};
    D2D1_RECT_F subtitles_rect_{};
    D2D1_RECT_F fullscreen_rect_{};
    D2D1_RECT_F popup_rect_{};

    std::vector<PopupRow> popup_rows_;

    Callbacks callbacks_;
    TransportState state_{};
    Popup popup_ = Popup::None;
    Control hovered_ = Control::None;
    Control pressed_ = Control::None;
    int hovered_row_ = -1;
    bool timeline_hovered_ = false;
    bool volume_hovered_ = false;
    bool dragging_timeline_ = false;
    bool dragging_volume_ = false;
    bool scrubbing_ = false;
    double scrub_fraction_ = 0.0;
    double last_scrub_fraction_ = -1.0;
    float hover_fraction_ = 0.0f;
    float timeline_track_left_ = 0.0f;
    float timeline_track_right_ = 0.0f;
};

} // namespace uf::ui
