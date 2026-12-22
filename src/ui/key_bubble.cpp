#include "key_bubble.h"

#include <objidl.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace Gdiplus { // GDI+ expects the min and max macros that NOMINMAX removes.
using std::max;
using std::min;
} // namespace Gdiplus
#include <gdiplus.h>

#include "../platform/win32.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kClass[] = L"MDPlusPlusKeyBubble";
constexpr UINT kMoving = 10, kStill = 60; // Milliseconds between steps.
constexpr ULONGLONG kPatience = 120;      // A shorter press on Alt never shows it.
constexpr ULONGLONG kPressed = 260;       // How long it stays on a command.
constexpr double kQuick = 34, kSlow = 21; // Spring frequencies: the side in front, and the one it pulls along.
constexpr double kDamping = 0.8;          // Below 1, so it lands with a slight give.

bool Animated() {
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    return on;
}

void Shape(Gdiplus::GraphicsPath& path, Gdiplus::RectF box, float radius) {
    const float size = std::min({radius * 2, box.Width, box.Height});
    if (size < 1) return;
    path.AddArc(box.X, box.Y, size, size, 180, 90);
    path.AddArc(box.X + box.Width - size, box.Y, size, size, 270, 90);
    path.AddArc(box.X + box.Width - size, box.Y + box.Height - size, size, size, 0, 90);
    path.AddArc(box.X, box.Y + box.Height - size, size, size, 90, 90);
    path.CloseFigure();
}

Gdiplus::RectF Grown(Gdiplus::RectF box, float by) {
    box.Inflate(by, by);
    return box;
}

} // namespace

KeyBubble::~KeyBubble() {
    if (window_ && IsWindow(window_)) DestroyWindow(window_);
}

bool KeyBubble::Create(HWND owner, HINSTANCE instance, std::function<void()> lost) {
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = Procedure;
    wc.hInstance = instance;
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc); // Fails harmlessly if a window before this one did it.
    owner_ = owner;
    lost_ = std::move(lost);
    window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kClass, L"", WS_POPUP, 0, 0, 0, 0, owner, nullptr, instance, this);
    return window_ != nullptr;
}

void KeyBubble::Rise(const RECT& from, const RECT& over, COLORREF color) {
    if (IsRectEmpty(&over)) return;
    held_ = true;
    rest_ = over;
    color_ = color;
    if (state_ == State::Hidden) {
        Place(from);
        opacity_ = pulse_ = 0;
        state_ = State::Waiting;
    } else {
        state_ = State::Resting; // Alt again while it was still leaving.
        Head(rest_);
    }
    since_ = GetTickCount64();
    Run(kMoving);
}

void KeyBubble::Rest(const RECT& over, COLORREF color) {
    if (state_ == State::Hidden || state_ == State::Leaving) return;
    const bool same = EqualRect(&over, &rest_) && color == color_;
    rest_ = over;
    if (same || state_ == State::Pressed) return;
    color_ = color;
    if (state_ == State::Resting) {
        Head(rest_);
        Run(kMoving);
    }
}

void KeyBubble::Press(const RECT& key, COLORREF color) {
    if (state_ == State::Hidden || state_ == State::Waiting) { // Too quick for the flight: close in on the key.
        RECT around = key;
        InflateRect(&around, 14, 8);
        Place(around);
        opacity_ = 0.35;
        held_ = state_ == State::Waiting;
    }
    color_ = color;
    pulse_ = 1;
    state_ = State::Pressed;
    since_ = GetTickCount64();
    Head(key);
    Run(kMoving);
}

void KeyBubble::Fall(const RECT& to) {
    held_ = false;
    if (state_ == State::Waiting) Hide();
    if (state_ != State::Resting) return; // On a command it fades there.
    state_ = State::Leaving;
    Head(to);
    Run(kMoving);
}

