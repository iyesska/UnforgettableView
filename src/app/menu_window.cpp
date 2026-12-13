#include "app/menu_window.h"

#include "ui/rendering/icons.h"
#include "ui/rendering/surfaces.h"
#include "ui/ui_geometry.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace uf::app {
namespace {

constexpr wchar_t kMenuClass[] = L"UnforgettableViewMenu";
constexpr float kRadius = 9.0f;
constexpr float kPadding = 6.0f;
constexpr float kRowHeight = 34.0f;
constexpr float kSeparatorHeight = 9.0f;
constexpr float kTextLeft = 16.0f;
constexpr float kShortcutRight = 16.0f;
constexpr float kLabelGap = 24.0f;
constexpr float kMinWidth = 244.0f;
constexpr float kMaxWidth = 380.0f;
constexpr float kScreenMargin = 8.0f;

D2D1_POINT_2F dip_point(LPARAM lparam, float scale) {
    const float x = static_cast<float>(static_cast<short>(LOWORD(lparam)));
    const float y = static_cast<float>(static_cast<short>(HIWORD(lparam)));
    return D2D1::Point2F(x / scale, y / scale);
}

} // namespace

MenuWindow::~MenuWindow() {
    Shutdown();
}

bool MenuWindow::Initialize(HINSTANCE instance, HWND owner, std::wstring& error) {
    owner_ = owner;
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DROPSHADOW;
    window_class.lpfnWndProc = &MenuWindow::WindowProc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = kMenuClass;
    if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = L"Could not register the menu window class.";
        return false;
    }

    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kMenuClass,
                              L"", WS_POPUP, 0, 0, 10, 10, owner, nullptr, instance, this);
    if (window_ == nullptr) {
        error = L"Could not create the menu window.";
        return false;
    }
    if (!renderer_.Initialize(window_, error)) {
        return false;
    }
    ShowWindow(window_, SW_HIDE);
    return true;
}

void MenuWindow::Shutdown() {
    Close();
    renderer_.Shutdown();
    if (window_ != nullptr && IsWindow(window_) != FALSE) {
        DestroyWindow(window_);
    }
    window_ = nullptr;
}

void MenuWindow::SetCallback(CommandCallback callback) {
    callback_ = std::move(callback);
}

void MenuWindow::SetTheme(const ui::Theme& theme) {
    theme_ = theme;
}

