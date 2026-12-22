#include "picker.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>

#include "painter.h"
#include "glass.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kClass[] = L"MDPlusPlusPicker";
constexpr wchar_t kKeys[] = L"123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr int kLargestSample = 30;

struct State {
    const std::wstring& title;
    const std::vector<Choice>& choices;
    int columns;
    int dpi;
    Fonts fonts;
    std::vector<platform::UniqueGdi<HFONT>> samples;
    std::size_t at = 0;
    std::optional<std::size_t> chosen;
    bool done = false;

    int Scale(int value) const { return MulDiv(value, dpi, 96); }
    bool Swatches() const { return choices[0].color.has_value(); }
    bool Details() const { return !choices[0].detail.empty(); }
    int CellWidth() const { return Scale(Swatches() ? 92 : Details() ? 430 : 220); }
    int CellHeight() const { return Scale(Swatches() ? 58 : Details() ? 52 : 38); }
    RECT Cell(std::size_t i) const {
        const int column = static_cast<int>(i) % columns, row = static_cast<int>(i) / columns;
        const int x = Scale(8) + column * (CellWidth() + Scale(4)), y = Scale(34) + row * (CellHeight() + Scale(4));
        return {x, y, x + CellWidth(), y + CellHeight()};
    }
    SIZE Size() const {
        const RECT last = Cell(choices.size() - 1);
        return {Scale(8) + columns * (CellWidth() + Scale(4)) + Scale(4), last.bottom + Scale(8)};
    }
};

void Paint(HWND window, State& state, HDC dc) {
    const Theme& theme = CurrentTheme();
    RECT client;
    GetClientRect(window, &client);
    Painter painter(dc, client);
    painter.Fill(client, theme.bar);
    painter.Round(client, 0, theme.bar, theme.line);
    painter.Text(state.title, {state.Scale(12), state.Scale(4), client.right, state.Scale(32)}, state.fonts.strong.get(), theme.text, DT_LEFT);
    for (std::size_t i = 0; i < state.choices.size(); ++i) {
        const Choice& choice = state.choices[i];
        const RECT box = state.Cell(i);
        const bool active = i == state.at;
        painter.Round(box, state.Scale(6), active ? theme.accentSoft : theme.raised, active ? theme.accent : theme.line);
        const int size = state.Scale(16);
        const RECT cap{box.left + state.Scale(5), box.top + state.Scale(5), box.left + state.Scale(5) + size, box.top + state.Scale(5) + size};
        RECT words{box.left + state.Scale(30), box.top, box.right - state.Scale(6), box.bottom};
        if (choice.color) {
            painter.Round({box.left + state.Scale(26), box.top + state.Scale(8), box.right - state.Scale(8), box.top + state.Scale(32)}, state.Scale(4), *choice.color, theme.line);
            words = {box.left + 2, box.bottom - state.Scale(22), box.right - 2, box.bottom - state.Scale(3)};
        }
        painter.Round(cap, state.Scale(3), active ? theme.accent : theme.bar, active ? theme.accent : theme.line);
        painter.Text(std::wstring_view(&kKeys[i], 1), cap, state.fonts.key.get(), active ? theme.onAccent : theme.muted);
        if (!choice.detail.empty()) {
            words.top += state.Scale(4);
            words.bottom = words.top + state.Scale(22);
            painter.Text(choice.detail, {words.left, words.bottom, words.right, box.bottom - state.Scale(5)}, state.fonts.caption.get(), theme.muted, DT_LEFT);
        }
        painter.Text(choice.name, words, !choice.detail.empty() ? state.fonts.strong.get() : state.samples[i] ? state.samples[i].get() : choice.color ? state.fonts.caption.get() : state.fonts.text.get(), theme.text,
                     choice.color ? DT_CENTER : DT_LEFT);
    }
}

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCALCSIZE) return 0; // It has a frame only so that Windows gives it glass; nothing of it shows.
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!state) return DefWindowProcW(window, message, w, l);
    const std::size_t count = state->choices.size();
    const auto under = [&]() -> std::optional<std::size_t> {
        const POINT point{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        for (std::size_t i = 0; i < count; ++i) {
            const RECT box = state->Cell(i);
            if (PtInRect(&box, point)) return i;
        }
        return {};
    };
    const auto move = [&](std::size_t to) {
        if (to >= count || to == state->at) return;
        state->at = to;
        InvalidateRect(window, nullptr, FALSE);
    };
    const auto finish = [&](std::optional<std::size_t> chosen) {
        state->chosen = chosen;
        state->done = true;
    };
    switch (message) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        Paint(window, *state, BeginPaint(window, &paint));
        EndPaint(window, &paint);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (const auto item = under()) move(*item);
        return 0;
    case WM_LBUTTONUP:
        if (const auto item = under()) finish(item);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE) finish(state->chosen);
        return 0;
    case WM_CLOSE: finish({}); return 0;
    case WM_SYSKEYDOWN: // The Alt that opened this may still be down.
    case WM_KEYDOWN: {
        const std::size_t columns = static_cast<std::size_t>(state->columns);
        switch (w) {
        case VK_ESCAPE: finish({}); return 0;
        case VK_RETURN:
        case VK_SPACE: finish(state->at); return 0;
        case VK_LEFT: move(state->at - 1); return 0;
        case VK_RIGHT: move(state->at + 1); return 0;
        case VK_UP: move(state->at - columns); return 0;
        case VK_DOWN: move(state->at + columns); return 0;
        default: break;
        }
        const std::wstring_view keys(kKeys, count);
        const wchar_t key = w >= VK_NUMPAD1 && w <= VK_NUMPAD9 ? static_cast<wchar_t>(L'1' + w - VK_NUMPAD1) : static_cast<wchar_t>(w);
        if (const std::size_t item = keys.find(key); item != std::wstring_view::npos) finish(item);
        return 0;
    }
    default: return DefWindowProcW(window, message, w, l);
    }
}

} // namespace