void KeyBubble::Dismiss() {
    held_ = false;
    if (state_ == State::Waiting) Hide();
    if (state_ != State::Resting) return;
    state_ = State::Leaving;
    Run(kMoving);
}

void KeyBubble::Place(const RECT& box) {
    const LONG sides[] = {box.left, box.top, box.right, box.bottom};
    for (int i = 0; i < 4; ++i) edges_[i] = {static_cast<double>(sides[i]), 0, static_cast<double>(sides[i]), kQuick};
}

void KeyBubble::Head(const RECT& box) {
    const LONG sides[] = {box.left, box.top, box.right, box.bottom};
    for (int i = 0; i < 4; ++i) {
        // Pulled by the side that faces where it is going.
        const double way = sides[i % 2] + sides[i % 2 + 2] - edges_[i % 2].at - edges_[i % 2 + 2].at;
        edges_[i].target = sides[i];
        edges_[i].stiffness = (i < 2) == (way < 0) ? kQuick : kSlow;
    }
    if (!Animated()) Place(box);
}

void KeyBubble::Step() {
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    const double passed = last_ ? std::min(0.05, static_cast<double>(now.QuadPart - last_) / static_cast<double>(frequency.QuadPart)) : 0.01;
    last_ = now.QuadPart;
    const ULONGLONG age = GetTickCount64() - since_;

    GUITHREADINFO gui{sizeof gui};
    GetGUIThreadInfo(GetCurrentThreadId(), &gui);
    if (held_ && (!IsWindowEnabled(owner_) || gui.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_INMOVESIZE))) {
        Dismiss();
        if (lost_) lost_();
    }
    if (state_ == State::Hidden) return;
    if (state_ == State::Waiting) {
        if (age < kPatience) return;
        state_ = State::Resting;
        Head(rest_);
    }
    if (state_ == State::Pressed && age >= kPressed) {
        state_ = held_ ? State::Resting : State::Leaving;
        if (held_) Head(rest_);
    }
    const bool leaving = state_ == State::Leaving;
    opacity_ = std::clamp(opacity_ + (leaving ? -passed / 0.2 : passed / 0.09), 0.0, 1.0);
    pulse_ = std::max(0.0, pulse_ - passed / 0.4);
    if (!Animated()) opacity_ = leaving ? 0 : 1, pulse_ = 0;
    if (leaving && opacity_ <= 0) {
        Hide();
        return;
    }
    bool moving = opacity_ < 1 || pulse_ > 0 || state_ == State::Pressed;
    constexpr double kSlice = 0.002; // Small steps keep a stiff spring stable.
    for (Edge& edge : edges_) {
        for (double left = passed; left > 0; left -= kSlice) {
            const double time = std::min(left, kSlice);
            edge.speed += (edge.stiffness * edge.stiffness * (edge.target - edge.at) - 2 * kDamping * edge.stiffness * edge.speed) * time;
            edge.at += edge.speed * time;
        }
        if (std::abs(edge.target - edge.at) < 0.3 && std::abs(edge.speed) < 8) edge.at = edge.target, edge.speed = 0;
        else moving = true;
    }
    Draw();
    Run(moving ? kMoving : kStill); // Still: only watching for menus.
}

