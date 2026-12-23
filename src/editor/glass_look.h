#pragma once

#include <windows.h>

namespace mdpp::editor {

struct Glass {
    COLORREF page = 0; // The text is drawn on this.
    int tint = 100;    // How much of it stays, in percent.
};

} // namespace mdpp::editor