void MenuWindow::Open(std::vector<MenuItem> items, D2D1_POINT_2F top_left) {
    if (window_ == nullptr || owner_ == nullptr || items.empty()) {
        return;
    }
    items_ = std::move(items);
    hovered_ = -1;
    selected_ = -1;

    float label_width = 0.0f;
    float shortcut_width = 0.0f;
    for (const MenuItem& item : items_) {
        label_width = std::max(
            label_width, renderer_.measure_text(item.label, 12.5f, DWRITE_FONT_WEIGHT_MEDIUM));
        if (!item.shortcut.empty()) {
            shortcut_width = std::max(shortcut_width, renderer_.measure_text(
                                                          item.shortcut, 10.5f,
                                                          DWRITE_FONT_WEIGHT_MEDIUM));
        }
    }
    const float content_width =
        label_width + (shortcut_width > 0.0f ? kLabelGap + shortcut_width : 0.0f);
    width_dip_ = std::clamp(kPadding * 2.0f + kTextLeft + content_width + kShortcutRight,
                            kMinWidth, kMaxWidth);

    height_dip_ = kPadding * 2.0f;
    for (const MenuItem& item : items_) {
        height_dip_ += kRowHeight;
        if (item.separator_before) {
            height_dip_ += kSeparatorHeight;
        }
    }

    const float scale = Scale();
    const UINT dpi = static_cast<UINT>(std::lround(scale * 96.0f));
    const int pixel_width = std::max(1, static_cast<int>(std::lround(width_dip_ * scale)));
    const int pixel_height = std::max(1, static_cast<int>(std::lround(height_dip_ * scale)));

    POINT origin{ 0, 0 };
    ClientToScreen(owner_, &origin);
    int x = origin.x + static_cast<int>(std::lround(top_left.x * scale));
    int y = origin.y + static_cast<int>(std::lround(top_left.y * scale));

    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    const HMONITOR handle = MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST);
    if (handle != nullptr && GetMonitorInfoW(handle, &monitor) != FALSE) {
        const int margin = static_cast<int>(std::lround(kScreenMargin * scale));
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

    open_ = true;
    SetWindowPos(window_, HWND_TOPMOST, x, y, pixel_width, pixel_height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    renderer_.Resize(static_cast<UINT>(pixel_width), static_cast<UINT>(pixel_height),
                     static_cast<float>(dpi));
    InvalidateRect(window_, nullptr, FALSE);
}

void MenuWindow::Close() {
    open_ = false;
    hovered_ = -1;
    selected_ = -1;
    items_.clear();
    if (window_ != nullptr && IsWindow(window_) != FALSE) {
        ShowWindow(window_, SW_HIDE);
    }
}

bool MenuWindow::open() const noexcept {
    return open_;
}

bool MenuWindow::HandleKey(UINT key) {
    if (!open_) {
        return false;
    }
    switch (key) {
    case VK_ESCAPE:
        Close();
        return true;
    case VK_UP:
        MoveSelection(-1);
        return true;
    case VK_DOWN:
        MoveSelection(1);
        return true;
    case VK_HOME:
        MoveSelection(-1);
        return true;
    case VK_END:
        MoveSelection(1);
        return true;
    case VK_RETURN:
        if (selected_ >= 0 && selected_ < static_cast<int>(items_.size())) {
            Invoke(selected_);
        }
        return true;
    default:
        return false;
    }
}

void MenuWindow::MoveSelection(int delta) {
    if (items_.empty() || delta == 0) {
        return;
    }
    int index = selected_;
    const int count = static_cast<int>(items_.size());
    const int step = delta > 0 ? 1 : -1;
    const bool wrapping = delta == 1 || delta == -1;
    int next = index;
    for (int attempt = 0; attempt < count; ++attempt) {
        next += step;
        if (next < 0) {
            next = wrapping ? count - 1 : 0;
        } else if (next >= count) {
            next = wrapping ? 0 : count - 1;
        }
        if (items_[static_cast<std::size_t>(next)].enabled) {
            index = next;
            break;
        }
    }
    if (index != selected_) {
        selected_ = index;
        hovered_ = -1;
        InvalidateRect(window_, nullptr, FALSE);
    }
}

void MenuWindow::Invoke(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size())) {
        return;
    }
    const MenuItem& item = items_[static_cast<std::size_t>(index)];
    if (!item.enabled) {
        return;
    }
    const int command = item.command;
    CommandCallback callback = callback_;
    Close();
    if (callback) {
        callback(command);
    }
}

std::size_t MenuWindow::item_count() const noexcept {
    return items_.size();
}

const MenuItem& MenuWindow::item(std::size_t index) const {
    return items_[index];
}

D2D1_RECT_F MenuWindow::item_screen_rect(std::size_t index) const {
    if (window_ == nullptr || index >= items_.size()) {
        return {};
    }
    POINT origin{ 0, 0 };
    ClientToScreen(window_, &origin);
    const float scale = Scale();
    const D2D1_RECT_F row = ItemRect(index);
    return D2D1::RectF(origin.x + row.left * scale, origin.y + row.top * scale,
                       origin.x + row.right * scale, origin.y + row.bottom * scale);
}

int MenuWindow::selected_index() const noexcept {
    return selected_;
}

bool MenuWindow::ActivateItem(std::size_t index) {
    if (!open_ || index >= items_.size() || !items_[index].enabled ||
        items_[index].header) {
        return false;
    }
    Invoke(static_cast<int>(index));
    return true;
}

void MenuWindow::SelectItem(std::size_t index) {
    if (!open_ || index >= items_.size() || !items_[index].enabled) {
        return;
    }
    selected_ = static_cast<int>(index);
    hovered_ = -1;
    InvalidateRect(window_, nullptr, FALSE);
}

