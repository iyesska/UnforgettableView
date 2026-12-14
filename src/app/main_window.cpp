#include "app/main_window.h"

#include "app/app_resources.h"
#include "app/commands.h"
#include "app/help_dialog.h"
#include "app/input_dialog.h"
#include "app/menu_window.h"
#include "core/filesystem/media_types.h"
#include "core/text/format.h"
#include "core/text/localization.h"
#include "platform/windows/system_theme.h"
#include "platform/windows/shell_integration.h"
#include "platform/windows/win32_error.h"
#include "ui/rendering/icons.h"
#include "ui/rendering/surfaces.h"
#include <windows.h>
#include <UIAutomationCore.h>
#include <UIAutomationCoreApi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <d2d1helper.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace uf::app {
namespace {

using ui::contains;
using ui::Icon;
using ui::inset;
using ui::rect_height;
using ui::rect_width;

constexpr wchar_t kWindowClass[] = L"UnforgettableViewWindow";
constexpr wchar_t kWindowTitle[] = L"UnforgettableView";
constexpr wchar_t kVideoSurfaceClass[] = L"UnforgettableViewVideoSurface";
constexpr wchar_t kPreviewClass[] = L"UnforgettableViewPreview";
constexpr wchar_t kPopupClass[] = L"UnforgettableViewTransportPopup";

constexpr UINT kImageLoadedMessage = WM_APP + 1;
constexpr UINT kMetadataLoadedMessage = WM_APP + 2;
constexpr UINT kFolderScannedMessage = WM_APP + 3;
constexpr UINT kProbeLoadedMessage = WM_APP + 4;
constexpr UINT kThumbnailReadyMessage = WM_APP + 5;
constexpr UINT kWaveformLoadedMessage = WM_APP + 6;
constexpr UINT kWelcomeMessage = WM_APP + 7;
constexpr UINT kDefaultsAppliedMessage = WM_APP + 8;

constexpr UINT_PTR kSlideshowTimer = 1;
constexpr UINT_PTR kStatusTimer = 2;
constexpr UINT_PTR kScreenshotTimer = 3;
constexpr UINT_PTR kTooltipTimer = 4;
constexpr UINT_PTR kPlayerTimer = 5;
constexpr UINT_PTR kMediaClickTimer = 6;

constexpr DWORD kStatusDurationMs = 3200;
constexpr DWORD kTooltipDelayMs = 550;
constexpr DWORD kSlideshowTickMs = 250;
constexpr DWORD kPlayerTickMs = 16;
constexpr DWORD kPlayerIdleTickMs = 120;
constexpr DWORD kPlayerPaintMs = 33;
constexpr DWORD kMediaClickDelayMs = 220;
constexpr int kSlideshowPresets[] = { 3, 5, 10, 15, 30 };
constexpr ViewCommand kSlideshowCommands[] = {
    ViewCommand::Slideshow3s, ViewCommand::Slideshow5s, ViewCommand::Slideshow10s,
    ViewCommand::Slideshow15s, ViewCommand::Slideshow30s,
};
constexpr float kMediaMargin = 16.0f;
constexpr float kCheckerCell = 10.0f;
constexpr float kGridScrollStep = 84.0f;

std::wstring canonical_path(std::wstring_view input) {
    std::wstring path(input);
    if (path.size() >= 2 && path.front() == L'"' && path.back() == L'"') {
        path = path.substr(1, path.size() - 2);
    }
    if (path.empty()) {
        return {};
    }
    DWORD required = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (required == 0) {
        return path;
    }
    std::wstring full(required, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), required, full.data(), nullptr);
    if (written == 0) {
        return path;
    }
    full.resize(written);
    return full;
}

std::wstring file_extension_lower(std::wstring_view path) {
    std::wstring extension(core::extension_lower(path));
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](wchar_t character) { return static_cast<wchar_t>(std::towlower(character)); });
    return extension;
}

bool paths_equal(std::wstring_view left, std::wstring_view right) {
    if (left.empty() || right.empty()) {
        return false;
    }
    return CompareStringOrdinal(left.data(), static_cast<int>(left.size()), right.data(),
                                static_cast<int>(right.size()), TRUE) == CSTR_EQUAL;
}

std::wstring join_path(const std::wstring& folder, const std::wstring& name) {
    if (folder.empty()) {
        return name;
    }
    if (folder.back() == L'\\' || folder.back() == L'/') {
        return folder + name;
    }
    return folder + L"\\" + name;
}

std::wstring theme_mode_name(core::ThemeMode mode) {
    switch (mode) {
    case core::ThemeMode::Dark:
        return core::tr(L"Dark");
    case core::ThemeMode::Light:
        return core::tr(L"Light");
    case core::ThemeMode::System:
    default:
        return core::tr(L"System");
    }
}

std::wstring language_name(core::Language language) {
    switch (language) {
    case core::Language::English:
        return core::tr(L"English");
    case core::Language::Spanish:
        return core::tr(L"Spanish");
    case core::Language::System:
    default:
        return core::tr(L"System");
    }
}

COLORREF gdi_color(D2D1_COLOR_F color) {
    const auto channel = [](float value) -> BYTE {
        return static_cast<BYTE>(
            std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
    };
    return RGB(channel(color.r), channel(color.g), channel(color.b));
}

void register_gdi_fonts_once() {
    static bool registered = false;
    if (registered) {
        return;
    }
    registered = true;
    constexpr WORD kFontIds[] = { IDR_FONT_REGULAR, IDR_FONT_MEDIUM, IDR_FONT_SEMIBOLD,
                                  IDR_FONT_BOLD, IDR_FONT_EXTRABOLD };
    HMODULE module = GetModuleHandleW(nullptr);
    for (const WORD id : kFontIds) {
        HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (resource == nullptr) {
            continue;
        }
        HGLOBAL loaded = LoadResource(module, resource);
        if (loaded == nullptr) {
            continue;
        }
        void* data = LockResource(loaded);
        const DWORD size = SizeofResource(module, resource);
        if (data != nullptr && size != 0) {
            DWORD installed = 0;
            AddFontMemResourceEx(data, size, nullptr, &installed);
        }
    }
}

std::wstring zoom_percent(float scale, float dpi_scale) {
    const int percent =
        static_cast<int>(std::lround(scale * dpi_scale * 100.0f));
    return std::to_wstring(std::max(1, percent)) + L"%";
}

std::wstring metadata_value(const media::Metadata& metadata, const std::wstring& label) {
    for (const media::MetadataItem& item : metadata.items) {
        if (item.label == label) {
            return item.value;
        }
    }
    return {};
}

std::wstring format_bits_per_second(std::int64_t bits) {
    if (bits <= 0) {
        return {};
    }
    if (bits >= 1000000) {
        return core::format_decimal(static_cast<double>(bits) / 1000000.0, 1) + L" Mbps";
    }
    return core::format_decimal(static_cast<double>(bits) / 1000.0, 0) + L" kbps";
}

std::wstring format_frame_rate(double frame_rate) {
    if (frame_rate <= 0.0) {
        return {};
    }
    return core::format_decimal(frame_rate, 2) + L" fps";
}

std::wstring format_hertz(int hertz) {
    if (hertz <= 0) {
        return {};
    }
    return core::format_decimal(static_cast<double>(hertz) / 1000.0, 1) + L" kHz";
}

bool has_visible_extension(const std::wstring& path) {
    const std::wstring extension = file_extension_lower(path);
    return !extension.empty();
}

// The libmpv child surface has no accessible content of its own; the media pane
// in the UI Automation tree describes it. Refusing the accessibility object keeps
// assistive tools from asking the video output for a tree of its own.
LRESULT CALLBACK VideoSurfaceProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_GETOBJECT) {
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

} // namespace

MainWindow::MainWindow() = default;

MainWindow::~MainWindow() {
    uia_.Detach();
    if (defaults_thread_.joinable()) {
        defaults_thread_.join();
        if (window_ != nullptr) {
            MSG pending{};
            while (PeekMessageW(&pending, window_, kDefaultsAppliedMessage,
                                kDefaultsAppliedMessage, PM_REMOVE) != FALSE) {
                delete reinterpret_cast<platform::DefaultsReport*>(pending.lParam);
            }
        }
    }
    dialog_.Shutdown();
    help_.Shutdown();
    menu_.Shutdown();
    transport_popup_renderer_.Shutdown();
    player_.Shutdown();
    image_loader_.Stop();
    metadata_loader_.Stop();
    folder_scanner_.Stop();
    probe_loader_.Stop();
    thumbnail_loader_.Stop();
    waveform_loader_.Stop();
    if (window_ != nullptr && IsWindow(window_) != FALSE) {
        DestroyWindow(window_);
    }
    window_ = nullptr;
}

bool MainWindow::Create(HINSTANCE instance, StartupOptions options, int show_command,
                        std::wstring& error) {
    instance_ = instance;
    options_ = std::move(options);
    settings_path_ = core::default_settings_path();
    settings_ = core::load_settings(settings_path_);

    if (options_.force_dark) {
        theme_override_ = core::ThemeMode::Dark;
    } else if (options_.force_light) {
        theme_override_ = core::ThemeMode::Light;
    }
    if (options_.force_english) {
        language_override_ = core::Language::English;
    } else if (options_.force_spanish) {
        language_override_ = core::Language::Spanish;
    }
    core::set_language(EffectiveLanguage());
    defaults_backup_available_ = platform::has_previous_defaults();
    grid_visible_ = settings_.grid_visible;
    info_visible_ = settings_.info_visible || options_.show_info;

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DBLCLKS;
    window_class.lpfnWndProc = &MainWindow::WindowProc;
    window_class.hInstance = instance_;
    window_class.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_UNFORGETTABLEVIEW_ICON));
    window_class.hIconSm = window_class.hIcon;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = kWindowClass;
    if (RegisterClassExW(&window_class) == 0 &&
        GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = core::tr(L"The window class could not be registered ({}).",
                         { platform::format_win32_error(GetLastError()) });
        return false;
    }

    const UINT system_dpi = GetDpiForSystem();
    const float scale = static_cast<float>(system_dpi) / 96.0f;
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    const int work_width = std::max(1L, work_area.right - work_area.left);
    const int work_height = std::max(1L, work_area.bottom - work_area.top);

    int width_dip = settings_.window_width > 0 ? settings_.window_width : 1280;
    int height_dip = settings_.window_height > 0 ? settings_.window_height : 820;
    const int max_width_dip =
        std::max(720, static_cast<int>(static_cast<float>(work_width) / scale) - 32);
    const int max_height_dip =
        std::max(520, static_cast<int>(static_cast<float>(work_height) / scale) - 32);
    width_dip = std::clamp(width_dip, 720, max_width_dip);
    height_dip = std::clamp(height_dip, 520, max_height_dip);

    const int window_width = std::max(320, MulDiv(width_dip, static_cast<int>(system_dpi), 96));
    const int window_height = std::max(240, MulDiv(height_dip, static_cast<int>(system_dpi), 96));
    int window_x = work_area.left + std::max(0, (work_width - window_width) / 2);
    int window_y = work_area.top + std::max(0, (work_height - window_height) / 2);
    if (settings_.has_window_position) {
        RECT target{ settings_.window_x, settings_.window_y, settings_.window_x + window_width,
                     settings_.window_y + window_height };
        HMONITOR monitor = MonitorFromRect(&target, MONITOR_DEFAULTTONULL);
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (monitor != nullptr && GetMonitorInfoW(monitor, &info) != FALSE) {
            window_x = std::clamp(settings_.window_x, static_cast<int>(info.rcWork.left),
                                  std::max(static_cast<int>(info.rcWork.left),
                                           static_cast<int>(info.rcWork.right) - window_width));
            window_y = std::clamp(settings_.window_y, static_cast<int>(info.rcWork.top),
                                  std::max(static_cast<int>(info.rcWork.top),
                                           static_cast<int>(info.rcWork.bottom) - window_height));
        }
    }

    constexpr DWORD kWindowStyle = WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                                   WS_SYSMENU | WS_CLIPCHILDREN;
    window_ = CreateWindowExW(WS_EX_APPWINDOW, kWindowClass, kWindowTitle, kWindowStyle, window_x,
                              window_y, window_width, window_height, nullptr, nullptr, instance,
                              this);
    if (window_ == nullptr) {
        error = core::tr(L"The main window could not be created ({}).",
                         { platform::format_win32_error(GetLastError()) });
        return false;
    }

    if (!Initialize(error)) {
        DestroyWindow(window_);
        window_ = nullptr;
        return false;
    }

    if (!options_.initial_path.empty()) {
        OpenPath(options_.initial_path, false);
    } else {
        RestoreSession();
    }

    if (settings_.maximized) {
        ShowWindow(window_, SW_SHOWMAXIMIZED);
    } else {
        ShowWindow(window_, show_command == SW_SHOWDEFAULT ? SW_SHOWNORMAL : show_command);
    }
    UpdateWindow(window_);

    if (!options_.screenshot_path.empty()) {
        screenshot_pending_ = true;
        SetTimer(window_, kScreenshotTimer,
                 static_cast<UINT>(std::max(120, options_.screenshot_delay_ms)), nullptr);
    } else if (!settings_.welcome_seen && options_.launched_without_arguments) {
        // Let the main window appear first; the guide is modal and disables it.
        // Opening a file directly never interrupts the first view with it.
        PostMessageW(window_, kWelcomeMessage, 0, 0);
    }
    return true;
}

bool MainWindow::Initialize(std::wstring& error) {
    if (!renderer_.Initialize(window_, error)) {
        return false;
    }
    initialized_ = true;
    register_gdi_fonts_once();
    ApplyTheme();
    ApplyLanguage();
    if (!menu_.Initialize(instance_, window_, error)) {
        return false;
    }
    menu_.SetCallback([this](int command) { HandleViewCommand(command); });
    menu_.SetTheme(theme_);
    if (!dialog_.Initialize(instance_, window_, error)) {
        return false;
    }
    dialog_.SetTheme(theme_);
    if (!help_.Initialize(instance_, window_, error)) {
        return false;
    }
    help_.SetTheme(theme_);

    title_bar_.SetCallbacks({
        [this] { ShowWindow(window_, SW_MINIMIZE); },
        [this] {
            ShowWindow(window_, IsZoomed(window_) != FALSE ? SW_RESTORE : SW_MAXIMIZE);
        },
        [this] { PostMessageW(window_, WM_CLOSE, 0, 0); },
    });

    tab_strip_.SetCallbacks({
        [this](std::size_t index) { ActivateTab(index); },
        [this](std::size_t index) { CloseTab(index); },
        [this] { OpenFileDialog(true); },
    });

    toolbar_.SetCallbacks({
        [this](ToolbarAction action) { RunToolbarAction(action); },
    });

    transport_.SetCallbacks({
        .toggle_play = [this] { TogglePlayback(); },
        .step_frame = [this](bool forward) {
            if (PlayerUsable()) {
                player_.FrameStep(forward);
                InvalidateAll();
            }
        },
        .seek = [this](double seconds, bool committed) {
            SeekPlayerTo(seconds, committed);
        },
        .set_speed = [this](double speed) { SetActiveSpeed(speed); },
        .set_loop = [this](bool loop) { SetActiveLoop(loop); },
        .cycle_ab = [this] { CycleAbLoop(); },
        .set_muted = [this](bool muted) {
            if (PlayerUsable()) {
                player_.SetMuted(muted);
                InvalidateAll();
            }
        },
        .set_volume = [this](double volume) { SetActiveVolume(volume); },
        .set_audio_track = [this](std::int64_t id) {
            if (PlayerUsable()) {
                player_.SetAudioTrack(id);
                InvalidateAll();
            }
        },
        .set_subtitle_track = [this](std::int64_t id) {
            if (PlayerUsable()) {
                player_.SetSubtitleTrack(id);
                InvalidateAll();
            }
        },
        .load_subtitle = [this] { OpenSubtitleDialog(); },
        .seek_chapter = [this](double seconds) { SeekPlayerTo(seconds, true); },
        .toggle_fullscreen = [this] { ToggleFullscreen(); },
    });

    WNDCLASSEXW surface_class{};
    surface_class.cbSize = sizeof(surface_class);
    surface_class.lpfnWndProc = &VideoSurfaceProc;
    surface_class.hInstance = instance_;
    surface_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    surface_class.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    surface_class.lpszClassName = kVideoSurfaceClass;
    if (RegisterClassExW(&surface_class) == 0 &&
        GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        player_error_ = core::tr(L"The playback surface could not be created.");
    } else {
        video_surface_ = CreateWindowExW(
            0, kVideoSurfaceClass, L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0,
            window_, nullptr, instance_, nullptr);
    }
    // The playback engine starts on demand, the first time a video or audio
    // file is opened, so image sessions never pay for libmpv's memory.

    WNDCLASSEXW preview_class{};
    preview_class.cbSize = sizeof(preview_class);
    preview_class.style = CS_DROPSHADOW;
    preview_class.lpfnWndProc = &MainWindow::PreviewProc;
    preview_class.hInstance = instance_;
    preview_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    preview_class.lpszClassName = kPreviewClass;
    if (RegisterClassExW(&preview_class) != 0 ||
        GetLastError() == ERROR_CLASS_ALREADY_EXISTS) {
        preview_window_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT, kPreviewClass, L"",
            WS_POPUP, 0, 0, 10, 10, window_, nullptr, instance_, this);
        if (preview_window_ != nullptr) {
            ShowWindow(preview_window_, SW_HIDE);
        }
    }

    WNDCLASSEXW popup_class{};
    popup_class.cbSize = sizeof(popup_class);
    popup_class.lpfnWndProc = &MainWindow::PopupProc;
    popup_class.hInstance = instance_;
    popup_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    popup_class.lpszClassName = kPopupClass;
    if (RegisterClassExW(&popup_class) != 0 ||
        GetLastError() == ERROR_CLASS_ALREADY_EXISTS) {
        transport_popup_window_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kPopupClass, L"",
            WS_POPUP, 0, 0, 10, 10, window_, nullptr, instance_, this);
        if (transport_popup_window_ != nullptr) {
            std::wstring popup_error;
            if (!transport_popup_renderer_.Initialize(transport_popup_window_, popup_error)) {
                OutputDebugStringW(
                    L"UnforgettableView: the transport popup renderer is unavailable.\n");
                DestroyWindow(transport_popup_window_);
                transport_popup_window_ = nullptr;
            } else {
                ShowWindow(transport_popup_window_, SW_HIDE);
            }
        }
    }

    image_loader_.Start(window_, kImageLoadedMessage);
    metadata_loader_.Start(window_, kMetadataLoadedMessage);
    folder_scanner_.Start(window_, kFolderScannedMessage);
    probe_loader_.Start(window_, kProbeLoadedMessage);
    thumbnail_loader_.Start(window_, kThumbnailReadyMessage);
    waveform_loader_.Start(window_, kWaveformLoadedMessage);
    DragAcceptFiles(window_, TRUE);
    Layout();
    UpdateTabs();
    UpdateToolbarState();
    UpdateWindowTitle();
    if (!uia_.Initialize(
            window_, [this] { return BuildUiaElements(); },
            [this](std::wstring_view key) { InvokeUia(key); },
            [this](std::wstring_view key, double value) { SetUiaValue(key, value); },
            [this](std::wstring_view key, bool value) { SetUiaToggle(key, value); },
            [this](std::wstring_view key) { FocusUia(key); })) {
        OutputDebugStringW(L"UnforgettableView: UI Automation provider unavailable.\n");
    }
    return true;
}

int MainWindow::Run() {
    MSG message{};
    int result = 0;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) != 0) {
        if (result == -1) {
            return 1;
        }
        if (HandleAccelerator(message)) {
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}

bool MainWindow::HandleAccelerator(MSG& message) {
    if (message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN) {
        return false;
    }
    if (window_ == nullptr || GetAncestor(message.hwnd, GA_ROOT) != window_) {
        return false;
    }
    return OnKeyDown(message.wParam);
}

bool MainWindow::OnKeyDown(WPARAM key) {
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    const Tab* tab = ActiveTab();

    if (menu_.open()) {
        if (menu_showing_intervals_ && (key == VK_ESCAPE || key == VK_LEFT)) {
            menu_showing_intervals_ = false;
            menu_.SetTheme(theme_);
            std::vector<MenuItem> items = BuildFileMenu();
            menu_.Open(items, menu_anchor_);
            for (std::size_t index = 0; index < items.size(); ++index) {
                if (items[index].command ==
                    static_cast<int>(ViewCommand::SlideshowInterval)) {
                    menu_.SelectItem(index);
                    break;
                }
            }
            AnnounceMenuSelection();
            InvalidateAll();
            return true;
        }
        if (menu_.HandleKey(static_cast<UINT>(key))) {
            AnnounceMenuSelection();
            InvalidateAll();
            return true;
        }
        menu_.Close();
        InvalidateAll();
        return true;
    }

    if (transport_.popup_open()) {
        if (transport_.HandleKey(static_cast<unsigned>(key))) {
            AnnounceTransportSelection();
            InvalidateAll();
            return true;
        }
        transport_.ClosePopups();
        InvalidateAll();
    }

    if (ctrl) {
        switch (key) {
        case 'O':
            OpenFileDialog(false);
            return true;
        case 'T':
            OpenFileDialog(true);
            return true;
        case 'W':
            RemoveActiveTab();
            return true;
        case VK_OEM_COMMA:
            RunToolbarAction(ToolbarAction::More);
            return true;
        case VK_TAB:
            if (!tabs_.empty()) {
                const std::size_t count = tabs_.size();
                const std::size_t next =
                    shift ? (active_tab_ + count - 1) % count : (active_tab_ + 1) % count;
                ActivateTab(next);
            }
            return true;
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9': {
            const std::size_t index = static_cast<std::size_t>(key - '1');
            if (index < tabs_.size()) {
                ActivateTab(index);
            }
            return true;
        }
        case 'C':
            if (shift && tab != nullptr) {
                CopyActivePathToClipboard();
                return true;
            }
            return false;
        case 'S':
            if (shift) {
                OpenSubtitleDialog();
                return true;
            }
            return false;
        case 'E':
            if (tab != nullptr) {
                ShowInExplorer(tab->path);
                return true;
            }
            return false;
        default:
            return false;
        }
    }

    if (grid_visible_ && HandleGridKey(static_cast<UINT>(key))) {
        return true;
    }

    switch (key) {
    case VK_LEFT:
        if (!IsTimeBased()) {
            NavigateFile(-1);
            return true;
        }
        SeekBy(shift ? -1.0 / 30.0 : -5.0);
        return true;
    case VK_RIGHT:
        if (!IsTimeBased()) {
            NavigateFile(1);
            return true;
        }
        SeekBy(shift ? 1.0 / 30.0 : 5.0);
        return true;
    case VK_HOME:
        if (IsTimeBased() && PlayerUsable()) {
            player_.SeekAbsolute(0.0);
            return true;
        }
        if (tab != nullptr && !tab->folder_files.empty()) {
            GoToFile(tab->folder_files.front());
            return true;
        }
        return false;
    case VK_END:
        if (IsTimeBased() && PlayerUsable()) {
            player_.SeekAbsolute(player_.state().duration);
            return true;
        }
        if (tab != nullptr && !tab->folder_files.empty()) {
            GoToFile(tab->folder_files.back());
            return true;
        }
        return false;
    case VK_PRIOR:
    case VK_OEM_4:
        if (IsTimeBased()) {
            JumpChapter(-1);
            return true;
        }
        return false;
    case VK_NEXT:
    case VK_OEM_6:
        if (IsTimeBased()) {
            JumpChapter(1);
            return true;
        }
        return false;
    case VK_SPACE:
        if (!IsTimeBased()) {
            ToggleSlideshow();
            return true;
        }
        TogglePlayback();
        return true;
    case VK_UP:
        if (IsTimeBased()) {
            SetActiveVolume(settings_.volume + 5.0);
            return true;
        }
        return false;
    case VK_DOWN:
        if (IsTimeBased()) {
            SetActiveVolume(settings_.volume - 5.0);
            return true;
        }
        return false;
    case VK_OEM_COMMA:
        if (IsTimeBased() && PlayerUsable()) {
            player_.FrameStep(false);
            return true;
        }
        return false;
    case VK_OEM_PERIOD:
        if (IsTimeBased() && PlayerUsable()) {
            player_.FrameStep(true);
            return true;
        }
        return false;
    case 'M':
        if (IsTimeBased() && PlayerUsable()) {
            player_.ToggleMute();
            InvalidateAll();
            return true;
        }
        return false;
    case 'L':
        if (IsTimeBased()) {
            SetActiveLoop(!player_.state().loop);
            return true;
        }
        return false;
    case 'A':
        if (IsTimeBased()) {
            CycleAbLoop();
            return true;
        }
        return false;
    case 'B':
        if (IsTimeBased()) {
            CycleAbLoop();
            return true;
        }
        return false;
    case VK_F1:
        help_.SetTheme(theme_);
        help_.ShowShortcuts();
        return true;
    case VK_F2:
        if (tab != nullptr && !dialog_.open()) {
            BeginRenameActiveFile();
            return true;
        }
        return false;
    case VK_DELETE:
        if (tab != nullptr && !dialog_.open()) {
            ConfirmDeleteActiveFile();
            return true;
        }
        return false;
    case VK_ESCAPE:
        if (fullscreen_) {
            ExitFullscreen();
            return true;
        }
        if (grid_visible_) {
            ToggleGrid();
            return true;
        }
        if (info_visible_) {
            ToggleInfo();
            return true;
        }
        return false;
    case VK_F11:
    case 'F':
        ToggleFullscreen();
        return true;
    case 'G':
        ToggleGrid();
        return true;
    case 'I':
        ToggleInfo();
        return true;
    case 'R':
        if (tab != nullptr && core::is_image_kind(tab->kind)) {
            RotateImage(90);
            return true;
        }
        return false;
    case 'S':
        if (tab != nullptr && core::is_image_kind(tab->kind)) {
            ToggleSlideshow();
            return true;
        }
        if (IsTimeBased() && PlayerUsable()) {
            transport_.OpenSubtitlePopup();
            InvalidateAll();
            return true;
        }
        return false;
    case 'T':
        if (IsTimeBased() && PlayerUsable() &&
            (player_.state().has_audio || !player_.state().audio_tracks.empty())) {
            transport_.OpenAudioPopup();
            InvalidateAll();
            return true;
        }
        return false;
    case '0':
        if (tab != nullptr && core::is_image_kind(tab->kind)) {
            SetFit(true);
            return true;
        }
        return false;
    case '1':
        if (tab != nullptr && core::is_image_kind(tab->kind)) {
            SetFit(false);
            return true;
        }
        return false;
    case VK_OEM_PLUS:
    case VK_ADD:
        if (tab != nullptr && core::is_image_kind(tab->kind)) {
            ZoomImage(1.12f, D2D1::Point2F(0.0f, 0.0f));
            return true;
        }
        if (IsTimeBased() && PlayerUsable()) {
            SetActiveSpeed(ui::TransportBar::StepSpeed(player_.state().speed, 1));
            return true;
        }
        return false;
    case VK_OEM_MINUS:
    case VK_SUBTRACT:
        if (tab != nullptr && core::is_image_kind(tab->kind)) {
            ZoomImage(1.0f / 1.12f, D2D1::Point2F(0.0f, 0.0f));
            return true;
        }
        if (IsTimeBased() && PlayerUsable()) {
            SetActiveSpeed(ui::TransportBar::StepSpeed(player_.state().speed, -1));
            return true;
        }
        return false;
    default:
        break;
    }
    (void)alt;
    return false;
}

