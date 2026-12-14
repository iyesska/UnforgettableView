#include "app/input_dialog.h"

#include "core/text/localization.h"
#include "ui/rendering/surfaces.h"
#include "ui/ui_geometry.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace uf::app {
namespace {

constexpr wchar_t kDialogClass[] = L"UnforgettableViewDialog";
constexpr float kWidth = 440.0f;
constexpr float kPadding = 24.0f;
constexpr float kRadius = 10.0f;
constexpr float kButtonRadius = 7.0f;
constexpr float kButtonHeight = 34.0f;
constexpr float kFieldHeight = 34.0f;
constexpr float kFooterGap = 20.0f;
constexpr int kEditId = 1001;

COLORREF to_gdi(D2D1_COLOR_F color) {
    const auto channel = [](float value) -> BYTE {
        return static_cast<BYTE>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
    };
    return RGB(channel(color.r), channel(color.g), channel(color.b));
}

std::wstring trim_copy(const std::wstring& value) {
    const auto first = value.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) {
        return {};
    }
    const auto last = value.find_last_not_of(L" \t\r\n");
    return value.substr(first, last - first + 1);
}

} // namespace

InputDialog::~InputDialog() {
    Shutdown();
}

bool InputDialog::Initialize(HINSTANCE instance, HWND owner, std::wstring& error) {
    owner_ = owner;
    instance_ = instance;
    edit_brush_ = CreateSolidBrush(to_gdi(theme_.content));
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DROPSHADOW;
    window_class.lpfnWndProc = &InputDialog::WindowProc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = kDialogClass;
    if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = L"Could not register the dialog window class.";
        return false;
    }

    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kDialogClass, L"", WS_POPUP, 0,
                              0, 10, 10, owner, nullptr, instance, this);
    if (window_ == nullptr) {
        error = L"Could not create the dialog window.";
        return false;
    }
    if (!renderer_.Initialize(window_, error)) {
        return false;
    }
    if (!uia_.Initialize(
            window_, [this] { return BuildUiaElements(); },
            [this](std::wstring_view key) { InvokeUia(key); },
            [](std::wstring_view, double) {},
            [](std::wstring_view, bool) {},
            [this](std::wstring_view key) { FocusUia(key); },
            [this](std::wstring_view key, std::wstring_view value) {
                SetUiaText(key, value);
            })) {
        OutputDebugStringW(L"UnforgettableView: dialog UI Automation provider unavailable.\n");
    }
    ShowWindow(window_, SW_HIDE);
    return true;
}

void InputDialog::Shutdown() {
    if (open_) {
        Close();
    }
    uia_.Detach();
    if (edit_ != nullptr && IsWindow(edit_) != FALSE) {
        DestroyWindow(edit_);
    }
    edit_ = nullptr;
    if (edit_font_ != nullptr) {
        DeleteObject(edit_font_);
        edit_font_ = nullptr;
    }
    if (edit_brush_ != nullptr) {
        DeleteObject(edit_brush_);
        edit_brush_ = nullptr;
    }
    renderer_.Shutdown();
    if (window_ != nullptr && IsWindow(window_) != FALSE) {
        DestroyWindow(window_);
    }
    window_ = nullptr;
}

void InputDialog::SetTheme(const ui::Theme& theme) {
    theme_ = theme;
    if (edit_brush_ != nullptr) {
        DeleteObject(edit_brush_);
    }
    edit_brush_ = CreateSolidBrush(to_gdi(theme_.content));
    if (open_) {
        InvalidateRect(window_, nullptr, FALSE);
        if (edit_ != nullptr) {
            InvalidateRect(edit_, nullptr, TRUE);
        }
    }
}

bool InputDialog::open() const noexcept {
    return open_;
}

void InputDialog::ResetContent() {
    message_.clear();
    confirm_label_.clear();
    cancel_label_ = core::tr(L"Cancel");
    footnote_.clear();
    error_.clear();
    focus_button_ = 0;
    hovered_button_ = 0;
    pressed_button_ = 0;
    rename_ = {};
    confirm_ = {};
}