std::optional<std::size_t> Pick(HWND owner, HINSTANCE instance, POINT screen, const std::wstring& title, const std::vector<Choice>& choices, int columns) {
    if (choices.empty() || choices.size() >= ARRAYSIZE(kKeys)) return {};
    WNDCLASSEXW wc{sizeof wc};
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = Procedure;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    const UINT dpi = GetDpiForWindow(owner);
    State state{title, choices, columns, static_cast<int>(dpi), Fonts(dpi), {}, 0, {}, false};
    for (const Choice& choice : choices) {
        LOGFONTW font{};
        GetObjectW(state.fonts.text.get(), sizeof font, &font);
        if (!choice.font.empty()) wcsncpy_s(font.lfFaceName, choice.font.c_str(), _TRUNCATE);
        if (choice.size) font.lfHeight = -state.Scale(std::min(choice.size, kLargestSample));
        state.samples.emplace_back(choice.font.empty() && !choice.size ? nullptr : CreateFontIndirectW(&font));
    }
    const SIZE size = state.Size();
    MONITORINFO monitor{sizeof monitor};
    GetMonitorInfoW(MonitorFromPoint(screen, MONITOR_DEFAULTTONEAREST), &monitor);
    const int x = std::max(monitor.rcWork.left, std::min(screen.x, monitor.rcWork.right - size.cx));
    const int y = std::max(monitor.rcWork.top, std::min(screen.y, monitor.rcWork.bottom - size.cy));
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, title.c_str(), WS_POPUP | WS_CAPTION, x, y, size.cx, size.cy, owner, nullptr, instance, &state);
    if (!window) return {};
    constexpr DWORD kCorners = 33, kSmallRound = 3; // Rounded on Windows 11, ignored before it.
    DwmSetWindowAttribute(window, kCorners, &kSmallRound, sizeof kSmallRound);
    ThemeFrame(window, true);
    ShowWindow(window, SW_SHOW);
    WakeGlass(window);
    SendMessageW(owner, WM_NCACTIVATE, TRUE, 0); // The app still looks active.
    MSG message{};
    while (!state.done && GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (!state.done) PostQuitMessage(static_cast<int>(message.wParam)); // The app is closing.
    DestroyWindow(window);
    return state.chosen;
}

} // namespace mdpp::ui
