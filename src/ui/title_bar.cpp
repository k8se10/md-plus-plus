#include "title_bar.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cwctype>

#include "commands.h"
#include "glass.h"
#include "resources.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

TitleBar* inMenu = nullptr; // The one whose menu is open; a hook has no other way to know.

constexpr int kButtons[] = {HTMINBUTTON, HTMAXBUTTON, HTCLOSE};
bool IsButton(LRESULT hit) { return hit == HTMINBUTTON || hit == HTMAXBUTTON || hit == HTCLOSE; }

int Border(UINT dpi) { return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi); }

} // namespace

bool TitleBar::Create(HWND parent, HINSTANCE instance, HMENU menu, std::function<void()> leave) {
    window_ = parent;
    menu_ = menu;
    leave_ = std::move(leave);
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        wchar_t text[64] = {};
        GetMenuStringW(menu, static_cast<UINT>(i), text, ARRAYSIZE(text), MF_BYPOSITION);
        const HWND button = CreateWindowExW(0, WC_BUTTONW, text, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | BS_OWNERDRAW, 0, 0, 0, 0, parent,
                                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kMenuFirst + i)), instance, nullptr);
        if (!button) return false;
        SetWindowSubclass(button, Button, static_cast<UINT_PTR>(i), reinterpret_cast<DWORD_PTR>(this));
        buttons_.push_back(button);
        labels_.push_back(text);
    }
    // With it Windows draws its own three buttons on the glass, behind ours.
    SetWindowLongPtrW(parent, GWL_STYLE, GetWindowLongPtrW(parent, GWL_STYLE) & ~WS_SYSMENU);
    SetWindowPos(parent, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    return true;
}

void TitleBar::SetFonts(const Fonts* fonts, UINT dpi) {
    fonts_ = fonts;
    dpi_ = dpi;
}

void TitleBar::SetDocument(std::wstring name, std::wstring folder) {
    name_ = std::move(name);
    folder_ = std::move(folder);
    Refresh();
}

void TitleBar::Refresh() const {
    RECT row;
    GetClientRect(window_, &row);
    row.bottom = Height();
    InvalidateRect(window_, &row, FALSE);
}

void TitleBar::Layout() {
    if (!fonts_) return;
    const HDC dc = GetDC(window_);
    const HGDIOBJ before = SelectObject(dc, fonts_->text.get());
    int x = Scale(38);
    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        RECT size{};
        DrawTextW(dc, labels_[i].c_str(), -1, &size, DT_CALCRECT | DT_SINGLELINE);
        const int width = size.right + Scale(18);
        MoveWindow(buttons_[i], x, Scale(5), width, Height() - Scale(9), TRUE);
        x += width;
    }
    SelectObject(dc, before);
    ReleaseDC(window_, dc);
    Refresh();
}

RECT TitleBar::CaptionButton(int hit) const {
    RECT client;
    GetClientRect(window_, &client);
    const int width = Scale(46), fromRight = hit == HTCLOSE ? 1 : hit == HTMAXBUTTON ? 2 : 3;
    return {client.right - fromRight * width, 0, client.right - (fromRight - 1) * width, Height()};
}