LRESULT CALLBACK MainWindow::WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    MainWindow* self = reinterpret_cast<MainWindow*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        self = static_cast<MainWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self != nullptr) {
            self->window_ = window;
        }
    }
    if (self != nullptr) {
        return self->HandleMessage(message, wparam, lparam);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT MainWindow::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_NCCALCSIZE:
        if (wparam != FALSE) {
            auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lparam);
            if (params == nullptr) {
                return 0;
            }
            if (IsZoomed(window_) != FALSE) {
                MONITORINFO monitor{};
                monitor.cbSize = sizeof(monitor);
                if (GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST),
                                    &monitor) != FALSE) {
                    params->rgrc[0] = monitor.rcWork;
                }
            }
            return 0;
        }
        return DefWindowProcW(window_, message, wparam, lparam);

    case WM_NCHITTEST: {
        POINT screen{ GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        RECT window_rect{};
        GetWindowRect(window_, &window_rect);
        const UINT dpi = GetDpiForWindow(window_);
        const int frame = std::max(
            4, GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) +
                   GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi));
        const int width = window_rect.right - window_rect.left;
        const int height = window_rect.bottom - window_rect.top;
        const int x = screen.x - window_rect.left;
        const int y = screen.y - window_rect.top;
        const bool left = x < frame;
        const bool right = x >= width - frame;
        const bool top = y < frame;
        const bool bottom = y >= height - frame;

        if (IsZoomed(window_) == FALSE) {
            if (top && left) {
                return HTTOPLEFT;
            }
            if (top && right) {
                return HTTOPRIGHT;
            }
            if (bottom && left) {
                return HTBOTTOMLEFT;
            }
            if (bottom && right) {
                return HTBOTTOMRIGHT;
            }
            if (left) {
                return HTLEFT;
            }
            if (right) {
                return HTRIGHT;
            }
            if (top) {
                return HTTOP;
            }
            if (bottom) {
                return HTBOTTOM;
            }
        }

        POINT client = screen;
        ScreenToClient(window_, &client);
        const float scale = DipScale();
        const D2D1_POINT_2F point = D2D1::Point2F(static_cast<float>(client.x) / scale,
                                                   static_cast<float>(client.y) / scale);
        if (!fullscreen_) {
            if (ui::contains(title_bar_.maximize_rect(), point.x, point.y)) {
                return HTMAXBUTTON;
            }
            if (!tab_strip_.contains_point(point.x, point.y) &&
                title_bar_.IsCaptionPoint(point.x, point.y)) {
                return HTCAPTION;
            }
        }
        return HTCLIENT;
    }

    case WM_NCLBUTTONDOWN:
        if (wparam == HTMAXBUTTON) {
            ShowWindow(window_, IsZoomed(window_) != FALSE ? SW_RESTORE : SW_MAXIMIZE);
            return 0;
        }
        return DefWindowProcW(window_, message, wparam, lparam);

    case WM_NCRBUTTONUP:
        if (wparam == HTCAPTION) {
            HMENU menu = GetSystemMenu(window_, FALSE);
            if (menu != nullptr) {
                const int command = TrackPopupMenu(
                    menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, GET_X_LPARAM(lparam),
                    GET_Y_LPARAM(lparam), 0, window_, nullptr);
                if (command != 0) {
                    PostMessageW(window_, WM_SYSCOMMAND, static_cast<WPARAM>(command), 0);
                }
            }
            return 0;
        }
        return DefWindowProcW(window_, message, wparam, lparam);

    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
        UINT dpi = GetDpiForWindow(window_);
        if (dpi == 0) {
            dpi = 96;
        }
        info->ptMinTrackSize.x = MulDiv(720, static_cast<int>(dpi), 96);
        info->ptMinTrackSize.y = MulDiv(520, static_cast<int>(dpi), 96);
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        if (GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor) !=
            FALSE) {
            info->ptMaxPosition.x = monitor.rcWork.left - monitor.rcMonitor.left;
            info->ptMaxPosition.y = monitor.rcWork.top - monitor.rcMonitor.top;
            info->ptMaxSize.x = monitor.rcWork.right - monitor.rcWork.left;
            info->ptMaxSize.y = monitor.rcWork.bottom - monitor.rcWork.top;
        }
        return 0;
    }

    case WM_SIZE:
        if (wparam != SIZE_MINIMIZED && initialized_) {
            UINT dpi = GetDpiForWindow(window_);
            if (dpi == 0) {
                dpi = 96;
            }
            renderer_.Resize(LOWORD(lparam), HIWORD(lparam), static_cast<float>(dpi));
            if (!fullscreen_) {
                Layout();
            } else {
                Layout();
            }
            ClampPan();
            InvalidateAll();
        }
        return 0;

    case WM_DPICHANGED: {
        const auto* suggested = reinterpret_cast<const RECT*>(lparam);
        if (suggested != nullptr) {
            SetWindowPos(window_, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT paint{};
        BeginPaint(window_, &paint);
        if (initialized_) {
            Paint();
        }
        EndPaint(window_, &paint);
        return 0;
    }

    case WM_ACTIVATE:
        active_ = LOWORD(wparam) != WA_INACTIVE;
        if (!active_) {
            menu_.Close();
            title_bar_.OnMouseLeave();
            tab_strip_.OnMouseLeave();
            toolbar_.OnMouseLeave();
            transport_.OnMouseLeave();
            transport_.ClosePopups();
            HideTimelinePreview();
            if (tooltip_visible_) {
                tooltip_visible_ = false;
                tooltip_text_.clear();
            }
        }
        InvalidateAll();
        return 0;

    case WM_SETTINGCHANGE: {
        const bool high_contrast_changed =
            platform::system_uses_high_contrast() != theme_.high_contrast;
        if (high_contrast_changed ||
            (EffectiveTheme() == core::ThemeMode::System &&
             (lparam == 0 || wcscmp(reinterpret_cast<LPCWSTR>(lparam), L"ImmersiveColorSet") == 0))) {
            ApplyTheme();
        }
        if (EffectiveLanguage() == core::Language::System) {
            ApplyLanguage();
        }
        return 0;
    }

    case WM_THEMECHANGED:
        ApplyTheme();
        return 0;

    case WM_DROPFILES: {
        HDROP drop = reinterpret_cast<HDROP>(wparam);
        UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT index = 0; index < count; ++index) {
            const UINT length = DragQueryFileW(drop, index, nullptr, 0);
            std::wstring path(length + 1, L'\0');
            DragQueryFileW(drop, index, path.data(), length + 1);
            path.resize(length);
            if (path.empty()) {
                continue;
            }
            DWORD attributes = GetFileAttributesW(path.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES) {
                continue;
            }
            if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                const std::wstring full = canonical_path(path);
                pending_folder_open_ = true;
                pending_folder_path_ = full;
                grid_visible_ = true;
                ++folder_request_;
                folder_scanner_.Request(full, folder_request_);
                ShowStatus(core::tr(L"Reading folder…"));
            } else if (core::is_subtitle_path(path)) {
                LoadSubtitleFile(path);
            } else {
                OpenPath(path, index > 0);
            }
        }
        DragFinish(drop);
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (!mouse_tracking_) {
            TRACKMOUSEEVENT track{};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = window_;
            TrackMouseEvent(&track);
            mouse_tracking_ = true;
        }
        const D2D1_POINT_2F point = ClientToDip(lparam);
        bool changed = false;

        if (waveform_scrubbing_) {
            ScrubWaveformTo(point, false);
            return 0;
        }

        if (title_bar_.OnMouseMove(point.x, point.y)) {
            changed = true;
        }
        if (tab_strip_.OnMouseMove(point.x, point.y)) {
            changed = true;
        }
        if (toolbar_.OnMouseMove(point.x, point.y)) {
            changed = true;
        }

        const bool over_transport =
            TransportVisible() &&
            (ui::contains(transport_.bounds(), point) ||
             (transport_.popup_open() && ui::contains(transport_.popup_rect(), point)) ||
             transport_.capturing());
        if (over_transport) {
            if (transport_.OnMouseMove(point.x, point.y)) {
                changed = true;
            }
        } else if (transport_.OnMouseLeave()) {
            changed = true;
        }
        UpdateTimelinePreview();

        Tab* active = ActiveTab();
        const bool media_error = active != nullptr && !active->error.empty() && !tabs_.empty();
        if (media_error) {
            const bool over_error = ui::contains(error_open_rect_, point.x, point.y);
            if (over_error != error_open_hovered_) {
                error_open_hovered_ = over_error;
                changed = true;
            }
        }

        bool over_empty = false;
        if (tabs_.empty()) {
            over_empty = ui::contains(empty_open_rect_, point.x, point.y);
            if (over_empty != empty_open_hovered_) {
                empty_open_hovered_ = over_empty;
                changed = true;
            }
        }

        int hover_index = -1;
        if (grid_visible_ && !tabs_.empty()) {
            hover_index = GridIndexAt(point);
            if (hover_index != grid_hover_index_) {
                grid_hover_index_ = hover_index;
                changed = true;
            }
        }

        if (dragging_media_) {
            const float dx = point.x - drag_last_.x;
            const float dy = point.y - drag_last_.y;
            if (dx != 0.0f || dy != 0.0f) {
                PanImage(dx, dy);
                drag_last_ = point;
                changed = true;
            }
        }

        std::wstring tooltip;
        if (ui::contains(title_bar_.close_rect(), point.x, point.y)) {
            tooltip = core::tr(L"Close");
        } else if (ui::contains(title_bar_.maximize_rect(), point.x, point.y)) {
            tooltip = core::tr(IsZoomed(window_) != FALSE ? L"Restore" : L"Maximize");
        } else if (ui::contains(title_bar_.minimize_rect(), point.x, point.y)) {
            tooltip = core::tr(L"Minimize");
        } else {
            tooltip = toolbar_.tooltip_for(point.x, point.y);
            if (tooltip.empty() && TransportVisible()) {
                tooltip = transport_.tooltip_for(point.x, point.y);
            }
            if (tooltip.empty() && over_empty) {
                tooltip = core::tr(L"Open file");
            }
            if (tooltip.empty() && error_open_hovered_) {
                tooltip = core::tr(L"Open file");
            }
        }
        if (tooltip != tooltip_text_) {
            tooltip_text_ = std::move(tooltip);
            tooltip_visible_ = false;
            if (tooltip_text_.empty()) {
                KillTimer(window_, kTooltipTimer);
            } else {
                tooltip_point_ = point;
                SetTimer(window_, kTooltipTimer, kTooltipDelayMs, nullptr);
            }
            changed = true;
        } else if (!tooltip_text_.empty()) {
            tooltip_point_ = point;
        }

        if (changed) {
            InvalidateAll();
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        mouse_tracking_ = false;
        title_bar_.OnMouseLeave();
        tab_strip_.OnMouseLeave();
        toolbar_.OnMouseLeave();
        transport_.OnMouseLeave();
        HideTimelinePreview();
        if (empty_open_hovered_) {
            empty_open_hovered_ = false;
            InvalidateAll();
        }
        if (error_open_hovered_) {
            error_open_hovered_ = false;
            InvalidateAll();
        }
        if (grid_hover_index_ != -1) {
            grid_hover_index_ = -1;
            InvalidateAll();
        }
        tooltip_visible_ = false;
        tooltip_text_.clear();
        KillTimer(window_, kTooltipTimer);
        return 0;

    case WM_SETCURSOR: {
        if (LOWORD(lparam) == HTCLIENT) {
            POINT screen{};
            GetCursorPos(&screen);
            ScreenToClient(window_, &screen);
            const float scale = DipScale();
            const D2D1_POINT_2F point = D2D1::Point2F(static_cast<float>(screen.x) / scale,
                                                       static_cast<float>(screen.y) / scale);
            const Tab* hover_tab = ActiveTab();
            const bool over_waveform =
                hover_tab != nullptr && hover_tab->kind == core::MediaKind::Audio &&
                waveform_.valid && !waveform_.peaks.empty() &&
                paths_equal(waveform_path_, hover_tab->path) &&
                ui::contains(AudioPlotRect(MediaRect()), point.x, point.y);
            const bool hand =
                over_waveform ||
                ui::contains(title_bar_.close_rect(), point.x, point.y) ||
                ui::contains(title_bar_.maximize_rect(), point.x, point.y) ||
                ui::contains(title_bar_.minimize_rect(), point.x, point.y) ||
                tab_strip_.contains_point(point.x, point.y) ||
                !toolbar_.tooltip_for(point.x, point.y).empty() ||
                (TransportVisible() && !transport_.tooltip_for(point.x, point.y).empty()) ||
                error_open_hovered_ ||
                (tabs_.empty() && ui::contains(empty_open_rect_, point.x, point.y)) ||
                (grid_visible_ && GridIndexAt(point) >= 0) ||
                dragging_media_;
            SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    }

    case WM_RBUTTONDOWN:
        if (menu_.open()) {
            menu_.Close();
            suppress_context_menu_ = true;
            InvalidateAll();
        }
        return 0;
    case WM_RBUTTONUP: {
        if (suppress_context_menu_) {
            suppress_context_menu_ = false;
            return 0;
        }
        const D2D1_POINT_2F point = ClientToDip(lparam);
        if (!tabs_.empty() && !transport_.popup_open() &&
            ui::contains(ContentRect(), point.x, point.y)) {
            OpenMediaContextMenu(point);
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        SetFocus(window_);
        if (menu_.open()) {
            menu_.Close();
            InvalidateAll();
            return 0;
        }
        const D2D1_POINT_2F point = ClientToDip(lparam);
        const bool over_transport =
            TransportVisible() &&
            (ui::contains(transport_.bounds(), point) ||
             (transport_.popup_open() && ui::contains(transport_.popup_rect(), point)) ||
             transport_.capturing());
        if (over_transport) {
            if (transport_.OnMouseDown(point.x, point.y)) {
                if (transport_.capturing()) {
                    SetCapture(window_);
                }
                UpdateTimelinePreview();
                InvalidateAll();
                return 0;
            }
        }
        if (transport_.popup_open()) {
            transport_.ClosePopups();
            UpdateTimelinePreview();
            InvalidateAll();
        }

        if (title_bar_.OnMouseDown(point.x, point.y) ||
            tab_strip_.OnMouseDown(point.x, point.y) ||
            toolbar_.OnMouseDown(point.x, point.y)) {
            InvalidateAll();
            return 0;
        }

        if (tabs_.empty()) {
            if (ui::contains(empty_open_rect_, point.x, point.y)) {
                empty_open_pressed_ = true;
                InvalidateAll();
            }
            return 0;
        }

        if (grid_visible_) {
            const int index = GridIndexAt(point);
            if (index >= 0) {
                selected_grid_index_ = index;
                InvalidateAll();
            }
            return 0;
        }

        Tab* tab = ActiveTab();
        if (tab != nullptr && !tab->error.empty() &&
            ui::contains(error_open_rect_, point.x, point.y)) {
            error_open_pressed_ = true;
            InvalidateAll();
            return 0;
        }

        if (tab != nullptr && tab->kind == core::MediaKind::Audio && waveform_.valid &&
            !waveform_.peaks.empty() && paths_equal(waveform_path_, tab->path)) {
            const D2D1_RECT_F plot = AudioPlotRect(MediaRect());
            if (rect_width(plot) > 0.0f && ui::contains(plot, point.x, point.y)) {
                waveform_scrubbing_ = true;
                SetCapture(window_);
                ScrubWaveformTo(point, false);
                return 0;
            }
        }

        if (tab != nullptr && core::is_time_based(tab->kind) &&
            ui::contains(MediaRect(), point)) {
            const DWORD now = GetTickCount();
            const float dx = point.x - media_down_point_.x;
            const float dy = point.y - media_down_point_.y;
            if (now - media_down_tick_ <= GetDoubleClickTime() &&
                std::abs(dx) < 4.0f && std::abs(dy) < 4.0f) {
                media_double_click_ = true;
                media_click_pending_ = false;
                KillTimer(window_, kMediaClickTimer);
                media_down_tick_ = 0;
                ToggleFullscreen();
                return 0;
            }
            media_double_click_ = false;
            media_down_tick_ = now;
            media_down_point_ = point;
            return 0;
        }

        if (tab != nullptr && core::is_image_kind(tab->kind) && image_bitmap_) {
            dragging_media_ = true;
            drag_last_ = point;
            SetCapture(window_);
            return 0;
        }
        return 0;
    }

    case WM_LBUTTONUP: {
        const D2D1_POINT_2F point = ClientToDip(lparam);
        if (waveform_scrubbing_) {
            waveform_scrubbing_ = false;
            ReleaseCapture();
            ScrubWaveformTo(point, true);
            return 0;
        }
        if (dragging_media_) {
            dragging_media_ = false;
            ReleaseCapture();
            return 0;
        }
        const bool over_transport =
            TransportVisible() &&
            (ui::contains(transport_.bounds(), point) ||
             (transport_.popup_open() && ui::contains(transport_.popup_rect(), point)));
        if (TransportVisible() && (over_transport || transport_.capturing())) {
            const bool was_capturing = transport_.capturing();
            const bool handled = transport_.OnMouseUp(point.x, point.y);
            if (was_capturing) {
                ReleaseCapture();
            }
            if (handled) {
                InvalidateAll();
                UpdateTimelinePreview();
                return 0;
            }
        }
        if (error_open_pressed_) {
            const bool activate = ui::contains(error_open_rect_, point.x, point.y);
            error_open_pressed_ = false;
            if (activate) {
                OpenFileDialog(false);
            }
            InvalidateAll();
            return 0;
        }
        if (title_bar_.OnMouseUp(point.x, point.y)) {
            return 0;
        }
        if (tab_strip_.OnMouseUp(point.x, point.y)) {
            InvalidateAll();
            return 0;
        }
        if (toolbar_.OnMouseUp(point.x, point.y)) {
            InvalidateAll();
            return 0;
        }
        if (tabs_.empty() && empty_open_pressed_) {
            empty_open_pressed_ = false;
            if (ui::contains(empty_open_rect_, point.x, point.y)) {
                OpenFileDialog(false);
            }
            InvalidateAll();
            return 0;
        }

        Tab* tab = ActiveTab();
        if (tab != nullptr && core::is_time_based(tab->kind) && !grid_visible_ &&
            ui::contains(MediaRect(), point)) {
            if (media_double_click_) {
                media_double_click_ = false;
                return 0;
            }
            media_click_pending_ = true;
            media_click_point_ = point;
            media_click_tick_ = GetTickCount();
            SetTimer(window_, kMediaClickTimer, kMediaClickDelayMs, nullptr);
            return 0;
        }
        return 0;
    }

    case WM_LBUTTONDBLCLK: {
        const D2D1_POINT_2F point = ClientToDip(lparam);
        if (grid_visible_ && !tabs_.empty()) {
            const int index = GridIndexAt(point);
            if (index >= 0) {
                Tab* tab = ActiveTab();
                if (tab != nullptr && static_cast<std::size_t>(index) < tab->folder_files.size()) {
                    GoToFile(tab->folder_files[static_cast<std::size_t>(index)]);
                }
            }
            return 0;
        }
        Tab* tab = ActiveTab();
        if (tab != nullptr && core::is_time_based(tab->kind) &&
            ui::contains(MediaRect(), point)) {
            media_double_click_ = true;
            media_click_pending_ = false;
            KillTimer(window_, kMediaClickTimer);
            ToggleFullscreen();
            return 0;
        }
        if (tab != nullptr && core::is_image_kind(tab->kind) && image_bitmap_ &&
            ui::contains(MediaRect(), point)) {
            SetFit(!tab->fit);
            return 0;
        }
        return 0;
    }

    case WM_MOUSEWHEEL: {
        if (menu_.open()) {
            menu_.Close();
            InvalidateAll();
            return 0;
        }
        POINT screen{ GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        ScreenToClient(window_, &screen);
        const float scale = DipScale();
        const D2D1_POINT_2F point = D2D1::Point2F(static_cast<float>(screen.x) / scale,
                                                   static_cast<float>(screen.y) / scale);
        const int delta = GET_WHEEL_DELTA_WPARAM(wparam);
        const int steps = delta / WHEEL_DELTA;

        if (tab_strip_.contains_point(point.x, point.y)) {
            if (tab_strip_.ScrollBy(static_cast<float>(-steps) * 64.0f)) {
                InvalidateAll();
            }
            return 0;
        }
        if (info_visible_ && !fullscreen_ && point.x >= MediaRect().right) {
            info_scroll_ -= steps * 48;
            InvalidateAll();
            return 0;
        }
        if (grid_visible_ && !tabs_.empty()) {
            grid_scroll_ -= static_cast<int>(steps * kGridScrollStep);
            grid_scroll_ = std::max(0, grid_scroll_);
            InvalidateAll();
            return 0;
        }
        Tab* tab = ActiveTab();
        if (tab != nullptr && core::is_image_kind(tab->kind) && image_bitmap_ &&
            ui::contains(MediaRect(), point)) {
            const float factor = std::pow(1.12f, static_cast<float>(steps));
            ZoomImage(factor, point);
            return 0;
        }
        return 0;
    }

    case WM_TIMER:
        if (wparam == kSlideshowTimer) {
            if (slideshow_active_) {
                NextSlideshowFrame();
            }
        } else if (wparam == kStatusTimer) {
            KillTimer(window_, kStatusTimer);
            status_message_.clear();
            InvalidateRect(window_, nullptr, FALSE);
        } else if (wparam == kScreenshotTimer) {
            KillTimer(window_, kScreenshotTimer);
            FinishScreenshot();
        } else if (wparam == kTooltipTimer) {
            KillTimer(window_, kTooltipTimer);
            if (!tooltip_text_.empty()) {
                tooltip_visible_ = true;
                InvalidateAll();
            }
        } else if (wparam == kPlayerTimer) {
            PumpPlayer();
        } else if (wparam == kMediaClickTimer) {
            KillTimer(window_, kMediaClickTimer);
            if (media_click_pending_) {
                media_click_pending_ = false;
                TogglePlayback();
            }
        }
        return 0;

    case kImageLoadedMessage:
        OnImageLoaded(reinterpret_cast<media::ImageData*>(lparam));
        return 0;

    case kMetadataLoadedMessage:
        OnMetadataLoaded(reinterpret_cast<media::Metadata*>(lparam));
        return 0;

    case kFolderScannedMessage:
        OnFolderScanned(reinterpret_cast<core::FolderScanResult*>(lparam));
        return 0;

    case kProbeLoadedMessage:
        OnProbeLoaded(reinterpret_cast<media::MediaProbe*>(lparam));
        return 0;

    case kThumbnailReadyMessage:
        OnThumbnailReady(reinterpret_cast<media::ThumbnailResult*>(lparam));
        return 0;

    case kWaveformLoadedMessage:
        OnWaveformLoaded(reinterpret_cast<media::WaveformData*>(lparam));
        return 0;

    case kWelcomeMessage:
        ShowWelcomeGuide();
        return 0;

    case kDefaultsAppliedMessage: {
        auto* report = reinterpret_cast<platform::DefaultsReport*>(lparam);
        OnDefaultsApplied(report, wparam != 0);
        return 0;
    }

    case WM_GETOBJECT:
        if (static_cast<LONG>(lparam) == UiaRootObjectId) {
            const LRESULT result = uia_.HandleGetObject(wparam, lparam);
            if (result != 0) {
                return result;
            }
        }
        break;

    case WM_CLOSE:
        RememberPlayback();
        player_.Shutdown();
        SaveSession();
        DestroyWindow(window_);
        window_ = nullptr;
        return 0;

    case WM_DESTROY:
        uia_.Detach();
        player_.Shutdown();
        image_loader_.Stop();
        metadata_loader_.Stop();
        folder_scanner_.Stop();
        probe_loader_.Stop();
        thumbnail_loader_.Stop();
        waveform_loader_.Stop();
        KillTimer(window_, kPlayerTimer);
        player_tick_ms_ = 0;
        KillTimer(window_, kMediaClickTimer);
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }
    return DefWindowProcW(window_, message, wparam, lparam);
}

void MainWindow::Layout() {
    if (!initialized_) {
        return;
    }
    menu_.Close();
    const float width = renderer_.width();
    title_bar_.Layout(D2D1::RectF(0.0f, 0.0f, width, ui::kTitleBarHeight));
    const float tabs_right = std::max(ui::kTitleBarTabsLeft + 40.0f,
                                      width - ui::kTitleBarControlsWidth - 8.0f);
    tab_strip_.Layout(D2D1::RectF(ui::kTitleBarTabsLeft, 0.0f, tabs_right,
                                  ui::kTitleBarHeight));
    toolbar_.Layout(D2D1::RectF(0.0f, ui::kTitleBarHeight, width,
                                ui::kTitleBarHeight + ui::kToolbarHeight));
    toolbar_.SetLocation(ActiveFolder());
    transport_.Layout(TransportRect());
    HideTimelinePreview();
    UpdateVideoSurface();
}

void MainWindow::Paint() {
    if (!renderer_.Begin(theme_.window)) {
        return;
    }
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        renderer_.End();
        return;
    }

    if (!fullscreen_) {
        title_bar_.Paint(renderer_, theme_, IsZoomed(window_) != FALSE, active_);
        tab_strip_.Paint(renderer_, theme_, active_);
        toolbar_.Paint(renderer_, theme_,
                       ui::ToolbarState{
                           .has_media = !tabs_.empty(),
                           .has_previous = false,
                           .has_next = false,
                           .grid = grid_visible_,
                           .info = info_visible_,
                           .slideshow = slideshow_active_,
                           .fit = ActiveTab() != nullptr ? ActiveTab()->fit : true,
                           .time_based = IsTimeBased(),
                       },
                       ActiveFolder());
    }

    const D2D1_RECT_F media = MediaRect();
    if (tabs_.empty()) {
        PaintEmptyState(ContentRect());
    } else if (grid_visible_) {
        PaintGrid(media);
    } else {
        const Tab* tab = ActiveTab();
        if (tab != nullptr) {
            if (core::is_image_kind(tab->kind)) {
                PaintImage(media);
            } else if (core::is_time_based(tab->kind)) {
                if (!tab->error.empty()) {
                    PaintErrorState(media, tab->error);
                } else if (tab->kind == core::MediaKind::Audio) {
                    PaintAudioView(media);
                } else if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.window)) {
                    target->FillRectangle(media, brush);
                }
            } else {
                PaintEmptyState(ContentRect());
            }
        }
    }

    if (!fullscreen_ && info_visible_ && !tabs_.empty()) {
        PaintInfoPanel(D2D1::RectF(media.right, media.top, renderer_.width(),
                                   ContentRect().bottom));
    }
    if (TransportVisible()) {
        PaintTransport();
    }
    if (!fullscreen_) {
        PaintStatusBar(D2D1::RectF(0.0f, renderer_.height() - ui::kStatusBarHeight,
                                   renderer_.width(), renderer_.height()));
    }

    if (tooltip_visible_ && !tooltip_text_.empty() && !transport_.popup_open()) {
        const float width = std::clamp(renderer_.measure_text(tooltip_text_, 11.5f,
                                                              DWRITE_FONT_WEIGHT_MEDIUM) +
                                           20.0f,
                                       60.0f, 520.0f);
        const float height = 30.0f;
        float left = tooltip_point_.x + 14.0f;
        float top = tooltip_point_.y + 18.0f;
        left = std::clamp(left, 8.0f, renderer_.width() - width - 8.0f);
        top = std::clamp(top, 8.0f, renderer_.height() - height - 8.0f);
        const D2D1_RECT_F rect = D2D1::RectF(left, top, left + width, top + height);
        ui::paint_floating_surface(renderer_, rect, 3, theme_, 8.0f);
        renderer_.draw_text(tooltip_text_, inset(rect, 10.0f, 0.0f), 11.5f,
                            DWRITE_FONT_WEIGHT_MEDIUM, theme_.text);
    }

    renderer_.End();
    UpdateTransportPopupWindow();
}

