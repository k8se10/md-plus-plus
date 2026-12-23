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

// Shows the finder with its top edge centred on a screen point. search returns
// the best items first, for each change of the typed text. Returns what to do,
// or nothing if it was closed. chosen receives the name.
std::function<void()> ShowFinder(HWND owner, HINSTANCE instance, POINT top, const std::function<std::vector<FinderItem>(const std::wstring&)>& search,
                                 std::wstring& chosen);

} // namespace mdpp::ui