void TitleBar::Paint(Painter& painter) {
    if (!fonts_) return;
    const Theme& theme = CurrentTheme();
    RECT client;
    GetClientRect(window_, &client);
    painter.Fill({0, 0, client.right, Height()}, theme.bar);
    painter.Picture(static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, Scale(18), Scale(18), LR_SHARED)), {Scale(10), 0, Scale(34), Height()}, Scale(18));

    // The name in the middle of the window, or of what is free if it does not fit there.
    RECT last;
    GetWindowRect(buttons_.back(), &last);
    MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&last), 2);
    const int left = last.right + Scale(12), right = CaptionButton(HTMINBUTTON).left - Scale(12), gap = Scale(8);
    if (right > left) {
        const int name = std::min(painter.Width(name_, fonts_->strong.get()) + Scale(2), right - left);
        const int room = right - left - name - gap, folder = folder_.empty() || room < Scale(60) ? 0 : std::min(painter.Width(folder_, fonts_->caption.get()) + Scale(2), room);
        const int all = name + (folder ? gap + folder : 0), x = std::clamp((static_cast<int>(client.right) - all) / 2, left, right - all);
        painter.Text(name_, {x, 0, x + name, Height()}, fonts_->strong.get(), active_ ? theme.text : theme.muted, DT_LEFT | DT_NOPREFIX);
        if (folder) painter.Text(folder_, {x + name + gap, 0, x + all, Height()}, fonts_->caption.get(), theme.muted, DT_LEFT | DT_NOPREFIX | DT_PATH_ELLIPSIS);
    }

    constexpr COLORREF kCloseRed = RGB(0xE8, 0x3B, 0x4B);
    for (const int hit : kButtons) {
        const RECT box = CaptionButton(hit);
        const bool hot = hot_ == hit, pressed = hot && pressed_ == hit, close = hit == HTCLOSE;
        if (hot) {
            const COLORREF fill = close ? kCloseRed : theme.hover;
            painter.Round({box.left + Scale(4), box.top + Scale(5), box.right - Scale(4), box.bottom - Scale(4)}, Scale(7), pressed ? Mix(theme.bar, fill, 30) : fill, close ? kCloseRed : theme.line);
        }
        const Icon icon = close ? Icon::Close : hit == HTMINBUTTON ? Icon::Minimize : IsZoomed(window_) ? Icon::Restore : Icon::Maximize;
        const COLORREF ink = hot && close ? RGB(255, 255, 255) : active_ ? theme.text : theme.muted;
        painter.Symbol(icon, {box.left, box.top + Scale(1), box.right, box.bottom}, Scale(16), ink, ink, theme.bar);
    }
}

void TitleBar::DrawMenuButton(const DRAWITEMSTRUCT& item) const {
    if (!fonts_) return;
    const Theme& theme = CurrentTheme();
    const auto index = static_cast<std::size_t>(item.CtlID - kMenuFirst);
    const bool open = open_ == static_cast<int>(index), focus = GetFocus() == item.hwndItem;
    Painter painter(item.hDC, item.rcItem);
    painter.Fill(item.rcItem, theme.bar);
    if (open || focus || hotMenu_ == item.hwndItem) painter.Round({item.rcItem.left, item.rcItem.top, item.rcItem.right - 1, item.rcItem.bottom - 1}, Scale(6), open ? theme.accentSoft : theme.hover, focus && !open ? theme.accent : theme.line);
    painter.Text(labels_[index], item.rcItem, fonts_->text.get(), theme.text, DT_CENTER | (focus ? 0 : DT_HIDEPREFIX));
}

void TitleBar::FocusMenus() {
    if (!buttons_.empty()) SetFocus(buttons_.front());
}

// --- Menus ----------------------------------------------------------------