void MainWindow::PaintEmptyState(D2D1_RECT_F area) {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    const float center_x = (area.left + area.right) * 0.5f;
    const float center_y = (area.top + area.bottom) * 0.5f;
    const D2D1_RECT_F icon_rect = D2D1::RectF(center_x - 18.0f, center_y - 72.0f,
                                               center_x + 18.0f, center_y - 36.0f);
    draw_icon(renderer_, Icon::Pictures, icon_rect, theme_.text_secondary, 1.25f);
    renderer_.draw_text(core::tr(L"Open a file to begin"),
                        D2D1::RectF(area.left, center_y - 18.0f, area.right,
                                    center_y + 6.0f),
                        14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text,
                        DWRITE_TEXT_ALIGNMENT_CENTER);
    renderer_.draw_text(core::tr(L"Drop an image, video, GIF or audio file here, or press Ctrl+O."),
                        D2D1::RectF(center_x - 220.0f, center_y + 12.0f, center_x + 220.0f,
                                    center_y + 58.0f),
                        11.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted,
                        DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true);

    const float button_width = 112.0f;
    const float button_height = 32.0f;
    empty_open_rect_ = D2D1::RectF(center_x - button_width * 0.5f, center_y + 76.0f,
                                   center_x + button_width * 0.5f,
                                   center_y + 76.0f + button_height);
    D2D1_COLOR_F fill = empty_open_pressed_ ? theme_.accent_hover
                                            : (empty_open_hovered_ ? theme_.accent_hover
                                                                   : theme_.accent);
    if (ID2D1SolidColorBrush* brush = renderer_.brush(fill)) {
        target->FillRoundedRectangle(
            D2D1::RoundedRect(empty_open_rect_, 7.0f, 7.0f), brush);
    }
    renderer_.draw_text(core::tr(L"Open file"), empty_open_rect_, 11.5f,
                        DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.on_accent,
                        DWRITE_TEXT_ALIGNMENT_CENTER);
}

void MainWindow::PaintCheckerboard(D2D1_RECT_F area) {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    if (!checker_brush_ || checker_generation_ != renderer_.target_generation() ||
        checker_light_ == theme_.dark) {
        checker_brush_.Reset();
        constexpr std::uint32_t kSize = 20;
        std::vector<std::uint8_t> pixels(kSize * kSize * 4);
        const D2D1_COLOR_F first = theme_.content;
        const D2D1_COLOR_F second = theme_.hover;
        for (std::uint32_t y = 0; y < kSize; ++y) {
            for (std::uint32_t x = 0; x < kSize; ++x) {
                const bool light = ((x / 10) + (y / 10)) % 2 == 0;
                const D2D1_COLOR_F color = light ? first : second;
                const std::size_t offset =
                    static_cast<std::size_t>(y * kSize + x) * 4;
                pixels[offset + 0] = static_cast<std::uint8_t>(color.b * 255.0f + 0.5f);
                pixels[offset + 1] = static_cast<std::uint8_t>(color.g * 255.0f + 0.5f);
                pixels[offset + 2] = static_cast<std::uint8_t>(color.r * 255.0f + 0.5f);
                pixels[offset + 3] = 255;
            }
        }
        ComPtr<ID2D1Bitmap> bitmap =
            renderer_.create_bitmap_from_pixels(pixels.data(), kSize, kSize, kSize * 4);
        if (bitmap) {
            const D2D1_BITMAP_BRUSH_PROPERTIES properties = D2D1::BitmapBrushProperties(
                D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP,
                D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            target->CreateBitmapBrush(bitmap.Get(), properties, checker_brush_.GetAddressOf());
        }
        checker_generation_ = renderer_.target_generation();
        checker_light_ = !theme_.dark;
    }
    if (checker_brush_) {
        checker_brush_->SetTransform(D2D1::Matrix3x2F::Translation(area.left, area.top));
        target->FillRectangle(area, checker_brush_.Get());
        checker_brush_->SetTransform(D2D1::Matrix3x2F::Identity());
    } else if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.content)) {
        target->FillRectangle(area, brush);
    }
}

void MainWindow::PaintImage(D2D1_RECT_F area) {
    ID2D1HwndRenderTarget* target = renderer_.target();
    Tab* tab = ActiveTab();
    if (target == nullptr || tab == nullptr) {
        return;
    }

    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.window)) {
        target->FillRectangle(area, brush);
    }

    if (image_loading_ && !image_bitmap_) {
        const float center_x = (area.left + area.right) * 0.5f;
        const float center_y = (area.top + area.bottom) * 0.5f;
        renderer_.draw_text(core::tr(L"Loading…"),
                            D2D1::RectF(area.left, center_y - 18.0f, area.right, center_y + 8.0f),
                            14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text,
                            DWRITE_TEXT_ALIGNMENT_CENTER);
        renderer_.draw_text(tab->title,
                            D2D1::RectF(center_x - 240.0f, center_y + 12.0f, center_x + 240.0f,
                                        center_y + 36.0f),
                            11.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted,
                            DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }

    if (!tab->error.empty()) {
        PaintErrorState(area, tab->error);
        return;
    }

    if (!image_bitmap_) {
        return;
    }
    if (image_generation_ != renderer_.target_generation()) {
        // The device bitmap died with the old render target; the pixels were
        // released after upload, so read them again from the file.
        image_bitmap_.Reset();
        LoadImageForActiveTab();
        return;
    }

    const float image_width = static_cast<float>(image_data_.width);
    const float image_height = static_cast<float>(image_data_.height);
    if (image_width <= 0.0f || image_height <= 0.0f) {
        return;
    }

    const bool rotated = (tab->rotation % 180) != 0;
    const float effective_width = rotated ? image_height : image_width;
    const float effective_height = rotated ? image_width : image_height;
    const float scale = ImageScale(*tab, area);

    D2D1_RECT_F padded = inset(area, kMediaMargin);
    if (rect_width(padded) <= 0.0f || rect_height(padded) <= 0.0f) {
        padded = area;
    }
    const float center_x = (padded.left + padded.right) * 0.5f + tab->pan.x;
    const float center_y = (padded.top + padded.bottom) * 0.5f + tab->pan.y;
    const float draw_width = effective_width * scale;
    const float draw_height = effective_height * scale;
    const D2D1_RECT_F bounds = D2D1::RectF(center_x - draw_width * 0.5f,
                                            center_y - draw_height * 0.5f,
                                            center_x + draw_width * 0.5f,
                                            center_y + draw_height * 0.5f);
    if (image_data_.has_alpha) {
        renderer_.push_clip(padded);
        PaintCheckerboard(bounds);
        renderer_.pop_clip();
    }

    const D2D1_MATRIX_3X2_F transform =
        D2D1::Matrix3x2F::Translation(-image_width * 0.5f, -image_height * 0.5f) *
        D2D1::Matrix3x2F::Rotation(static_cast<float>(tab->rotation)) *
        D2D1::Matrix3x2F::Scale(scale, scale) *
        D2D1::Matrix3x2F::Translation(center_x, center_y);
    target->SetTransform(transform);
    const float pixels_per_dip = scale * DipScale();
    const D2D1_BITMAP_INTERPOLATION_MODE mode =
        pixels_per_dip >= 0.98f && pixels_per_dip <= 1.02f
            ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR
            : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR;
    target->DrawBitmap(image_bitmap_.Get(),
                       D2D1::RectF(0.0f, 0.0f, image_width, image_height), 1.0f, mode);
    target->SetTransform(D2D1::Matrix3x2F::Identity());
}

void MainWindow::PaintErrorState(D2D1_RECT_F area, const std::wstring& message) {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.window)) {
        target->FillRectangle(area, brush);
    }
    const float center_x = (area.left + area.right) * 0.5f;
    const float center_y = (area.top + area.bottom) * 0.5f;
    const D2D1_RECT_F icon_rect =
        D2D1::RectF(center_x - 18.0f, center_y - 72.0f, center_x + 18.0f, center_y - 36.0f);
    draw_icon(renderer_, Icon::Alert, icon_rect, theme_.text_muted, 1.25f);
    renderer_.draw_text(core::tr(L"This file can't be opened"),
                        D2D1::RectF(area.left, center_y - 18.0f, area.right, center_y + 6.0f),
                        14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text,
                        DWRITE_TEXT_ALIGNMENT_CENTER);
    renderer_.draw_text(message,
                        D2D1::RectF(center_x - 240.0f, center_y + 12.0f, center_x + 240.0f,
                                    center_y + 54.0f),
                        11.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted,
                        DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true);
    error_open_rect_ =
        D2D1::RectF(center_x - 56.0f, center_y + 72.0f, center_x + 56.0f, center_y + 104.0f);
    const D2D1_COLOR_F fill = error_open_pressed_ ? theme_.active
                              : error_open_hovered_ ? theme_.hover
                                                    : theme_.accent_soft;
    if (ID2D1SolidColorBrush* brush = renderer_.brush(fill)) {
        target->FillRoundedRectangle(D2D1::RoundedRect(error_open_rect_, 7.0f, 7.0f), brush);
    }
    renderer_.draw_text(core::tr(L"Open file"), error_open_rect_, 11.5f,
                        DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.accent,
                        DWRITE_TEXT_ALIGNMENT_CENTER);
}

void MainWindow::PaintAudioView(D2D1_RECT_F area) {
    ID2D1HwndRenderTarget* target = renderer_.target();
    Tab* tab = ActiveTab();
    if (target == nullptr || tab == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.window)) {
        target->FillRectangle(area, brush);
    }
    const media::PlayerSnapshot& state = player_.state();
    const float center_x = (area.left + area.right) * 0.5f;
    if (rect_width(area) < 280.0f || rect_height(area) < 220.0f) {
        renderer_.draw_text(tab->title,
                            D2D1::RectF(area.left, area.top, area.right, area.bottom - 12.0f),
                            14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text,
                            DWRITE_TEXT_ALIGNMENT_CENTER);
        renderer_.draw_text(core::friendly_type_name(tab->path),
                            D2D1::RectF(area.left, area.bottom - 12.0f, area.right, area.bottom),
                            11.0f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted,
                            DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }

    const float panel_width = std::min(rect_width(area) - 96.0f, 720.0f);
    const float panel_height = 168.0f;
    const float block_height = panel_height + 78.0f;
    const float top = area.top +
                      std::max(24.0f, (rect_height(area) - block_height) * 0.5f - 12.0f);

    renderer_.draw_text(tab->title,
                        D2D1::RectF(center_x - panel_width * 0.5f, top,
                                    center_x + panel_width * 0.5f, top + 26.0f),
                        15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text,
                        DWRITE_TEXT_ALIGNMENT_CENTER);
    std::wstring detail = core::friendly_type_name(tab->path);
    if (state.duration > 0.0) {
        detail += L" · ";
        detail += core::format_duration(state.duration);
    } else if (state.error.empty()) {
        detail = core::tr(L"Loading media…");
    }
    renderer_.draw_text(detail,
                        D2D1::RectF(center_x - 240.0f, top + 28.0f, center_x + 240.0f,
                                    top + 48.0f),
                        11.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted,
                        DWRITE_TEXT_ALIGNMENT_CENTER);

    const D2D1_RECT_F panel = D2D1::RectF(center_x - panel_width * 0.5f, top + 64.0f,
                                          center_x + panel_width * 0.5f,
                                          top + 64.0f + panel_height);
    ui::paint_floating_surface(renderer_, panel, 5, theme_, 12.0f);

    const D2D1_RECT_F inner = inset(panel, 26.0f, 18.0f);
    const bool have_waveform = waveform_.valid && !waveform_.peaks.empty() &&
                               paths_equal(waveform_path_, tab->path);
    const double duration = state.duration > 0.0
                                ? state.duration
                                : (have_waveform ? waveform_.duration : 0.0);
    const double position = state.loaded ? state.position : 0.0;
    renderer_.draw_text(core::format_timecode(position),
                        D2D1::RectF(inner.left, inner.top, inner.left + 120.0f,
                                    inner.top + 18.0f),
                        10.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted);
    if (duration > 0.0) {
        renderer_.draw_text(core::format_timecode(duration),
                            D2D1::RectF(inner.right - 120.0f, inner.top, inner.right,
                                        inner.top + 18.0f),
                            10.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted,
                            DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    const D2D1_RECT_F plot = AudioPlotRect(area);
    if (!have_waveform) {
        renderer_.draw_text(core::tr(waveform_loading_ ? L"Analyzing audio…" : L"No audio"),
                            plot, 11.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted,
                            DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }

    const float progress =
        duration > 0.0 ? static_cast<float>(std::clamp(position / duration, 0.0, 1.0)) : 0.0f;
    const float playhead_x = plot.left + rect_width(plot) * progress;
    const float middle_y = (plot.top + plot.bottom) * 0.5f;
    const int bar_count = std::clamp(static_cast<int>(rect_width(plot) / 4.0f), 16, 200);
    const float step = rect_width(plot) / static_cast<float>(bar_count);
    const float bar_width = std::max(1.5f, step * 0.45f);
    const float maximum_amplitude = rect_height(plot) * 0.46f;
    for (int index = 0; index < bar_count; ++index) {
        const float bar_center = plot.left + step * (static_cast<float>(index) + 0.5f);
        const std::size_t peak_index = std::min(
            waveform_.peaks.size() - 1,
            static_cast<std::size_t>(static_cast<float>(index + 1) / static_cast<float>(bar_count) *
                                     static_cast<float>(waveform_.peaks.size())));
        const float peak = waveform_.peaks[peak_index];
        const float amplitude =
            std::max(1.5f, std::pow(peak, 0.7f) * maximum_amplitude);
        const D2D1_COLOR_F color =
            state.loaded && bar_center <= playhead_x ? theme_.accent : theme_.border_strong;
        if (ID2D1SolidColorBrush* brush = renderer_.brush(color)) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(bar_center - bar_width * 0.5f,
                                              middle_y - amplitude,
                                              bar_center + bar_width * 0.5f,
                                              middle_y + amplitude),
                                  bar_width * 0.5f, bar_width * 0.5f),
                brush);
        }
    }

    if (state.loaded && duration > 0.0) {
        if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.accent)) {
            target->FillRectangle(D2D1::RectF(playhead_x - 0.75f, plot.top - 6.0f,
                                              playhead_x + 0.75f, plot.bottom + 4.0f),
                                  brush);
            target->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F(playhead_x, plot.top - 6.0f), 3.5f, 3.5f),
                brush);
        }
    }
}

void MainWindow::PaintTransport() {
    transport_.Paint(renderer_, theme_, MakeTransportState());
}

