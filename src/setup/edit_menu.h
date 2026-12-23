// "Edit with MD++" in the menu that a right-click on a file opens. No UI.
#pragma once

#include <filesystem>

#include "install.h"

namespace mdpp::setup {

enum class MenuPlace {
    First,  // Windows 11's own menu.
    Second, // Windows 10's only menu, which Windows 11 keeps under "Show more options".
};
MenuPlace AddEditMenu(const std::filesystem::path& app, const Places& places);
void DropEditMenu(const Places& places);
bool HasEditMenu(const std::filesystem::path& app, const Places& places); // For this copy of MD++.
bool HasFirstMenu(); // Whether this Windows has two of them.

} // namespace mdpp::setup
