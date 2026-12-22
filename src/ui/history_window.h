// The History window: pick an old version, see which parts differ from the
// document now, and bring back one part or all of it.
#pragma once

#include <windows.h>

#include <functional>
#include <string>

#include "../history/log.h"

namespace mdpp::ui {

struct HistoryActions {
    std::function<std::string()> currentText;
    // Replaces lines [begin, end), counted from 0, as one undoable edit.
    std::function<void(std::size_t begin, std::size_t end, const std::string& text)> replaceLines;
};

void ShowHistory(HWND parent, HINSTANCE instance, const history::Log& log, const std::wstring& name, const HistoryActions& actions);

} // namespace mdpp::ui
