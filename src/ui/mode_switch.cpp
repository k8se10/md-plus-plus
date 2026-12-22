#include "mode_switch.h"

#include <windowsx.h>

#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kClass[] = L"MDPlusPlusModeSwitch";

} // namespace

bool ModeSwitch::Create(HWND parent, HINSTANCE instance, std::function<void()> toggle) {
    toggle_ = std::move(toggle);
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = Procedure;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    window_ = CreateWindowExW(0, kClass, L"View or edit", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 0, 0, parent, nullptr, instance, this);
    return window_ != nullptr;
}

void ModeSwitch::SetFonts(const Fonts* fonts, UINT dpi) {
    fonts_ = fonts;
    dpi_ = dpi;
    InvalidateRect(window_, nullptr, FALSE);
}

void ModeSwitch::Show(bool viewing, bool canView) {
    if (viewing_ == viewing && canView_ == canView) return;
    viewing_ = viewing;
    canView_ = canView;
    InvalidateRect(window_, nullptr, FALSE);
}

void ModeSwitch::Paint(HDC dc) {
    if (!fonts_) return;
    const Theme& theme = CurrentTheme();
    const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(dpi_), 96); };
    RECT client;
    GetClientRect(window_, &client);
    Painter painter(dc, client);
    painter.Fill(client, theme.bar);
    painter.Fill({0, client.bottom - 1, client.right, client.bottom}, theme.line);
    const RECT tray{scale(6), scale(4), client.right - scale(8), client.bottom - scale(5)};
    painter.Round(tray, scale(7), theme.hover, theme.hover);
    const int middle = (tray.left + tray.right) / 2;
    const auto half = [&](bool view, const wchar_t* name, Icon icon) {
        const bool active = view == viewing_, enabled = view ? canView_ : true;
        const RECT box{view ? tray.left + scale(2) : middle, tray.top + scale(2), view ? middle : tray.right - scale(2), tray.bottom - scale(2)};
        if (active) painter.Round(box, scale(5), theme.accent, theme.accent);
        const COLORREF ink = active ? theme.onAccent : enabled && hot_ ? theme.text : theme.muted;
        const int words = painter.Width(name, fonts_->strong.get()), x = (box.left + box.right - words - scale(25)) / 2;
        const COLORREF back = active ? theme.accent : theme.hover;
        painter.Symbol(icon, {x, box.top, x + scale(18), box.bottom}, scale(18), ink, Mix(ink, back, 25), back);
        painter.Text(name, {x + scale(25), box.top, box.right, box.bottom}, fonts_->strong.get(), ink, DT_LEFT);
    };
    half(true, L"View", Icon::View);
    half(false, L"Edit", Icon::Edit);
}

LRESULT CALLBACK ModeSwitch::Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        auto* self = static_cast<ModeSwitch*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<ModeSwitch*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self) return DefWindowProcW(window, message, w, l);
    const auto setHot = [&](bool hot) {
        if (self->hot_ == hot) return;
        self->hot_ = hot;
        InvalidateRect(window, nullptr, FALSE);
    };
    switch (message) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        self->Paint(BeginPaint(window, &paint));
        EndPaint(window, &paint);
        return 0;
    }
    case WM_MOUSEMOVE: {
        setHot(true);
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, window, 0};
        TrackMouseEvent(&track);
        return 0;
    }
    case WM_MOUSELEAVE: setHot(false); return 0;
    case WM_LBUTTONUP: {
        RECT client;
        GetClientRect(window, &client);
        const bool view = GET_X_LPARAM(l) < client.right / 2;
        if (view != self->viewing_ && (self->canView_ || !view)) self->toggle_();
        return 0;
    }
    default: return DefWindowProcW(window, message, w, l);
    }
}

} // namespace mdpp::ui