void MainWindow::UpdateTransportPopupWindow() {
    if (transport_popup_window_ == nullptr) {
        return;
    }
    const bool show = TransportVisible() && transport_.popup_open();
    if (!show) {
        if (transport_popup_visible_) {
            ShowWindow(transport_popup_window_, SW_HIDE);
            transport_popup_visible_ = false;
        }
        return;
    }
    const D2D1_RECT_F popup = transport_.popup_rect();
    if (rect_width(popup) <= 0.0f || rect_height(popup) <= 0.0f) {
        return;
    }
    const float scale = DipScale();
    const int pixel_width =
        std::max(1, static_cast<int>(std::lround(rect_width(popup) * scale)));
    const int pixel_height =
        std::max(1, static_cast<int>(std::lround(rect_height(popup) * scale)));
    const float dpi = scale * 96.0f;
    if (pixel_width != transport_popup_width_ || pixel_height != transport_popup_height_ ||
        std::abs(transport_popup_renderer_.dpi() - dpi) > 0.5f) {
        transport_popup_width_ = pixel_width;
        transport_popup_height_ = pixel_height;
        transport_popup_renderer_.Resize(static_cast<UINT>(pixel_width),
                                         static_cast<UINT>(pixel_height), dpi);
        const int radius = std::max(4, static_cast<int>(std::lround(9.0f * scale)));
        HRGN region = CreateRoundRectRgn(0, 0, pixel_width + 1, pixel_height + 1, radius, radius);
        SetWindowRgn(transport_popup_window_, region, TRUE);
    }

    POINT origin{ 0, 0 };
    ClientToScreen(window_, &origin);
    const int x = origin.x + static_cast<int>(std::lround(popup.left * scale));
    const int y = origin.y + static_cast<int>(std::lround(popup.top * scale));
    SetWindowPos(transport_popup_window_, HWND_TOPMOST, x, y, pixel_width, pixel_height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    transport_popup_visible_ = true;
    InvalidateRect(transport_popup_window_, nullptr, FALSE);
}

void MainWindow::PaintTransportPopupWindow(HWND window) {
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(window, &paint);
    if (dc == nullptr) {
        return;
    }
    RECT client{};
    GetClientRect(window, &client);
    if (client.right > 0 && client.bottom > 0 &&
        transport_popup_renderer_.Begin(theme_.raised)) {
        transport_.PaintPopup(transport_popup_renderer_, theme_, MakeTransportState());
        transport_popup_renderer_.End();
    }
    EndPaint(window, &paint);
}

void MainWindow::UpdateTimelinePreview() {
    Tab* tab = ActiveTab();
    const media::PlayerSnapshot& state = player_.state();
    const bool want = preview_window_ != nullptr && TransportVisible() &&
                      transport_.timeline_hover_active() && !transport_.popup_open() &&
                      tab != nullptr && core::is_time_based(tab->kind) &&
                      tab->kind != core::MediaKind::Audio && tab->error.empty() &&
                      state.loaded && state.has_video && state.duration > 0.0;
    if (!want) {
        HideTimelinePreview();
        return;
    }
    const double seconds = transport_.timeline_hover_seconds();
    const double bucket = std::floor(seconds * 2.0) / 2.0;
    const std::wstring key = ThumbnailKey(tab->path, bucket, 320, 180);
    const auto pixels = thumbnail_pixels_.find(key);
    if (pixels == thumbnail_pixels_.end()) {
        RequestThumbnail(tab->path, tab->kind, bucket, 320, 180);
        HideTimelinePreview();
        return;
    }
    ShowTimelinePreview(pixels->second, seconds, key);
}

void MainWindow::ShowTimelinePreview(const media::ThumbnailImage& image, double seconds,
                                     const std::wstring& key) {
    if (preview_window_ == nullptr || !image.valid()) {
        return;
    }
    constexpr int kMaxWidth = 240;
    constexpr int kMaxHeight = 135;
    const float image_scale = std::min(
        { static_cast<float>(kMaxWidth) / static_cast<float>(image.width),
          static_cast<float>(kMaxHeight) / static_cast<float>(image.height), 1.0f });
    const int display_width =
        std::max(1, static_cast<int>(std::lround(image.width * image_scale)));
    const int display_height =
        std::max(1, static_cast<int>(std::lround(image.height * image_scale)));
    constexpr int kBorder = 1;
    constexpr int kFooter = 22;
    const int panel_width = display_width + kBorder * 2;
    const int panel_height = display_height + kFooter + kBorder * 2;

    float left = transport_.timeline_hover_x() - panel_width * 0.5f;
    left = std::clamp(left, 8.0f, std::max(8.0f, renderer_.width() - panel_width - 8.0f));
    float top = transport_.bounds().top - panel_height - 10.0f;
    top = std::max(8.0f, top);

    POINT origin{ 0, 0 };
    ClientToScreen(window_, &origin);
    const float scale = DipScale();
    const int pixel_width = std::max(1, static_cast<int>(std::lround(panel_width * scale)));
    const int pixel_height = std::max(1, static_cast<int>(std::lround(panel_height * scale)));
    const int x = origin.x + static_cast<int>(std::lround(left * scale));
    const int y = origin.y + static_cast<int>(std::lround(top * scale));

    if (key != preview_key_) {
        preview_key_ = key;
        preview_pixels_ = image.pixels;
        preview_pixel_width_ = image.width;
        preview_pixel_height_ = image.height;
        preview_display_width_ = display_width;
        preview_display_height_ = display_height;
        preview_timecode_ = core::format_timecode(seconds);
        const int radius = std::max(4, static_cast<int>(std::lround(10.0f * scale)));
        HRGN region = CreateRoundRectRgn(0, 0, pixel_width + 1, pixel_height + 1, radius, radius);
        SetWindowRgn(preview_window_, region, TRUE);
        InvalidateRect(preview_window_, nullptr, FALSE);
    }
    SetWindowPos(preview_window_, HWND_TOPMOST, x, y, pixel_width, pixel_height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    preview_visible_ = true;
}

void MainWindow::HideTimelinePreview() {
    if (preview_window_ != nullptr && preview_visible_) {
        ShowWindow(preview_window_, SW_HIDE);
    }
    preview_visible_ = false;
}

void MainWindow::PaintPreviewWindow(HWND window) {
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(window, &paint);
    if (dc == nullptr) {
        return;
    }
    RECT client{};
    GetClientRect(window, &client);
    const int width = client.right;
    const int height = client.bottom;
    if (width <= 0 || height <= 0) {
        EndPaint(window, &paint);
        return;
    }

    HDC memory = CreateCompatibleDC(dc);
    HBITMAP back = CreateCompatibleBitmap(dc, width, height);
    HGDIOBJ old_bitmap = SelectObject(memory, back);

    HBRUSH background = CreateSolidBrush(gdi_color(theme_.raised));
    FillRect(memory, &client, background);
    DeleteObject(background);

    if (preview_display_width_ > 0 && preview_display_height_ > 0 &&
        preview_pixel_width_ > 0 && preview_pixel_height_ > 0 &&
        preview_pixels_.size() >= static_cast<std::size_t>(preview_pixel_width_) *
                                     preview_pixel_height_ * 4) {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = static_cast<LONG>(preview_pixel_width_);
        info.bmiHeader.biHeight = -static_cast<LONG>(preview_pixel_height_);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        SetStretchBltMode(memory, HALFTONE);
        StretchDIBits(memory, 1, 1, preview_display_width_, preview_display_height_, 0, 0,
                      static_cast<int>(preview_pixel_width_),
                      static_cast<int>(preview_pixel_height_), preview_pixels_.data(), &info,
                      DIB_RGB_COLORS, SRCCOPY);
    }

    RECT footer{ 1, preview_display_height_ + 1, width - 1, height - 1 };
    HBRUSH footer_brush = CreateSolidBrush(gdi_color(theme_.chrome));
    FillRect(memory, &footer, footer_brush);
    DeleteObject(footer_brush);

    SetBkMode(memory, TRANSPARENT);
    SetTextColor(memory, gdi_color(theme_.text_secondary));
    const int dpi = static_cast<int>(GetDpiForWindow(window));
    HFONT font = CreateFontW(-MulDiv(11, dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Manrope");
    HGDIOBJ old_font = SelectObject(memory, font);
    RECT text_rect = footer;
    DrawTextW(memory, preview_timecode_.c_str(), -1, &text_rect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(memory, old_font);
    DeleteObject(font);

    HBRUSH border_brush = CreateSolidBrush(gdi_color(theme_.border_strong));
    FrameRect(memory, &client, border_brush);
    DeleteObject(border_brush);

    BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);

    SelectObject(memory, old_bitmap);
    DeleteObject(back);
    DeleteDC(memory);
    EndPaint(window, &paint);
}

LRESULT CALLBACK MainWindow::PreviewProc(HWND window, UINT message, WPARAM wparam,
                                         LPARAM lparam) {
    MainWindow* self = reinterpret_cast<MainWindow*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_NCCREATE: {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    case WM_PAINT:
        if (self != nullptr) {
            self->PaintPreviewWindow(window);
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    default:
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT CALLBACK MainWindow::PopupProc(HWND window, UINT message, WPARAM wparam,
                                       LPARAM lparam) {
    MainWindow* self = reinterpret_cast<MainWindow*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_NCCREATE: {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    case WM_PAINT:
        if (self != nullptr) {
            self->PaintTransportPopupWindow(window);
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
        if (self != nullptr && self->window_ != nullptr) {
            POINT point{ GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
            ClientToScreen(window, &point);
            ScreenToClient(self->window_, &point);
            if (message == WM_MOUSEMOVE) {
                TRACKMOUSEEVENT track{ sizeof(track), TME_LEAVE, window, 0 };
                TrackMouseEvent(&track);
            }
            SendMessageW(self->window_, message, wparam, MAKELPARAM(point.x, point.y));
            return 0;
        }
        break;
    case WM_MOUSELEAVE:
        if (self != nullptr && self->window_ != nullptr) {
            SendMessageW(self->window_, WM_MOUSELEAVE, 0, 0);
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    default:
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

void MainWindow::PaintGrid(D2D1_RECT_F area) {
    ID2D1HwndRenderTarget* target = renderer_.target();
    Tab* tab = ActiveTab();
    if (target == nullptr || tab == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.content)) {
        target->FillRectangle(area, brush);
    }

    if (!tab->folder_loaded) {
        renderer_.draw_text(core::tr(L"Reading folder…"),
                            D2D1::RectF(area.left, area.top, area.right, area.bottom),
                            11.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted,
                            DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }
    if (tab->folder_files.empty()) {
        renderer_.draw_text(core::tr(L"No supported files in this folder"),
                            D2D1::RectF(area.left, area.top, area.right, area.bottom),
                            14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text,
                            DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }

    const int columns = GridColumns();
    const int total_rows =
        (static_cast<int>(tab->folder_files.size()) + columns - 1) / std::max(1, columns);
    const float tile_total_height = ui::kGridTileHeight + ui::kGridGutter;
    const float content_height =
        static_cast<float>(total_rows) * tile_total_height + ui::kGridSidePadding;
    const int max_scroll = std::max(0, static_cast<int>(std::ceil(
                                           content_height - rect_height(area))));
    grid_scroll_ = std::clamp(grid_scroll_, 0, max_scroll);

    renderer_.push_clip(area);
    for (int index = 0; index < static_cast<int>(tab->folder_files.size()); ++index) {
        const D2D1_RECT_F tile = GridTileRect(index);
        if (tile.bottom < area.top || tile.top > area.bottom) {
            continue;
        }
        const bool selected = index == selected_grid_index_;
        const bool hovered = index == grid_hover_index_;
        const D2D1_COLOR_F fill = selected ? theme_.selection
                                           : (hovered ? theme_.hover : theme_.content);
        if (ID2D1SolidColorBrush* brush = renderer_.brush(fill)) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(tile, ui::kGridTileRadius, ui::kGridTileRadius), brush);
        }
        if (selected) {
            if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.accent)) {
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(inset(tile, 1.0f), ui::kGridTileRadius,
                                      ui::kGridTileRadius),
                    brush, 1.5f);
            }
        }

        const D2D1_RECT_F image_well = D2D1::RectF(
            tile.left + 8.0f, tile.top + 8.0f, tile.right - 8.0f,
            tile.top + 8.0f + ui::kGridImageHeight);
        if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.raised)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(image_well, 6.0f, 6.0f), brush);
        }
        const core::MediaKind kind = core::media_kind_for_path(tab->folder_files[index]);
        bool painted_thumbnail = false;
        if (kind != core::MediaKind::Audio && kind != core::MediaKind::None) {
            const std::wstring key = ThumbnailKey(tab->folder_files[index], 0.0, 320, 224);
            if (ID2D1Bitmap* thumbnail = LookupThumbnail(key); thumbnail != nullptr) {
                const D2D1_SIZE_F size = thumbnail->GetSize();
                if (size.width > 0.0f && size.height > 0.0f) {
                    const D2D1_RECT_F well = inset(image_well, 2.0f);
                    const float scale = std::min(rect_width(well) / size.width,
                                                 rect_height(well) / size.height);
                    const float width = size.width * scale;
                    const float height = size.height * scale;
                    const float center_x = (well.left + well.right) * 0.5f;
                    const float center_y = (well.top + well.bottom) * 0.5f;
                    const D2D1_RECT_F destination =
                        D2D1::RectF(center_x - width * 0.5f, center_y - height * 0.5f,
                                    center_x + width * 0.5f, center_y + height * 0.5f);
                    target->DrawBitmap(thumbnail, destination, 1.0f,
                                       D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                    painted_thumbnail = true;
                }
            } else {
                RequestThumbnail(tab->folder_files[index], kind, 0.0, 320, 224);
            }
        }
        if (!painted_thumbnail) {
            Icon icon = Icon::File;
            if (kind == core::MediaKind::Video) {
                icon = Icon::Videos;
            } else if (kind == core::MediaKind::Audio) {
                icon = Icon::Music;
            } else if (kind == core::MediaKind::Animation ||
                       kind == core::MediaKind::Image) {
                icon = Icon::Pictures;
            }
            const float icon_size = 28.0f;
            const D2D1_RECT_F icon_rect = D2D1::RectF(
                (image_well.left + image_well.right - icon_size) * 0.5f,
                (image_well.top + image_well.bottom - icon_size) * 0.5f,
                (image_well.left + image_well.right + icon_size) * 0.5f,
                (image_well.top + image_well.bottom + icon_size) * 0.5f);
            draw_icon(renderer_, icon, icon_rect,
                      selected ? theme_.selection_text_secondary : theme_.text_muted, 1.1f);
        }

        const std::wstring name = core::file_name(tab->folder_files[index]);
        const D2D1_RECT_F name_rect = D2D1::RectF(tile.left + 10.0f, image_well.bottom + 6.0f,
                                                   tile.right - 10.0f, image_well.bottom + 24.0f);
        renderer_.draw_text(name, name_rect, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM,
                            selected ? theme_.selection_text : theme_.text);
        const D2D1_RECT_F meta_rect = D2D1::RectF(tile.left + 10.0f, image_well.bottom + 24.0f,
                                                   tile.right - 10.0f, tile.bottom - 6.0f);
        renderer_.draw_text(core::friendly_type_name(tab->folder_files[index]), meta_rect, 10.5f,
                            DWRITE_FONT_WEIGHT_REGULAR,
                            selected ? theme_.selection_text_secondary : theme_.text_muted);
    }
    renderer_.pop_clip();

    if (max_scroll > 0.0f) {
        const float track_top = area.top + 4.0f;
        const float track_bottom = area.bottom - 4.0f;
        const float track_height = std::max(1.0f, track_bottom - track_top);
        const float thumb_height =
            std::max(24.0f, track_height * (rect_height(area) / content_height));
        const float thumb_top =
            track_top + (track_height - thumb_height) *
                            (static_cast<float>(grid_scroll_) / static_cast<float>(max_scroll));
        const D2D1_RECT_F thumb = D2D1::RectF(area.right - 9.0f, thumb_top, area.right - 5.0f,
                                              thumb_top + thumb_height);
        if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.scrollbar)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(thumb, 2.0f, 2.0f), brush);
        }
    }
}

void MainWindow::PaintInfoPanel(D2D1_RECT_F area) {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr || rect_width(area) < 120.0f) {
        return;
    }
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.chrome)) {
        target->FillRectangle(area, brush);
    }
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.border)) {
        target->DrawLine(D2D1::Point2F(area.left + 0.5f, area.top),
                         D2D1::Point2F(area.left + 0.5f, area.bottom), brush, 1.0f);
    }
    renderer_.push_clip(area);

    const Tab* tab = ActiveTab();
    const std::wstring title =
        metadata_.title.empty() && tab != nullptr ? tab->title : metadata_.title;
    const std::wstring kind =
        metadata_.kind.empty() && tab != nullptr ? core::friendly_type_name(tab->path)
                                                 : metadata_.kind;
    renderer_.draw_text(title,
                        D2D1::RectF(area.left + 16.0f, area.top + 16.0f, area.right - 16.0f,
                                    area.top + 42.0f),
                        15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text);
    renderer_.draw_text(kind,
                        D2D1::RectF(area.left + 16.0f, area.top + 42.0f, area.right - 16.0f,
                                    area.top + 62.0f),
                        10.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted);
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.border)) {
        target->DrawLine(D2D1::Point2F(area.left + 16.0f, area.top + 74.5f),
                         D2D1::Point2F(area.right - 16.0f, area.top + 74.5f), brush, 1.0f);
    }
    renderer_.draw_tracked_text(core::tr(L"Metadata"),
                                D2D1::RectF(area.left + 16.0f, area.top + 84.0f,
                                            area.right - 16.0f, area.top + 102.0f),
                                9.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_muted, 1.4f);

    float y = area.top + 110.0f - static_cast<float>(info_scroll_);
    const float label_width = 92.0f;
    const float content_left = area.left + 16.0f;
    const float value_left = content_left + label_width;
    const float value_width = std::max(40.0f, area.right - 24.0f - value_left);
    float content_bottom = y;

    if (metadata_loading_ && metadata_.items.empty()) {
        renderer_.draw_text(core::tr(L"Loading…"),
                            D2D1::RectF(content_left, y, area.right - 16.0f, y + 24.0f),
                            11.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted);
        content_bottom = y + 24.0f;
    } else if (metadata_.items.empty()) {
        renderer_.draw_text(core::tr(L"No metadata"),
                            D2D1::RectF(content_left, y, area.right - 16.0f, y + 24.0f),
                            11.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted);
        content_bottom = y + 24.0f;
    } else {
        for (const media::MetadataItem& item : metadata_.items) {
            const float label_height = 14.0f;
            const float value_height = renderer_.measure_wrapped_text_height(
                item.value, value_width, 12.5f, DWRITE_FONT_WEIGHT_MEDIUM);
            const float row_height = std::max(34.0f, label_height + value_height + 10.0f);
            if (y + row_height >= area.top && y <= area.bottom) {
                renderer_.draw_text(item.label,
                                    D2D1::RectF(content_left, y, value_left, y + label_height),
                                    10.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted);
                renderer_.draw_text(item.value,
                                    D2D1::RectF(value_left, y, value_left + value_width,
                                                y + value_height),
                                    12.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text,
                                    DWRITE_TEXT_ALIGNMENT_LEADING,
                                    DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
            }
            y += row_height;
            content_bottom = y;
        }
    }

    if (tab != nullptr && core::is_time_based(tab->kind)) {
        y += 10.0f;
        renderer_.draw_tracked_text(core::tr(L"Media"),
                                    D2D1::RectF(content_left, y, area.right - 16.0f,
                                                y + 18.0f),
                                    9.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_muted,
                                    1.4f);
        y += 22.0f;
        const auto paint_probe_row = [&](const std::wstring& label,
                                         const std::wstring& value) {
            const float label_height = 14.0f;
            const float value_height = renderer_.measure_wrapped_text_height(
                value, value_width, 12.5f, DWRITE_FONT_WEIGHT_MEDIUM);
            const float row_height = std::max(34.0f, label_height + value_height + 10.0f);
            if (y + row_height >= area.top && y <= area.bottom) {
                renderer_.draw_text(label,
                                    D2D1::RectF(content_left, y, value_left, y + label_height),
                                    10.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted);
                renderer_.draw_text(value,
                                    D2D1::RectF(value_left, y, value_left + value_width,
                                                y + value_height),
                                    12.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text,
                                    DWRITE_TEXT_ALIGNMENT_LEADING,
                                    DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
            }
            y += row_height;
            content_bottom = y;
        };
        if (!probe_.valid) {
            renderer_.draw_text(core::tr(probe_loading_ ? L"Analyzing media…"
                                                        : L"No media info"),
                                D2D1::RectF(content_left, y, area.right - 16.0f, y + 24.0f),
                                11.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted);
            y += 24.0f;
            content_bottom = y;
        } else {
            if (!probe_.container.empty()) {
                paint_probe_row(core::tr(L"Container"), probe_.container);
            }
            if (!probe_.video_codec.empty()) {
                paint_probe_row(core::tr(L"Video codec"), probe_.video_codec);
            }
            if (probe_.video_width > 0 && probe_.video_height > 0) {
                paint_probe_row(core::tr(L"Dimensions"),
                                std::to_wstring(probe_.video_width) + L" × " +
                                    std::to_wstring(probe_.video_height));
            }
            if (probe_.frame_rate > 0.0) {
                paint_probe_row(core::tr(L"Frame rate"),
                                format_frame_rate(probe_.frame_rate));
            }
            if (probe_.bitrate > 0) {
                paint_probe_row(core::tr(L"Bitrate"),
                                format_bits_per_second(probe_.bitrate));
            }
            if (!probe_.audio_codec.empty()) {
                paint_probe_row(core::tr(L"Audio codec"), probe_.audio_codec);
            }
            if (probe_.audio_channels > 0) {
                paint_probe_row(core::tr(L"Channels"),
                                std::to_wstring(probe_.audio_channels));
            }
            if (probe_.audio_sample_rate > 0) {
                paint_probe_row(core::tr(L"Sample rate"),
                                format_hertz(probe_.audio_sample_rate));
            }
        }
    }

    const float content_height = content_bottom + static_cast<float>(info_scroll_) - area.top;
    const int max_scroll = std::max(0, static_cast<int>(std::ceil(
                                           content_height - rect_height(area) + 8.0f)));
    info_scroll_ = std::clamp(info_scroll_, 0, max_scroll);
    renderer_.pop_clip();

    if (max_scroll > 0) {
        const float track_top = area.top + 8.0f;
        const float track_bottom = area.bottom - 8.0f;
        const float track_height = std::max(1.0f, track_bottom - track_top);
        const float thumb_height =
            std::max(24.0f, track_height * (rect_height(area) / (content_height + 1.0f)));
        const float thumb_top =
            track_top + (track_height - thumb_height) *
                            (static_cast<float>(info_scroll_) / static_cast<float>(max_scroll));
        const D2D1_RECT_F thumb = D2D1::RectF(area.right - 9.0f, thumb_top, area.right - 5.0f,
                                              thumb_top + thumb_height);
        if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.scrollbar)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(thumb, 2.0f, 2.0f), brush);
        }
    }
}

std::wstring MainWindow::StatusBarText() const {
    if (!status_message_.empty() && GetTickCount() - status_started_ < kStatusDurationMs) {
        return status_message_;
    }
    const Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return core::tr(L"Open a file or drag one here.");
    }
    std::wstring text = tab->title;
    text += L" · ";
    text += core::friendly_type_name(tab->path);
    if (core::is_image_kind(tab->kind) && image_data_.width > 0) {
        const std::uint32_t width =
            image_data_.source_width > 0 ? image_data_.source_width : image_data_.width;
        const std::uint32_t height =
            image_data_.source_height > 0 ? image_data_.source_height : image_data_.height;
        text += L" · " + std::to_wstring(width) + L" × " + std::to_wstring(height);
    }
    if (!tab->folder_files.empty() && tab->folder_index < tab->folder_files.size()) {
        text += L" · " + std::to_wstring(tab->folder_index + 1) + L" of " +
                std::to_wstring(tab->folder_files.size());
    }
    return text;
}

std::wstring MainWindow::InfoPanelText() const {
    const Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return core::tr(L"No metadata");
    }
    std::wstring text =
        metadata_.title.empty() ? tab->title : metadata_.title;
    const std::wstring kind =
        metadata_.kind.empty() ? core::friendly_type_name(tab->path) : metadata_.kind;
    if (!kind.empty()) {
        text += L"\n" + kind;
    }
    text += L"\n\n" + core::tr(L"Metadata") + L"\n";
    if (metadata_loading_ && metadata_.items.empty()) {
        text += core::tr(L"Loading.");
    } else if (metadata_.items.empty()) {
        text += core::tr(L"No metadata");
    } else {
        for (const media::MetadataItem& item : metadata_.items) {
            text += item.label + L": " + item.value + L"\n";
        }
    }
    if (core::is_time_based(tab->kind)) {
        text += L"\n" + core::tr(L"Media") + L"\n";
        if (!probe_.valid) {
            text += core::tr(probe_loading_ ? L"Analyzing media." : L"No media info");
        } else {
            const auto row = [&](const std::wstring& label, const std::wstring& value) {
                text += label + L": " + value + L"\n";
            };
            if (!probe_.container.empty()) {
                row(core::tr(L"Container"), probe_.container);
            }
            if (!probe_.video_codec.empty()) {
                row(core::tr(L"Video codec"), probe_.video_codec);
            }
            if (probe_.video_width > 0 && probe_.video_height > 0) {
                row(core::tr(L"Dimensions"),
                    std::to_wstring(probe_.video_width) + L" × " +
                        std::to_wstring(probe_.video_height));
            }
            if (probe_.frame_rate > 0.0) {
                row(core::tr(L"Frame rate"), format_frame_rate(probe_.frame_rate));
            }
            if (probe_.bitrate > 0) {
                row(core::tr(L"Bitrate"), format_bits_per_second(probe_.bitrate));
            }
            if (!probe_.audio_codec.empty()) {
                row(core::tr(L"Audio codec"), probe_.audio_codec);
            }
            if (probe_.audio_channels > 0) {
                row(core::tr(L"Channels"), std::to_wstring(probe_.audio_channels));
            }
            if (probe_.audio_sample_rate > 0) {
                row(core::tr(L"Sample rate"), format_hertz(probe_.audio_sample_rate));
            }
        }
    }
    while (!text.empty() && text.back() == L'\n') {
        text.pop_back();
    }
    return text;
}

void MainWindow::PaintStatusBar(D2D1_RECT_F area) {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.chrome)) {
        target->FillRectangle(area, brush);
    }
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.border)) {
        target->DrawLine(D2D1::Point2F(area.left, area.top + 0.5f),
                         D2D1::Point2F(area.right, area.top + 0.5f), brush, 1.0f);
    }

    const std::wstring left = StatusBarText();
    renderer_.draw_text(left,
                        D2D1::RectF(area.left + 16.0f, area.top, area.right - 140.0f,
                                    area.bottom),
                        10.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted);

    const Tab* tab = ActiveTab();
    std::wstring right;
    if (tab != nullptr && core::is_image_kind(tab->kind) && image_bitmap_) {
        right = zoom_percent(ImageScale(*tab, MediaRect()), DipScale());
    }
    if (!right.empty()) {
        renderer_.draw_text(right,
                            D2D1::RectF(area.right - 120.0f, area.top, area.right - 16.0f,
                                        area.bottom),
                            10.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted,
                            DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
}

void MainWindow::PaintFocusRing(D2D1_RECT_F rect, bool visible) {
    if (!visible) {
        return;
    }
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.accent)) {
        renderer_.target()->DrawRoundedRectangle(D2D1::RoundedRect(rect, 7.0f, 7.0f), brush,
                                                 1.5f);
    }
}

