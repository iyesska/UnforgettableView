#pragma once

#include "core/filesystem/folder_scan.h"
#include "core/filesystem/folder_scanner.h"
#include "core/filesystem/media_types.h"
#include "core/storage/settings.h"
#include "app/help_dialog.h"
#include "app/input_dialog.h"
#include "app/menu_window.h"
#include "media/image.h"
#include "media/image_loader.h"
#include "media/metadata.h"
#include "media/metadata_loader.h"
#include "media/player.h"
#include "media/probe.h"
#include "media/thumbnail.h"
#include "media/waveform.h"
#include "platform/windows/association_defaults.h"
#include "ui/components/tab_strip.h"
#include "ui/components/title_bar.h"
#include "ui/components/toolbar.h"
#include "ui/components/transport_bar.h"
#include "ui/accessibility/uia_provider.h"
#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"

#include <windows.h>

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace uf::app {

using ui::Renderer;
using ui::Theme;
using ui::TitleBar;
using ui::TabStrip;
using ui::Toolbar;
using ui::ToolbarAction;
using ui::TransportBar;
using ui::TransportState;
using ui::UiaProvider;

struct StartupOptions {
    std::wstring initial_path;
    std::wstring screenshot_path;
    int screenshot_delay_ms = 700;
    bool force_dark = false;
    bool force_light = false;
    bool force_english = false;
    bool force_spanish = false;
    bool show_info = false;
    /// True when the process was started with no switches or paths at all.
    bool launched_without_arguments = false;
};

class MainWindow {
public:
    MainWindow();
    ~MainWindow();

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool Create(HINSTANCE instance, StartupOptions options, int show_command, std::wstring& error);
    int Run();
    bool HandleAccelerator(MSG& message);

private:
    struct Tab {
        std::wstring path;
        std::wstring title;
        core::MediaKind kind = core::MediaKind::None;
        std::wstring error;
        bool fit = true;
        float zoom = 1.0f;
        D2D1_POINT_2F pan{ 0.0f, 0.0f };
        int rotation = 0;
        double position = 0.0;
        double speed = 1.0;
        bool loop = false;
        double ab_a = -1.0;
        double ab_b = -1.0;
        std::vector<std::wstring> folder_files;
        std::size_t folder_index = 0;
        bool folder_loaded = false;
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    bool Initialize(std::wstring& error);
    void Layout();
    void Paint();
    void PaintEmptyState(D2D1_RECT_F area);
    void PaintImage(D2D1_RECT_F area);
    void PaintCheckerboard(D2D1_RECT_F area);
    void PaintErrorState(D2D1_RECT_F area, const std::wstring& message);
    void PaintAudioView(D2D1_RECT_F area);
    void PaintTransport();
    void UpdateTransportPopupWindow();
    void PaintTransportPopupWindow(HWND window);
    void UpdateTimelinePreview();
    void ShowTimelinePreview(const media::ThumbnailImage& image, double seconds,
                             const std::wstring& key);
    void HideTimelinePreview();
    void PaintPreviewWindow(HWND window);
    void PaintGrid(D2D1_RECT_F area);
    void PaintInfoPanel(D2D1_RECT_F area);
    void PaintStatusBar(D2D1_RECT_F area);
    [[nodiscard]] std::wstring StatusBarText() const;
    [[nodiscard]] std::wstring InfoPanelText() const;
    void PaintFocusRing(D2D1_RECT_F rect, bool visible);

    void ApplyTheme();
    void ApplyLanguage();
    void SetThemeMode(core::ThemeMode mode);
    void SetInterfaceLanguage(core::Language language);
    void SetRememberPosition(bool remember);
    bool UseDarkTheme() const;
    [[nodiscard]] core::ThemeMode EffectiveTheme() const;
    [[nodiscard]] core::Language EffectiveLanguage() const;
    void UpdateWindowTitle();
    void UpdateToolbarState();
    void UpdateTabs();
    void UpdateVideoSurface();

    void OpenPath(const std::wstring& path, bool new_tab);
    void OpenFileDialog(bool new_tab = false);
    void OpenSubtitleDialog();
    bool LoadSubtitleFile(const std::wstring& path);
    void ActivateTab(std::size_t index);
    void CloseTab(std::size_t index);
    void RemoveActiveTab();
    void NavigateFile(int delta);
    void LoadActiveTab();
    void LoadImageForActiveTab();
    void RequestMetadataForActiveTab();
    void StartFolderScan();
    void ActivateFolderResult(const core::FolderScanResult& result);
    void OnImageLoaded(media::ImageData* image);
    void OnMetadataLoaded(media::Metadata* metadata);
    void OnFolderScanned(core::FolderScanResult* result);
    void OnProbeLoaded(media::MediaProbe* probe);
    void OnThumbnailReady(media::ThumbnailResult* result);
    void OnWaveformLoaded(media::WaveformData* waveform);

    void RequestProbeForActiveTab();
    void RequestWaveformForActiveTab();
    void RequestThumbnail(std::wstring path, core::MediaKind kind, double seconds,
                          int max_width, int max_height);
    [[nodiscard]] ID2D1Bitmap* LookupThumbnail(const std::wstring& key);
    [[nodiscard]] std::wstring ThumbnailKey(const std::wstring& path, double seconds,
                                            int max_width, int max_height) const;
    void TrimThumbnailCache();
    void FinishScreenshot();

    void RunToolbarAction(ui::ToolbarAction action);
    [[nodiscard]] RECT UiaScreenRect(D2D1_RECT_F rect) const;
    [[nodiscard]] std::vector<ui::UiaElement> BuildUiaElements();
    void InvokeUia(std::wstring_view key);
    void SetUiaValue(std::wstring_view key, double value);
    void SetUiaToggle(std::wstring_view key, bool value);
    void FocusUia(std::wstring_view key);

    void InitializePlayer();
    void ReleasePlayer();
    void SyncPlayerTimer();
    void PumpPlayer();
    void RememberPlayback();
    [[nodiscard]] double SavedPlaybackPosition(const std::wstring& path) const;
    void StorePlaybackPosition(const std::wstring& path, double seconds);
    void ForgetPlaybackPosition(const std::wstring& path);
    void MovePlaybackPosition(const std::wstring& from, const std::wstring& to);
    void TogglePlayback();
    void SeekBy(double seconds);
    void JumpChapter(int direction);
    void SeekPlayerTo(double seconds, bool committed);
    void ScrubWaveformTo(D2D1_POINT_2F point, bool committed);
    void CycleAbLoop();
    void SetActiveSpeed(double speed);
    void SetActiveVolume(double volume);
    void SetActiveLoop(bool loop);
    void AttachVideoMouseForwarding();
    static LRESULT CALLBACK VideoChildProc(HWND window, UINT message, WPARAM wparam,
                                           LPARAM lparam, UINT_PTR subclass, DWORD_PTR ref);
    static LRESULT CALLBACK PreviewProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    static LRESULT CALLBACK PopupProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    [[nodiscard]] TransportState MakeTransportState() const;
    [[nodiscard]] bool TransportVisible() const;
    [[nodiscard]] D2D1_RECT_F TransportRect() const;
    [[nodiscard]] D2D1_RECT_F AudioPlotRect(D2D1_RECT_F area) const;
    [[nodiscard]] bool PlayerUsable() const;

    void ToggleGrid();
    void ToggleInfo();
    void ToggleSlideshow();
    void StopSlideshow();
    void ToggleFullscreen();
    void EnterFullscreen();
    void ExitFullscreen();
    void SetFit(bool fit);
    void RotateImage(int degrees);
    void ZoomImage(float factor, D2D1_POINT_2F anchor);
    void PanImage(float dx, float dy);
    void ClampPan();
    void NextSlideshowFrame();
    void GoToFile(const std::wstring& path);
    void ShowInExplorer(const std::wstring& path);
    void OpenMoreMenu();
    void OpenMediaContextMenu(D2D1_POINT_2F point);
    void OpenIntervalMenu();
    void SetSlideshowInterval(int seconds);
    void HandleViewCommand(int command);
    void BeginRenameActiveFile();
    void ConfirmDeleteActiveFile();
    [[nodiscard]] std::wstring RenameActiveFileTo(const std::wstring& name);
    void DeleteActiveFile();
    void CopyActivePathToClipboard();
    void OpenActiveFileWith();
    [[nodiscard]] std::vector<MenuItem> BuildFileMenu() const;
    [[nodiscard]] std::vector<MenuItem> BuildIntervalMenu() const;

    void SaveSession();
    void RestoreSession();
    void SaveWindowPlacement();
    void CaptureWindowToPng(const std::wstring& path);
    bool OnKeyDown(WPARAM key);
    void ShowStatus(std::wstring message);
    /// Speaks a short state change through the dedicated live region without
    /// touching the visible status line.
    void Announce(std::wstring message);
    void AnnounceMenuSelection();
    void AnnounceTransportSelection();
    void ShowError(std::wstring title, std::wstring detail);
    void ShowWelcomeGuide();
    void OpenDefaultAppsForViewer();
    void ConfirmApplyDefaults();
    void ConfirmRestoreDefaults();
    void StartDefaultsOperation(bool restore);
    void OnDefaultsApplied(platform::DefaultsReport* report, bool restore);
    void InvalidateAll();
    void InvalidateContent();
    [[nodiscard]] D2D1_RECT_F MediaRect() const;
    [[nodiscard]] D2D1_RECT_F ContentRect() const;
    [[nodiscard]] int GridColumns() const;
    [[nodiscard]] D2D1_RECT_F GridTileRect(int index) const;
    [[nodiscard]] int GridMaxScroll() const;
    [[nodiscard]] int GridIndexAt(D2D1_POINT_2F point) const;
    [[nodiscard]] bool HandleGridKey(UINT key);
    void ScrollGridToSelection();
    [[nodiscard]] bool IsTimeBased() const;
    [[nodiscard]] float ImageScale(const Tab& tab, D2D1_RECT_F area) const;
    [[nodiscard]] Tab* ActiveTab();
    [[nodiscard]] const Tab* ActiveTab() const;
    [[nodiscard]] float DipScale() const;
    [[nodiscard]] D2D1_POINT_2F ClientToDip(LPARAM lparam) const;
    [[nodiscard]] std::wstring ActiveFolder() const;

    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    bool initialized_ = false;
    bool active_ = true;
    bool screenshot_pending_ = false;
    bool exiting_ = false;
    bool defaults_busy_ = false;
    bool defaults_backup_available_ = false;
    std::thread defaults_thread_;

    Renderer renderer_;
    Theme theme_;
    TitleBar title_bar_;
    TabStrip tab_strip_;
    Toolbar toolbar_;
    TransportBar transport_;
    MenuWindow menu_;
    InputDialog dialog_;
    HelpDialog help_;
    UiaProvider uia_;
    core::Settings settings_;
    std::wstring settings_path_;
    StartupOptions options_;
    /// Command-line theme and language choices apply to this launch only and
    /// never overwrite the saved preference.
    std::optional<core::ThemeMode> theme_override_;
    std::optional<core::Language> language_override_;

    media::Player player_;
    HWND video_surface_ = nullptr;
    HWND preview_window_ = nullptr;
    bool preview_visible_ = false;
    HWND transport_popup_window_ = nullptr;
    ui::Renderer transport_popup_renderer_;
    bool transport_popup_visible_ = false;
    int transport_popup_width_ = 0;
    int transport_popup_height_ = 0;
    std::wstring preview_key_;
    std::wstring preview_timecode_;
    std::vector<std::uint8_t> preview_pixels_;
    std::uint32_t preview_pixel_width_ = 0;
    std::uint32_t preview_pixel_height_ = 0;
    int preview_display_width_ = 0;
    int preview_display_height_ = 0;
    bool player_ready_ = false;
    bool player_scrubbing_ = false;
    bool player_resume_after_scrub_ = false;
    double resume_hint_seconds_ = 0.0;
    bool waveform_scrubbing_ = false;
    std::wstring uia_focus_key_;
    bool video_forwarded_ = false;
    DWORD last_player_paint_ = 0;
    UINT player_tick_ms_ = 0;
    std::wstring player_error_;

    std::vector<Tab> tabs_;
    std::size_t active_tab_ = 0;

    media::ImageLoader image_loader_;
    media::MetadataLoader metadata_loader_;
    core::FolderScanner folder_scanner_;
    media::ProbeLoader probe_loader_;
    media::ThumbnailLoader thumbnail_loader_;
    media::WaveformLoader waveform_loader_;
    std::uint64_t image_request_ = 0;
    std::uint64_t metadata_request_ = 0;
    std::uint64_t folder_request_ = 0;
    std::uint64_t probe_request_ = 0;
    std::uint64_t waveform_request_ = 0;
    bool pending_folder_open_ = false;
    std::wstring pending_folder_path_;

    media::MediaProbe probe_;
    bool probe_loading_ = false;
    media::WaveformData waveform_;
    std::wstring waveform_path_;
    bool waveform_loading_ = false;

    std::unordered_map<std::wstring, media::ThumbnailImage> thumbnail_pixels_;
    std::unordered_map<std::wstring, Microsoft::WRL::ComPtr<ID2D1Bitmap>> thumbnail_bitmaps_;
    std::unordered_set<std::wstring> thumbnail_pending_;
    std::deque<std::wstring> thumbnail_order_;
    std::size_t thumbnail_bytes_ = 0;
    std::uint64_t thumbnail_generation_ = 0;

    Microsoft::WRL::ComPtr<ID2D1Bitmap> image_bitmap_;
    std::uint64_t image_generation_ = 0;
    Microsoft::WRL::ComPtr<ID2D1BitmapBrush> checker_brush_;
    std::uint64_t checker_generation_ = 0;
    bool checker_light_ = false;
    media::ImageData image_data_;
    media::Metadata metadata_;
    bool image_loading_ = false;
    bool metadata_loading_ = false;

    bool grid_visible_ = false;
    bool info_visible_ = false;
    bool slideshow_active_ = false;
    bool menu_showing_intervals_ = false;
    D2D1_POINT_2F menu_anchor_ = D2D1::Point2F(0.0f, 0.0f);
    bool fullscreen_ = false;
    bool fullscreen_restore_maximized_ = false;
    WINDOWPLACEMENT saved_placement_{};
    int grid_scroll_ = 0;
    int info_scroll_ = 0;
    int grid_hover_index_ = -1;
    int selected_grid_index_ = -1;
    std::wstring status_message_;
    std::wstring announcement_;
    DWORD status_started_ = 0;
    DWORD slideshow_last_tick_ = 0;
    std::wstring tooltip_text_;
    D2D1_POINT_2F tooltip_point_{ 0.0f, 0.0f };
    DWORD tooltip_started_ = 0;
    bool tooltip_visible_ = false;

    RECT restore_rect_{};
    DWORD restore_style_ = 0;
    DWORD restore_ex_style_ = 0;

    bool mouse_tracking_ = false;
    bool suppress_context_menu_ = false;
    bool dragging_media_ = false;
    bool media_click_pending_ = false;
    bool media_double_click_ = false;
    DWORD media_click_tick_ = 0;
    D2D1_POINT_2F media_click_point_{ 0.0f, 0.0f };
    DWORD media_down_tick_ = 0;
    D2D1_POINT_2F media_down_point_{ 0.0f, 0.0f };
    D2D1_POINT_2F drag_last_{ 0.0f, 0.0f };

    D2D1_RECT_F empty_open_rect_{};
    bool empty_open_hovered_ = false;
    bool empty_open_pressed_ = false;
    D2D1_RECT_F error_open_rect_{};
    bool error_open_hovered_ = false;
    bool error_open_pressed_ = false;

    friend LRESULT CALLBACK window_proc_thunk(HWND, UINT, WPARAM, LPARAM);
};

} // namespace uf::app
