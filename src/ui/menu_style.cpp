#include "menu_style.h"

#include <commctrl.h>

#include <algorithm>
#include <cwctype>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "theme.h"

namespace mdpp::ui {
namespace {

struct Entry {
    std::wstring name, keys;
    bool separator = false;
};
// Windows hands each entry back by address. Kept until its menu opens again or is gone.
std::map<HMENU, std::vector<std::unique_ptr<Entry>>> menus;

int Scaled(HWND window, int value) { return MulDiv(value, static_cast<int>(GetDpiForWindow(window)), 96); }

void Prepare(HMENU menu) {
    std::erase_if(menus, [](const auto& each) { return !IsMenu(each.first); });
    auto& entries = menus[menu];
    std::vector<std::unique_ptr<Entry>> fresh;
    const int count = GetMenuItemCount(menu);
    for (int i = 0; i < count; ++i) {
        wchar_t text[512] = {};
        MENUITEMINFOW info{sizeof info};
        info.fMask = MIIM_FTYPE | MIIM_STRING;
        info.dwTypeData = text;
        info.cch = ARRAYSIZE(text);
        if (!GetMenuItemInfoW(menu, static_cast<UINT>(i), TRUE, &info)) continue;
        auto entry = std::make_unique<Entry>();
        entry->name = text;
        if (const std::size_t tab = entry->name.find(L'\t'); tab != std::wstring::npos) {
            entry->keys = entry->name.substr(tab + 1);
            entry->name.resize(tab);
        }
        entry->separator = info.fType & MFT_SEPARATOR;
        info.fMask = MIIM_FTYPE | MIIM_DATA;
        info.fType |= MFT_OWNERDRAW;
        info.dwItemData = reinterpret_cast<ULONG_PTR>(entry.get());
        SetMenuItemInfoW(menu, static_cast<UINT>(i), TRUE, &info);
        fresh.push_back(std::move(entry));
    }
    entries = std::move(fresh); // Only now does nothing point to the old ones.
    MENUINFO look{sizeof look};
    look.fMask = MIM_BACKGROUND;
    look.hbrBack = ThemeBrush(CurrentTheme().bar);
    SetMenuInfo(menu, &look);
}

void Measure(HWND window, const Fonts& fonts, MEASUREITEMSTRUCT& item) {
    const auto& entry = *reinterpret_cast<const Entry*>(item.itemData);
    if (entry.separator) {
        item.itemHeight = static_cast<UINT>(Scaled(window, 9));
        return;
    }
    const HDC dc = GetDC(window);
    const HGDIOBJ before = SelectObject(dc, fonts.text.get());
    RECT name{}, keys{};
    DrawTextW(dc, entry.name.c_str(), -1, &name, DT_CALCRECT | DT_SINGLELINE);
    DrawTextW(dc, entry.keys.c_str(), -1, &keys, DT_CALCRECT | DT_SINGLELINE);
    SelectObject(dc, before);
    ReleaseDC(window, dc);
    item.itemHeight = static_cast<UINT>(std::max(static_cast<int>(name.bottom) + Scaled(window, 8), Scaled(window, 28)));
    item.itemWidth = static_cast<UINT>(name.right + (entry.keys.empty() ? 0 : keys.right + Scaled(window, 28)) + Scaled(window, 48));
}

void Draw(HWND window, const Fonts& fonts, const DRAWITEMSTRUCT& item) {
    const auto& entry = *reinterpret_cast<const Entry*>(item.itemData);
    const Theme& theme = CurrentTheme();
    const RECT& box = item.rcItem;
    const auto scale = [&](int value) { return Scaled(window, value); };
    Painter painter(item.hDC, box);
    painter.Fill(box, theme.bar);
    if (entry.separator) {
        const int middle = (box.top + box.bottom) / 2;
        painter.Fill({box.left + scale(10), middle, box.right - scale(10), middle + 1}, theme.line);
        return;
    }
    const bool off = item.itemState & (ODS_DISABLED | ODS_GRAYED), hot = item.itemState & ODS_SELECTED;
    if (hot) painter.Round({box.left + scale(3), box.top + 1, box.right - scale(3), box.bottom - 1}, scale(5), off ? theme.hover : theme.accentSoft, off ? theme.hover : theme.accentSoft);
    const COLORREF ink = off ? Mix(theme.muted, theme.bar, 60) : theme.text;
    if (item.itemState & ODS_CHECKED) {
        const int size = scale(7), x = box.left + scale(14), y = (box.top + box.bottom - size) / 2;
        painter.Round({x, y, x + size + 1, y + size + 1}, size, theme.accent, theme.accent);
    }
    const UINT marks = item.itemState & ODS_NOACCEL ? DT_HIDEPREFIX : 0;
    painter.Text(entry.name, {box.left + scale(32), box.top, box.right - scale(14), box.bottom}, fonts.text.get(), ink, DT_LEFT | marks);
    painter.Text(entry.keys, {box.left, box.top, box.right - scale(16), box.bottom}, fonts.caption.get(), off ? ink : theme.muted, DT_RIGHT | DT_NOPREFIX);
}

// Windows does not know the underlined letters of entries it did not draw.
LRESULT Letter(HMENU menu, wchar_t typed) {
    const auto found = menus.find(menu);
    if (found == menus.end()) return MAKELRESULT(0, MNC_IGNORE);
    for (std::size_t i = 0; i < found->second.size(); ++i) {
        const std::wstring& name = found->second[i]->name;
        const std::size_t mark = name.find(L'&');
        if (mark != std::wstring::npos && mark + 1 < name.size() && std::towlower(name[mark + 1]) == std::towlower(typed)) return MAKELRESULT(i, MNC_EXECUTE);
    }
    return MAKELRESULT(0, MNC_IGNORE);
}

LRESULT CALLBACK Styled(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data) {
    const Fonts& fonts = *reinterpret_cast<const Fonts*>(data);
    switch (message) {
    case WM_INITMENUPOPUP: {
        const LRESULT result = DefSubclassProc(window, message, w, l); // The app fills it first.
        Prepare(reinterpret_cast<HMENU>(w));
        return result;
    }
    case WM_MEASUREITEM: {
        auto& item = *reinterpret_cast<MEASUREITEMSTRUCT*>(l);
        if (item.CtlType != ODT_MENU || !item.itemData) break;
        Measure(window, fonts, item);
        return TRUE;
    }
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(l);
        if (item.CtlType != ODT_MENU || !item.itemData) break;
        Draw(window, fonts, item);
        return TRUE;
    }
    case WM_MENUCHAR: return Letter(reinterpret_cast<HMENU>(l), static_cast<wchar_t>(LOWORD(w)));
    case WM_NCDESTROY: RemoveWindowSubclass(window, Styled, id); break;
    default: break;
    }
    return DefSubclassProc(window, message, w, l);
}

} // namespace

void StyleMenus(HWND window, const Fonts* fonts) { SetWindowSubclass(window, Styled, 1, reinterpret_cast<DWORD_PTR>(fonts)); }

} // namespace mdpp::ui
