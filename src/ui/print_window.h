// Print: on white paper, with the browser's own preview, choice of printer and "Save
// as PDF". What View shows, or, by the switch at the top, what Edit shows.
#pragma once

#include <windows.h>

#include <optional>
#include <string>

#include "../convert/print_page.h"

namespace mdpp::ui {

struct PrintChoice {
    std::optional<convert::PrintPage> view; // Empty for what has no View, such as a program.
    convert::PrintPage edit;
};

// Starts with the view, if there is one. folder: of the document, for the pictures beside it. pictures: from other websites
// too. False if there is no browser to print with.
bool PrintDocument(HWND parent, HINSTANCE instance, const PrintChoice& choice, const std::wstring& folder, bool pictures);

std::string_view PrintStyle(); // viewer.css.

} // namespace mdpp::ui