void MainWindow::ApplyTheme() {
    const bool light = !UseDarkTheme();
    theme_ = ui::make_theme(light, platform::system_uses_high_contrast());
    menu_.SetTheme(theme_);
    dialog_.SetTheme(theme_);
    help_.SetTheme(theme_);
    if (window_ != nullptr) {
        BOOL dark = theme_.dark ? TRUE : FALSE;
        DwmSetWindowAttribute(window_, 20, &dark, sizeof(dark));
    }
    checker_brush_.Reset();
    checker_generation_ = 0;
    InvalidateAll();
}

void MainWindow::ApplyLanguage() {
    core::set_language(EffectiveLanguage());
    UpdateWindowTitle();
    UpdateTabs();
    UpdateToolbarState();
    InvalidateAll();
}

core::ThemeMode MainWindow::EffectiveTheme() const {
    return theme_override_.value_or(settings_.theme);
}

core::Language MainWindow::EffectiveLanguage() const {
    return language_override_.value_or(settings_.language);
}

bool MainWindow::UseDarkTheme() const {
    switch (EffectiveTheme()) {
    case core::ThemeMode::Dark:
        return true;
    case core::ThemeMode::Light:
        return false;
    case core::ThemeMode::System:
    default:
        return !platform::system_uses_light_theme();
    }
}

void MainWindow::UpdateWindowTitle() {
    std::wstring title = kWindowTitle;
    const Tab* tab = ActiveTab();
    if (tab != nullptr) {
        title = tab->title + L" — " + kWindowTitle;
    }
    SetWindowTextW(window_, title.c_str());
}

void MainWindow::UpdateToolbarState() {
    const Tab* tab = ActiveTab();
    toolbar_.SetLocation(ActiveFolder());
    if (tab != nullptr) {
        const auto found = std::find_if(tab->folder_files.begin(), tab->folder_files.end(),
                                        [&](const std::wstring& path) {
                                            return paths_equal(path, tab->path);
                                        });
        if (found != tab->folder_files.end()) {
            const_cast<Tab*>(tab)->folder_index =
                static_cast<std::size_t>(std::distance(tab->folder_files.begin(), found));
        }
    }
}

void MainWindow::UpdateTabs() {
    std::vector<ui::TabStrip::Tab> tabs;
    tabs.reserve(tabs_.size());
    for (const Tab& tab : tabs_) {
        tabs.push_back({ tab.path, tab.title, tab.kind });
    }
    tab_strip_.SetTabs(std::move(tabs), active_tab_);
    InvalidateAll();
}

void MainWindow::OpenPath(const std::wstring& input_path, bool new_tab) {
    const std::wstring path = canonical_path(input_path);
    if (path.empty()) {
        return;
    }
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        ShowStatus(core::tr(L"The file could not be found"));
        return;
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        pending_folder_open_ = true;
        pending_folder_path_ = path;
        grid_visible_ = true;
        ++folder_request_;
        folder_scanner_.Request(path, folder_request_);
        ShowStatus(core::tr(L"Reading folder…"));
        InvalidateAll();
        return;
    }
    if (!core::is_supported_media(path)) {
        ShowStatus(core::tr(L"Unsupported format."));
        return;
    }

    for (std::size_t index = 0; index < tabs_.size(); ++index) {
        if (paths_equal(tabs_[index].path, path)) {
            ActivateTab(index);
            return;
        }
    }

    Tab tab;
    tab.path = path;
    tab.title = core::file_name(path);
    tab.kind = core::media_kind_for_path(path);
    tab.speed = settings_.speed;
    tab.loop = settings_.loop;
    tab.position = SavedPlaybackPosition(path);
    resume_hint_seconds_ = PlayerUsable() ? tab.position : 0.0;

    if (new_tab || tabs_.empty()) {
        tabs_.push_back(std::move(tab));
        active_tab_ = tabs_.size() - 1;
    } else {
        const bool keep_grid = grid_visible_;
        RememberPlayback();
        tabs_[active_tab_] = std::move(tab);
        grid_visible_ = keep_grid;
    }

    settings_.last_folder = core::parent_path(path);
    selected_grid_index_ = -1;
    grid_scroll_ = 0;
    info_scroll_ = 0;
    LoadActiveTab();
}

void MainWindow::RunToolbarAction(ToolbarAction action) {
    switch (action) {
    case ToolbarAction::Open:
        OpenFileDialog(false);
        break;
    case ToolbarAction::Previous:
        NavigateFile(-1);
        break;
    case ToolbarAction::Next:
        NavigateFile(1);
        break;
    case ToolbarAction::ToggleGrid:
        ToggleGrid();
        break;
    case ToolbarAction::Fit:
        SetFit(true);
        break;
    case ToolbarAction::ActualSize:
        SetFit(false);
        break;
    case ToolbarAction::Rotate:
        RotateImage(90);
        break;
    case ToolbarAction::ToggleSlideshow:
        ToggleSlideshow();
        break;
    case ToolbarAction::ToggleInfo:
        ToggleInfo();
        break;
    case ToolbarAction::More:
        OpenMoreMenu();
        break;
    case ToolbarAction::Reveal: {
        const Tab* tab = ActiveTab();
        if (tab != nullptr) {
            ShowInExplorer(tab->path);
        }
        break;
    }
    }
}

void MainWindow::OpenFileDialog(bool new_tab) {
    if (window_ == nullptr) {
        return;
    }
    const std::wstring filter = core::open_dialog_filter();
    const std::wstring dialog_title = core::tr(L"Open media");
    std::wstring path(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window_;
    dialog.lpstrFilter = filter.c_str();
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.lpstrTitle = dialog_title.c_str();
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&dialog) == FALSE) {
        return;
    }
    path.resize(wcslen(path.c_str()));
    OpenPath(path, new_tab);
}

void MainWindow::OpenSubtitleDialog() {
    if (window_ == nullptr) {
        return;
    }
    if (!PlayerUsable() || !player_.state().loaded) {
        ShowStatus(core::tr(L"Open a video before loading subtitles."));
        return;
    }
    const std::wstring filter = core::subtitle_dialog_filter();
    const std::wstring dialog_title = core::tr(L"Load subtitle");
    std::wstring path(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window_;
    dialog.lpstrFilter = filter.c_str();
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.lpstrTitle = dialog_title.c_str();
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&dialog) == FALSE) {
        return;
    }
    path.resize(wcslen(path.c_str()));
    LoadSubtitleFile(path);
}

bool MainWindow::LoadSubtitleFile(const std::wstring& path) {
    if (!core::is_subtitle_path(path)) {
        return false;
    }
    if (!PlayerUsable() || !player_.state().loaded) {
        ShowStatus(core::tr(L"Open a video before loading subtitles."));
        return false;
    }
    if (!player_.AddSubtitle(path)) {
        ShowStatus(core::tr(L"The subtitle file could not be loaded."));
        return false;
    }
    transport_.ClosePopups();
    ShowStatus(core::tr(L"Subtitle loaded"));
    InvalidateAll();
    return true;
}

void MainWindow::ActivateTab(std::size_t index) {
    if (index >= tabs_.size() || index == active_tab_) {
        return;
    }
    RememberPlayback();
    active_tab_ = index;
    LoadActiveTab();
}

void MainWindow::CloseTab(std::size_t index) {
    if (index >= tabs_.size()) {
        return;
    }
    RememberPlayback();
    tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(index));
    if (tabs_.empty()) {
        active_tab_ = 0;
        image_bitmap_.Reset();
        image_data_ = {};
        metadata_ = {};
        grid_visible_ = false;
        info_visible_ = false;
        player_.Stop();
        KillTimer(window_, kPlayerTimer);
        player_tick_ms_ = 0;
        ReleasePlayer();
        UpdateVideoSurface();
        UpdateTabs();
        UpdateWindowTitle();
        UpdateToolbarState();
        InvalidateAll();
        return;
    }
    if (active_tab_ > index) {
        --active_tab_;
    } else if (active_tab_ == index) {
        active_tab_ = std::min(index, tabs_.size() - 1);
    }
    LoadActiveTab();
}

void MainWindow::RemoveActiveTab() {
    if (!tabs_.empty()) {
        CloseTab(active_tab_);
    }
}

void MainWindow::NavigateFile(int delta) {
    Tab* tab = ActiveTab();
    if (tab == nullptr || tab->folder_files.empty()) {
        return;
    }
    std::size_t index = tab->folder_index;
    const auto found = std::find_if(tab->folder_files.begin(), tab->folder_files.end(),
                                    [&](const std::wstring& path) {
                                        return paths_equal(path, tab->path);
                                    });
    if (found != tab->folder_files.end()) {
        index = static_cast<std::size_t>(std::distance(tab->folder_files.begin(), found));
    }
    const auto count = tab->folder_files.size();
    const std::size_t next =
        (index + static_cast<std::size_t>(delta) + count * 2) % count;
    if (next == index) {
        return;
    }
    GoToFile(tab->folder_files[next]);
}

void MainWindow::LoadActiveTab() {
    Tab* tab = ActiveTab();
    if (tab == nullptr) {
        image_bitmap_.Reset();
        image_data_ = {};
        metadata_ = {};
        probe_ = {};
        probe_loading_ = false;
        waveform_ = {};
        waveform_path_.clear();
        waveform_loading_ = false;
        ++probe_request_;
        ++waveform_request_;
        UpdateTabs();
        UpdateWindowTitle();
        UpdateToolbarState();
        InvalidateAll();
        return;
    }

    if (!core::is_image_kind(tab->kind)) {
        StopSlideshow();
    }

    image_bitmap_.Reset();
    checker_brush_.Reset();
    image_data_ = {};
    metadata_ = {};
    probe_ = {};
    probe_loading_ = false;
    waveform_ = {};
    waveform_path_.clear();
    waveform_loading_ = false;
    HideTimelinePreview();
    tab->error.clear();
    image_loading_ = false;
    metadata_loading_ = true;

    ++image_request_;
    ++metadata_request_;
    if (tab->kind == core::MediaKind::Image) {
        image_loading_ = true;
        image_loader_.Request(tab->path, image_request_);
    }

    if (core::is_time_based(tab->kind)) {
        if (!player_ready_ && player_error_.empty()) {
            InitializePlayer();
        }
        if (PlayerUsable()) {
            player_.Load(tab->path, tab->position, tab->speed != 0.0 ? tab->speed : 1.0);
            player_.SetLoop(tab->loop);
            if (tab->ab_a >= 0.0) {
                player_.SetAbLoop(tab->ab_a, tab->ab_b);
            } else {
                player_.ClearAbLoop();
            }
            player_.SetVolume(settings_.volume);
            player_scrubbing_ = false;
            player_resume_after_scrub_ = false;
            video_forwarded_ = false;
            SetTimer(window_, kPlayerTimer, kPlayerTickMs, nullptr);
            player_tick_ms_ = kPlayerTickMs;
        } else {
            tab->error = player_error_.empty()
                             ? core::tr(L"The playback engine (libmpv) is not available.")
                             : player_error_;
        }
    } else {
        player_.Stop();
        KillTimer(window_, kPlayerTimer);
        player_tick_ms_ = 0;
        player_scrubbing_ = false;
        player_resume_after_scrub_ = false;
        ReleasePlayer();
    }

    metadata_loader_.Request(tab->path, metadata_request_);
    if (core::is_time_based(tab->kind)) {
        RequestProbeForActiveTab();
    } else {
        ++probe_request_;
    }
    if (tab->kind == core::MediaKind::Audio) {
        RequestWaveformForActiveTab();
    } else {
        ++waveform_request_;
    }
    StartFolderScan();
    UpdateVideoSurface();

    UpdateTabs();
    UpdateWindowTitle();
    UpdateToolbarState();
    if (resume_hint_seconds_ > 0.0) {
        ShowStatus(core::tr(L"Resumed at {}", { core::format_duration(resume_hint_seconds_) }));
        resume_hint_seconds_ = 0.0;
    } else {
        uia_.NotifyLiveRegion();
    }
    InvalidateAll();
}

void MainWindow::LoadImageForActiveTab() {
    Tab* tab = ActiveTab();
    if (tab == nullptr || tab->kind != core::MediaKind::Image) {
        return;
    }
    ++image_request_;
    image_loading_ = true;
    image_loader_.Request(tab->path, image_request_);
}

void MainWindow::RequestMetadataForActiveTab() {
    Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return;
    }
    ++metadata_request_;
    metadata_loading_ = true;
    metadata_loader_.Request(tab->path, metadata_request_);
}

void MainWindow::RequestProbeForActiveTab() {
    Tab* tab = ActiveTab();
    if (tab == nullptr || !core::is_time_based(tab->kind)) {
        return;
    }
    probe_ = {};
    probe_loading_ = true;
    ++probe_request_;
    probe_loader_.Request(tab->path, probe_request_);
}

void MainWindow::RequestWaveformForActiveTab() {
    Tab* tab = ActiveTab();
    if (tab == nullptr || tab->kind != core::MediaKind::Audio) {
        return;
    }
    waveform_ = {};
    waveform_path_ = tab->path;
    waveform_loading_ = true;
    ++waveform_request_;
    waveform_loader_.Request(tab->path, 1600, waveform_request_);
}

void MainWindow::InitializePlayer() {
    if (video_surface_ == nullptr) {
        if (player_error_.empty()) {
            player_error_ = core::tr(L"The playback surface could not be created.");
        }
        return;
    }
    std::wstring error;
    if (!player_.Initialize(video_surface_, error)) {
        player_ready_ = false;
        player_error_ = std::move(error);
        ShowWindow(video_surface_, SW_HIDE);
        return;
    }
    player_ready_ = true;
    player_.SetVolume(settings_.volume);
}

void MainWindow::ReleasePlayer() {
    if (!player_ready_) {
        return;
    }
    // libmpv keeps decoder and GPU resources while idle, so tear it down as
    // soon as no video, animation or audio is on screen.
    player_.Shutdown();
    player_ready_ = false;
    video_forwarded_ = false;
}

void MainWindow::SyncPlayerTimer() {
    if (!player_ready_ || window_ == nullptr) {
        return;
    }
    const media::PlayerSnapshot& state = player_.state();
    // Poll at display rate only while frames are actually moving; a paused or
    // idle player just needs a slow heartbeat to pick up external events.
    const UINT wanted =
        (state.playing || state.seeking) ? kPlayerTickMs : kPlayerIdleTickMs;
    if (wanted != player_tick_ms_) {
        SetTimer(window_, kPlayerTimer, wanted, nullptr);
        player_tick_ms_ = wanted;
    }
}

void MainWindow::PumpPlayer() {
    if (!player_ready_) {
        return;
    }
    const media::PlayerSnapshot& before = player_.state();
    const bool was_loaded = before.loaded;
    const bool was_playing = before.playing;
    const bool was_seeking = before.seeking;
    const std::wstring was_error = before.error;
    const std::size_t audio_count = before.audio_tracks.size();
    const std::size_t subtitle_count = before.subtitle_tracks.size();
    const bool had_video = before.has_video;

    player_.Pump();
    const media::PlayerSnapshot& state = player_.state();

    bool view_changed = false;
    Tab* tab = ActiveTab();
    if (tab != nullptr && core::is_time_based(tab->kind)) {
        if (!state.error.empty() && tab->error != state.error) {
            tab->error = state.error;
            ShowStatus(core::tr(L"Playback failed: {}", { state.error }));
            view_changed = true;
        } else if (state.loaded && !tab->error.empty()) {
            tab->error.clear();
            view_changed = true;
        }
        if (state.loaded) {
            tab->position = state.position;
            tab->speed = state.speed;
            tab->loop = state.loop;
            tab->ab_a = state.ab_a;
            tab->ab_b = state.ab_b;
        }
        if (state.loaded && !video_forwarded_) {
            AttachVideoMouseForwarding();
        }
        if (view_changed) {
            UpdateVideoSurface();
        }
    }

    const bool state_changed =
        was_loaded != state.loaded || was_playing != state.playing ||
        was_seeking != state.seeking || was_error != state.error ||
        audio_count != state.audio_tracks.size() ||
        subtitle_count != state.subtitle_tracks.size() || had_video != state.has_video;

    SyncPlayerTimer();

    const DWORD now = GetTickCount();
    if (view_changed || state_changed || (state.seeking && now - last_player_paint_ >= 16) ||
        (state.playing && now - last_player_paint_ >= kPlayerPaintMs)) {
        last_player_paint_ = now;
        InvalidateAll();
    }
}

void MainWindow::RememberPlayback() {
    if (!PlayerUsable()) {
        return;
    }
    Tab* tab = ActiveTab();
    if (tab == nullptr || !core::is_time_based(tab->kind)) {
        return;
    }
    const media::PlayerSnapshot& state = player_.state();
    if (!state.loaded) {
        return;
    }
    tab->position = state.position;
    tab->speed = state.speed;
    tab->loop = state.loop;
    tab->ab_a = state.ab_a;
    tab->ab_b = state.ab_b;
    if (settings_.remember_position) {
        if (state.duration > 0.0 && state.position >= state.duration - 5.0) {
            ForgetPlaybackPosition(tab->path);
        } else if (state.position >= 3.0) {
            StorePlaybackPosition(tab->path, state.position);
        }
    }
}

double MainWindow::SavedPlaybackPosition(const std::wstring& path) const {
    if (!settings_.remember_position) {
        return 0.0;
    }
    for (const core::PlaybackPosition& position : settings_.positions) {
        if (paths_equal(position.path, path)) {
            return position.seconds;
        }
    }
    return 0.0;
}

void MainWindow::StorePlaybackPosition(const std::wstring& path, double seconds) {
    if (!settings_.remember_position || path.empty() || path.find(L'=') != std::wstring::npos ||
        !std::isfinite(seconds) || seconds <= 0.0) {
        return;
    }
    for (auto it = settings_.positions.begin(); it != settings_.positions.end(); ++it) {
        if (paths_equal(it->path, path)) {
            it->seconds = seconds;
            core::PlaybackPosition entry = std::move(*it);
            settings_.positions.erase(it);
            settings_.positions.push_back(std::move(entry));
            return;
        }
    }
    if (settings_.positions.size() >= 60) {
        settings_.positions.erase(settings_.positions.begin());
    }
    settings_.positions.push_back({ path, seconds });
}

void MainWindow::ForgetPlaybackPosition(const std::wstring& path) {
    settings_.positions.erase(
        std::remove_if(settings_.positions.begin(), settings_.positions.end(),
                       [&](const core::PlaybackPosition& position) {
                           return paths_equal(position.path, path);
                       }),
        settings_.positions.end());
}

void MainWindow::MovePlaybackPosition(const std::wstring& from, const std::wstring& to) {
    const double seconds = SavedPlaybackPosition(from);
    if (seconds <= 0.0) {
        return;
    }
    ForgetPlaybackPosition(from);
    StorePlaybackPosition(to, seconds);
}

void MainWindow::TogglePlayback() {
    if (!PlayerUsable()) {
        return;
    }
    const media::PlayerSnapshot& state = player_.state();
    if (!state.loaded) {
        return;
    }
    if (state.eof) {
        player_.SeekAbsolute(0.0);
        player_.Play();
    } else {
        player_.TogglePause();
    }
    SyncPlayerTimer();
    InvalidateAll();
}

void MainWindow::SeekBy(double seconds) {
    if (!PlayerUsable() || seconds == 0.0) {
        return;
    }
    player_.SeekRelative(seconds);
    InvalidateAll();
}

void MainWindow::JumpChapter(int direction) {
    if (!PlayerUsable() || direction == 0) {
        return;
    }
    const media::PlayerSnapshot& snapshot = player_.state();
    const std::vector<media::PlayerChapter>& chapters = snapshot.chapters;
    if (chapters.empty()) {
        return;
    }
    std::size_t target = chapters.size();
    if (direction > 0) {
        for (std::size_t index = 0; index < chapters.size(); ++index) {
            if (chapters[index].time > snapshot.position + 0.05) {
                target = index;
                break;
            }
        }
    } else {
        for (std::size_t index = 0; index < chapters.size(); ++index) {
            if (chapters[index].time < snapshot.position - 0.25) {
                target = index;
            }
        }
        if (target == chapters.size()) {
            SeekPlayerTo(0.0, true);
            ShowStatus(core::tr(L"Start of the file"));
            return;
        }
    }
    if (target >= chapters.size()) {
        return;
    }
    SeekPlayerTo(chapters[target].time, true);
    const std::wstring title =
        chapters[target].title.empty()
            ? core::tr(L"Chapter {}", { std::to_wstring(target + 1) })
            : chapters[target].title;
    ShowStatus(title + L" \u00B7 " + core::format_timecode(chapters[target].time));
}

void MainWindow::SeekPlayerTo(double seconds, bool committed) {
    if (!PlayerUsable()) {
        return;
    }
    if (!player_scrubbing_) {
        player_resume_after_scrub_ = player_.state().playing;
        if (player_resume_after_scrub_) {
            player_.SetPaused(true);
        }
        player_scrubbing_ = true;
    }
    player_.SeekAbsolute(seconds, true);
    if (Tab* tab = ActiveTab()) {
        tab->position = seconds;
    }
    if (committed) {
        if (player_resume_after_scrub_) {
            player_.Play();
        }
        player_scrubbing_ = false;
        player_resume_after_scrub_ = false;
    }
    SyncPlayerTimer();
    InvalidateAll();
}

void MainWindow::ScrubWaveformTo(D2D1_POINT_2F point, bool committed) {
    if (!PlayerUsable()) {
        waveform_scrubbing_ = false;
        return;
    }
    const D2D1_RECT_F plot = AudioPlotRect(MediaRect());
    if (rect_width(plot) <= 0.0f) {
        return;
    }
    double duration = player_.state().duration;
    if (duration <= 0.0) {
        duration = waveform_.duration;
    }
    if (duration <= 0.0) {
        return;
    }
    const double fraction =
        std::clamp(static_cast<double>((point.x - plot.left) / rect_width(plot)), 0.0, 1.0);
    SeekPlayerTo(duration * fraction, committed);
}

void MainWindow::CycleAbLoop() {
    if (!PlayerUsable()) {
        return;
    }
    const media::PlayerSnapshot& state = player_.state();
    if (!state.loaded || state.duration <= 0.0) {
        return;
    }
    if (state.ab_a < 0.0) {
        player_.SetAbLoop(state.position, -1.0);
        ShowStatus(core::tr(L"Loop A set at {}", { core::format_timecode(state.position) }));
    } else if (state.ab_b <= state.ab_a) {
        if (state.position <= state.ab_a + 0.05) {
            ShowStatus(core::tr(L"Mark B after A"));
            return;
        }
        player_.SetAbLoop(state.ab_a, state.position);
        ShowStatus(core::tr(L"Loop B set at {}", { core::format_timecode(state.position) }));
    } else {
        player_.ClearAbLoop();
        ShowStatus(core::tr(L"Loop cleared"));
    }
    if (Tab* tab = ActiveTab()) {
        tab->ab_a = player_.state().ab_a;
        tab->ab_b = player_.state().ab_b;
    }
    InvalidateAll();
}

void MainWindow::SetActiveSpeed(double speed) {
    if (!PlayerUsable()) {
        return;
    }
    player_.SetSpeed(speed);
    settings_.speed = speed;
    if (Tab* tab = ActiveTab()) {
        tab->speed = speed;
    }
    InvalidateAll();
}

void MainWindow::SetActiveVolume(double volume) {
    volume = std::clamp(volume, 0.0, 100.0);
    settings_.volume = volume;
    if (PlayerUsable()) {
        player_.SetVolume(volume);
    }
    InvalidateAll();
}

void MainWindow::SetActiveLoop(bool loop) {
    if (!PlayerUsable()) {
        return;
    }
    player_.SetLoop(loop);
    settings_.loop = loop;
    if (Tab* tab = ActiveTab()) {
        tab->loop = loop;
    }
    InvalidateAll();
}