void TitleBar::Open(std::size_t index, bool keyboard) {
    if (open_ >= 0) return;
    const HWND before = GetFocus();
    const bool ours = std::ranges::find(buttons_, before) != buttons_.end();
    SetFocus(buttons_[index]); // View mode is another process and would take the keys.
    inMenu = this;
    const HHOOK hook = SetWindowsHookExW(WH_MSGFILTER, InMenu, nullptr, GetCurrentThreadId());
    for (next_ = static_cast<int>(index); next_ >= 0;) {
        open_ = std::exchange(next_, -1);
        const HWND button = buttons_[static_cast<std::size_t>(open_)];
        chosenIn_ = GetSubMenu(menu_, open_);
        opensMore_ = false;
        RedrawWindow(button, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
        RECT box;
        GetWindowRect(button, &box);
        if (keyboard) PostMessageW(window_, WM_KEYDOWN, VK_DOWN, 0); // Marks the first entry.
        TrackPopupMenu(chosenIn_, TPM_LEFTALIGN | TPM_TOPALIGN, box.left, box.bottom + Scale(2), 0, window_, nullptr);
        InvalidateRect(button, nullptr, FALSE);
    }
    open_ = -1;
    if (hook) UnhookWindowsHookEx(hook);
    inMenu = nullptr;
    if (before && !ours) SetFocus(before);
    else leave_();
    if (std::ranges::find(buttons_, GetFocus()) != buttons_.end()) SetFocus(window_); // The view was not ready to take it.
}

// Moves between the menus while one is open, as a menu bar does.
LRESULT CALLBACK TitleBar::InMenu(int code, WPARAM w, LPARAM l) {
    TitleBar* bar = inMenu;
    if (code != MSGF_MENU || !bar) return CallNextHookEx(nullptr, code, w, l);
    const MSG& message = *reinterpret_cast<const MSG*>(l);
    const int count = static_cast<int>(bar->buttons_.size());
    const auto go = [&](int to) {
        bar->next_ = to;
        EndMenu();
        return 1;
    };
    if (message.message == WM_MOUSEMOVE || message.message == WM_LBUTTONDOWN) {
        const HWND under = WindowFromPoint(message.pt);
        for (int i = 0; i < count; ++i) {
            if (bar->buttons_[static_cast<std::size_t>(i)] != under) continue;
            if (i != bar->open_) return go(i);
            if (message.message == WM_LBUTTONDOWN) return go(-1); // A second click closes it.
        }
    }
    if (message.message == WM_KEYDOWN) {
        if (message.wParam == VK_RIGHT && !bar->opensMore_) return go((bar->open_ + 1) % count);
        if (message.wParam == VK_LEFT && bar->chosenIn_ == GetSubMenu(bar->menu_, bar->open_)) return go((bar->open_ + count - 1) % count);
    }
    return CallNextHookEx(nullptr, code, w, l);
}

LRESULT CALLBACK TitleBar::Button(HWND button, UINT message, WPARAM w, LPARAM l, UINT_PTR index, DWORD_PTR self) {
    auto& bar = *reinterpret_cast<TitleBar*>(self);
    const std::size_t count = bar.buttons_.size();
    switch (message) {
    case WM_NCDESTROY: RemoveWindowSubclass(button, Button, index); break;
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: bar.Open(index, false); return 0;
    case WM_MOUSEMOVE:
        if (bar.hotMenu_ != button) {
            bar.hotMenu_ = button;
            InvalidateRect(button, nullptr, FALSE);
            TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, button, 0};
            TrackMouseEvent(&track);
        }
        break;
    case WM_MOUSELEAVE:
        if (bar.hotMenu_ == button) bar.hotMenu_ = nullptr;
        InvalidateRect(button, nullptr, FALSE);
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS: InvalidateRect(button, nullptr, FALSE); break;
    case WM_KEYDOWN:
        switch (w) {
        case VK_LEFT: SetFocus(bar.buttons_[(index + count - 1) % count]); return 0;
        case VK_RIGHT: SetFocus(bar.buttons_[(index + 1) % count]); return 0;
        case VK_DOWN:
        case VK_UP:
        case VK_SPACE:
        case VK_RETURN: bar.Open(index, true); return 0;
        case VK_TAB:
        case VK_ESCAPE: bar.leave_(); return 0;
        }
        break;
    case WM_CHAR: // A menu's underlined letter.
        SendMessageW(bar.window_, WM_SYSCOMMAND, SC_KEYMENU, static_cast<LPARAM>(w));
        return 0;
    }
    return DefSubclassProc(button, message, w, l);
}

// --- The window's frame ---------------------------------------------------

bool TitleBar::HasMenu(wchar_t letter) const {
    return std::ranges::any_of(labels_, [&](const std::wstring& label) {
        const std::size_t mark = label.find(L'&');
        return mark != std::wstring::npos && std::towlower(label[mark + 1]) == std::towlower(letter);
    });
}

LRESULT TitleBar::HitTest(LPARAM l) const {
    const LRESULT frame = DefWindowProcW(window_, WM_NCHITTEST, 0, l);
    if (frame != HTCLIENT) return frame;
    POINT at{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    ScreenToClient(window_, &at);
    if (at.y >= Height()) return HTCLIENT;
    if (at.y < Border(dpi_) / 2 && !IsZoomed(window_)) return HTTOP;
    for (const int hit : kButtons) {
        const RECT box = CaptionButton(hit);
        if (PtInRect(&box, at)) return hit;
    }
    return at.x < Scale(36) ? HTSYSMENU : HTCAPTION;
}

void TitleBar::WindowMenu(POINT at) {
    const HMENU menu = CreatePopupMenu();
    const bool zoomed = IsZoomed(window_), small = IsIconic(window_);
    const auto add = [&](UINT command, const wchar_t* text, bool on) { AppendMenuW(menu, MF_STRING | (on ? 0 : MF_GRAYED), command, text); };
    add(SC_RESTORE, L"&Restore", zoomed || small);
    add(SC_MOVE, L"&Move", !zoomed && !small);
    add(SC_SIZE, L"&Size", !zoomed && !small);
    add(SC_MINIMIZE, L"Mi&nimize", !small);
    add(SC_MAXIMIZE, L"Ma&ximize", !zoomed);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(SC_CLOSE, L"&Close\tAlt+F4", true);
    SetMenuDefaultItem(menu, SC_CLOSE, FALSE);
    if (GetFocus() == nullptr) SetFocus(window_); // View mode is another process and would take the keys.
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (command) PostMessageW(window_, WM_SYSCOMMAND, static_cast<WPARAM>(command), 0);
}

void TitleBar::Hover(LRESULT hit) {
    if (!IsButton(hit)) hit = HTNOWHERE;
    if (hit != HTNOWHERE) {
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE | TME_NONCLIENT, window_, 0};
        TrackMouseEvent(&track);
    }
    if (std::exchange(hot_, hit) != hit) Refresh();
}