void InputDialog::ShowRename(std::wstring current_name, RenameHandler on_rename) {
    if (window_ == nullptr) {
        return;
    }
    ResetContent();
    mode_ = Mode::Rename;
    danger_ = false;
    title_ = core::tr(L"Rename");
    SetWindowTextW(window_, title_.c_str());
    confirm_label_ = core::tr(L"Save");
    rename_ = std::move(on_rename);
    height_dip_ = 196.0f;
    Layout();

    if (edit_ == nullptr) {
        edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0,
                                10, 10, window_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditId)), instance_,
                                nullptr);
        SetWindowSubclass(edit_, &InputDialog::EditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }
    // A borderless edit keeps its own frame off; the parent paints the field.
    LONG_PTR style = GetWindowLongPtrW(edit_, GWL_EXSTYLE);
    SetWindowLongPtrW(edit_, GWL_EXSTYLE, style & ~WS_EX_CLIENTEDGE);
    SetWindowTextW(edit_, current_name.c_str());
    ShowWindow(edit_, SW_SHOW);

    open_ = true;
    PositionWindow();
    UpdateEditBounds();
    SetForegroundWindow(window_);
    SetFocus(edit_);
    const std::size_t dot = current_name.find_last_of(L'.');
    const std::size_t base_length =
        dot == std::wstring::npos || dot == 0 ? current_name.size() : dot;
    SendMessageW(edit_, EM_SETSEL, 0, static_cast<LPARAM>(base_length));
    InvalidateRect(window_, nullptr, FALSE);
}

void InputDialog::ShowConfirm(std::wstring title, std::wstring message,
                              std::wstring confirm_label, bool danger, ConfirmHandler on_confirm,
                              std::wstring cancel_label, std::wstring footnote) {
    if (window_ == nullptr) {
        return;
    }
    ResetContent();
    mode_ = Mode::Confirm;
    danger_ = danger;
    title_ = std::move(title);
    SetWindowTextW(window_, title_.c_str());
    message_ = std::move(message);
    confirm_label_ = std::move(confirm_label);
    if (!cancel_label.empty()) {
        cancel_label_ = std::move(cancel_label);
    }
    footnote_ = std::move(footnote);
    confirm_ = std::move(on_confirm);
    height_dip_ = footnote_.empty() ? 176.0f : 236.0f;
    Layout();
    if (edit_ != nullptr) {
        ShowWindow(edit_, SW_HIDE);
    }
    open_ = true;
    focus_button_ = danger_ ? 1 : 2;
    PositionWindow();
    SetForegroundWindow(window_);
    SetFocus(window_);
    InvalidateRect(window_, nullptr, FALSE);
}

void InputDialog::Close() {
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
    rename_ = {};
    confirm_ = {};
}

float InputDialog::Scale() const {
    if (owner_ != nullptr) {
        const UINT dpi = GetDpiForWindow(owner_);
        if (dpi > 0) {
            return static_cast<float>(dpi) / 96.0f;
        }
    }
    return 1.0f;
}

float InputDialog::ButtonWidth(const std::wstring& label, float minimum) const {
    return std::max(minimum,
                    renderer_.measure_text(label, 12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD) + 36.0f);
}

void InputDialog::Layout() {
    width_dip_ = kWidth;
    const float footer_top = height_dip_ - kFooterGap - kButtonHeight;
    const float cancel_width = ButtonWidth(cancel_label_, 84.0f);
    const float primary_width = ButtonWidth(confirm_label_, 92.0f);
    const float cancel_right = width_dip_ - kPadding;
    cancel_rect_ = D2D1::RectF(cancel_right - cancel_width, footer_top, cancel_right,
                               footer_top + kButtonHeight);
    primary_rect_ = D2D1::RectF(cancel_rect_.left - 8.0f - primary_width, footer_top,
                                cancel_rect_.left - 8.0f, footer_top + kButtonHeight);

    field_rect_ = D2D1::RectF(kPadding, 58.0f, width_dip_ - kPadding, 58.0f + kFieldHeight);
}

