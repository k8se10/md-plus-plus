// The look of Windows' own text boxes and lists: rounded like the buttons, with room around
// the text, and lit while they have the focus.
#pragma once

#include <windows.h>

namespace mdpp::ui {

void DressField(HWND control); // Once, after it is made. Give it its full size; the room is inside.

} // namespace mdpp::ui
