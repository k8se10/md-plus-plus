#include "command_finder.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>

#include "dialog.h"
#include "field.h"
#include "painter.h"
#include "glass.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kClass[] = L"MDPlusPlusFinder";
constexpr int kTextId = 1;
constexpr int kWidth = 640, kTop = 54, kRow = 44, kRows = 9, kFooter = 30;

struct State {
    const FinderAsk& ask;
    int dpi;
    Fonts fonts;
    HWND text = nullptr;
    std::vector<FinderItem> items;
    std::size_t at = 0;
    std::size_t first = 0; // The topmost row on screen.
    bool done = false;
    bool chosen = false;
    bool erased = false;

    int Scale(int value) const { return MulDiv(value, dpi, 96); }
    RECT Row(std::size_t row, int width) const {
        const int y = Scale(kTop + 6) + static_cast<int>(row) * Scale(kRow);
        return {Scale(8), y, width - Scale(8), y + Scale(kRow) - 2};
    }
};

std::wstring Typed(const State& state) {
    std::wstring typed(static_cast<std::size_t>(GetWindowTextLengthW(state.text)), L'\0');
    GetWindowTextW(state.text, typed.data(), static_cast<int>(typed.size()) + 1);
    return typed;
}

void Choose(State& state) { // An item that only tells something cannot be chosen.
    if (state.at < state.items.size() && state.items[state.at].run) state.chosen = state.done = true;
    else MessageBeep(MB_OK);
}

void Refresh(HWND window, State& state) {
    state.items = state.ask.search(Typed(state));
    state.at = state.first = 0;
    // As tall as its results, so there is nothing empty to look at.
    RECT client;
    GetClientRect(window, &client);
    const int rows = std::clamp(static_cast<int>(state.items.size()), 1, kRows);
    SetWindowPos(window, nullptr, 0, 0, client.right, state.Scale(kTop + 12 + rows * kRow + kFooter), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(window, nullptr, FALSE);
}

void Move(HWND window, State& state, int steps) {
    if (state.items.empty()) return;
    const int count = static_cast<int>(state.items.size());
    state.at = static_cast<std::size_t>(((static_cast<int>(state.at) + steps) % count + count) % count);
    state.first = std::clamp(state.first, state.at >= kRows ? state.at - (kRows - 1) : 0, state.at);
    InvalidateRect(window, nullptr, FALSE);
}

void Paint(HWND window, State& state, HDC dc) {
    const Theme& theme = CurrentTheme();
    RECT client;
    GetClientRect(window, &client);
    Painter painter(dc, client);
    painter.Round(client, 0, theme.bar, theme.line);
    painter.Fill({1, 1, client.right - 1, state.Scale(kTop)}, theme.page);
    painter.Fill({1, state.Scale(kTop), client.right - 1, state.Scale(kTop) + 1}, theme.line);
    painter.Symbol(Icon::Find, {state.Scale(12), 0, state.Scale(44), state.Scale(kTop)}, state.Scale(22), theme.accent, Mix(theme.accent, theme.page, 25), theme.page);
    for (std::size_t row = 0; row < kRows && state.first + row < state.items.size(); ++row) {
        const FinderItem& item = state.items[state.first + row];
        const RECT box = state.Row(row, client.right);
        const bool active = state.first + row == state.at;
        const COLORREF back = active ? theme.accentSoft : theme.bar;
        if (active) painter.Round(box, state.Scale(6), back, theme.accent);
        painter.Symbol(item.icon, {box.left + state.Scale(8), box.top, box.left + state.Scale(36), box.bottom}, state.Scale(24), item.tint, Mix(item.tint, back, 25), back);
        const int right = box.right - state.Scale(12), keys = painter.Width(item.keys, state.fonts.caption.get());
        painter.Text(item.keys, {right - keys - 2, box.top, right + 2, box.bottom}, state.fonts.caption.get(), theme.muted, DT_RIGHT | DT_NOPREFIX);
        const int left = box.left + state.Scale(48), name = std::min(painter.Width(item.name, state.fonts.strong.get()), right - keys - left - state.Scale(12));
        painter.Text(item.name, {left, box.top, left + name + 2, box.bottom}, state.fonts.strong.get(), theme.text, DT_LEFT | DT_NOPREFIX);
        const RECT rest{left + name + state.Scale(12), box.top, right - keys - state.Scale(10), box.bottom};
        if (rest.right > rest.left + state.Scale(20)) painter.Text(item.detail, rest, state.fonts.caption.get(), theme.muted, DT_LEFT | DT_NOPREFIX | DT_PATH_ELLIPSIS);
    }
    if (state.items.empty()) painter.Text(L"Nothing matches. Try another word, or press Esc.", state.Row(0, client.right), state.fonts.text.get(), theme.muted);
    painter.Text(state.ask.next ? L"\x2191 \x2193  choose      Enter  go      Tab  another language      Esc  close" : L"\x2191 \x2193  choose      Enter  go      Esc  close", {0, client.bottom - state.Scale(kFooter), client.right, client.bottom}, state.fonts.caption.get(), theme.muted);
}

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCALCSIZE) return 0; // It has a frame only so that Windows gives it glass; nothing of it shows.
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!state) return DefWindowProcW(window, message, w, l);
    const auto under = [&]() -> std::size_t { // items.size() for none.
        RECT client;
        GetClientRect(window, &client);
        for (std::size_t row = 0; row < kRows && state->first + row < state->items.size(); ++row) {
            const RECT box = state->Row(row, client.right);
            if (PtInRect(&box, {GET_X_LPARAM(l), GET_Y_LPARAM(l)})) return state->first + row;
        }
        return state->items.size();
    };
    switch (message) {
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT: return *ColorControls(message, w, l);
    case WM_PAINT: {
        PAINTSTRUCT paint;
        Paint(window, *state, BeginPaint(window, &paint));
        EndPaint(window, &paint);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == kTextId && HIWORD(w) == EN_CHANGE && state->text) Refresh(window, *state);
        return 0;
    case WM_MOUSEMOVE:
        if (const std::size_t item = under(); item < state->items.size() && item != state->at) {
            state->at = item;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEWHEEL: Move(window, *state, GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1); return 0;
    case WM_LBUTTONUP:
        if (const std::size_t item = under(); item < state->items.size()) {
            state->at = item;
            Choose(*state);
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE) state->done = true;
        else if (state->text) SetFocus(state->text);
        return 0;
    case WM_CLOSE: state->done = true; return 0;
    default: return DefWindowProcW(window, message, w, l);
    }
}

} // namespace

