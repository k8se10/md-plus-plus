// Draws the standard status bar in the app's look. Parts from the third on open
// a menu when clicked, and light up under the mouse to say so.
#pragma once

#include <windows.h>

#include "painter.h"

namespace mdpp::ui {

void StyleStatusBar(HWND bar);
void SetStatusBarFonts(HWND bar, const Fonts* fonts); // fonts must outlive the bar or be replaced first.

} // namespace mdpp::ui
