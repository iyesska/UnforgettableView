#include "app/help_dialog.h"

#include "core/text/localization.h"
#include "ui/ui_geometry.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <d2d1helper.h>
#include <windowsx.h>

namespace uf::app {
namespace {

constexpr wchar_t kHelpClass[] = L"UnforgettableViewHelp";
constexpr float kWidth = 560.0f;
constexpr float kPadding = 24.0f;
constexpr float kRadius = 10.0f;
constexpr float kButtonRadius = 7.0f;
constexpr float kButtonHeight = 34.0f;
constexpr float kButtonWidth = 92.0f;
constexpr float kBodyTop = 104.0f;
constexpr float kFooterHeight = 70.0f;
constexpr float kFooterGap = 18.0f;
constexpr float kHeadingHeight = 24.0f;
constexpr float kHeadingGap = 12.0f;
constexpr float kRowHeight = 28.0f;
constexpr float kParagraphGap = 12.0f;
constexpr float kKeyColumnWidth = 190.0f;
constexpr float kScrollStep = 48.0f;

} // namespace

HelpDialog::~HelpDialog() {
    Shutdown();
}

bool HelpDialog::Initialize(HINSTANCE instance, HWND owner, std::wstring& error) {
    owner_ = owner;
    instance_ = instance;

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DROPSHADOW;
    window_class.lpfnWndProc = &HelpDialog::WindowProc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = kHelpClass;
    if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = L"Could not register the help window class.";
        return false;
    }

    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kHelpClass,
                              L"", WS_POPUP, 0, 0, 10, 10, owner, nullptr, instance, this);
    if (window_ == nullptr) {
        error = L"Could not create the help window.";
        return false;
    }
    if (!renderer_.Initialize(window_, error)) {
        return false;
    }
    if (!uia_.Initialize(
            window_, [this] { return BuildUiaElements(); },
            [this](std::wstring_view key) { InvokeUia(key); },
            [this](std::wstring_view key, double value) { SetUiaValue(key, value); },
            [](std::wstring_view, bool) {},
            [this](std::wstring_view key) { FocusUia(key); })) {
        OutputDebugStringW(L"UnforgettableView: help UI Automation provider unavailable.\n");
    }
    ShowWindow(window_, SW_HIDE);
    return true;
}

void HelpDialog::Shutdown() {
    if (open_) {
        Close();
    }
    uia_.Detach();
    renderer_.Shutdown();
    if (window_ != nullptr && IsWindow(window_) != FALSE) {
        DestroyWindow(window_);
    }
    window_ = nullptr;
}

void HelpDialog::SetTheme(const ui::Theme& theme) {
    theme_ = theme;
    if (open_) {
        InvalidateRect(window_, nullptr, FALSE);
    }
}

bool HelpDialog::open() const noexcept {
    return open_;
}

void HelpDialog::ResetContent() {
    title_.clear();
    lead_.clear();
    rows_.clear();
    scroll_ = 0.0f;
    hovered_button_ = 0;
    pressed_button_ = 0;
}

void HelpDialog::ShowShortcuts() {
    if (window_ == nullptr) {
        return;
    }
    ResetContent();
    mode_ = Mode::Shortcuts;
    title_ = core::tr(L"Keyboard shortcuts");
    lead_ = core::tr(L"Every command, with the key that runs it.");
    BuildShortcutRows();
    SetWindowTextW(window_, title_.c_str());
    Layout();
    open_ = true;
    PositionWindow();
    SetForegroundWindow(window_);
    SetFocus(window_);
    InvalidateRect(window_, nullptr, FALSE);
}

void HelpDialog::ShowAbout(std::wstring version) {
    if (window_ == nullptr) {
        return;
    }
    ResetContent();
    mode_ = Mode::About;
    title_ = core::tr(L"About UnforgettableView");
    lead_ = core::tr(L"A native Windows viewer for images, video, GIF and audio.");
    BuildAboutRows(version);
    SetWindowTextW(window_, title_.c_str());
    Layout();
    open_ = true;
    PositionWindow();
    SetForegroundWindow(window_);
    SetFocus(window_);
    InvalidateRect(window_, nullptr, FALSE);
}

