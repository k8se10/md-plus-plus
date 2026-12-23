#include "field.h"

#include <commctrl.h>

#include <algorithm>

#include "glass.h"
#include "painter.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr int kCorner = 5; // The same as DrawButton's.

int Scaled(HWND control, int value) { return MulDiv(value, static_cast<int>(GetDpiForWindow(control)), 96); }

bool IsLine(HWND control) {
    wchar_t type[16] = {};
    GetClassNameW(control, type, ARRAYSIZE(type));
    return _wcsicmp(type, WC_EDITW) == 0 && !(GetWindowLongW(control, GWL_STYLE) & ES_MULTILINE);
}

SIZE Room(HWND control, int height) {
    if (!IsLine(control)) return {Scaled(control, 4), Scaled(control, 4)};
    TEXTMETRICW text{};
    const HDC dc = GetDC(control);
    const HGDIOBJ before = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0)));
    GetTextMetricsW(dc, &text);
    SelectObject(dc, before);
    ReleaseDC(control, dc);
    return {Scaled(control, 7), std::max(1L, (height - text.tmHeight) / 2)}; // Windows writes at the top; this puts the line in the middle.
}

void Paint(HWND control) {
    const Theme& theme = CurrentTheme();
    RECT all;
    GetWindowRect(control, &all);
    OffsetRect(&all, -all.left, -all.top);
    const SIZE room = Room(control, all.bottom);
    const HDC dc = GetWindowDC(control);
    ExcludeClipRect(dc, room.cx, room.cy, all.right - room.cx, all.bottom - room.cy); // The text, and the scroll bars.
    {
        Painter painter(dc, all, control);
        painter.Fill(all, theme.bar);
        painter.Round(all, Scaled(control, kCorner), theme.page, GetFocus() == control ? theme.accent : theme.line, true);
    }
    ReleaseDC(control, dc);
}

LRESULT CALLBACK Field(HWND control, UINT message, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    switch (message) {
    case WM_NCCALCSIZE: {
        RECT& box = w ? reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0] : *reinterpret_cast<RECT*>(l);
        const SIZE room = Room(control, box.bottom - box.top);
        InflateRect(&box, -room.cx, -room.cy);
        break;
    }
    case WM_NCPAINT: {
        const LRESULT result = DefSubclassProc(control, message, w, l);
        Paint(control);
        return result;
    }
    case WM_NCHITTEST: { // A click beside the text still belongs to it.
        const LRESULT hit = DefSubclassProc(control, message, w, l);
        return hit == HTNOWHERE || hit == HTBORDER ? HTCLIENT : hit;
    }
    case WM_SETFONT: {
        const LRESULT result = DefSubclassProc(control, message, w, l);
        SetWindowPos(control, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return result;
    }
    case WM_SETFOCUS:
    case WM_KILLFOCUS: {
        const LRESULT result = DefSubclassProc(control, message, w, l);
        RedrawWindow(control, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
        return result;
    }
    case WM_SIZE:
        if (HasGlass(control)) { // Nothing solid may stick out past its corners there.
            RECT all;
            GetWindowRect(control, &all);
            const int round = 2 * Scaled(control, kCorner) + 1;
            SetWindowRgn(control, CreateRoundRectRgn(0, 0, all.right - all.left + 1, all.bottom - all.top + 1, round, round), TRUE);
        }
        break;
    case WM_NCDESTROY: RemoveWindowSubclass(control, Field, id); break;
    default: break;
    }
    return DefSubclassProc(control, message, w, l);
}

} // namespace

void DressField(HWND control) {
    SetWindowSubclass(control, Field, 1, 0);
    SetWindowPos(control, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

} // namespace mdpp::ui
