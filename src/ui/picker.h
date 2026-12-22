// A small pop-up to choose one of a few things, used wherever a command needs a
// choice. Works like the command deck: every item has a key, and arrows, Enter,
// Escape and the mouse work too.
#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

namespace mdpp::ui {

struct Choice {
    std::wstring name;
    std::optional<COLORREF> color; // Shown as a swatch.
    std::wstring font;             // Shown in its own letters.
    int size = 0;                  // Shown at this size, in pixels.
    std::wstring detail = {};      // A line of explanation under the name.
};

// screen is where its top left corner goes, if it fits there.
std::optional<std::size_t> Pick(HWND owner, HINSTANCE instance, POINT screen, const std::wstring& title, const std::vector<Choice>& choices, int columns);

} // namespace mdpp::ui