int MenuWindow::HitTest(float x, float y) const {
    for (std::size_t index = 0; index < items_.size(); ++index) {
        if (ui::contains(ItemRect(index), x, y)) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

D2D1_RECT_F MenuWindow::ItemRect(std::size_t index) const {
    float top = kPadding;
    for (std::size_t current = 0; current < items_.size(); ++current) {
        if (items_[current].separator_before) {
            top += kSeparatorHeight;
        }
        if (current == index) {
            return D2D1::RectF(kPadding, top, width_dip_ - kPadding, top + kRowHeight);
        }
        top += kRowHeight;
    }
    return {};
}

float MenuWindow::Scale() const {
    if (owner_ != nullptr) {
        const UINT dpi = GetDpiForWindow(owner_);
        if (dpi > 0) {
            return static_cast<float>(dpi) / 96.0f;
        }
    }
    return 1.0f;
}

void MenuWindow::Paint() {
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

    for (std::size_t index = 0; index < items_.size(); ++index) {
        const MenuItem& item = items_[index];
        const D2D1_RECT_F row = ItemRect(index);
        if (row.right <= row.left) {
            continue;
        }
        if (item.separator_before) {
            const float line_y = row.top - kSeparatorHeight * 0.5f;
            if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.border)) {
                target->DrawLine(D2D1::Point2F(kPadding + 8.0f, line_y),
                                 D2D1::Point2F(width_dip_ - kPadding - 8.0f, line_y), brush,
                                 1.0f);
            }
        }

        const bool hovered = static_cast<int>(index) == hovered_;
        const bool selected = !hovered && static_cast<int>(index) == selected_;
        if ((hovered || selected) && item.enabled) {
            if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.hover)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(ui::inset(row, 0.0f, 1.0f), 6.0f, 6.0f), brush);
            }
        }

        D2D1_COLOR_F color = theme_.text;
        if (!item.enabled) {
            color = theme_.text_muted;
        } else if (item.danger) {
            color = theme_.danger;
        }
        D2D1_RECT_F label_rect = row;
        label_rect.left += kTextLeft;
        label_rect.right -= kShortcutRight;
        if (item.checked) {
            label_rect.right -= 22.0f;
        } else if (!item.shortcut.empty()) {
            label_rect.right -= renderer_.measure_text(item.shortcut, 10.5f,
                                                       DWRITE_FONT_WEIGHT_MEDIUM) +
                                kLabelGap;
        }
        renderer_.draw_text(item.label, label_rect, 12.5f, DWRITE_FONT_WEIGHT_MEDIUM, color);
        const float center_y = (row.top + row.bottom) * 0.5f;
        if (item.checked) {
            const float right = width_dip_ - kShortcutRight;
            ui::draw_icon(renderer_, ui::Icon::Check,
                          D2D1::RectF(right - 12.0f, center_y - 6.0f, right, center_y + 6.0f),
                          theme_.accent, 1.5f);
        } else if (!item.shortcut.empty()) {
            D2D1_RECT_F shortcut_rect = row;
            shortcut_rect.right -= kShortcutRight;
            renderer_.draw_text(item.shortcut, shortcut_rect, 10.5f,
                                DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted,
                                DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
    }
    renderer_.End();
}

LRESULT CALLBACK MenuWindow::WindowProc(HWND window, UINT message, WPARAM wparam,
                                        LPARAM lparam) {
    MenuWindow* self = reinterpret_cast<MenuWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<MenuWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self != nullptr) {
        self->window_ = window;
        return self->HandleMessage(message, wparam, lparam);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT MenuWindow::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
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
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        if (!open_) {
            break;
        }
        const D2D1_POINT_2F point = dip_point(lparam, Scale());
        const int hit = HitTest(point.x, point.y);
        if (hit != hovered_) {
            hovered_ = hit;
            if (hit >= 0) {
                selected_ = hit;
            }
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
        if (hovered_ != -1) {
            hovered_ = -1;
            InvalidateRect(window_, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP: {
        const D2D1_POINT_2F point = dip_point(lparam, Scale());
        Invoke(HitTest(point.x, point.y));
        return 0;
    }
    case WM_LBUTTONDOWN:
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
