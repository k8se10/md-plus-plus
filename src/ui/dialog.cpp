#include "dialog.h"

#include <commctrl.h>

#include <algorithm>
#include <cstring>

#include "painter.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

struct Start {
    DLGPROC procedure;
    void* parameter;
};

bool IsBox(HWND control) {
    wchar_t type[16] = {};
    GetClassNameW(control, type, ARRAYSIZE(type));
    return _wcsicmp(type, WC_LISTBOXW) == 0 || _wcsicmp(type, WC_EDITW) == 0;
}

void DrawListItem(const DRAWITEMSTRUCT& item) {
    const Theme& theme = CurrentTheme();
    const bool selected = item.itemState & ODS_SELECTED;
    Painter painter(item.hDC, item.rcItem);
    painter.Fill(item.rcItem, selected ? theme.accentSoft : theme.page);
    if (item.itemID == static_cast<UINT>(-1)) return;
    std::wstring text(static_cast<std::size_t>(SendMessageW(item.hwndItem, LB_GETTEXTLEN, item.itemID, 0)), L'\0');
    SendMessageW(item.hwndItem, LB_GETTEXT, item.itemID, reinterpret_cast<LPARAM>(text.data()));
    const int gap = MulDiv(8, static_cast<int>(GetDpiForWindow(item.hwndItem)), 96);
    if (selected && item.itemState & ODS_FOCUS) painter.Fill({item.rcItem.left, item.rcItem.top, item.rcItem.left + gap / 3, item.rcItem.bottom}, theme.accent);
    painter.Text(text, {item.rcItem.left + gap, item.rcItem.top, item.rcItem.right, item.rcItem.bottom},
                 reinterpret_cast<HFONT>(SendMessageW(item.hwndItem, WM_GETFONT, 0, 0)), theme.text, DT_LEFT | DT_NOPREFIX);
}

LRESULT CALLBACK Themed(HWND dialog, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (const auto brush = ColorControls(message, w, l)) return *brush;
    switch (message) {
    case WM_MEASUREITEM: { // Only the lists ask; a window that is still being made has no DPI of its own.
        auto& item = *reinterpret_cast<MEASUREITEMSTRUCT*>(l);
        item.itemHeight = static_cast<UINT>(MulDiv(22, static_cast<int>(GetDpiForWindow(dialog)), 96));
        return TRUE;
    }
    case WM_DRAWITEM:
        DrawListItem(*reinterpret_cast<const DRAWITEMSTRUCT*>(l));
        return TRUE;
    case WM_NOTIFY:
        if (const auto drawn = DrawButton(*reinterpret_cast<const NMHDR*>(l))) return *drawn;
        break;
    case WM_PAINT: {
        const LRESULT result = DefSubclassProc(dialog, message, w, l);
        const HDC dc = GetDC(dialog);
        for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            if (!IsBox(child)) continue;
            RECT box;
            GetWindowRect(child, &box);
            MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&box), 2);
            InflateRect(&box, 1, 1);
            FrameRect(dc, &box, ThemeBrush(CurrentTheme().line));
        }
        ReleaseDC(dialog, dc);
        return result;
    }
    case WM_NCDESTROY: RemoveWindowSubclass(dialog, Themed, 0); break;
    default: break;
    }
    return DefSubclassProc(dialog, message, w, l);
}

INT_PTR CALLBACK Begin(HWND dialog, UINT message, WPARAM w, LPARAM l) {
    if (message != WM_INITDIALOG) return FALSE;
    const Start& start = *reinterpret_cast<const Start*>(l);
    ThemeFrame(dialog);
    SetWindowSubclass(dialog, Themed, 0, 0);
    SetWindowLongPtrW(dialog, DWLP_DLGPROC, reinterpret_cast<LONG_PTR>(start.procedure));
    return start.procedure(dialog, message, w, reinterpret_cast<LPARAM>(start.parameter));
}

} // namespace

Dialog::Dialog(const wchar_t* title, short width, short height) {
    DLGTEMPLATE header{};
    header.style = DS_MODALFRAME | DS_CENTER | DS_SHELLFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    header.cx = width;
    header.cy = height;
    template_.resize(sizeof header / sizeof(WORD));
    std::memcpy(template_.data(), &header, sizeof header);
    const auto text = [&](const wchar_t* c) {
        do template_.push_back(static_cast<WORD>(*c));
        while (*c++);
    };
    template_.push_back(0); // No menu.
    template_.push_back(0); // Default window class.
    text(title);
    template_.push_back(9); // Font size.
    text(kUiFont);
}