void HelpDialog::Close() {
    if (!open_) {
        return;
    }
    open_ = false;
    mode_ = Mode::None;
    EnableWindow(owner_, TRUE);
    ShowWindow(window_, SW_HIDE);
    if (owner_ != nullptr) {
        SetForegroundWindow(owner_);
    }
    ResetContent();
}

void HelpDialog::BuildShortcutRows() {
    const auto heading = [this](const wchar_t* label) {
        rows_.push_back({ core::tr(label), L"", true, false });
    };
    const auto row = [this](const wchar_t* label, const wchar_t* keys) {
        rows_.push_back({ core::tr(label), core::tr(keys), false, false });
    };

    heading(L"Playback");
    row(L"Play or pause", L"Space");
    row(L"Seek back 5 s", L"Left");
    row(L"Seek forward 5 s", L"Right");
    row(L"Step back", L",");
    row(L"Step forward", L".");
    row(L"Volume", L"Up / Down");
    row(L"Mute", L"M");
    row(L"Loop", L"L");
    row(L"Loop A-B", L"A / B");
    row(L"Chapters", L"PgUp / PgDn");
    row(L"Speed", L"− / +");
    row(L"Audio track", L"T");
    row(L"Subtitles", L"S");

    heading(L"Images");
    row(L"Previous or next file", L"Left / Right");
    row(L"Zoom", L"+ / −");
    row(L"Fit or actual size", L"0 / 1");
    row(L"Rotate", L"R");
    row(L"Slideshow", L"Space / S");

    heading(L"Files and tabs");
    row(L"Open file", L"Ctrl+O");
    row(L"Open file in a new tab", L"Ctrl+T");
    row(L"Close tab", L"Ctrl+W");
    row(L"Next or previous tab", L"Ctrl+Tab");
    row(L"Rename", L"F2");
    row(L"Move to Recycle Bin", L"Del");
    row(L"Show in Explorer", L"Ctrl+E");
    row(L"Copy path", L"Ctrl+Shift+C");
    row(L"Load subtitle", L"Ctrl+Shift+S");

    heading(L"View");
    row(L"Grid", L"G");
    row(L"Info", L"I");
    row(L"Fullscreen", L"F11");
    row(L"More", L"Ctrl+,");
    row(L"Close panel or fullscreen", L"Esc");
    row(L"Keyboard shortcuts", L"F1");

    heading(L"Mouse");
    row(L"Play or pause (video)", L"Click picture");
    row(L"Fullscreen (video)", L"Double-click picture");
    row(L"Fit or actual size (images)", L"Double-click picture");
    row(L"Zoom (images)", L"Wheel");
    row(L"Pan (images)", L"Drag");
    row(L"Seek", L"Drag timeline");
}

void HelpDialog::BuildAboutRows(std::wstring_view version) {
    rows_.push_back({ core::tr(L"Version {}", { version }), L"", false, false });
    rows_.push_back({ core::tr(L"Every frame, right where you want it."), L"", false, true });
    rows_.push_back(
        { core::tr(L"Built with Win32, Direct2D, DirectWrite, WIC and libmpv."), L"", false,
          true });
    rows_.push_back({ core::tr(L"Your files are only read, never edited."), L"", false, true });
    rows_.push_back({ core::tr(L"Press F1 for keyboard shortcuts."), L"", false, false });
}

void HelpDialog::Layout() {
    width_dip_ = kWidth;
    body_rect_ = D2D1::RectF(kPadding, kBodyTop, width_dip_ - kPadding, 10000.0f);

    const float scale = Scale();
    RECT owner_rect{};
    GetClientRect(owner_, &owner_rect);
    const float owner_height =
        static_cast<float>(owner_rect.bottom - owner_rect.top) / std::max(0.1f, scale);
    const float available = std::max(360.0f, owner_height - 48.0f);
    const float desired = kBodyTop + ContentHeight() + kFooterHeight;
    height_dip_ = std::clamp(desired, 320.0f, std::min(620.0f, available));
    body_rect_.bottom = height_dip_ - kFooterHeight;

    const float footer_top = height_dip_ - kFooterGap - kButtonHeight;
    close_rect_ = D2D1::RectF(width_dip_ - kPadding - kButtonWidth, footer_top,
                              width_dip_ - kPadding, footer_top + kButtonHeight);
}

