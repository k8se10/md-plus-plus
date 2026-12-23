#include "status_bar.h"

#include <commctrl.h>
#include <windowsx.h>

#include <string>

#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kFonts[] = L"MDPlusPlusFonts", kHot[] = L"MDPlusPlusHot"; // Window properties.
constexpr int kFirstClickable = 2;

void Paint(HWND bar, HDC dc) {
    const auto* fonts = static_cast<const Fonts*>(GetPropW(bar, kFonts));
    if (!fonts) return;
    const Theme& theme = CurrentTheme();
    const int dpi = static_cast<int>(GetDpiForWindow(bar)), gap = MulDiv(10, dpi, 96), hot = static_cast<int>(reinterpret_cast<INT_PTR>(GetPropW(bar, kHot))) - 1;
    RECT client;
    GetClientRect(bar, &client);
    Painter painter(dc, client);
    painter.Fill(client, theme.bar);
    painter.Fill({0, 0, client.right, 1}, theme.line);
    for (int i = 0, count = static_cast<int>(SendMessageW(bar, SB_GETPARTS, 0, 0)); i < count; ++i) {
        RECT box;
        SendMessageW(bar, SB_GETRECT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&box));
        std::wstring text(LOWORD(SendMessageW(bar, SB_GETTEXTLENGTHW, static_cast<WPARAM>(i), 0)), L'\0');
        SendMessageW(bar, SB_GETTEXTW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(text.data()));
        box = {box.left, 1, i + 1 == count ? client.right : box.right, client.bottom};
        const bool clickable = i >= kFirstClickable;
        if (clickable && i == hot) painter.Fill(box, theme.hover);
        painter.Text(text, {box.left + gap, box.top, box.right - gap / 2, box.bottom}, fonts->text.get(), clickable && i == hot ? theme.text : theme.muted, DT_LEFT | DT_NOPREFIX);
    }
}

LRESULT CALLBACK Procedure(HWND bar, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    const auto setHot = [&](int part) {
        const HANDLE next = reinterpret_cast<HANDLE>(static_cast<INT_PTR>(part + 1));
        if (GetPropW(bar, kHot) == next) return;
        SetPropW(bar, kHot, next);
        InvalidateRect(bar, nullptr, FALSE);
    };
    switch (message) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        Paint(bar, BeginPaint(bar, &paint));
        EndPaint(bar, &paint);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int over = -1;
        for (int i = kFirstClickable, count = static_cast<int>(SendMessageW(bar, SB_GETPARTS, 0, 0)); i < count; ++i) {
            RECT box;
            SendMessageW(bar, SB_GETRECT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&box));
            if (GET_X_LPARAM(l) >= box.left && GET_X_LPARAM(l) < box.right) over = i;
        }
        setHot(over);
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, bar, 0};
        TrackMouseEvent(&track);
        break;
    }
    case WM_MOUSELEAVE: setHot(-1); break;
    case WM_NCDESTROY:
        RemovePropW(bar, kFonts);
        RemovePropW(bar, kHot);
        RemoveWindowSubclass(bar, Procedure, 0);
        break;
    default: break;
    }
    return DefSubclassProc(bar, message, w, l);
}

} // namespace

void StyleStatusBar(HWND bar) { SetWindowSubclass(bar, Procedure, 0, 0); }

void SetStatusBarFonts(HWND bar, const Fonts* fonts) {
    SetPropW(bar, kFonts, const_cast<Fonts*>(fonts));
    SendMessageW(bar, WM_SETFONT, reinterpret_cast<WPARAM>(fonts->text.get()), TRUE);
    SendMessageW(bar, SB_SETMINHEIGHT, static_cast<WPARAM>(MulDiv(24, static_cast<int>(GetDpiForWindow(bar)), 96)), 0);
}

} // namespace mdpp::ui