INT_PTR Dialog::Run(HINSTANCE instance, HWND parent, DLGPROC procedure, void* parameter) {
    std::vector<DWORD> aligned((template_.size() + 1) / 2);
    std::memcpy(aligned.data(), template_.data(), template_.size() * sizeof(WORD));
    Start start{procedure, parameter};
    return DialogBoxIndirectParamW(instance, reinterpret_cast<const DLGTEMPLATE*>(aligned.data()), parent, Begin, reinterpret_cast<LPARAM>(&start));
}

HWND AddControl(HWND dialog, const wchar_t* type, const std::wstring& text, DWORD style, RECT units, int id, DWORD extendedStyle) {
    RECT size{units.right, units.bottom, 0, 0}, corner{units.left, units.top, 0, 0};
    MapDialogRect(dialog, &size);
    MapDialogRect(dialog, &corner);
    // The dialog draws the edges, since Windows has none for dark mode.
    if (_wcsicmp(type, WC_LISTBOXW) == 0) style |= LBS_OWNERDRAWFIXED | LBS_HASSTRINGS;
    const HWND control = CreateWindowExW(extendedStyle & ~WS_EX_CLIENTEDGE, type, text.c_str(), WS_CHILD | WS_VISIBLE | style, corner.left, corner.top, size.left, size.top,
                                         dialog, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(control, WM_SETFONT, static_cast<WPARAM>(SendMessageW(dialog, WM_GETFONT, 0, 0)), 0);
    ThemeControl(control);
    return control;
}

std::optional<LRESULT> ColorControls(UINT message, WPARAM w, LPARAM) {
    const Theme& theme = CurrentTheme();
    const HDC dc = reinterpret_cast<HDC>(w);
    const auto colors = [&](COLORREF back) {
        SetTextColor(dc, theme.text);
        SetBkColor(dc, back);
        return reinterpret_cast<LRESULT>(ThemeBrush(back));
    };
    switch (message) {
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: return colors(theme.bar);
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: return colors(theme.page);
    default: return {};
    }
}

int ShowMessage(HWND parent, HINSTANCE instance, const std::wstring& text, UINT flags) {
    struct State {
        const std::wstring& text;
        UINT flags;
    } state{text, flags};
    const auto procedure = [](HWND dialog, UINT message, WPARAM w, LPARAM l) -> INT_PTR {
        if (message == WM_COMMAND) {
            const int id = LOWORD(w);
            // Escape sends IDCANCEL even where there is nothing to cancel.
            if (id == IDCANCEL && !GetDlgItem(dialog, IDCANCEL)) {
                if (GetDlgItem(dialog, IDOK)) EndDialog(dialog, IDOK);
                return TRUE;
            }
            if (GetDlgItem(dialog, id)) EndDialog(dialog, id);
            return TRUE;
        }
        if (message != WM_INITDIALOG) return FALSE;
        const State& given = *reinterpret_cast<const State*>(l);
        const int dpi = static_cast<int>(GetDpiForWindow(dialog));
        const auto scale = [&](int value) { return MulDiv(value, dpi, 96); };
        struct Button {
            int id;
            const wchar_t* text;
        };
        std::vector<Button> buttons;
        switch (given.flags & MB_TYPEMASK) {
        case MB_OKCANCEL: buttons = {{IDOK, L"OK"}, {IDCANCEL, L"Cancel"}}; break;
        case MB_YESNO: buttons = {{IDYES, L"&Yes"}, {IDNO, L"&No"}}; break;
        case MB_YESNOCANCEL: buttons = {{IDYES, L"&Yes"}, {IDNO, L"&No"}, {IDCANCEL, L"Cancel"}}; break;
        default: buttons = {{IDOK, L"OK"}}; break;
        }
        const UINT kind = given.flags & MB_ICONMASK;
        const PWSTR icon = kind == MB_ICONERROR ? IDI_ERROR : kind == MB_ICONWARNING ? IDI_WARNING : kind == MB_ICONQUESTION ? IDI_QUESTION : IDI_INFORMATION;
        MessageBeep(kind);
        const HFONT font = reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0));
        const HDC dc = GetDC(dialog);
        const HGDIOBJ before = SelectObject(dc, font);
        RECT words{0, 0, scale(420), 0};
        const UINT format = DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL;
        DrawTextW(dc, given.text.c_str(), -1, &words, DT_CALCRECT | format);
        SelectObject(dc, before);
        ReleaseDC(dialog, dc);
        const auto add = [&](const wchar_t* type, const wchar_t* label, DWORD style, RECT box, int id) {
            const HWND control = CreateWindowExW(0, type, label, WS_CHILD | WS_VISIBLE | style, box.left, box.top, box.right - box.left, box.bottom - box.top, dialog,
                                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), 0);
            ThemeControl(control);
            return control;
        };
        const int edge = scale(20), iconSize = scale(32), textLeft = edge + iconSize + scale(16), buttonWidth = scale(92), buttonHeight = scale(30), gap = scale(8);
        const int count = static_cast<int>(buttons.size());
        const int width = std::max({scale(340), textLeft + static_cast<int>(words.right) + edge, count * (buttonWidth + gap) + 2 * edge});
        const int textHeight = std::max(static_cast<int>(words.bottom), iconSize);
        const HWND picture = add(WC_STATICW, L"", SS_ICON | SS_REALSIZECONTROL, {edge, edge, edge + iconSize, edge + iconSize}, -1);
        SendMessageW(picture, STM_SETICON, reinterpret_cast<WPARAM>(LoadIconW(nullptr, icon)), 0);
        add(WC_STATICW, given.text.c_str(), SS_NOPREFIX | SS_EDITCONTROL, {textLeft, edge + std::max(0, (iconSize - static_cast<int>(words.bottom)) / 2), width - edge, edge + textHeight + 1}, 0xFFFF);
        const int top = edge + textHeight + scale(22), chosen = given.flags & MB_DEFBUTTON2 ? 1 : 0;
        int x = width - edge - count * buttonWidth - (count - 1) * gap;
        for (int i = 0; i < count; ++i, x += buttonWidth + gap) {
            const HWND button = add(WC_BUTTONW, buttons[static_cast<std::size_t>(i)].text, WS_TABSTOP | (i == chosen ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON),
                                    {x, top, x + buttonWidth, top + buttonHeight}, buttons[static_cast<std::size_t>(i)].id);
            if (i == chosen) {
                SendMessageW(dialog, DM_SETDEFID, static_cast<WPARAM>(buttons[static_cast<std::size_t>(i)].id), 0);
                SetFocus(button);
            }
        }
        RECT frame{0, 0, width, top + buttonHeight + scale(16)};
        AdjustWindowRectExForDpi(&frame, static_cast<DWORD>(GetWindowLongW(dialog, GWL_STYLE)), FALSE, static_cast<DWORD>(GetWindowLongW(dialog, GWL_EXSTYLE)), static_cast<UINT>(dpi));
        // Over the middle of its owner, but never off the screen.
        RECT owner;
        const HWND parentWindow = GetWindow(dialog, GW_OWNER);
        GetWindowRect(parentWindow ? parentWindow : GetDesktopWindow(), &owner);
        MONITORINFO monitor{sizeof monitor};
        GetMonitorInfoW(MonitorFromWindow(dialog, MONITOR_DEFAULTTONEAREST), &monitor);
        const LONG w2 = frame.right - frame.left, h2 = frame.bottom - frame.top;
        const LONG left = std::clamp((owner.left + owner.right - w2) / 2, monitor.rcWork.left, std::max(monitor.rcWork.left, monitor.rcWork.right - w2));
        const LONG topEdge = std::clamp((owner.top + owner.bottom - h2) / 2, monitor.rcWork.top, std::max(monitor.rcWork.top, monitor.rcWork.bottom - h2));
        SetWindowPos(dialog, nullptr, left, topEdge, w2, h2, SWP_NOZORDER | SWP_NOACTIVATE);
        return FALSE; // The focus is set.
    };
    return static_cast<int>(Dialog(L"MD++", 200, 80).Run(instance, parent, procedure, &state));
}

} // namespace mdpp::ui