void InputDialog::UpdateEditBounds() {
    if (edit_ == nullptr) {
        return;
    }
    const float scale = Scale();
    const RECT rect{
        static_cast<LONG>(std::lround((field_rect_.left + 1.0f) * scale)),
        static_cast<LONG>(std::lround((field_rect_.top + 1.0f) * scale)),
        static_cast<LONG>(std::lround((field_rect_.right - 1.0f) * scale)),
        static_cast<LONG>(std::lround((field_rect_.bottom - 1.0f) * scale)),
    };
    SetWindowPos(edit_, nullptr, rect.left, rect.top, rect.right - rect.left,
                 rect.bottom - rect.top, SWP_NOZORDER | SWP_NOACTIVATE);

    HFONT font = CreateFontW(-std::lround(12.5f * scale), 0, 0, 0, FW_MEDIUM, FALSE, FALSE,
                             FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Manrope");
    SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (edit_font_ != nullptr) {
        DeleteObject(edit_font_);
    }
    edit_font_ = font;
    SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                 MAKELPARAM(std::lround(10.0f * scale), std::lround(10.0f * scale)));
}

void InputDialog::PositionWindow() {
    const float scale = Scale();
    const UINT dpi = static_cast<UINT>(std::lround(scale * 96.0f));
    const int pixel_width = std::max(1, static_cast<int>(std::lround(width_dip_ * scale)));
    const int pixel_height = std::max(1, static_cast<int>(std::lround(height_dip_ * scale)));

    RECT owner_rect{};
    GetClientRect(owner_, &owner_rect);
    POINT origin{ 0, 0 };
    ClientToScreen(owner_, &origin);
    const int screen_width = owner_rect.right - owner_rect.left;
    const int screen_height = owner_rect.bottom - owner_rect.top;
    int x = origin.x + (screen_width - pixel_width) / 2;
    int y = origin.y + (screen_height - pixel_height) / 2;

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

int InputDialog::ButtonHitTest(float x, float y) const {
    if (ui::contains(cancel_rect_, x, y)) {
        return 1;
    }
    if (ui::contains(primary_rect_, x, y)) {
        return 2;
    }
    return 0;
}

void InputDialog::FocusButton(int button) {
    focus_button_ = button;
    if (button == 0 && mode_ == Mode::Rename && edit_ != nullptr) {
        SetFocus(edit_);
    } else {
        SetFocus(window_);
    }
    InvalidateRect(window_, nullptr, FALSE);
}

void InputDialog::MoveFocus(int delta) {
    if (mode_ == Mode::Rename) {
        if (delta > 0) {
            focus_button_ = focus_button_ == 0 ? 1 : (focus_button_ == 1 ? 2 : 0);
        } else {
            focus_button_ = focus_button_ == 0 ? 2 : (focus_button_ == 2 ? 1 : 0);
        }
    } else {
        if (delta > 0) {
            focus_button_ = focus_button_ == 2 ? 1 : 2;
        } else {
            focus_button_ = focus_button_ == 1 ? 2 : 1;
        }
    }
    FocusButton(focus_button_);
}

RECT InputDialog::ScreenBounds(D2D1_RECT_F rect) const {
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

std::wstring InputDialog::CurrentEditText() const {
    if (edit_ == nullptr) {
        return {};
    }
    const int length = GetWindowTextLengthW(edit_);
    if (length <= 0) {
        return {};
    }
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(edit_, text.data(), static_cast<int>(text.size()));
    text.resize(static_cast<std::size_t>(length));
    return text;
}

std::vector<ui::UiaElement> InputDialog::BuildUiaElements() {
    std::vector<ui::UiaElement> elements;
    if (!open_) {
        return elements;
    }
    auto add = [&](std::wstring key, std::wstring name, ui::UiaRole role,
                   D2D1_RECT_F rect) {
        ui::UiaElement element;
        element.key = std::move(key);
        element.name = std::move(name);
        element.role = role;
        element.bounds = ScreenBounds(rect);
        elements.push_back(std::move(element));
    };
    add(L"dialog.title", title_, ui::UiaRole::Text,
        D2D1::RectF(kPadding, 22.0f, width_dip_ - kPadding, 46.0f));
    elements.back().focusable = false;
    if (mode_ == Mode::Rename) {
        add(L"dialog.edit", core::tr(L"Name"), ui::UiaRole::Edit, field_rect_);
        elements.back().text = CurrentEditText();
        elements.back().has_focus = focus_button_ == 0;
    } else {
        add(L"dialog.message", message_, ui::UiaRole::Text,
            D2D1::RectF(kPadding, 56.0f, width_dip_ - kPadding,
                        footnote_.empty() ? 112.0f : 126.0f));
        elements.back().focusable = false;
        if (!footnote_.empty()) {
            add(L"dialog.footnote", footnote_, ui::UiaRole::Text,
                D2D1::RectF(kPadding, 132.0f, width_dip_ - kPadding, 174.0f));
            elements.back().focusable = false;
        }
    }
    if (!error_.empty()) {
        add(L"dialog.error", error_, ui::UiaRole::Text,
            D2D1::RectF(kPadding, 96.0f, width_dip_ - kPadding, 114.0f));
        elements.back().focusable = false;
    }
    add(L"dialog.cancel", cancel_label_, ui::UiaRole::Button, cancel_rect_);
    elements.back().has_focus = focus_button_ == 1;
    add(L"dialog.primary", confirm_label_, ui::UiaRole::Button, primary_rect_);
    elements.back().has_focus = focus_button_ == 2;
    return elements;
}

void InputDialog::InvokeUia(std::wstring_view key) {
    if (key == L"dialog.cancel") {
        Cancel();
    } else if (key == L"dialog.primary") {
        Submit();
    }
}

void InputDialog::FocusUia(std::wstring_view key) {
    if (key == L"dialog.edit") {
        FocusButton(0);
    } else if (key == L"dialog.cancel") {
        FocusButton(1);
    } else if (key == L"dialog.primary") {
        FocusButton(2);
    }
}

void InputDialog::SetUiaText(std::wstring_view key, std::wstring_view value) {
    if (key != L"dialog.edit" || mode_ != Mode::Rename || edit_ == nullptr) {
        return;
    }
    const std::wstring text(value);
    SetWindowTextW(edit_, text.c_str());
    SendMessageW(edit_, EM_SETSEL, static_cast<WPARAM>(text.size()),
                 static_cast<LPARAM>(text.size()));
    InvalidateRect(window_, nullptr, FALSE);
}

void InputDialog::Submit() {
    if (!open_) {
        return;
    }
    if (mode_ == Mode::Rename) {
        wchar_t buffer[512] = {};
        if (edit_ != nullptr) {
            GetWindowTextW(edit_, buffer, static_cast<int>(std::size(buffer)));
        }
        const std::wstring name = trim_copy(buffer);
        if (name.empty()) {
            error_ = core::tr(L"Enter a file name.");
            InvalidateRect(window_, nullptr, FALSE);
            return;
        }
        if (rename_) {
            error_ = rename_(name);
        }
        if (error_.empty()) {
            Close();
        } else {
            InvalidateRect(window_, nullptr, FALSE);
            if (edit_ != nullptr) {
                SetFocus(edit_);
            }
        }
        return;
    }
    ConfirmHandler handler = confirm_;
    Close();
    if (handler) {
        handler();
    }
}

void InputDialog::Cancel() {
    Close();
}

void InputDialog::Paint() {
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

    renderer_.draw_text(title_, D2D1::RectF(kPadding, 22.0f, width_dip_ - kPadding, 46.0f),
                        15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text);

    if (mode_ == Mode::Rename) {
        if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.content)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(field_rect_, 8.0f, 8.0f), fill);
        }
        const D2D1_COLOR_F border_color = focus_button_ == 0 ? theme_.accent : theme_.border;
        if (ID2D1SolidColorBrush* border = renderer_.brush(border_color)) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(ui::inset(field_rect_, 0.5f), 8.0f, 8.0f), border, 1.0f);
        }
        if (!error_.empty()) {
            renderer_.draw_text(error_,
                                D2D1::RectF(kPadding, 96.0f, width_dip_ - kPadding, 114.0f),
                                10.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.danger);
        } else {
            renderer_.draw_text(core::tr(L"The name is used in this folder only."),
                                D2D1::RectF(kPadding, 96.0f, width_dip_ - kPadding, 114.0f),
                                10.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted);
        }
    } else {
        renderer_.draw_text(message_,
                            D2D1::RectF(kPadding, 56.0f, width_dip_ - kPadding,
                                        footnote_.empty() ? 112.0f : 126.0f),
                            11.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_secondary,
                            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
                            true);
        if (!footnote_.empty()) {
            renderer_.draw_text(footnote_,
                                D2D1::RectF(kPadding, 132.0f, width_dip_ - kPadding, 174.0f),
                                10.5f, DWRITE_FONT_WEIGHT_REGULAR, theme_.text_muted,
                                DWRITE_TEXT_ALIGNMENT_LEADING,
                                DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
        }
    }

    const auto paint_button = [&](const D2D1_RECT_F& rect, const std::wstring& label,
                                  bool primary, bool focused, bool hovered) {
        D2D1_COLOR_F fill = primary ? (danger_ ? theme_.danger : theme_.accent) : theme_.content;
        if (hovered) {
            fill = primary ? (danger_ ? theme_.danger_hover : theme_.accent_hover)
                           : theme_.hover;
        }
        if (ID2D1SolidColorBrush* brush = renderer_.brush(fill)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(rect, kButtonRadius, kButtonRadius),
                                         brush);
        }
        if (primary) {
            if (ID2D1SolidColorBrush* brush =
                    renderer_.brush(danger_ ? theme_.on_danger : theme_.on_accent)) {
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(ui::inset(rect, 0.5f), kButtonRadius, kButtonRadius), brush,
                    0.0f);
            }
        } else if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.border)) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(ui::inset(rect, 0.5f), kButtonRadius, kButtonRadius), brush,
                1.0f);
        }
        if (focused) {
            if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.accent)) {
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(ui::inset(rect, -2.0f), kButtonRadius + 2.0f,
                                      kButtonRadius + 2.0f),
                    brush, 1.5f);
            }
        }
        const D2D1_COLOR_F color =
            primary ? (danger_ ? theme_.on_danger : theme_.on_accent) : theme_.text;
        renderer_.draw_text(label, rect, 12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, color,
                            DWRITE_TEXT_ALIGNMENT_CENTER);
    };

    paint_button(cancel_rect_, cancel_label_, false, focus_button_ == 1,
                 hovered_button_ == 1);
    paint_button(primary_rect_, confirm_label_, true, focus_button_ == 2, hovered_button_ == 2);

    renderer_.End();
}

