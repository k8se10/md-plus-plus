// Every colour in the app, and the Windows calls that apply them to menus, title
// bars and standard controls. Follows the Windows light, dark or contrast theme
// unless the user picks one.
#pragma once

#include <windows.h>

#include "../editor/editor_view.h"

namespace mdpp::ui {

enum class ThemeChoice { System, Light, Dark };

// One colour per command layer, so a glance says where you are.
enum class Tint { Text, Blocks, Insert, Lines, File, Reading, Count };

struct Theme {
    bool dark = false;
    COLORREF page;       // Behind text.
    COLORREF bar;        // Title bar, menus, tabs and status.
    COLORREF raised;     // Buttons and command tiles.
    COLORREF hover;
    COLORREF line;       // Borders.
    COLORREF text;
    COLORREF muted;
    COLORREF accent;     // What is active.
    COLORREF onAccent;
    COLORREF accentSoft; // Behind something switched on.
    editor::Palette editor;
    COLORREF tints[static_cast<int>(Tint::Count)];

    COLORREF Of(Tint tint) const { return tints[static_cast<int>(tint)]; }
};

COLORREF Mix(COLORREF over, COLORREF under, int percent);

const Theme& CurrentTheme();
Theme PaperTheme(); // Light, whatever is chosen.
void ChooseTheme(ThemeChoice choice); // Also call when Windows' own setting changes.

HBRUSH ThemeBrush(COLORREF color); // Owned by the theme; valid until it changes.
void ThemeFrame(HWND window, bool glass = false); // Title bar, and see-through if wanted and possible.
void ThemeControl(HWND control);   // Scroll bars and the insides of a standard control.

} // namespace mdpp::ui
