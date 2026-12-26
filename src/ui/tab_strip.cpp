#include "tab_strip.h"

#include <commctrl.h>
#include <windowsx.h>

#include <utility>

#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr int kPadding = 36; // Each side: room for the text gap and the close button.
constexpr int kMaxName = 260;

// The arrows that appear when the tabs do not fit.
LRESULT CALLBACK Arrows(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR strip) {
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, Arrows, id);
    if (message == WM_ERASEBKGND) return 1;
    if (message != WM_PAINT) return DefSubclassProc(window, message, w, l);
    const Theme& theme = CurrentTheme();
    RECT all;
    GetClientRect(window, &all);
    PAINTSTRUCT paint;
    const HDC dc = BeginPaint(window, &paint);
    {
        Painter painter(dc, all);
        painter.Fill(all, theme.bar);
        const HFONT font = reinterpret_cast<HFONT>(SendMessageW(reinterpret_cast<HWND>(strip), WM_GETFONT, 0, 0));
        const int middle = all.right / 2;
        painter.Text(L"\x2039", {0, 0, middle, all.bottom}, font, theme.text);
        painter.Text(L"\x203A", {middle, 0, all.right, all.bottom}, font, theme.text);
    }
    EndPaint(window, &paint);
    return 0;
}

bool IsMarkdownName(std::wstring_view name) {
    const auto ends = [&](std::wstring_view end) { return name.size() >= end.size() && _wcsicmp(name.data() + name.size() - end.size(), end.data()) == 0; };
    return ends(L".mdp") || ends(L".md") || ends(L".markdown") || name.find(L'.') == std::wstring_view::npos; // New ones are MDP.
}

} // namespace

HWND TabStrip::Create(HWND parent, HINSTANCE instance, int id, Events events) {
    events_ = std::move(events);
    window_ = CreateWindowExW(0, WC_TABCONTROLW, L"Open files", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TCS_FOCUSNEVER, 0, 0, 0, 0, parent,
                              reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    if (window_) SetWindowSubclass(window_, Procedure, 0, reinterpret_cast<DWORD_PTR>(this));
    return window_;
}

void TabStrip::SetFonts(const Fonts* fonts, UINT dpi) {
    fonts_ = fonts;
    dpi_ = dpi;
    TabCtrl_SetPadding(window_, Scale(kPadding), Scale(9)); // First: only a new font makes the control measure its tabs again.
    SendMessageW(window_, WM_SETFONT, reinterpret_cast<WPARAM>(fonts->text.get()), TRUE);
    if (const HWND arrows = FindWindowExW(window_, nullptr, UPDOWN_CLASSW, nullptr)) InvalidateRect(arrows, nullptr, FALSE);
}

void TabStrip::SetBeside(int tab) {
    if (beside_ != tab) beside_ = tab, InvalidateRect(window_, nullptr, FALSE);
}

int TabStrip::TabUnder(POINT screen) const {
    ScreenToClient(window_, &screen);
    return TabAt(screen);
}

int TabStrip::TabAt(POINT point) const {
    for (int i = 0, count = TabCtrl_GetItemCount(window_); i < count; ++i) {
        const RECT box = TabRect(i);
        if (PtInRect(&box, point)) return i;
    }
    return -1;
}

RECT TabStrip::TabRect(int tab) const {
    RECT box{}, client;
    TabCtrl_GetItemRect(window_, tab, &box);
    GetClientRect(window_, &client);
    return {box.left, 0, box.right, client.bottom}; // Without the shift the control gives the selected tab.
}

RECT TabStrip::CloseRect(int tab) const {
    const RECT box = TabRect(tab);
    const int size = Scale(20), y = (box.top + box.bottom - size) / 2;
    return {box.right - size - Scale(6), y, box.right - Scale(6), y + size};
}

RECT TabStrip::AddRect() const {
    const int count = TabCtrl_GetItemCount(window_);
    const RECT last = count ? TabRect(count - 1) : RECT{};
    RECT client;
    GetClientRect(window_, &client);
    const int size = Scale(24), y = (client.bottom - size) / 2, x = last.right + Scale(6);
    return {x, y, x + size, y + size};
}

void TabStrip::Paint(HDC dc) {
    if (!fonts_) return;
    const Theme& theme = CurrentTheme();
    RECT client;
    GetClientRect(window_, &client);
    Painter painter(dc, client);
    painter.Fill(client, theme.bar);
    painter.Fill({0, client.bottom - 1, client.right, client.bottom}, theme.line);
    const int current = TabCtrl_GetCurSel(window_), under = TabAt(mouse_);
    for (int i = 0, count = TabCtrl_GetItemCount(window_); i < count; ++i) {
        const RECT box = TabRect(i), close = CloseRect(i);
        const bool active = i == current;
        if (active) {
            painter.Round({box.left + Scale(3), Scale(4), box.right - Scale(3), box.bottom - Scale(5)}, Scale(7), theme.raised, theme.accent);
        } else if (i == beside_) {
            painter.Round({box.left + Scale(3), Scale(4), box.right - Scale(3), box.bottom - Scale(5)}, Scale(7), i == under ? theme.hover : theme.bar, theme.line);
        } else if (i == under) {
            painter.Round({box.left + Scale(3), Scale(4), box.right - Scale(3), box.bottom - Scale(5)}, Scale(7), theme.hover, theme.hover);
        }
        wchar_t text[kMaxName] = {};
        TCITEMW item{TCIF_TEXT};
        item.pszText = text;
        item.cchTextMax = kMaxName;
        TabCtrl_GetItem(window_, i, &item);
        std::wstring_view name = text;
        const bool unsaved = name.starts_with(L"* ");
        if (unsaved) name.remove_prefix(2);
        const bool document = IsMarkdownName(name);
        const COLORREF back = active ? theme.raised : i == under ? theme.hover : theme.bar, ink = document ? theme.accent : theme.muted;
        painter.Symbol(document ? Icon::Document : Icon::Page, {box.left + Scale(12), box.top, box.left + Scale(30), box.bottom}, Scale(18), ink, Mix(ink, back, 20), back);
        painter.Text(name, {box.left + Scale(37), box.top, close.left - Scale(4), box.bottom}, fonts_->text.get(), active ? theme.text : theme.muted, DT_LEFT);
        const bool overClose = PtInRect(&close, mouse_);
        if (overClose) painter.Round(close, Scale(4), active ? theme.hover : theme.line, active ? theme.hover : theme.line);
        if (unsaved && i != under) { // A dot until the mouse comes near.
            const int size = Scale(8), x = (close.left + close.right - size) / 2, y = (close.top + close.bottom - size) / 2;
            painter.Round({x, y, x + size, y + size}, size / 2, theme.accent, theme.accent);
        } else if (active || i == under) {
            painter.Symbol(Icon::Close, close, Scale(12), overClose ? theme.text : theme.muted, theme.bar, theme.bar);
        }
    }
    if (const HWND arrows = FindWindowExW(window_, nullptr, UPDOWN_CLASSW, nullptr); arrows && IsWindowVisible(arrows)) {
        RECT box; // Tabs that do not fit stop here.
        GetWindowRect(arrows, &box);
        MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&box), 2);
        painter.Fill({box.left, 0, client.right, client.bottom - 1}, theme.bar);
        return;
    }
    const RECT add = AddRect();
    if (PtInRect(&add, mouse_)) painter.Round(add, Scale(4), theme.hover, theme.hover);
    painter.Symbol(Icon::Insert, add, Scale(18), theme.muted, theme.bar, theme.bar);
}