float HelpDialog::RowHeight(const Row& row) const {
    if (row.heading) {
        return kHeadingHeight;
    }
    if (row.paragraph) {
        const float width = std::max(80.0f, body_rect_.right - body_rect_.left);
        return renderer_.measure_wrapped_text_height(row.label, width, 11.5f,
                                                     DWRITE_FONT_WEIGHT_REGULAR) +
               kParagraphGap;
    }
    return kRowHeight;
}

float HelpDialog::RowGap(const Row& row) const {
    return row.heading ? kHeadingGap : 0.0f;
}

float HelpDialog::ContentHeight() const {
    float height = 8.0f;
    for (const Row& row : rows_) {
        height += RowGap(row) + RowHeight(row);
    }
    return height;
}

float HelpDialog::MaxScroll() const {
    const float body_height = std::max(1.0f, body_rect_.bottom - body_rect_.top);
    return std::max(0.0f, ContentHeight() - body_height);
}

D2D1_RECT_F HelpDialog::RowRect(std::size_t index) const {
    float top = body_rect_.top - scroll_;
    for (std::size_t current = 0; current < rows_.size(); ++current) {
        const Row& row = rows_[current];
        top += RowGap(row);
        const float height = RowHeight(row);
        if (current == index) {
            return D2D1::RectF(body_rect_.left, top, body_rect_.right, top + height);
        }
        top += height;
    }
    return {};
}

void HelpDialog::ScrollBy(float delta) {
    const float maximum = MaxScroll();
    if (maximum <= 0.0f) {
        return;
    }
    const float next = std::clamp(scroll_ + delta, 0.0f, maximum);
    if (next == scroll_) {
        return;
    }
    scroll_ = next;
    InvalidateRect(window_, nullptr, FALSE);
}

void HelpDialog::PositionWindow() {
    const float scale = Scale();
    const UINT dpi = static_cast<UINT>(std::lround(scale * 96.0f));
    const int pixel_width = std::max(1, static_cast<int>(std::lround(width_dip_ * scale)));
    const int pixel_height = std::max(1, static_cast<int>(std::lround(height_dip_ * scale)));

    RECT owner_rect{};
    GetClientRect(owner_, &owner_rect);
    POINT origin{ 0, 0 };
    ClientToScreen(owner_, &origin);
    const int owner_width = owner_rect.right - owner_rect.left;
    const int owner_height = owner_rect.bottom - owner_rect.top;
    int x = origin.x + (owner_width - pixel_width) / 2;
    int y = origin.y + (owner_height - pixel_height) / 2;

    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    const HMONITOR handle = MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST);
    if (handle != nullptr && GetMonitorInfoW(handle, &monitor) != FALSE) {
        const int margin = static_cast<int>(std::lround(8.0f * scale));
        const int work_left = static_cast<int>(monitor.rcWork.left);
        const int work_top = static_cast<int>(monitor.rcWork.top);
        const int work_right = static_cast<int>(monitor.rcWork.right);
        const int work_bottom = static_cast<int>(monitor.rcWork.bottom);
        x = std::clamp(x, work_left + margin,
                       std::max(work_left + margin, work_right - pixel_width - margin));
        y = std::clamp(y, work_top + margin,
                       std::max(work_top + margin, work_bottom - pixel_height - margin));
    }

    const int radius = std::max(2, static_cast<int>(std::lround(kRadius * scale)));
    HRGN region = CreateRoundRectRgn(0, 0, pixel_width + 1, pixel_height + 1, radius, radius);
    SetWindowRgn(window_, region, FALSE);

    EnableWindow(owner_, FALSE);
    SetWindowPos(window_, HWND_TOPMOST, x, y, pixel_width, pixel_height, SWP_SHOWWINDOW);
    renderer_.Resize(static_cast<UINT>(pixel_width), static_cast<UINT>(pixel_height),
                     static_cast<float>(dpi));
    InvalidateRect(window_, nullptr, FALSE);
}