void MainWindow::UpdateVideoSurface() {
    if (video_surface_ == nullptr) {
        return;
    }
    const Tab* tab = ActiveTab();
    const bool show = player_ready_ && !grid_visible_ && tab != nullptr &&
                      tab->error.empty() && core::is_time_based(tab->kind) &&
                      tab->kind != core::MediaKind::Audio;
    if (!show) {
        ShowWindow(video_surface_, SW_HIDE);
        return;
    }
    const D2D1_RECT_F media = MediaRect();
    if (rect_width(media) < 1.0f || rect_height(media) < 1.0f) {
        ShowWindow(video_surface_, SW_HIDE);
        return;
    }
    const float scale = DipScale();
    const int x = static_cast<int>(std::lround(media.left * scale));
    const int y = static_cast<int>(std::lround(media.top * scale));
    const int width = std::max(1, static_cast<int>(std::lround(rect_width(media) * scale)));
    const int height = std::max(1, static_cast<int>(std::lround(rect_height(media) * scale)));
    SetWindowPos(video_surface_, HWND_TOP, x, y, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void MainWindow::AttachVideoMouseForwarding() {
    if (video_surface_ == nullptr) {
        return;
    }
    bool found = false;
    EnumChildWindows(
        video_surface_,
        [](HWND child, LPARAM ref) -> BOOL {
            SetWindowSubclass(child, &MainWindow::VideoChildProc, 1, ref);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(this));
    EnumChildWindows(
        video_surface_,
        [](HWND, LPARAM data) -> BOOL {
            *reinterpret_cast<bool*>(data) = true;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&found));
    video_forwarded_ = found;
}

LRESULT CALLBACK MainWindow::VideoChildProc(HWND window, UINT message, WPARAM wparam,
                                            LPARAM lparam, UINT_PTR subclass, DWORD_PTR ref) {
    (void)subclass;
    MainWindow* self = reinterpret_cast<MainWindow*>(ref);
    if (self == nullptr || self->window_ == nullptr) {
        return DefSubclassProc(window, message, wparam, lparam);
    }
    switch (message) {
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP: {
        POINT point{ GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        ClientToScreen(window, &point);
        ScreenToClient(self->window_, &point);
        if (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN) {
            SetFocus(self->window_);
        }
        SendMessageW(self->window_, message, wparam, MAKELPARAM(point.x, point.y));
        return 0;
    }
    case WM_MOUSEWHEEL:
        SendMessageW(self->window_, message, wparam, lparam);
        return 0;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return TRUE;
    case WM_ERASEBKGND:
        return 1;
    default:
        break;
    }
    return DefSubclassProc(window, message, wparam, lparam);
}

void MainWindow::StartFolderScan() {
    const std::wstring folder = ActiveFolder();
    if (folder.empty()) {
        return;
    }
    ++folder_request_;
    folder_scanner_.Request(folder, folder_request_);
}

void MainWindow::ActivateFolderResult(const core::FolderScanResult& result) {
    if (result.request != folder_request_) {
        return;
    }
    for (Tab& tab : tabs_) {
        if (paths_equal(core::parent_path(tab.path), result.folder)) {
            tab.folder_files = result.files;
            tab.folder_loaded = true;
            const auto found = std::find_if(tab.folder_files.begin(), tab.folder_files.end(),
                                            [&](const std::wstring& path) {
                                                return paths_equal(path, tab.path);
                                            });
            tab.folder_index = found == tab.folder_files.end()
                                   ? 0
                                   : static_cast<std::size_t>(
                                         std::distance(tab.folder_files.begin(), found));
        }
    }
    if (grid_visible_) {
        InvalidateAll();
    }
}

void MainWindow::OnImageLoaded(media::ImageData* raw) {
    std::unique_ptr<media::ImageData> image(raw);
    if (!image || image->request != image_request_) {
        return;
    }
    image_loading_ = false;
    Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return;
    }
    if (!image->ok) {
        tab->error = image->error;
        ShowStatus(image->error);
        InvalidateAll();
        return;
    }
    image_data_ = std::move(*image);
    image_bitmap_ = renderer_.create_bitmap_from_pixels(image_data_.pixels.data(),
                                                         image_data_.width, image_data_.height,
                                                         image_data_.stride);
    image_generation_ = renderer_.target_generation();
    // The device bitmap keeps its own copy, so the CPU buffer can go now. A
    // 40-megapixel photo would otherwise hold 160 MB for as long as it is open.
    std::vector<std::uint8_t>().swap(image_data_.pixels);
    image_data_.stride = 0;
    if (!image_bitmap_) {
        tab->error = core::tr(L"The image could not be displayed.");
        ShowStatus(tab->error);
    }
    ClampPan();
    InvalidateAll();
}

void MainWindow::OnMetadataLoaded(media::Metadata* raw) {
    std::unique_ptr<media::Metadata> metadata(raw);
    if (!metadata || metadata->request != metadata_request_) {
        return;
    }
    metadata_ = std::move(*metadata);
    metadata_loading_ = false;
    if (info_visible_) {
        info_scroll_ = 0;
        InvalidateAll();
    }
}

void MainWindow::OnFolderScanned(core::FolderScanResult* raw) {
    std::unique_ptr<core::FolderScanResult> result(raw);
    if (!result) {
        return;
    }
    if (pending_folder_open_ && paths_equal(result->folder, pending_folder_path_)) {
        pending_folder_open_ = false;
        grid_visible_ = true;
        if (!result->files.empty()) {
            OpenPath(result->files.front(), true);
        } else {
            ShowStatus(core::tr(L"No supported files in this folder"));
        }
    }
    ActivateFolderResult(*result);
}

void MainWindow::OnProbeLoaded(media::MediaProbe* raw) {
    std::unique_ptr<media::MediaProbe> probe(raw);
    if (!probe || probe->request != probe_request_) {
        return;
    }
    probe_ = std::move(*probe);
    probe_loading_ = false;
    if (info_visible_) {
        InvalidateAll();
    }
}

void MainWindow::OnThumbnailReady(media::ThumbnailResult* raw) {
    std::unique_ptr<media::ThumbnailResult> result(raw);
    if (!result) {
        return;
    }
    thumbnail_pending_.erase(result->key);
    if (!result->image.valid()) {
        return;
    }
    thumbnail_bytes_ += result->image.pixels.size();
    thumbnail_pixels_[result->key] = std::move(result->image);
    thumbnail_order_.push_back(result->key);
    TrimThumbnailCache();
    UpdateTimelinePreview();
    // Only the grid paints thumbnails inside this window; timeline previews
    // live in their own window. Avoid repainting for irrelevant completions.
    if (grid_visible_) {
        InvalidateAll();
    }
}

void MainWindow::OnWaveformLoaded(media::WaveformData* raw) {
    std::unique_ptr<media::WaveformData> waveform(raw);
    if (!waveform || waveform->request != waveform_request_) {
        return;
    }
    waveform_loading_ = false;
    Tab* tab = ActiveTab();
    if (tab == nullptr || tab->kind != core::MediaKind::Audio ||
        !paths_equal(tab->path, waveform_path_)) {
        InvalidateAll();
        return;
    }
    waveform_ = std::move(*waveform);
    InvalidateAll();
}

std::wstring MainWindow::ThumbnailKey(const std::wstring& path, double seconds, int max_width,
                                      int max_height) const {
    wchar_t suffix[64] = {};
    swprintf_s(suffix, L"|%.1f|%d|%d", seconds, max_width, max_height);
    return path + suffix;
}

void MainWindow::RequestThumbnail(std::wstring path, core::MediaKind kind, double seconds,
                                  int max_width, int max_height) {
    const std::wstring key = ThumbnailKey(path, seconds, max_width, max_height);
    if (thumbnail_bitmaps_.contains(key) || thumbnail_pixels_.contains(key) ||
        thumbnail_pending_.contains(key)) {
        return;
    }
    if (thumbnail_pending_.size() >= 96) {
        return;
    }
    thumbnail_pending_.insert(key);
    media::ThumbnailRequest request;
    request.key = key;
    request.path = std::move(path);
    request.kind = kind;
    request.seconds = seconds;
    request.max_width = max_width;
    request.max_height = max_height;
    thumbnail_loader_.Request(std::move(request));
}

ID2D1Bitmap* MainWindow::LookupThumbnail(const std::wstring& key) {
    const std::uint64_t generation = renderer_.target_generation();
    if (generation != thumbnail_generation_) {
        thumbnail_generation_ = generation;
        thumbnail_bitmaps_.clear();
    }
    if (const auto found = thumbnail_bitmaps_.find(key); found != thumbnail_bitmaps_.end()) {
        return found->second.Get();
    }
    const auto pixels = thumbnail_pixels_.find(key);
    if (pixels == thumbnail_pixels_.end()) {
        return nullptr;
    }
    ComPtr<ID2D1Bitmap> bitmap = renderer_.create_bitmap_from_pixels(
        pixels->second.pixels.data(), pixels->second.width, pixels->second.height,
        pixels->second.width * 4);
    if (!bitmap) {
        return nullptr;
    }
    thumbnail_bytes_ = thumbnail_bytes_ > pixels->second.pixels.size()
                           ? thumbnail_bytes_ - pixels->second.pixels.size()
                           : 0;
    ID2D1Bitmap* raw = bitmap.Get();
    thumbnail_bitmaps_[key] = std::move(bitmap);
    thumbnail_pixels_.erase(pixels);
    return raw;
}

void MainWindow::TrimThumbnailCache() {
    constexpr std::size_t kMaxBytes = 48ull * 1024ull * 1024ull;
    constexpr std::size_t kMaxEntries = 192;
    while (!thumbnail_order_.empty() &&
           (thumbnail_bytes_ > kMaxBytes ||
            thumbnail_pixels_.size() + thumbnail_bitmaps_.size() > kMaxEntries)) {
        const std::wstring key = std::move(thumbnail_order_.front());
        thumbnail_order_.pop_front();
        if (const auto pixels = thumbnail_pixels_.find(key); pixels != thumbnail_pixels_.end()) {
            thumbnail_bytes_ = thumbnail_bytes_ > pixels->second.pixels.size()
                                   ? thumbnail_bytes_ - pixels->second.pixels.size()
                                   : 0;
            thumbnail_pixels_.erase(pixels);
            continue;
        }
        thumbnail_bitmaps_.erase(key);
    }
}

void MainWindow::FinishScreenshot() {
    if (!screenshot_pending_) {
        return;
    }
    screenshot_pending_ = false;
    if (!options_.screenshot_path.empty()) {
        CaptureWindowToPng(options_.screenshot_path);
    }
    player_.Shutdown();
    DestroyWindow(window_);
    window_ = nullptr;
}

void MainWindow::ToggleGrid() {
    if (tabs_.empty()) {
        return;
    }
    grid_visible_ = !grid_visible_;
    if (grid_visible_) {
        grid_scroll_ = 0;
        grid_hover_index_ = -1;
        selected_grid_index_ = ActiveTab() != nullptr
                                   ? static_cast<int>(ActiveTab()->folder_index)
                                   : -1;
    }
    Layout();
    if (grid_visible_) {
        ScrollGridToSelection();
    }
    InvalidateAll();
}

void MainWindow::ToggleInfo() {
    if (tabs_.empty()) {
        return;
    }
    info_visible_ = !info_visible_;
    info_scroll_ = 0;
    ClampPan();
    Layout();
    InvalidateAll();
}

void MainWindow::ToggleSlideshow() {
    const Tab* tab = ActiveTab();
    if (tab == nullptr || !core::is_image_kind(tab->kind)) {
        return;
    }
    if (slideshow_active_) {
        StopSlideshow();
        return;
    }
    slideshow_active_ = true;
    slideshow_last_tick_ = GetTickCount();
    SetTimer(window_, kSlideshowTimer, kSlideshowTickMs, nullptr);
    if (grid_visible_) {
        grid_visible_ = false;
        selected_grid_index_ = -1;
        Layout();
    }
    InvalidateAll();
}

void MainWindow::StopSlideshow() {
    if (!slideshow_active_) {
        return;
    }
    slideshow_active_ = false;
    KillTimer(window_, kSlideshowTimer);
    InvalidateAll();
}

void MainWindow::NextSlideshowFrame() {
    if (!slideshow_active_) {
        return;
    }
    const DWORD now = GetTickCount();
    if (IsIconic(window_) != FALSE) {
        slideshow_last_tick_ = now;
        return;
    }
    if (now - slideshow_last_tick_ >=
        static_cast<DWORD>(std::max(1, settings_.slideshow_seconds)) * 1000U) {
        slideshow_last_tick_ = now;
        NavigateFile(1);
    }
}

void MainWindow::ToggleFullscreen() {
    if (fullscreen_) {
        ExitFullscreen();
    } else {
        EnterFullscreen();
    }
}

void MainWindow::EnterFullscreen() {
    if (fullscreen_) {
        return;
    }
    fullscreen_restore_maximized_ = IsZoomed(window_) != FALSE;
    GetWindowPlacement(window_, &saved_placement_);
    restore_style_ = static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_STYLE));
    restore_ex_style_ = static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_EXSTYLE));
    GetWindowRect(window_, &restore_rect_);

    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor) == FALSE) {
        return;
    }
    SetWindowLongPtrW(window_, GWL_STYLE,
                      static_cast<LONG_PTR>(WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN));
    SetWindowPos(window_, HWND_TOP, monitor.rcMonitor.left, monitor.rcMonitor.top,
                 monitor.rcMonitor.right - monitor.rcMonitor.left,
                 monitor.rcMonitor.bottom - monitor.rcMonitor.top,
                 SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    fullscreen_ = true;
    Layout();
    ClampPan();
    InvalidateAll();
}

void MainWindow::ExitFullscreen() {
    if (!fullscreen_) {
        return;
    }
    fullscreen_ = false;
    SetWindowLongPtrW(window_, GWL_STYLE, static_cast<LONG_PTR>(restore_style_));
    SetWindowLongPtrW(window_, GWL_EXSTYLE, static_cast<LONG_PTR>(restore_ex_style_));
    SetWindowPos(window_, nullptr, restore_rect_.left, restore_rect_.top,
                 restore_rect_.right - restore_rect_.left,
                 restore_rect_.bottom - restore_rect_.top,
                 SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    if (fullscreen_restore_maximized_) {
        ShowWindow(window_, SW_MAXIMIZE);
    }
    Layout();
    ClampPan();
    InvalidateAll();
}

void MainWindow::SetFit(bool fit) {
    Tab* tab = ActiveTab();
    if (tab == nullptr || !core::is_image_kind(tab->kind)) {
        return;
    }
    tab->fit = fit;
    tab->zoom = 1.0f;
    tab->pan = D2D1::Point2F(0.0f, 0.0f);
    InvalidateAll();
}

void MainWindow::RotateImage(int degrees) {
    Tab* tab = ActiveTab();
    if (tab == nullptr || !core::is_image_kind(tab->kind)) {
        return;
    }
    tab->rotation = (tab->rotation + degrees) % 360;
    if (tab->rotation < 0) {
        tab->rotation += 360;
    }
    tab->pan = D2D1::Point2F(0.0f, 0.0f);
    InvalidateAll();
}

void MainWindow::ZoomImage(float factor, D2D1_POINT_2F anchor) {
    Tab* tab = ActiveTab();
    if (tab == nullptr || !core::is_image_kind(tab->kind) || !image_bitmap_) {
        return;
    }
    const D2D1_RECT_F area = MediaRect();
    const float previous_scale = ImageScale(*tab, area);
    if (tab->fit) {
        tab->fit = false;
        tab->zoom = previous_scale * DipScale();
    }
    tab->zoom = std::clamp(tab->zoom * factor, 0.02f, 16.0f);
    const float new_scale = ImageScale(*tab, area);
    if (new_scale > 0.0f && previous_scale > 0.0f) {
        const float center_x = (area.left + area.right) * 0.5f;
        const float center_y = (area.top + area.bottom) * 0.5f;
        const float ratio = new_scale / previous_scale;
        tab->pan.x = (tab->pan.x + center_x - anchor.x) * ratio + anchor.x - center_x;
        tab->pan.y = (tab->pan.y + center_y - anchor.y) * ratio + anchor.y - center_y;
    }
    ClampPan();
    InvalidateAll();
}

void MainWindow::PanImage(float dx, float dy) {
    Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return;
    }
    tab->pan.x += dx;
    tab->pan.y += dy;
    ClampPan();
    InvalidateAll();
}

void MainWindow::ClampPan() {
    Tab* tab = ActiveTab();
    if (tab == nullptr || !image_bitmap_ || !core::is_image_kind(tab->kind)) {
        return;
    }
    const D2D1_RECT_F area = inset(MediaRect(), kMediaMargin);
    if (rect_width(area) <= 0.0f || rect_height(area) <= 0.0f) {
        return;
    }
    const bool rotated = (tab->rotation % 180) != 0;
    const float width = static_cast<float>(rotated ? image_data_.height : image_data_.width);
    const float height = static_cast<float>(rotated ? image_data_.width : image_data_.height);
    const float scale = ImageScale(*tab, MediaRect());
    const float max_x = std::max(0.0f, (width * scale - rect_width(area)) * 0.5f);
    const float max_y = std::max(0.0f, (height * scale - rect_height(area)) * 0.5f);
    tab->pan.x = std::clamp(tab->pan.x, -max_x, max_x);
    tab->pan.y = std::clamp(tab->pan.y, -max_y, max_y);
}

void MainWindow::GoToFile(const std::wstring& path) {
    OpenPath(path, false);
}

void MainWindow::ShowInExplorer(const std::wstring& path) {
    PIDLIST_ABSOLUTE item = nullptr;
    if (SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &item, 0, nullptr)) && item != nullptr) {
        SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
        CoTaskMemFree(item);
    } else {
        const std::wstring folder = core::parent_path(path);
        ShellExecuteW(window_, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

std::vector<MenuItem> MainWindow::BuildFileMenu() const {
    const Tab* tab = ActiveTab();
    const bool has_file = tab != nullptr && !tab->path.empty();
    const auto theme_item = [&](ViewCommand command, core::ThemeMode mode, bool separator) {
        return MenuItem{ static_cast<int>(command),
                         core::tr(L"Theme") + L" · " + theme_mode_name(mode), L"", false,
                         separator, true, EffectiveTheme() == mode };
    };
    const auto language_item = [&](ViewCommand command, core::Language language,
                                   bool separator) {
        return MenuItem{ static_cast<int>(command),
                         core::tr(L"Language") + L" · " + language_name(language), L"", false,
                         separator, true, EffectiveLanguage() == language };
    };
    std::vector<MenuItem> items;
    items.push_back({ static_cast<int>(ViewCommand::Rename), core::tr(L"Rename"), L"F2",
                      false, false, has_file });
    items.push_back({ static_cast<int>(ViewCommand::MoveToRecycleBin),
                      core::tr(L"Move to Recycle Bin"), core::tr(L"Del"), true, false,
                      has_file });
    items.push_back({ static_cast<int>(ViewCommand::ShowInExplorer),
                      core::tr(L"Show in Explorer"), L"Ctrl+E", false, true, has_file });
    items.push_back({ static_cast<int>(ViewCommand::OpenWith), core::tr(L"Open with"), L"",
                      false, false, has_file });
    items.push_back({ static_cast<int>(ViewCommand::CopyPath), core::tr(L"Copy path"),
                      L"Ctrl+Shift+C", false, true, has_file });
    items.push_back({ static_cast<int>(ViewCommand::SetDefaultViewer),
                      core::tr(L"Set as default for all types"), L"", false, true, true });
    items.push_back({ static_cast<int>(ViewCommand::OpenDefaultApps),
                      core::tr(L"Open Default apps"), L"", false, false, true });
    if (defaults_backup_available_) {
        items.push_back({ static_cast<int>(ViewCommand::RestorePreviousDefaults),
                          core::tr(L"Restore previous defaults"), L"", false, false, true });
    }
    items.push_back(theme_item(ViewCommand::ThemeDark, core::ThemeMode::Dark, true));
    items.push_back(theme_item(ViewCommand::ThemeLight, core::ThemeMode::Light, false));
    items.push_back(theme_item(ViewCommand::ThemeSystem, core::ThemeMode::System, false));
    items.push_back(language_item(ViewCommand::LanguageEnglish, core::Language::English, true));
    items.push_back(language_item(ViewCommand::LanguageSpanish, core::Language::Spanish, false));
    items.push_back(language_item(ViewCommand::LanguageSystem, core::Language::System, false));
    items.push_back({ static_cast<int>(ViewCommand::SlideshowInterval),
                      core::tr(L"Slideshow interval") + L" · " +
                          std::to_wstring(settings_.slideshow_seconds) + L" s",
                      L"", false, true, true, false });
    items.push_back({ static_cast<int>(ViewCommand::ToggleRememberPosition),
                      core::tr(L"Remember playback position"), L"", false, true, true,
                      settings_.remember_position });
    items.push_back({ static_cast<int>(ViewCommand::KeyboardShortcuts),
                      core::tr(L"Keyboard shortcuts"), L"F1", false, true, true });
    items.push_back({ static_cast<int>(ViewCommand::About),
                      core::tr(L"About UnforgettableView"), L"", false, false, true });
    return items;
}

std::vector<MenuItem> MainWindow::BuildIntervalMenu() const {
    std::vector<MenuItem> items;
    items.push_back({ 0, core::tr(L"Slideshow interval"), L"", false, false, false, false,
                      true });
    for (std::size_t index = 0; index < std::size(kSlideshowPresets); ++index) {
        items.push_back({ static_cast<int>(kSlideshowCommands[index]),
                          std::to_wstring(kSlideshowPresets[index]) + L" s", L"", false,
                          false, true, settings_.slideshow_seconds == kSlideshowPresets[index] });
    }
    return items;
}

void MainWindow::OpenMoreMenu() {
    const D2D1_RECT_F anchor = toolbar_.action_rect(ToolbarAction::More);
    D2D1_POINT_2F top_left = D2D1::Point2F(anchor.left, anchor.bottom + 6.0f);
    if (rect_width(anchor) <= 0.0f) {
        top_left = D2D1::Point2F(std::max(8.0f, renderer_.width() - 280.0f), 56.0f);
    }
    menu_anchor_ = top_left;
    menu_showing_intervals_ = false;
    menu_.SetTheme(theme_);
    menu_.Open(BuildFileMenu(), top_left);
}

void MainWindow::OpenIntervalMenu() {
    menu_showing_intervals_ = true;
    menu_.SetTheme(theme_);
    menu_.Open(BuildIntervalMenu(), menu_anchor_);
    for (std::size_t index = 0; index < std::size(kSlideshowPresets); ++index) {
        if (settings_.slideshow_seconds == kSlideshowPresets[index]) {
            menu_.SelectItem(index + 1);
            break;
        }
    }
}

void MainWindow::SetSlideshowInterval(int seconds) {
    const int interval = std::clamp(seconds, 2, 60);
    if (settings_.slideshow_seconds != interval) {
        settings_.slideshow_seconds = interval;
        slideshow_last_tick_ = GetTickCount();
        SaveSession();
    }
    ShowStatus(core::tr(L"Slideshow every {} s", { std::to_wstring(interval) }));
}

void MainWindow::OpenMediaContextMenu(D2D1_POINT_2F point) {
    if (tabs_.empty()) {
        return;
    }
    menu_.SetTheme(theme_);
    menu_showing_intervals_ = false;
    menu_.Open(BuildFileMenu(), point);
}

void MainWindow::HandleViewCommand(int command) {
    switch (static_cast<ViewCommand>(command)) {
    case ViewCommand::Rename:
        BeginRenameActiveFile();
        break;
    case ViewCommand::MoveToRecycleBin:
        ConfirmDeleteActiveFile();
        break;
    case ViewCommand::ShowInExplorer: {
        const Tab* tab = ActiveTab();
        if (tab != nullptr) {
            ShowInExplorer(tab->path);
        }
        break;
    }
    case ViewCommand::OpenWith:
        OpenActiveFileWith();
        break;
    case ViewCommand::CopyPath:
        CopyActivePathToClipboard();
        break;
    case ViewCommand::SetDefaultViewer:
        ConfirmApplyDefaults();
        break;
    case ViewCommand::OpenDefaultApps:
        OpenDefaultAppsForViewer();
        break;
    case ViewCommand::RestorePreviousDefaults:
        ConfirmRestoreDefaults();
        break;
    case ViewCommand::ThemeDark:
        SetThemeMode(core::ThemeMode::Dark);
        break;
    case ViewCommand::ThemeLight:
        SetThemeMode(core::ThemeMode::Light);
        break;
    case ViewCommand::ThemeSystem:
        SetThemeMode(core::ThemeMode::System);
        break;
    case ViewCommand::LanguageEnglish:
        SetInterfaceLanguage(core::Language::English);
        break;
    case ViewCommand::LanguageSpanish:
        SetInterfaceLanguage(core::Language::Spanish);
        break;
    case ViewCommand::LanguageSystem:
        SetInterfaceLanguage(core::Language::System);
        break;
    case ViewCommand::ToggleRememberPosition:
        SetRememberPosition(!settings_.remember_position);
        break;
    case ViewCommand::SlideshowInterval:
        OpenIntervalMenu();
        break;
    case ViewCommand::Slideshow3s:
        SetSlideshowInterval(3);
        break;
    case ViewCommand::Slideshow5s:
        SetSlideshowInterval(5);
        break;
    case ViewCommand::Slideshow10s:
        SetSlideshowInterval(10);
        break;
    case ViewCommand::Slideshow15s:
        SetSlideshowInterval(15);
        break;
    case ViewCommand::Slideshow30s:
        SetSlideshowInterval(30);
        break;
    case ViewCommand::KeyboardShortcuts:
        help_.SetTheme(theme_);
        help_.ShowShortcuts();
        break;
    case ViewCommand::About:
        help_.SetTheme(theme_);
        help_.ShowAbout(UF_VERSION);
        break;
    }
}

void MainWindow::SetRememberPosition(bool remember) {
    if (settings_.remember_position == remember) {
        return;
    }
    settings_.remember_position = remember;
    if (!remember) {
        settings_.positions.clear();
    }
    SaveSession();
    ShowStatus(core::tr(L"Remember playback position") + L" · " +
               core::tr(remember ? L"On" : L"Off"));
}

void MainWindow::SetThemeMode(core::ThemeMode mode) {
    const bool changed = EffectiveTheme() != mode;
    theme_override_.reset();
    settings_.theme = mode;
    if (changed) {
        ApplyTheme();
        ShowStatus(core::tr(L"Theme") + L" · " + theme_mode_name(mode));
    }
    SaveSession();
}

void MainWindow::SetInterfaceLanguage(core::Language language) {
    const bool changed = EffectiveLanguage() != language;
    language_override_.reset();
    settings_.language = language;
    if (changed) {
        ApplyLanguage();
        ShowStatus(core::tr(L"Language") + L" · " + language_name(language));
    }
    SaveSession();
}

void MainWindow::BeginRenameActiveFile() {
    const Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return;
    }
    dialog_.SetTheme(theme_);
    const std::wstring name = core::file_name(tab->path);
    dialog_.ShowRename(name, [this](const std::wstring& new_name) {
        return RenameActiveFileTo(new_name);
    });
}

std::wstring MainWindow::RenameActiveFileTo(const std::wstring& name) {
    Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return core::tr(L"The file could not be renamed.");
    }
    if (name.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) {
        return core::tr(L"The file name contains characters that aren't allowed.");
    }
    if (name == L"." || name == L"..") {
        return core::tr(L"The file name is not valid.");
    }
    const std::wstring folder = core::parent_path(tab->path);
    const std::wstring new_path = join_path(folder, name);
    if (paths_equal(new_path, tab->path)) {
        return {};
    }
    if (GetFileAttributesW(new_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return core::tr(L"A file with that name already exists.");
    }
    const std::wstring old_path = tab->path;
    if (MoveFileW(old_path.c_str(), new_path.c_str()) == FALSE) {
        return core::tr(L"The file could not be renamed.");
    }
    for (std::wstring& file : tab->folder_files) {
        if (paths_equal(file, old_path)) {
            file = new_path;
        }
    }
    tab->path = new_path;
    tab->title = name;
    MovePlaybackPosition(old_path, new_path);
    LoadActiveTab();
    StartFolderScan();
    UpdateTabs();
    UpdateWindowTitle();
    SaveSession();
    ShowStatus(core::tr(L"Renamed to {}", { name }));
    return {};
}

void MainWindow::ConfirmDeleteActiveFile() {
    const Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return;
    }
    const std::wstring name = core::file_name(tab->path);
    dialog_.SetTheme(theme_);
    dialog_.ShowConfirm(core::tr(L"Move to Recycle Bin?"),
                        name + L"\n" + core::tr(L"This file will be moved to the Recycle Bin."),
                        core::tr(L"Move to Recycle Bin"), true, [this] { DeleteActiveFile(); });
}

