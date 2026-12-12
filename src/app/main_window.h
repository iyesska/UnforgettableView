#pragma once

#include "core/filesystem/folder_scan.h"
#include "core/filesystem/folder_scanner.h"
#include "core/filesystem/media_types.h"
#include "core/storage/settings.h"
#include "media/image.h"
#include "media/image_loader.h"
#include "media/metadata.h"
#include "media/metadata_loader.h"
#include "media/player.h"
#include "ui/components/tab_strip.h"
#include "ui/components/title_bar.h"
#include "ui/components/toolbar.h"
#include "ui/components/transport_bar.h"
#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"

#include <windows.h>

#include <cstdint>
#include <string>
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

struct StartupOptions {
    std::wstring initial_path;
    std::wstring screenshot_path;
    int screenshot_delay_ms = 700;
    bool force_dark = false;
    bool force_light = false;
    bool force_english = false;
    bool force_spanish = false;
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
    void PaintGrid(D2D1_RECT_F area);
    void PaintInfoPanel(D2D1_RECT_F area);
    void PaintStatusBar(D2D1_RECT_F area);
    void PaintFocusRing(D2D1_RECT_F rect, bool visible);

    void ApplyTheme();
    void ApplyLanguage();
    bool UseDarkTheme() const;
    void UpdateWindowTitle();
    void UpdateToolbarState();
    void UpdateTabs();
    void UpdateVideoSurface();

    void OpenPath(const std::wstring& path, bool new_tab);
    void OpenFileDialog(bool new_tab = false);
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
    void FinishScreenshot();

    void InitializePlayer();
    void PumpPlayer();
    void RememberPlayback();
    void TogglePlayback();
    void SeekBy(double seconds);
    void SeekPlayerTo(double seconds, bool committed);
    void CycleAbLoop();
    void SetActiveSpeed(double speed);
    void SetActiveVolume(double volume);
    void SetActiveLoop(bool loop);
    void AttachVideoMouseForwarding();
    static LRESULT CALLBACK VideoChildProc(HWND window, UINT message, WPARAM wparam,
                                           LPARAM lparam, UINT_PTR subclass, DWORD_PTR ref);
    [[nodiscard]] TransportState MakeTransportState() const;
    [[nodiscard]] bool TransportVisible() const;
    [[nodiscard]] D2D1_RECT_F TransportRect() const;
    [[nodiscard]] bool PlayerUsable() const;

    void ToggleGrid();
    void ToggleInfo();
    void ToggleSlideshow();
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

    void SaveSession();
    void RestoreSession();
    void SaveWindowPlacement();
    void CaptureWindowToPng(const std::wstring& path);
    bool OnKeyDown(WPARAM key);
    void ShowStatus(std::wstring message);
    void ShowError(std::wstring title, std::wstring detail);
    void InvalidateAll();
    void InvalidateContent();
    [[nodiscard]] D2D1_RECT_F MediaRect() const;
    [[nodiscard]] D2D1_RECT_F ContentRect() const;
    [[nodiscard]] int GridColumns() const;
    [[nodiscard]] D2D1_RECT_F GridTileRect(int index) const;
    [[nodiscard]] int GridIndexAt(D2D1_POINT_2F point) const;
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

    Renderer renderer_;
    Theme theme_;
    TitleBar title_bar_;
    TabStrip tab_strip_;
    Toolbar toolbar_;
    TransportBar transport_;
    core::Settings settings_;
    std::wstring settings_path_;
    StartupOptions options_;

    media::Player player_;
    HWND video_surface_ = nullptr;
    bool player_ready_ = false;
    bool player_scrubbing_ = false;
    bool player_resume_after_scrub_ = false;
    bool video_forwarded_ = false;
    DWORD last_player_paint_ = 0;
    std::wstring player_error_;

    std::vector<Tab> tabs_;
    std::size_t active_tab_ = 0;

    media::ImageLoader image_loader_;
    media::MetadataLoader metadata_loader_;
    core::FolderScanner folder_scanner_;
    std::uint64_t image_request_ = 0;
    std::uint64_t metadata_request_ = 0;
    std::uint64_t folder_request_ = 0;
    bool pending_folder_open_ = false;
    std::wstring pending_folder_path_;

    Microsoft::WRL::ComPtr<ID2D1Bitmap> image_bitmap_;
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
    bool fullscreen_ = false;
    bool fullscreen_restore_maximized_ = false;
    WINDOWPLACEMENT saved_placement_{};
    int grid_scroll_ = 0;
    int info_scroll_ = 0;
    int grid_hover_index_ = -1;
    int selected_grid_index_ = -1;
    std::wstring status_message_;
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