void HelpDialog::Paint() {
    if (!open_ || !renderer_.Begin(theme_.raised)) {
        return;
    }
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        renderer_.End();
        return;
    }

    if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border_strong)) {
        target->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(0.5f, 0.5f, width_dip_ - 0.5f, height_dip_ - 0.5f),
                              kRadius, kRadius),
            border, 1.0f);
    }

    renderer_.draw_tracked_text(L"UNFORGETTABLE VIEW",
                                D2D1::RectF(kPadding, 18.0f, width_dip_ - kPadding, 34.0f),
                                9.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_muted, 1.6f);
    renderer_.draw_text(title_,
                        D2D1::RectF(kPadding, 38.0f, width_dip_ - kPadding, 62.0f), 15.5f,
                        DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text);
    if (!lead_.empty()) {
        renderer_.draw_text(lead_,
                            D2D1::RectF(kPadding, 64.0f, width_dip_ - kPadding, 86.0f), 11.5f,
                            DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted,
                            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
                            true);
    }
    if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
        target->DrawLine(D2D1::Point2F(kPadding, kBodyTop - 8.5f),
                         D2D1::Point2F(width_dip_ - kPadding, kBodyTop - 8.5f), border, 1.0f);
    }

    renderer_.push_clip(body_rect_);
    const float keys_left = width_dip_ - kPadding - kKeyColumnWidth;
    for (std::size_t index = 0; index < rows_.size(); ++index) {
        const Row& row = rows_[index];
        const D2D1_RECT_F rect = RowRect(index);
        if (rect.bottom < body_rect_.top || rect.top > body_rect_.bottom) {
            continue;
        }
        if (row.heading) {
            renderer_.draw_tracked_text(row.label,
                                        D2D1::RectF(rect.left, rect.top, rect.right,
                                                    rect.top + kHeadingHeight),
                                        9.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                        theme_.text_muted, 1.3f);
            continue;
        }
        if (row.paragraph) {
            renderer_.draw_text(row.label, rect, 11.5f, DWRITE_FONT_WEIGHT_REGULAR,
                                theme_.text_secondary, DWRITE_TEXT_ALIGNMENT_LEADING,
                                DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
            continue;
        }
        renderer_.draw_text(row.label,
                            D2D1::RectF(rect.left, rect.top, keys_left - 16.0f, rect.bottom),
                            12.0f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text);
        if (!row.keys.empty()) {
            renderer_.draw_text(row.keys,
                                D2D1::RectF(keys_left, rect.top, width_dip_ - kPadding,
                                            rect.bottom),
                                10.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted,
                                DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
    }
    renderer_.pop_clip();

    const float maximum = MaxScroll();
    if (maximum > 0.0f) {
        const float track_top = body_rect_.top + 4.0f;
        const float track_bottom = body_rect_.bottom - 4.0f;
        const float track_height = std::max(1.0f, track_bottom - track_top);
        const float body_height = std::max(1.0f, body_rect_.bottom - body_rect_.top);
        const float thumb_height =
            std::max(24.0f, track_height * (body_height / (ContentHeight() + 1.0f)));
        const float thumb_top =
            track_top + (track_height - thumb_height) * (scroll_ / maximum);
        const D2D1_RECT_F thumb = D2D1::RectF(width_dip_ - 9.0f, thumb_top,
                                              width_dip_ - 5.0f, thumb_top + thumb_height);
        if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.scrollbar)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(thumb, 2.0f, 2.0f), brush);
        }
    }

    if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
        target->DrawLine(D2D1::Point2F(kPadding, height_dip_ - kFooterHeight + 0.5f),
                         D2D1::Point2F(width_dip_ - kPadding,
                                       height_dip_ - kFooterHeight + 0.5f),
                         border, 1.0f);
    }

    const bool hovered = hovered_button_ == 1;
    if (ID2D1SolidColorBrush* brush =
            renderer_.brush(hovered ? theme_.accent_hover : theme_.accent)) {
        target->FillRoundedRectangle(
            D2D1::RoundedRect(close_rect_, kButtonRadius, kButtonRadius), brush);
    }
    renderer_.draw_text(core::tr(L"Close"), close_rect_, 12.5f,
                        DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.on_accent,
                        DWRITE_TEXT_ALIGNMENT_CENTER);
    if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.accent)) {
        target->DrawRoundedRectangle(
            D2D1::RoundedRect(ui::inset(close_rect_, -2.0f), kButtonRadius + 2.0f,
                              kButtonRadius + 2.0f),
            brush, 1.5f);
    }

    renderer_.End();
}