std::optional<LRESULT> TitleBar::Handle(UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_NCCALCSIZE: {
        if (!w) return {};
        // The usual borders on the sides, and none on top: that row is ours.
        RECT& box = reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0];
        const LONG top = box.top;
        const LRESULT result = DefWindowProcW(window_, message, w, l);
        // A maximized window reaches past the top of its screen.
        box.top = top + (IsZoomed(window_) ? Border(GetDpiForWindow(window_)) : 0);
        return result;
    }
    case WM_NCHITTEST: return HitTest(l);
    case WM_NCMOUSEMOVE: Hover(static_cast<LRESULT>(w)); return {};
    case WM_MOUSEMOVE:
    case WM_NCMOUSELEAVE:
        pressed_ = HTNOWHERE;
        Hover(HTNOWHERE);
        return {};
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (w == HTSYSMENU) {
            if (message == WM_NCLBUTTONDBLCLK) {
                PostMessageW(window_, WM_SYSCOMMAND, SC_CLOSE, 0);
                return 0;
            }
            POINT below{0, Height()};
            ClientToScreen(window_, &below);
            WindowMenu(below);
            return 0;
        }
        if (!IsButton(static_cast<LRESULT>(w))) return {};
        pressed_ = static_cast<LRESULT>(w); // Windows would draw its old buttons here.
        Refresh();
        return 0;
    case WM_NCLBUTTONUP: {
        const LRESULT pressed = std::exchange(pressed_, HTNOWHERE);
        if (!IsButton(static_cast<LRESULT>(w))) return {};
        Refresh();
        if (pressed != static_cast<LRESULT>(w)) return 0;
        const WPARAM command = w == HTCLOSE ? SC_CLOSE : w == HTMINBUTTON ? SC_MINIMIZE : IsZoomed(window_) ? SC_RESTORE : SC_MAXIMIZE;
        PostMessageW(window_, WM_SYSCOMMAND, command, 0);
        return 0;
    }
    case WM_NCRBUTTONUP:
        if (w != HTCAPTION && w != HTSYSMENU) return {};
        WindowMenu({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        return 0;
    case WM_ACTIVATE:
        active_ = LOWORD(w) != WA_INACTIVE;
        Refresh();
        return {};
    case WM_MENUSELECT:
        if (open_ >= 0 && HIWORD(w) != 0xFFFF) {
            chosenIn_ = reinterpret_cast<HMENU>(l);
            opensMore_ = HIWORD(w) & MF_POPUP;
        }
        return {};
    case WM_SYSCOMMAND:
        if ((w & 0xFFF0) != SC_KEYMENU) return {};
        if (l == ' ') {
            POINT below{0, Height()};
            ClientToScreen(window_, &below);
            WindowMenu(below);
            return 0;
        }
        if (l == 0) {
            FocusMenus();
            return 0;
        }
        for (std::size_t i = 0; i < labels_.size(); ++i) {
            const std::size_t mark = labels_[i].find(L'&');
            if (mark == std::wstring::npos || std::towlower(labels_[i][mark + 1]) != std::towlower(static_cast<wint_t>(l))) continue;
            Open(i, true);
            return 0;
        }
        return {};
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(l);
        if (std::ranges::find(buttons_, item.hwndItem) == buttons_.end()) return {};
        DrawMenuButton(item);
        return TRUE;
    }
    case WM_COMMAND: // How accessibility tools press a button.
        if (LOWORD(w) < kMenuFirst || LOWORD(w) >= kMenuFirst + static_cast<int>(buttons_.size())) return {};
        if (HIWORD(w) == BN_CLICKED) Open(static_cast<std::size_t>(LOWORD(w) - kMenuFirst), true);
        return 0;
    }
    return {};
}

} // namespace mdpp::ui