void KeyBubble::Draw() {
    const float scale = static_cast<float>(GetDpiForWindow(owner_)) / 96.0f;
    const int glow = static_cast<int>(12 * scale);
    // Springs may carry two sides past each other for a moment.
    const double left = std::min(edges_[0].at, edges_[2].at), top = std::min(edges_[1].at, edges_[3].at);
    const double right = std::max(edges_[0].at, edges_[2].at), bottom = std::max(edges_[1].at, edges_[3].at);
    POINT corner{static_cast<LONG>(std::floor(left)) - glow, static_cast<LONG>(std::floor(top)) - glow};
    SIZE size{static_cast<LONG>(std::ceil(right)) + glow - corner.x, static_cast<LONG>(std::ceil(bottom)) + glow - corner.y};
    if (size.cx > 16000 || size.cy > 16000) return;

    BITMAPINFO info{};
    info.bmiHeader = {sizeof info.bmiHeader, size.cx, -size.cy, 1, 32, BI_RGB};
    void* pixels = nullptr;
    const platform::UniqueMemoryDc dc(CreateCompatibleDC(nullptr));
    const platform::UniqueGdi<HBITMAP> bitmap(CreateDIBSection(dc.get(), &info, DIB_RGB_COLORS, &pixels, nullptr, 0));
    if (!dc || !bitmap) return;
    {
        using namespace Gdiplus;
        Bitmap surface(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(pixels));
        Graphics graphics(&surface);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        const RectF box(static_cast<float>(left - corner.x), static_cast<float>(top - corner.y), static_cast<float>(right - left), static_cast<float>(bottom - top));
        const float radius = 13 * scale;
        const bool dark = CurrentTheme().dark;
        const auto tinted = [&](double alpha) { return Color(static_cast<BYTE>(std::clamp(alpha, 0.0, 255.0)), GetRValue(color_), GetGValue(color_), GetBValue(color_)); };
        const auto fill = [&](const RectF& area, float round, const Brush& brush) {
            GraphicsPath path;
            Shape(path, area, round);
            graphics.FillPath(&brush, &path);
        };
        const auto line = [&](const RectF& area, float round, const Brush& brush, float width) {
            GraphicsPath path;
            Shape(path, area, round);
            const Pen pen(&brush, width);
            graphics.DrawPath(&pen, &path);
        };
        for (int ring = 1; ring <= 5; ++ring) { // Light around it.
            const float by = static_cast<float>(ring) * 2 * scale;
            const SolidBrush brush(tinted((dark ? 26 : 20) / ring + pulse_ * 40 / ring));
            line(Grown(box, by - scale), radius + by, brush, 2 * scale);
        }
        const SolidBrush body(tinted((dark ? 34 : 26) + pulse_ * 80));
        fill(box, radius, body);
        const RectF whole = Grown(box, 1);
        const LinearGradientBrush shine(whole, Color(dark ? 46 : 90, 255, 255, 255), Color(0, 255, 255, 255), LinearGradientModeVertical);
        fill(box, radius, shine);
        const SolidBrush edge(tinted(190 + pulse_ * 65));
        line(Grown(box, -0.75f * scale), radius, edge, 1.5f * scale);
        const LinearGradientBrush rim(whole, Color(dark ? 170 : 230, 255, 255, 255), Color(20, 255, 255, 255), LinearGradientModeVertical);
        line(Grown(box, -2 * scale), radius - scale, rim, scale);
    }
    const HGDIOBJ before = SelectObject(dc.get(), bitmap.get());
    POINT origin{};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(opacity_ * 255), AC_SRC_ALPHA};
    UpdateLayeredWindow(window_, nullptr, &corner, &size, dc.get(), &origin, 0, &blend, ULW_ALPHA);
    SelectObject(dc.get(), before);
    if (!IsWindowVisible(window_)) ShowWindow(window_, SW_SHOWNOACTIVATE);
}

void KeyBubble::Hide() {
    state_ = State::Hidden;
    held_ = false;
    KillTimer(window_, 1);
    interval_ = 0;
    last_ = 0;
    ShowWindow(window_, SW_HIDE);
}

void KeyBubble::Run(UINT interval) {
    if (interval_ == interval) return;
    if (interval_ != kMoving) last_ = 0;
    interval_ = interval;
    SetTimer(window_, 1, interval, nullptr);
}

LRESULT CALLBACK KeyBubble::Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<KeyBubble*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_TIMER && self) {
        self->Step();
        return 0;
    }
    if (message == WM_NCDESTROY && self) self->window_ = nullptr;
    return DefWindowProcW(window, message, w, l);
}

} // namespace mdpp::ui