float HelpDialog::Scale() const {
    if (owner_ != nullptr) {
        const UINT dpi = GetDpiForWindow(owner_);
        if (dpi > 0) {
            return static_cast<float>(dpi) / 96.0f;
        }
    }
    return 1.0f;
}

int HelpDialog::ButtonHitTest(float x, float y) const {
    return ui::contains(close_rect_, x, y) ? 1 : 0;
}

RECT HelpDialog::ScreenBounds(D2D1_RECT_F rect) const {
    POINT origin{ 0, 0 };
    if (window_ != nullptr) {
        ClientToScreen(window_, &origin);
    }
    const float scale = Scale();
    return RECT{ origin.x + static_cast<LONG>(std::lround(rect.left * scale)),
                 origin.y + static_cast<LONG>(std::lround(rect.top * scale)),
                 origin.x + static_cast<LONG>(std::lround(rect.right * scale)),
                 origin.y + static_cast<LONG>(std::lround(rect.bottom * scale)) };
}

std::vector<ui::UiaElement> HelpDialog::BuildUiaElements() {
    std::vector<ui::UiaElement> elements;
    if (!open_) {
        return elements;
    }
    auto add = [&](std::wstring key, std::wstring name, ui::UiaRole role,
                   D2D1_RECT_F rect) -> bool {
        ui::UiaElement element;
        element.key = std::move(key);
        element.name = std::move(name);
        element.role = role;
        element.bounds = ScreenBounds(rect);
        elements.push_back(std::move(element));
        return true;
    };

    add(L"help.title", title_, ui::UiaRole::Text,
        D2D1::RectF(kPadding, 38.0f, width_dip_ - kPadding, 62.0f));
    elements.back().focusable = false;
    if (!lead_.empty()) {
        add(L"help.lead", lead_, ui::UiaRole::Text,
            D2D1::RectF(kPadding, 64.0f, width_dip_ - kPadding, 86.0f));
        elements.back().focusable = false;
    }

    const float maximum = MaxScroll();
    if (maximum > 0.0f) {
        if (add(L"help.scroll", title_, ui::UiaRole::Scroll, body_rect_)) {
            elements.back().scrollable = true;
            elements.back().focusable = false;
            elements.back().automation_id = L"help.scroll";
            elements.back().scroll_percent = 100.0 * static_cast<double>(scroll_ / maximum);
            const float body_height = std::max(1.0f, body_rect_.bottom - body_rect_.top);
            elements.back().view_size =
                100.0 * static_cast<double>(body_height / (ContentHeight() + 1.0f));
            elements.back().step = 5.0;
            elements.back().large_step = std::max(1.0, elements.back().view_size);
        }
    }

    for (std::size_t index = 0; index < rows_.size(); ++index) {
        const Row& row = rows_[index];
        const D2D1_RECT_F rect = RowRect(index);
        std::wstring name = row.label;
        if (!row.heading && !row.paragraph && !row.keys.empty()) {
            name += L": " + row.keys;
        }
        const std::wstring key =
            (row.heading ? L"help.heading." : L"help.row.") + std::to_wstring(index);
        if (add(key, std::move(name), ui::UiaRole::Text, rect)) {
            elements.back().focusable = false;
            elements.back().offscreen =
                rect.bottom < body_rect_.top || rect.top > body_rect_.bottom;
        }
    }

    add(L"help.close", core::tr(L"Close"), ui::UiaRole::Button, close_rect_);
    elements.back().has_focus = true;
    elements.back().automation_id = L"help.close";
    return elements;
}