FinderAnswer ShowFinder(HWND owner, HINSTANCE instance, const FinderAsk& ask) {
    WNDCLASSEXW wc{sizeof wc};
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = Procedure;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    const UINT dpi = GetDpiForWindow(owner);
    State state{ask, static_cast<int>(dpi), Fonts(dpi)};
    RECT parent;
    GetClientRect(owner, &parent);
    const int width = std::min(state.Scale(kWidth), static_cast<int>(parent.right) - state.Scale(24)), height = state.Scale(kTop + 12 + kRows * kRow + kFooter);
    MONITORINFO monitor{sizeof monitor};
    GetMonitorInfoW(MonitorFromPoint(ask.at, MONITOR_DEFAULTTONEAREST), &monitor);
    const int left = ask.corner ? std::max<int>(monitor.rcWork.left, std::min<int>(ask.at.x, monitor.rcWork.right - width)) : ask.at.x - width / 2;
    const int top = ask.corner ? std::max<int>(monitor.rcWork.top, std::min<int>(ask.at.y, monitor.rcWork.bottom - height)) : ask.at.y;
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"Do anything", WS_POPUP | WS_CAPTION | WS_CLIPCHILDREN, left, top, width, height, owner, nullptr, instance, &state);
    if (!window) return {};
    const int line = state.Scale(36);
    state.text = CreateWindowExW(0, WC_EDITW, L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, state.Scale(46), (state.Scale(kTop) - line) / 2, width - state.Scale(56), line, window,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(kTextId)), instance, nullptr);
    SendMessageW(state.text, WM_SETFONT, reinterpret_cast<WPARAM>(state.fonts.large.get()), 0);
    SendMessageW(state.text, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(ask.question));
    ThemeControl(state.text);
    Refresh(window, state);
    constexpr DWORD kCorners = 33, kSmallRound = 3; // Rounded on Windows 11, ignored before it.
    DwmSetWindowAttribute(window, kCorners, &kSmallRound, sizeof kSmallRound);
    ThemeFrame(window, true);
    ShowWindow(window, SW_SHOW);
    WakeGlass(window);
    if (HasGlass(window)) KeepSolid(state.text);
    DressField(state.text);
    SetFocus(state.text);
    SendMessageW(owner, WM_NCACTIVATE, TRUE, 0); // The app still looks active.
    MSG message{};
    while (!state.done && GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (message.message == WM_KEYDOWN && (message.hwnd == state.text || message.hwnd == window)) {
            bool taken = true;
            switch (message.wParam) {
            case VK_UP: Move(window, state, -1); break;
            case VK_DOWN: Move(window, state, 1); break;
            case VK_PRIOR: Move(window, state, -std::min<int>(kRows, static_cast<int>(state.at))); break;
            case VK_NEXT: Move(window, state, std::min<int>(kRows, static_cast<int>(state.items.size()) - 1 - static_cast<int>(state.at))); break;
            case VK_RETURN: Choose(state); break;
            case VK_TAB:
                if (ask.next) {
                    SetWindowTextW(state.text, ask.next(Typed(state)).c_str());
                    SendMessageW(state.text, EM_SETSEL, 0x7FFF, 0x7FFF); // The caret goes behind it.
                }
                break;
            case VK_BACK:
                if (GetWindowTextLengthW(state.text) > 0) taken = false;
                else state.done = state.erased = ask.corner;
                break;
            case VK_ESCAPE: state.done = true; break;
            default: taken = false; break;
            }
            if (taken) continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (!state.done) PostQuitMessage(static_cast<int>(message.wParam)); // The app is closing.
    FinderAnswer answer{{}, {}, Typed(state), state.erased};
    if (state.chosen && state.at < state.items.size()) {
        answer.name = state.items[state.at].name;
        answer.run = std::move(state.items[state.at].run);
    }
    DestroyWindow(window);
    return answer;
}

} // namespace mdpp::ui