LRESULT CALLBACK InputDialog::EditProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam,
                                       UINT_PTR subclass, DWORD_PTR ref) {
    (void)subclass;
    auto* self = reinterpret_cast<InputDialog*>(ref);
    if (message == WM_KEYDOWN && self != nullptr) {
        switch (wparam) {
        case VK_RETURN:
            self->Submit();
            return 0;
        case VK_ESCAPE:
            self->Cancel();
            return 0;
        case VK_TAB:
            self->MoveFocus((GetKeyState(VK_SHIFT) & 0x8000) != 0 ? -1 : 1);
            return 0;
        default:
            break;
        }
    }
    if (message == WM_CHAR && (wparam == L'\r' || wparam == L'\n' || wparam == L'\t')) {
        return 0;
    }
    return DefSubclassProc(window, message, wparam, lparam);
}

LRESULT CALLBACK InputDialog::WindowProc(HWND window, UINT message, WPARAM wparam,
                                         LPARAM lparam) {
    InputDialog* self = reinterpret_cast<InputDialog*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<InputDialog*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self != nullptr) {
        self->window_ = window;
        return self->HandleMessage(message, wparam, lparam);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT InputDialog::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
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
    case WM_CTLCOLOREDIT: {
        HDC dc = reinterpret_cast<HDC>(wparam);
        SetTextColor(dc, to_gdi(theme_.text));
        SetBkColor(dc, to_gdi(theme_.content));
        return reinterpret_cast<LRESULT>(edit_brush_ != nullptr
                                             ? edit_brush_
                                             : GetSysColorBrush(COLOR_WINDOW));
    }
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
        if (hit != 0 && hit == pressed) {
            if (hit == 1) {
                Cancel();
            } else {
                Submit();
            }
        }
        return 0;
    }
    case WM_KEYDOWN: {
        switch (wparam) {
        case VK_ESCAPE:
            Cancel();
            return 0;
        case VK_RETURN:
            if (focus_button_ == 1) {
                Cancel();
            } else {
                Submit();
            }
            return 0;
        case VK_TAB:
            MoveFocus((GetKeyState(VK_SHIFT) & 0x8000) != 0 ? -1 : 1);
            return 0;
        case VK_SPACE:
            if (focus_button_ == 1) {
                Cancel();
            } else if (focus_button_ == 2) {
                Submit();
            }
            return 0;
        default:
            break;
        }
        break;
    }
    case WM_CLOSE:
        Cancel();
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