void MainWindow::DeleteActiveFile() {
    const Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return;
    }
    const std::wstring deleted_path = tab->path;
    std::wstring from = deleted_path;
    from.push_back(L'\0');
    SHFILEOPSTRUCTW operation{};
    operation.hwnd = window_;
    operation.wFunc = FO_DELETE;
    operation.pFrom = from.c_str();
    operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    const int result = SHFileOperationW(&operation);
    if (result != 0 || operation.fAnyOperationsAborted != FALSE) {
        ShowError(core::tr(L"Move to Recycle Bin"),
                  core::tr(L"The file could not be moved to the Recycle Bin."));
        return;
    }
    CloseTab(active_tab_);
    ForgetPlaybackPosition(deleted_path);
    ShowStatus(core::tr(L"Moved to Recycle Bin"));
    StartFolderScan();
    SaveSession();
}

void MainWindow::CopyActivePathToClipboard() {
    const Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return;
    }
    if (OpenClipboard(window_) != FALSE) {
        EmptyClipboard();
        const std::size_t bytes = (tab->path.size() + 1) * sizeof(wchar_t);
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (memory != nullptr) {
            void* destination = GlobalLock(memory);
            if (destination != nullptr) {
                std::memcpy(destination, tab->path.c_str(), bytes);
                GlobalUnlock(memory);
                SetClipboardData(CF_UNICODETEXT, memory);
            }
        }
        CloseClipboard();
        ShowStatus(core::tr(L"Copied path"));
    }
}

void MainWindow::OpenActiveFileWith() {
    const Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return;
    }
    OPENASINFO info{};
    info.pcszFile = tab->path.c_str();
    info.oaifInFlags = OAIF_ALLOW_REGISTRATION | OAIF_EXEC;
    SHOpenWithDialog(window_, &info);
}

void MainWindow::SaveSession() {
    if (!options_.screenshot_path.empty() || window_ == nullptr) {
        return;
    }
    RECT rect{};
    if (fullscreen_) {
        rect = restore_rect_;
    } else {
        GetWindowRect(window_, &rect);
    }
    if (rect.right > rect.left && rect.bottom > rect.top) {
        settings_.has_window_position = true;
        settings_.window_x = rect.left;
        settings_.window_y = rect.top;
        settings_.window_width = rect.right - rect.left;
        settings_.window_height = rect.bottom - rect.top;
    }
    settings_.maximized = IsZoomed(window_) != FALSE;
    settings_.tabs.clear();
    for (const Tab& tab : tabs_) {
        settings_.tabs.push_back(tab.path);
    }
    settings_.active_tab = static_cast<int>(active_tab_);
    core::save_settings(settings_path_, settings_);
}

void MainWindow::RestoreSession() {
    if (settings_.tabs.empty()) {
        return;
    }
    for (const std::wstring& path : settings_.tabs) {
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES ||
            !core::is_supported_media(path)) {
            continue;
        }
        Tab tab;
        tab.path = path;
        tab.title = core::file_name(path);
        tab.kind = core::media_kind_for_path(path);
        tab.speed = settings_.speed;
        tab.loop = settings_.loop;
        tab.position = SavedPlaybackPosition(path);
        tabs_.push_back(std::move(tab));
    }
    if (tabs_.empty()) {
        return;
    }
    active_tab_ = std::min<std::size_t>(
        static_cast<std::size_t>(std::max(0, settings_.active_tab)), tabs_.size() - 1);
    const Tab& active = tabs_[active_tab_];
    resume_hint_seconds_ =
        PlayerUsable() && core::is_time_based(active.kind) ? active.position : 0.0;
    LoadActiveTab();
}

void MainWindow::SaveWindowPlacement() {
    SaveSession();
}

void MainWindow::CaptureWindowToPng(const std::wstring& path) {
    RECT client{};
    GetClientRect(window_, &client);
    const int width = std::max(1L, client.right - client.left);
    const int height = std::max(1L, client.bottom - client.top);

    HDC window_dc = GetDC(window_);
    if (window_dc == nullptr) {
        return;
    }
    HDC memory_dc = CreateCompatibleDC(window_dc);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(window_dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap == nullptr || bits == nullptr) {
        DeleteDC(memory_dc);
        ReleaseDC(window_, window_dc);
        return;
    }
    HGDIOBJ previous = SelectObject(memory_dc, bitmap);
    if (PrintWindow(window_, memory_dc, PW_CLIENTONLY | PW_RENDERFULLCONTENT) == FALSE) {
        BitBlt(memory_dc, 0, 0, width, height, window_dc, 0, 0, SRCCOPY);
    }
    GdiFlush();

    ComPtr<IWICImagingFactory> factory;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(factory.GetAddressOf()));
    if (factory) {
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        if (SUCCEEDED(factory->CreateStream(stream.GetAddressOf())) &&
            SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
            SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr,
                                             encoder.GetAddressOf())) &&
            SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
            SUCCEEDED(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr)) &&
            frame && SUCCEEDED(frame->Initialize(nullptr))) {
            frame->SetSize(static_cast<UINT>(width), static_cast<UINT>(height));
            WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
            frame->SetPixelFormat(&format);
            frame->WritePixels(static_cast<UINT>(height), static_cast<UINT>(width) * 4,
                               static_cast<UINT>(width) * 4 * static_cast<UINT>(height),
                               static_cast<BYTE*>(bits));
            frame->Commit();
            encoder->Commit();
        }
    }

    SelectObject(memory_dc, previous);
    DeleteObject(bitmap);
    DeleteDC(memory_dc);
    ReleaseDC(window_, window_dc);
}

void MainWindow::ShowStatus(std::wstring message) {
    status_message_ = std::move(message);
    status_started_ = GetTickCount();
    SetTimer(window_, kStatusTimer, kStatusDurationMs, nullptr);
    InvalidateAll();
    uia_.NotifyLiveRegion();
}

void MainWindow::Announce(std::wstring message) {
    if (message.empty() || message == announcement_) {
        return;
    }
    announcement_ = std::move(message);
    uia_.NotifyLiveRegion(L"announce");
}

void MainWindow::AnnounceMenuSelection() {
    const int selected = menu_.selected_index();
    if (selected < 0 || static_cast<std::size_t>(selected) >= menu_.item_count()) {
        return;
    }
    const MenuItem& item = menu_.item(static_cast<std::size_t>(selected));
    std::wstring text = item.label;
    if (!item.shortcut.empty()) {
        text += L", " + item.shortcut;
    }
    if (item.checked) {
        text += L", " + core::tr(L"Selected");
    }
    Announce(std::move(text));
}

void MainWindow::AnnounceTransportSelection() {
    if (!transport_.popup_open()) {
        return;
    }
    const std::vector<ui::TransportPopupItem> items = transport_.popup_items();
    const int hovered = transport_.popup_hovered_index();
    if (hovered < 0 || static_cast<std::size_t>(hovered) >= items.size()) {
        return;
    }
    const ui::TransportPopupItem& item = items[static_cast<std::size_t>(hovered)];
    std::wstring text = item.label;
    if (!item.detail.empty()) {
        text += L", " + item.detail;
    }
    if (item.selected) {
        text += L", " + core::tr(L"Selected");
    }
    Announce(std::move(text));
}

void MainWindow::ShowError(std::wstring title, std::wstring detail) {
    ShowStatus(std::move(title));
    if (Tab* tab = ActiveTab()) {
        tab->error = std::move(detail);
    }
    InvalidateAll();
}

void MainWindow::OpenDefaultAppsForViewer() {
    wchar_t module[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, module, MAX_PATH);
    std::wstring error;
    const bool ok = platform::register_shell_integration(
        module, core::tr(L"Open with UnforgettableView"),
        core::tr(L"Open folder in UnforgettableView"), error);
    if (!ok) {
        ShowStatus(error.empty() ? core::tr(L"Windows could not record the file handler.")
                                 : error);
    }
    platform::open_default_apps_settings();
}

void MainWindow::ConfirmApplyDefaults() {
    if (window_ == nullptr || dialog_.open() || help_.open()) {
        return;
    }
    const std::wstring count =
        std::to_wstring(platform::supported_extensions().size());
    dialog_.SetTheme(theme_);
    dialog_.ShowConfirm(
        core::tr(L"Set UnforgettableView as default"),
        core::tr(L"UnforgettableView will open {} photo, video, GIF and audio file types. "
                 L"You can undo this from the More menu.",
                 { count }),
        core::tr(L"Set as default"), false, [this] { StartDefaultsOperation(false); },
        core::tr(L"Cancel"),
        core::tr(L"Windows has no supported bulk switch, so UnforgettableView records and "
                 L"verifies the same per-user choices Windows keeps. A major update may "
                 L"reset them."));
}

void MainWindow::ConfirmRestoreDefaults() {
    if (window_ == nullptr || dialog_.open() || help_.open()) {
        return;
    }
    const std::wstring count =
        std::to_wstring(platform::supported_extensions().size());
    dialog_.SetTheme(theme_);
    dialog_.ShowConfirm(
        core::tr(L"Restore previous defaults"),
        core::tr(L"UnforgettableView will stop being the default for {} file types, and "
                 L"the apps you used before will open them again.",
                 { count }),
        core::tr(L"Restore"), false, [this] { StartDefaultsOperation(true); },
        core::tr(L"Cancel"),
        core::tr(L"Only the choices saved the last time you set all file types are "
                 L"restored."));
}

void MainWindow::StartDefaultsOperation(bool restore) {
    if (window_ == nullptr) {
        return;
    }
    if (defaults_busy_) {
        ShowStatus(core::tr(restore ? L"Restoring default apps…" : L"Applying default apps…"));
        return;
    }
    if (defaults_thread_.joinable()) {
        defaults_thread_.join();
    }
    defaults_busy_ = true;
    ShowStatus(core::tr(restore ? L"Restoring default apps…" : L"Applying default apps…"));

    const HWND window = window_;
    defaults_thread_ = std::thread([window, restore] {
        platform::DefaultsReport report;
        if (restore) {
            report = platform::restore_previous_defaults();
        } else {
            wchar_t module[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, module, MAX_PATH);
            std::wstring registration_error;
            const bool registered = platform::register_shell_integration(
                module, core::tr(L"Open with UnforgettableView"),
                core::tr(L"Open folder in UnforgettableView"), registration_error);
            if (!registered) {
                report.total =
                    static_cast<int>(platform::supported_extensions().size());
                std::wstring reason;
                report.supported = platform::defaults_supported(reason);
                report.error = registration_error.empty()
                                   ? core::tr(L"Windows could not record the file handler.")
                                   : registration_error;
            } else {
                report = platform::apply_defaults_for_all();
            }
        }
        auto* payload = new platform::DefaultsReport(std::move(report));
        if (PostMessageW(window, kDefaultsAppliedMessage, restore ? 1 : 0,
                         reinterpret_cast<LPARAM>(payload)) == FALSE) {
            delete payload;
        }
    });
}

void MainWindow::OnDefaultsApplied(platform::DefaultsReport* raw, bool restore) {
    const std::unique_ptr<platform::DefaultsReport> report(raw);
    defaults_busy_ = false;
    if (report == nullptr) {
        return;
    }
    defaults_backup_available_ = platform::has_previous_defaults();

    if (!report->failed_extensions.empty()) {
        const std::wstring failed =
            std::to_wstring(report->failed_extensions.size());
        const std::wstring total = std::to_wstring(report->total);
        const std::wstring message =
            restore ? core::tr(L"Windows could not restore {} of {} file types.",
                               { failed, total })
                    : core::tr(L"Windows kept {} of {} file types for another app.",
                               { failed, total });
        if (dialog_.open() || help_.open()) {
            ShowStatus(message);
            return;
        }
        dialog_.SetTheme(theme_);
        dialog_.ShowConfirm(
            core::tr(restore ? L"Some previous defaults could not be restored"
                             : L"Some file types could not be set"),
            message, core::tr(L"Open Default apps"), false,
            [this] { OpenDefaultAppsForViewer(); }, core::tr(L"Later"),
            core::tr(L"Open Default apps to choose an app for the remaining types."));
        return;
    }

    if (!report->supported || !report->error.empty()) {
        const std::wstring message =
            report->error.empty() ? core::tr(L"Windows did not allow the change.")
                                  : report->error;
        if (dialog_.open() || help_.open()) {
            ShowStatus(message);
            return;
        }
        dialog_.SetTheme(theme_);
        dialog_.ShowConfirm(core::tr(L"Default apps"), message,
                            core::tr(L"Open Default apps"), false,
                            [this] { OpenDefaultAppsForViewer(); },
                            core::tr(L"Not now"),
                            core::tr(L"Windows controls which app opens each file type."));
        return;
    }

    const std::wstring applied = std::to_wstring(report->applied);
    const std::wstring message =
        restore ? core::tr(L"Previous defaults restored for {} file types.", { applied })
                : core::tr(L"UnforgettableView is now the default for {} file types.",
                           { applied });
    ShowStatus(message);
    Announce(message);
}

void MainWindow::ShowWelcomeGuide() {
    if (window_ == nullptr || dialog_.open() || help_.open()) {
        return;
    }
    // The guide is shown once per settings file. Record it before opening so a
    // crash or a forced kill cannot make it appear on every launch.
    settings_.welcome_seen = true;
    SaveSession();
    const std::wstring count =
        std::to_wstring(platform::supported_extensions().size());
    dialog_.SetTheme(theme_);
    dialog_.ShowConfirm(
        core::tr(L"Make UnforgettableView your default"),
        core::tr(L"Set UnforgettableView to open your photos, videos, GIFs and audio in "
                 L"one step. It will become the default for {} file types, and you can "
                 L"undo it at any time.",
                 { count }),
        core::tr(L"Set as default"), false, [this] { StartDefaultsOperation(false); },
        core::tr(L"Not now"),
        core::tr(L"Windows has no supported bulk switch, so UnforgettableView records and "
                 L"verifies the same per-user choices Windows keeps. A major update may "
                 L"reset them."));
}

void MainWindow::InvalidateAll() {
    if (window_ != nullptr) {
        InvalidateRect(window_, nullptr, FALSE);
    }
}

void MainWindow::InvalidateContent() {
    if (window_ != nullptr) {
        InvalidateRect(window_, nullptr, FALSE);
    }
}

RECT MainWindow::UiaScreenRect(D2D1_RECT_F rect) const {
    POINT origin{ 0, 0 };
    if (window_ != nullptr) {
        ClientToScreen(window_, &origin);
    }
    const float scale = DipScale();
    RECT result{};
    result.left = origin.x + static_cast<LONG>(std::lround(rect.left * scale));
    result.top = origin.y + static_cast<LONG>(std::lround(rect.top * scale));
    result.right = origin.x + static_cast<LONG>(std::lround(rect.right * scale));
    result.bottom = origin.y + static_cast<LONG>(std::lround(rect.bottom * scale));
    return result;
}