void HelpDialog::InvokeUia(std::wstring_view key) {
    if (key == L"help.close") {
        Close();
    }
}

void HelpDialog::FocusUia(std::wstring_view key) {
    if (key == L"help.close") {
        SetFocus(window_);
    }
}

void HelpDialog::SetUiaValue(std::wstring_view key, double value) {
    if (key != L"help.scroll") {
        return;
    }
    const float maximum = MaxScroll();
    scroll_ = std::clamp(static_cast<float>(maximum * std::clamp(value, 0.0, 100.0) / 100.0),
                         0.0f, maximum);
    InvalidateRect(window_, nullptr, FALSE);
}

LRESULT CALLBACK HelpDialog::WindowProc(HWND window, UINT message, WPARAM wparam,
                                        LPARAM lparam) {
    HelpDialog* self =
        reinterpret_cast<HelpDialog*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<HelpDialog*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self != nullptr) {
        self->window_ = window;
        return self->HandleMessage(message, wparam, lparam);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT HelpDialog::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        BeginPaint(window_, &paint);
        Paint();
        EndPaint(window_, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_GETOBJECT:
        return uia_.HandleGetObject(wparam, lparam);
    case WM_MOUSEMOVE: {
        if (!open_) {
            break;
        }
        const float scale = Scale();
        const float x = static_cast<float>(static_cast<short>(LOWORD(lparam))) / scale;
        const float y = static_cast<float>(static_cast<short>(HIWORD(lparam))) / scale;
        const int hit = ButtonHitTest(x, y);
        if (hit != hovered_button_) {
            hovered_button_ = hit;
            InvalidateRect(window_, nullptr, FALSE);
        }
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = window_;
        TrackMouseEvent(&track);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (hovered_button_ != 0) {
            hovered_button_ = 0;
            InvalidateRect(window_, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        const float scale = Scale();
        pressed_button_ = ButtonHitTest(
            static_cast<float>(static_cast<short>(LOWORD(lparam))) / scale,
            static_cast<float>(static_cast<short>(HIWORD(lparam))) / scale);
        return 0;
    }
    case WM_LBUTTONUP: {
        const float scale = Scale();
        const int hit = ButtonHitTest(
            static_cast<float>(static_cast<short>(LOWORD(lparam))) / scale,
            static_cast<float>(static_cast<short>(HIWORD(lparam))) / scale);
        const int pressed = pressed_button_;
        pressed_button_ = 0;
        if (hit == 1 && pressed == 1) {
            Close();
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        const int steps = GET_WHEEL_DELTA_WPARAM(wparam) / WHEEL_DELTA;
        ScrollBy(-static_cast<float>(steps) * kScrollStep);
        return 0;
    }
    case WM_KEYDOWN: {
        switch (wparam) {
        case VK_ESCAPE:
        case VK_RETURN:
        case VK_SPACE:
            Close();
            return 0;
        case VK_PRIOR:
            ScrollBy(-std::max(80.0f, body_rect_.bottom - body_rect_.top) * 0.9f);
            return 0;
        case VK_NEXT:
            ScrollBy(std::max(80.0f, body_rect_.bottom - body_rect_.top) * 0.9f);
            return 0;
        case VK_UP:
            ScrollBy(-kScrollStep);
            return 0;
        case VK_DOWN:
            ScrollBy(kScrollStep);
            return 0;
        case VK_HOME:
            ScrollBy(-MaxScroll());
            return 0;
        case VK_END:
            ScrollBy(MaxScroll());
            return 0;
        default:
            break;
        }
        break;
    }
    case WM_CLOSE:
        Close();
        return 0;
    case WM_DESTROY:
        window_ = nullptr;
        break;
    default:
        break;
    }
    return DefWindowProcW(window_, message, wparam, lparam);
}

} // namespace uf::app