LRESULT CALLBACK TabStrip::Procedure(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR self) {
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, Procedure, 0);
    else if (reinterpret_cast<TabStrip*>(self)->window_ == window) return reinterpret_cast<TabStrip*>(self)->Handle(message, w, l);
    return DefSubclassProc(window, message, w, l);
}

LRESULT TabStrip::Handle(UINT message, WPARAM w, LPARAM l) {
    const POINT point{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    const auto onClose = [&](int tab) {
        const RECT box = CloseRect(tab);
        return PtInRect(&box, point) != 0;
    };
    switch (message) {
    case WM_PARENTNOTIFY:
        if (LOWORD(w) == WM_CREATE) SetWindowSubclass(reinterpret_cast<HWND>(l), Arrows, 1, reinterpret_cast<DWORD_PTR>(window_));
        break;
    case WM_NCHITTEST: return HTCLIENT; // Beside its tabs, where our + is, the control would let the mouse through.
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        Paint(BeginPaint(window_, &paint));
        EndPaint(window_, &paint);
        return 0;
    }
    case WM_MOUSEMOVE: {
        mouse_ = point;
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, window_, 0};
        TrackMouseEvent(&track);
        InvalidateRect(window_, nullptr, FALSE);
        if (dragging_ >= 0 && w & MK_LBUTTON) {
            const int over = TabAt(point);
            if (over >= 0 && over != dragging_) {
                // Only past the middle, or tabs of different widths would swap back and forth.
                const RECT box = TabRect(over);
                const int middle = (box.left + box.right) / 2;
                if (over > dragging_ ? point.x > middle : point.x < middle) {
                    events_.move(static_cast<std::size_t>(dragging_), static_cast<std::size_t>(over));
                    dragging_ = over;
                }
            }
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        mouse_ = {-1, -1};
        InvalidateRect(window_, nullptr, FALSE);
        break;
    case WM_LBUTTONDOWN: {
        const int tab = TabAt(point);
        const RECT add = AddRect();
        if (tab < 0) {
            if (PtInRect(&add, point)) events_.add();
            return 0;
        }
        if (onClose(tab)) {
            closing_ = tab;
            SetCapture(window_);
            return 0;
        }
        const LRESULT result = DefSubclassProc(window_, message, w, l); // Selects it.
        dragging_ = TabAt(point);
        SetCapture(window_);
        return result;
    }
    case WM_LBUTTONUP: {
        const int tab = std::exchange(closing_, -1);
        dragging_ = -1;
        if (GetCapture() == window_) ReleaseCapture();
        if (tab >= 0 && TabAt(point) == tab && onClose(tab)) events_.close(static_cast<std::size_t>(tab));
        return 0;
    }
    case WM_CAPTURECHANGED: closing_ = dragging_ = -1; break;
    case WM_MBUTTONUP:
        if (const int tab = TabAt(point); tab >= 0) events_.close(static_cast<std::size_t>(tab));
        return 0;
    default: break;
    }
    return DefSubclassProc(window_, message, w, l);
}

} // namespace mdpp::ui