std::vector<ui::UiaElement> MainWindow::BuildUiaElements() {
    std::vector<ui::UiaElement> elements;
    auto add = [&](std::wstring key, std::wstring name, ui::UiaRole role,
                   D2D1_RECT_F rect) -> bool {
        if (rect_width(rect) <= 0.0f || rect_height(rect) <= 0.0f) {
            return false;
        }
        ui::UiaElement element;
        element.has_focus = key == uia_focus_key_;
        element.key = std::move(key);
        element.name = std::move(name);
        element.role = role;
        element.bounds = UiaScreenRect(rect);
        elements.push_back(std::move(element));
        return true;
    };
    auto add_button = [&](std::wstring key, std::wstring name, D2D1_RECT_F rect,
                          bool enabled = true) {
        if (add(std::move(key), std::move(name), ui::UiaRole::Button, rect)) {
            elements.back().enabled = enabled;
        }
    };

    const Tab* tab = ActiveTab();

    if (!fullscreen_) {
        add_button(L"title.minimize", core::tr(L"Minimize"), title_bar_.minimize_rect());
        add_button(L"title.maximize",
                   core::tr(IsZoomed(window_) != FALSE ? L"Restore" : L"Maximize"),
                   title_bar_.maximize_rect());
        add_button(L"title.close", core::tr(L"Close"), title_bar_.close_rect());

        for (std::size_t index = 0; index < tabs_.size(); ++index) {
            const std::wstring& path = tabs_[index].path;
            if (add(L"tab:" + path, tabs_[index].title, ui::UiaRole::TabItem,
                    tab_strip_.tab_rect(index))) {
                elements.back().selected = index == active_tab_;
                elements.back().offscreen = !tab_strip_.tab_visible(index);
                elements.back().help = core::friendly_type_name(path);
            }
            if (add(L"tabclose:" + path, core::tr(L"Close tab"), ui::UiaRole::Button,
                    tab_strip_.close_rect(index))) {
                elements.back().offscreen = !tab_strip_.tab_visible(index);
                elements.back().help = tabs_[index].title;
            }
        }
        add_button(L"tab.new", core::tr(L"New tab"), tab_strip_.new_tab_rect());

        const auto add_toolbar = [&](std::wstring key, std::wstring name,
                                     ToolbarAction action) {
            bool enabled = false;
            const D2D1_RECT_F rect = toolbar_.action_bounds(action, &enabled);
            add_button(std::move(key), std::move(name), rect, enabled);
        };
        add_toolbar(L"toolbar.open", core::tr(L"Open file"), ToolbarAction::Open);
        add_toolbar(L"toolbar.previous", core::tr(L"Previous file"),
                    ToolbarAction::Previous);
        add_toolbar(L"toolbar.next", core::tr(L"Next file"), ToolbarAction::Next);
        add_toolbar(L"toolbar.grid", core::tr(L"Grid"), ToolbarAction::ToggleGrid);
        add_toolbar(L"toolbar.fit", core::tr(L"Fit"), ToolbarAction::Fit);
        add_toolbar(L"toolbar.actual", core::tr(L"Actual size"), ToolbarAction::ActualSize);
        add_toolbar(L"toolbar.rotate", core::tr(L"Rotate"), ToolbarAction::Rotate);
        add_toolbar(L"toolbar.slideshow",
                    core::tr(slideshow_active_ ? L"Stop slideshow" : L"Slideshow"),
                    ToolbarAction::ToggleSlideshow);
        add_toolbar(L"toolbar.info", core::tr(L"Info"), ToolbarAction::ToggleInfo);
        add_toolbar(L"toolbar.more", core::tr(L"More"), ToolbarAction::More);
        add_toolbar(L"toolbar.reveal", core::tr(L"Show in Explorer"),
                    ToolbarAction::Reveal);
    }

    if (grid_visible_ && tab != nullptr) {
        const D2D1_RECT_F area = MediaRect();
        const int max_scroll = GridMaxScroll();
        if (max_scroll > 0 && add(L"grid", core::tr(L"Files"), ui::UiaRole::Scroll, area)) {
            elements.back().scrollable = true;
            elements.back().scroll_percent =
                100.0 * static_cast<double>(grid_scroll_) / static_cast<double>(max_scroll);
            elements.back().view_size =
                100.0 * static_cast<double>(rect_height(area)) /
                static_cast<double>(rect_height(area) + max_scroll);
            elements.back().step = 5.0;
            elements.back().large_step = std::max(1.0, elements.back().view_size);
            elements.back().automation_id = L"grid";
            elements.back().help = core::tr(L"Files in this folder");
        }
        for (std::size_t index = 0; index < tab->folder_files.size(); ++index) {
            const D2D1_RECT_F tile = GridTileRect(static_cast<int>(index));
            if (tile.bottom < area.top || tile.top > area.bottom ||
                tile.right < area.left || tile.left > area.right) {
                continue;
            }
            const std::wstring& path = tab->folder_files[index];
            if (add(L"grid:" + path, core::file_name(path), ui::UiaRole::ListItem, tile)) {
                elements.back().selected =
                    static_cast<int>(index) == selected_grid_index_;
                elements.back().help = core::friendly_type_name(path);
            }
        }
    } else if (tab == nullptr) {
        add_button(L"empty.open", core::tr(L"Open file"), empty_open_rect_);
    } else {
        const D2D1_RECT_F media = MediaRect();
        if (add(L"media", tab->title, ui::UiaRole::Pane, media)) {
            elements.back().help = core::friendly_type_name(tab->path);
            elements.back().automation_id = L"media";
        }
        if (!tab->error.empty()) {
            const float center_y = (media.top + media.bottom) * 0.5f;
            const D2D1_RECT_F error_rect =
                D2D1::RectF(media.left, center_y - 24.0f, media.right, center_y + 60.0f);
            if (add(L"error", tab->error, ui::UiaRole::Text, error_rect)) {
                elements.back().help = core::tr(L"This file can't be opened");
                elements.back().focusable = false;
            }
            add_button(L"error.open", core::tr(L"Open file"), error_open_rect_);
        }
        if (tab->kind == core::MediaKind::Audio && waveform_.valid &&
            !waveform_.peaks.empty() && paths_equal(waveform_path_, tab->path)) {
            const D2D1_RECT_F plot = AudioPlotRect(media);
            if (add(L"waveform", core::tr(L"Audio waveform"), ui::UiaRole::Slider, plot)) {
                const media::PlayerSnapshot& snapshot = player_.state();
                elements.back().minimum = 0.0;
                elements.back().maximum = waveform_.duration;
                elements.back().value =
                    snapshot.duration > 0.0 ? snapshot.position : 0.0;
                elements.back().step = waveform_.duration / 100.0;
                elements.back().large_step = waveform_.duration / 10.0;
                elements.back().help = core::tr(L"Playback position");
            }
        }
    }

    if (menu_.open()) {
        for (std::size_t index = 0; index < menu_.item_count(); ++index) {
            const MenuItem& item = menu_.item(index);
            const D2D1_RECT_F rect = menu_.item_screen_rect(index);
            ui::UiaElement element;
            element.key = L"menu." + std::to_wstring(index);
            element.name = item.label;
            element.role = item.header ? ui::UiaRole::Text : ui::UiaRole::Button;
            element.bounds = { static_cast<LONG>(rect.left), static_cast<LONG>(rect.top),
                               static_cast<LONG>(rect.right),
                               static_cast<LONG>(rect.bottom) };
            element.enabled = item.enabled;
            element.focusable = item.enabled && !item.header;
            element.has_focus = static_cast<int>(index) == menu_.selected_index();
            std::wstring help = item.checked ? core::tr(L"Selected") : std::wstring();
            if (!item.shortcut.empty()) {
                const std::wstring hint =
                    core::tr(L"Shortcut: {}", { item.shortcut });
                help = help.empty() ? hint : help + L", " + hint;
            }
            element.help = std::move(help);
            elements.push_back(std::move(element));
        }
    }

    if (TransportVisible()) {
        const TransportState state = MakeTransportState();
        add_button(L"transport.play", core::tr(state.playing ? L"Pause" : L"Play"),
                   transport_.play_rect(), state.loaded);
        add_button(L"transport.stepback", core::tr(L"Step back"),
                   transport_.step_back_rect(), state.loaded);
        add_button(L"transport.stepforward", core::tr(L"Step forward"),
                   transport_.step_forward_rect(), state.loaded);

        if (add(L"transport.timeline", core::tr(L"Timeline"), ui::UiaRole::Slider,
                transport_.timeline_rect())) {
            elements.back().minimum = 0.0;
            elements.back().maximum = state.duration;
            elements.back().value = state.position;
            elements.back().step = state.duration > 0.0 ? state.duration / 100.0 : 1.0;
            elements.back().large_step = 10.0;
            elements.back().enabled = state.loaded && state.duration > 0.0;
            elements.back().help = core::tr(L"Playback position");
        }
        if (add(L"transport.speed", core::tr(L"Speed"), ui::UiaRole::Slider,
                transport_.speed_rect())) {
            elements.back().minimum = -8.0;
            elements.back().maximum = 8.0;
            elements.back().value = std::abs(state.speed) > 0.0 ? state.speed : 1.0;
            elements.back().step = 0.1;
            elements.back().large_step = 1.0;
        }
        if (add(L"transport.volume", core::tr(L"Volume"), ui::UiaRole::Slider,
                transport_.volume_rect())) {
            elements.back().minimum = 0.0;
            elements.back().maximum = 100.0;
            elements.back().value = state.volume;
            elements.back().step = 1.0;
            elements.back().large_step = 10.0;
        }
        if (add(L"transport.mute",
                core::tr(state.muted ? L"Unmute" : L"Mute"), ui::UiaRole::Toggle,
                transport_.mute_rect())) {
            elements.back().toggled = state.muted;
            elements.back().enabled = state.has_audio;
        }
        if (add(L"transport.loop", core::tr(L"Loop"), ui::UiaRole::Toggle,
                transport_.loop_rect())) {
            elements.back().toggled = state.loop;
        }
        if (add(L"transport.ab", core::tr(L"Loop A-B"), ui::UiaRole::Toggle,
                transport_.marker_rect())) {
            elements.back().enabled = state.loaded && state.duration > 0.0;
            elements.back().toggled = state.ab_a >= 0.0;
            if (state.ab_a >= 0.0) {
                const double end =
                    state.ab_b > state.ab_a ? state.ab_b : state.duration;
                elements.back().help =
                    core::tr(L"A-B loop from {} to {}",
                             { core::format_timecode(state.ab_a),
                               core::format_timecode(end) });
            } else {
                elements.back().help = core::tr(L"No A-B loop");
            }
        }
        add_button(L"transport.audio", core::tr(L"Audio track"), transport_.audio_rect(),
                   state.has_audio || !state.audio_tracks.empty());
        add_button(L"transport.chapters", core::tr(L"Chapters"), transport_.chapters_rect(),
                   !state.chapters.empty());
        add_button(L"transport.subtitles", core::tr(L"Subtitles"),
                   transport_.subtitles_rect(), state.loaded);
        add_button(L"transport.fullscreen",
                   core::tr(state.fullscreen ? L"Exit fullscreen" : L"Fullscreen"),
                   transport_.fullscreen_rect());
        if (transport_.popup_open()) {
            const std::vector<ui::TransportPopupItem> items = transport_.popup_items();
            for (std::size_t index = 0; index < items.size(); ++index) {
                std::wstring name = items[index].label;
                if (!items[index].detail.empty()) {
                    name += L" \u00B7 " + items[index].detail;
                }
                if (add(L"transport.popup." + std::to_wstring(index), std::move(name),
                        ui::UiaRole::Button, items[index].rect)) {
                    elements.back().selected = items[index].selected;
                }
            }
        }
    }

    if (!fullscreen_ && info_visible_ && tab != nullptr) {
        const D2D1_RECT_F media = MediaRect();
        const D2D1_RECT_F info = D2D1::RectF(media.right, media.top, renderer_.width(),
                                             ContentRect().bottom);
        if (add(L"info", InfoPanelText(), ui::UiaRole::Text, info)) {
            elements.back().automation_id = L"info";
            elements.back().focusable = false;
        }
    }

    if (!announcement_.empty() &&
        add(L"announce", announcement_, ui::UiaRole::Text,
            D2D1::RectF(0.0f, 0.0f, 1.0f, 1.0f))) {
        elements.back().focusable = false;
        elements.back().automation_id = L"announce";
    }

    if (!fullscreen_) {
        if (add(L"status", StatusBarText(), ui::UiaRole::Text,
                D2D1::RectF(0.0f, renderer_.height() - ui::kStatusBarHeight,
                            renderer_.width(), renderer_.height()))) {
            elements.back().focusable = false;
        }
    }

    return elements;
}

void MainWindow::InvokeUia(std::wstring_view key) {
    if (key.starts_with(L"menu.")) {
        std::size_t index = 0;
        for (const wchar_t character : key.substr(5)) {
            if (character < L'0' || character > L'9' || index > 1000) {
                return;
            }
            index = index * 10 + static_cast<std::size_t>(character - L'0');
        }
        menu_.ActivateItem(index);
        InvalidateAll();
        return;
    }
    if (key == L"title.minimize") {
        ShowWindow(window_, SW_MINIMIZE);
        return;
    }
    if (key == L"title.maximize") {
        ShowWindow(window_, IsZoomed(window_) != FALSE ? SW_RESTORE : SW_MAXIMIZE);
        return;
    }
    if (key == L"title.close") {
        PostMessageW(window_, WM_CLOSE, 0, 0);
        return;
    }
    if (key == L"tab.new") {
        OpenFileDialog(true);
        return;
    }
    if (key.starts_with(L"tabclose:")) {
        const std::wstring_view path = key.substr(9);
        for (std::size_t index = 0; index < tabs_.size(); ++index) {
            if (tabs_[index].path == path) {
                CloseTab(index);
                return;
            }
        }
        return;
    }
    if (key.starts_with(L"tab:")) {
        const std::wstring_view path = key.substr(4);
        for (std::size_t index = 0; index < tabs_.size(); ++index) {
            if (tabs_[index].path == path) {
                ActivateTab(index);
                return;
            }
        }
        return;
    }
    if (key.starts_with(L"grid:")) {
        GoToFile(std::wstring(key.substr(5)));
        return;
    }
    if (key == L"empty.open" || key == L"error.open") {
        OpenFileDialog(false);
        return;
    }
    if (key == L"toolbar.open") {
        RunToolbarAction(ToolbarAction::Open);
    } else if (key == L"toolbar.previous") {
        RunToolbarAction(ToolbarAction::Previous);
    } else if (key == L"toolbar.next") {
        RunToolbarAction(ToolbarAction::Next);
    } else if (key == L"toolbar.grid") {
        RunToolbarAction(ToolbarAction::ToggleGrid);
    } else if (key == L"toolbar.fit") {
        RunToolbarAction(ToolbarAction::Fit);
    } else if (key == L"toolbar.actual") {
        RunToolbarAction(ToolbarAction::ActualSize);
    } else if (key == L"toolbar.rotate") {
        RunToolbarAction(ToolbarAction::Rotate);
    } else if (key == L"toolbar.slideshow") {
        RunToolbarAction(ToolbarAction::ToggleSlideshow);
    } else if (key == L"toolbar.info") {
        RunToolbarAction(ToolbarAction::ToggleInfo);
    } else if (key == L"toolbar.more") {
        RunToolbarAction(ToolbarAction::More);
    } else if (key == L"toolbar.reveal") {
        RunToolbarAction(ToolbarAction::Reveal);
    } else if (key == L"transport.play") {
        TogglePlayback();
    } else if (key == L"transport.stepback") {
        if (PlayerUsable()) {
            player_.FrameStep(false);
            InvalidateAll();
        }
    } else if (key == L"transport.stepforward") {
        if (PlayerUsable()) {
            player_.FrameStep(true);
            InvalidateAll();
        }
    } else if (key == L"transport.ab") {
        CycleAbLoop();
    } else if (key == L"transport.audio") {
        transport_.OpenAudioPopup();
        InvalidateAll();
    } else if (key == L"transport.chapters") {
        transport_.OpenChapterPopup();
        InvalidateAll();
    } else if (key == L"transport.subtitles") {
        transport_.OpenSubtitlePopup();
        InvalidateAll();
    } else if (key.starts_with(L"transport.popup.")) {
        const std::size_t index =
            static_cast<std::size_t>(_wtoi(std::wstring(key.substr(16)).c_str()));
        if (transport_.ActivatePopupItem(index)) {
            InvalidateAll();
        }
    } else if (key == L"transport.fullscreen") {
        ToggleFullscreen();
    }
}

void MainWindow::SetUiaValue(std::wstring_view key, double value) {
    if (key == L"grid") {
        const int max_scroll = GridMaxScroll();
        grid_scroll_ = std::clamp(
            static_cast<int>(std::lround(static_cast<double>(max_scroll) *
                                         std::clamp(value, 0.0, 100.0) / 100.0)),
            0, max_scroll);
        InvalidateAll();
        return;
    }
    if (key == L"waveform" || key == L"transport.timeline") {
        SeekPlayerTo(value, true);
        return;
    }
    if (key == L"transport.volume") {
        SetActiveVolume(value);
        return;
    }
    if (key == L"transport.speed") {
        if (std::abs(value) < 0.05) {
            return;
        }
        SetActiveSpeed(value);
    }
}

void MainWindow::SetUiaToggle(std::wstring_view key, bool value) {
    if (key == L"transport.loop") {
        SetActiveLoop(value);
        return;
    }
    if (key == L"transport.mute" && PlayerUsable()) {
        player_.SetMuted(value);
        InvalidateAll();
    }
}

void MainWindow::FocusUia(std::wstring_view key) {
    uia_focus_key_ = std::wstring(key);
    if (key.starts_with(L"tab:")) {
        const std::wstring_view path = key.substr(4);
        for (std::size_t index = 0; index < tabs_.size(); ++index) {
            if (tabs_[index].path == path) {
                ActivateTab(index);
                break;
            }
        }
    } else if (key.starts_with(L"grid:")) {
        const std::wstring path(key.substr(5));
        Tab* tab = ActiveTab();
        if (tab != nullptr) {
            for (std::size_t index = 0; index < tab->folder_files.size(); ++index) {
                if (paths_equal(tab->folder_files[index], path)) {
                    selected_grid_index_ = static_cast<int>(index);
                    ScrollGridToSelection();
                    break;
                }
            }
        }
    }
    SetFocus(window_);
    InvalidateAll();
}

D2D1_RECT_F MainWindow::ContentRect() const {
    if (fullscreen_) {
        return D2D1::RectF(0.0f, 0.0f, renderer_.width(), renderer_.height());
    }
    const float top = ui::kTitleBarHeight + ui::kToolbarHeight;
    const float bottom = renderer_.height() - ui::kStatusBarHeight;
    return D2D1::RectF(0.0f, top, renderer_.width(), std::max(top, bottom));
}

D2D1_RECT_F MainWindow::MediaRect() const {
    D2D1_RECT_F content = ContentRect();
    if (!fullscreen_ && info_visible_ && !tabs_.empty()) {
        content.right = std::max(content.left, content.right - ui::kInfoPanelWidth);
    }
    if (TransportVisible()) {
        content.bottom = std::max(content.top, content.bottom - ui::kTransportHeight);
    }
    return content;
}

D2D1_RECT_F MainWindow::AudioPlotRect(D2D1_RECT_F area) const {
    if (rect_width(area) < 280.0f || rect_height(area) < 220.0f) {
        return {};
    }
    const float center_x = (area.left + area.right) * 0.5f;
    const float panel_width = std::min(rect_width(area) - 96.0f, 720.0f);
    const float panel_height = 168.0f;
    const float block_height = panel_height + 78.0f;
    const float top =
        area.top + std::max(24.0f, (rect_height(area) - block_height) * 0.5f - 12.0f);
    const D2D1_RECT_F panel =
        D2D1::RectF(center_x - panel_width * 0.5f, top + 64.0f,
                    center_x + panel_width * 0.5f, top + 64.0f + panel_height);
    const D2D1_RECT_F inner = inset(panel, 26.0f, 18.0f);
    return D2D1::RectF(inner.left, inner.top + 26.0f, inner.right, inner.bottom - 2.0f);
}

D2D1_RECT_F MainWindow::TransportRect() const {
    if (!TransportVisible()) {
        return {};
    }
    D2D1_RECT_F content = ContentRect();
    if (!fullscreen_ && info_visible_ && !tabs_.empty()) {
        content.right = std::max(content.left, content.right - ui::kInfoPanelWidth);
    }
    const float top = std::max(content.top, content.bottom - ui::kTransportHeight);
    return D2D1::RectF(content.left, top, content.right, content.bottom);
}

bool MainWindow::TransportVisible() const {
    return IsTimeBased() && !grid_visible_ && !tabs_.empty();
}

bool MainWindow::PlayerUsable() const {
    return player_ready_ && player_.ready();
}

TransportState MainWindow::MakeTransportState() const {
    TransportState state;
    state.fullscreen = fullscreen_;
    if (!PlayerUsable()) {
        state.volume = settings_.volume;
        if (const Tab* tab = ActiveTab()) {
            state.speed = tab->speed;
            state.loop = tab->loop;
        }
        return state;
    }
    const media::PlayerSnapshot& snapshot = player_.state();
    state.loaded = snapshot.loaded;
    state.playing = snapshot.playing;
    state.paused = snapshot.paused;
    state.seeking = snapshot.seeking || player_scrubbing_;
    state.has_video = snapshot.has_video;
    state.has_audio = snapshot.has_audio;
    state.muted = snapshot.muted;
    state.loop = snapshot.loop;
    state.position = snapshot.position;
    state.duration = snapshot.duration;
    state.speed = snapshot.speed;
    state.volume = snapshot.volume;
    state.ab_a = snapshot.ab_a;
    state.ab_b = snapshot.ab_b;
    state.error = snapshot.error;
    for (const media::PlayerTrack& track : snapshot.audio_tracks) {
        state.audio_tracks.push_back({ track.id, track.title, track.selected });
    }
    for (const media::PlayerTrack& track : snapshot.subtitle_tracks) {
        state.subtitle_tracks.push_back({ track.id, track.title, track.selected });
    }
    for (std::size_t index = 0; index < snapshot.chapters.size(); ++index) {
        const media::PlayerChapter& chapter = snapshot.chapters[index];
        ui::TransportChapter row;
        row.time = chapter.time;
        row.label = chapter.title.empty()
                        ? core::tr(L"Chapter {}", { std::to_wstring(index + 1) })
                        : chapter.title;
        state.chapters.push_back(std::move(row));
    }
    for (std::size_t index = 0; index < state.chapters.size(); ++index) {
        if (snapshot.position + 0.001 >= state.chapters[index].time) {
            state.chapters[index].selected = true;
        }
        if (index + 1 < state.chapters.size() &&
            snapshot.position + 0.001 >= state.chapters[index + 1].time) {
            state.chapters[index].selected = false;
        }
    }
    if (const Tab* tab = ActiveTab(); tab != nullptr && !tab->error.empty()) {
        state.loaded = false;
        state.error = tab->error;
    }
    return state;
}

bool MainWindow::HandleGridKey(UINT key) {
    const Tab* tab = ActiveTab();
    if (tab == nullptr || tab->folder_files.empty()) {
        return false;
    }
    const int count = static_cast<int>(tab->folder_files.size());
    const int columns = GridColumns();
    int index = selected_grid_index_;
    if (index < 0 || index >= count) {
        index = std::clamp(static_cast<int>(tab->folder_index), 0, count - 1);
    }
    const D2D1_RECT_F area = MediaRect();
    const float stride = ui::kGridTileHeight + ui::kGridGutter;
    const int visible_rows = std::max(
        1, static_cast<int>(std::floor((rect_height(area) - ui::kGridSidePadding * 2.0f +
                                        ui::kGridGutter) /
                                       stride)));
    int next = index;
    switch (key) {
    case VK_LEFT:
        next = index - 1;
        break;
    case VK_RIGHT:
        next = index + 1;
        break;
    case VK_UP:
        next = index - columns;
        break;
    case VK_DOWN:
        next = index + columns;
        break;
    case VK_HOME:
        next = 0;
        break;
    case VK_END:
        next = count - 1;
        break;
    case VK_PRIOR:
        next = index - columns * visible_rows;
        break;
    case VK_NEXT:
        next = index + columns * visible_rows;
        break;
    case VK_RETURN:
        GoToFile(tab->folder_files[static_cast<std::size_t>(index)]);
        return true;
    default:
        return false;
    }
    next = std::clamp(next, 0, count - 1);
    if (next != selected_grid_index_) {
        selected_grid_index_ = next;
        ScrollGridToSelection();
    }
    InvalidateAll();
    return true;
}

void MainWindow::ScrollGridToSelection() {
    const Tab* tab = ActiveTab();
    if (tab == nullptr || selected_grid_index_ < 0 || tab->folder_files.empty()) {
        return;
    }
    const D2D1_RECT_F area = MediaRect();
    const D2D1_RECT_F tile = GridTileRect(selected_grid_index_);
    const float top = area.top + ui::kGridSidePadding;
    const float bottom = area.bottom - ui::kGridSidePadding;
    int target = grid_scroll_;
    if (tile.top < top) {
        target -= static_cast<int>(std::ceil(top - tile.top));
    } else if (tile.bottom > bottom) {
        target += static_cast<int>(std::ceil(tile.bottom - bottom));
    }
    grid_scroll_ = std::clamp(target, 0, GridMaxScroll());
}

int MainWindow::GridColumns() const {
    const D2D1_RECT_F area = MediaRect();
    const float available = std::max(0.0f, rect_width(area) - ui::kGridSidePadding * 2.0f);
    const int columns = static_cast<int>(
        std::floor((available + ui::kGridGutter) /
                   (ui::kGridTileWidth + ui::kGridGutter)));
    return std::max(1, columns);
}

D2D1_RECT_F MainWindow::GridTileRect(int index) const {
    const D2D1_RECT_F area = MediaRect();
    const int columns = GridColumns();
    const int row = index / columns;
    const int column = index % columns;
    const float left = area.left + ui::kGridSidePadding +
                       static_cast<float>(column) * (ui::kGridTileWidth + ui::kGridGutter);
    const float top = area.top + ui::kGridSidePadding +
                      static_cast<float>(row) * (ui::kGridTileHeight + ui::kGridGutter) -
                      static_cast<float>(grid_scroll_);
    return D2D1::RectF(left, top, left + ui::kGridTileWidth, top + ui::kGridTileHeight);
}

int MainWindow::GridMaxScroll() const {
    const Tab* tab = ActiveTab();
    if (tab == nullptr || !grid_visible_) {
        return 0;
    }
    const D2D1_RECT_F area = MediaRect();
    const int columns = GridColumns();
    const int total_rows =
        (static_cast<int>(tab->folder_files.size()) + columns - 1) / std::max(1, columns);
    const float content_height =
        static_cast<float>(total_rows) * (ui::kGridTileHeight + ui::kGridGutter) +
        ui::kGridSidePadding;
    return std::max(0, static_cast<int>(std::ceil(content_height - rect_height(area))));
}

int MainWindow::GridIndexAt(D2D1_POINT_2F point) const {
    const Tab* tab = ActiveTab();
    if (tab == nullptr || !tab->folder_loaded || tab->folder_files.empty()) {
        return -1;
    }
    const D2D1_RECT_F area = MediaRect();
    if (!contains(area, point)) {
        return -1;
    }
    const int columns = GridColumns();
    const float local_x = point.x - (area.left + ui::kGridSidePadding);
    const float local_y = point.y - (area.top + ui::kGridSidePadding) +
                          static_cast<float>(grid_scroll_);
    const float stride_x = ui::kGridTileWidth + ui::kGridGutter;
    const float stride_y = ui::kGridTileHeight + ui::kGridGutter;
    const int column = static_cast<int>(std::floor(local_x / stride_x));
    const int row = static_cast<int>(std::floor(local_y / stride_y));
    if (column < 0 || column >= columns || row < 0) {
        return -1;
    }
    const int index = row * columns + column;
    if (index < 0 || index >= static_cast<int>(tab->folder_files.size())) {
        return -1;
    }
    return index;
}

bool MainWindow::IsTimeBased() const {
    const Tab* tab = ActiveTab();
    return tab != nullptr && core::is_time_based(tab->kind);
}

float MainWindow::ImageScale(const Tab& tab, D2D1_RECT_F area) const {
    const float image_width = static_cast<float>(image_data_.width > 0 ? image_data_.width
                                                                       : 1);
    const float image_height = static_cast<float>(image_data_.height > 0 ? image_data_.height
                                                                         : 1);
    const bool rotated = (tab.rotation % 180) != 0;
    const float effective_width = rotated ? image_height : image_width;
    const float effective_height = rotated ? image_width : image_height;
    if (tab.fit) {
        const D2D1_RECT_F padded = inset(area, kMediaMargin);
        const float available_width = std::max(1.0f, rect_width(padded));
        const float available_height = std::max(1.0f, rect_height(padded));
        const float scale = std::min(available_width / effective_width,
                                     available_height / effective_height);
        return std::max(0.001f, scale * tab.zoom);
    }
    return std::max(0.001f, tab.zoom / std::max(0.5f, DipScale()));
}

MainWindow::Tab* MainWindow::ActiveTab() {
    if (tabs_.empty() || active_tab_ >= tabs_.size()) {
        return nullptr;
    }
    return &tabs_[active_tab_];
}

const MainWindow::Tab* MainWindow::ActiveTab() const {
    if (tabs_.empty() || active_tab_ >= tabs_.size()) {
        return nullptr;
    }
    return &tabs_[active_tab_];
}

float MainWindow::DipScale() const {
    if (initialized_) {
        return std::max(0.5f, renderer_.dpi() / 96.0f);
    }
    UINT dpi = window_ != nullptr ? GetDpiForWindow(window_) : 96;
    if (dpi == 0) {
        dpi = 96;
    }
    return static_cast<float>(dpi) / 96.0f;
}

D2D1_POINT_2F MainWindow::ClientToDip(LPARAM lparam) const {
    const float scale = DipScale();
    return D2D1::Point2F(static_cast<float>(GET_X_LPARAM(lparam)) / scale,
                         static_cast<float>(GET_Y_LPARAM(lparam)) / scale);
}

std::wstring MainWindow::ActiveFolder() const {
    const Tab* tab = ActiveTab();
    if (tab == nullptr) {
        return settings_.last_folder;
    }
    return core::parent_path(tab->path);
}

} // namespace uf::app
