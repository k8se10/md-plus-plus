// Pop-up menus in the app's look and font. They stay ordinary Windows menus, so
// keys, screen readers and submenus work as everywhere.
#pragma once

#include "painter.h"

namespace mdpp::ui {

// For every menu this window opens. Call again when the fonts change.
void StyleMenus(HWND window, const Fonts* fonts);

} // namespace mdpp::ui
