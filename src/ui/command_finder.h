// The finder: one box that reaches every command, open tab, recent file and
// heading. Type a few letters, press Enter.
#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "icons.h"

namespace mdpp::ui {

struct FinderItem {
    std::wstring name;
    std::wstring detail;
    std::wstring keys;
    Icon icon;
    COLORREF tint;
    std::function<void()> run;
};

struct FinderAsk {
    POINT at{};           // On screen: the middle of its top edge,
    bool corner = false;  // or its top left corner. It moves up if there is no room below.
    const wchar_t* question = L"";
    std::function<std::vector<FinderItem>(const std::wstring&)> search; // The best items first, for each change of the typed text.
    std::function<std::wstring(const std::wstring&)> next;              // What Tab makes of the typed text.
};
struct FinderAnswer {
    std::function<void()> run; // Nothing if it was closed.
    std::wstring name, typed;
    bool erased = false;       // Closed with Backspace, when there was nothing left to erase.
};
FinderAnswer ShowFinder(HWND owner, HINSTANCE instance, const FinderAsk& ask);

} // namespace mdpp::ui
