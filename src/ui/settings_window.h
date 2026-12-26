// The window for how writing looks and works: font, tabs and typing help.
#pragma once

#include <windows.h>

#include <functional>

#include "../editor/editor_view.h"

namespace mdpp::ui {

// Shows each change at once through show. True if the user kept them.
bool ShowSettings(HWND parent, HINSTANCE instance, editor::WritingOptions& options, const std::function<void(const editor::WritingOptions&)>& show);

} // namespace mdpp::ui
