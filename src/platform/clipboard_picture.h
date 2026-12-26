// Pictures on the clipboard: a screenshot, one copied from a page or an app, or picture files.
// Needs COM.
#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace mdpp::platform {

struct Picture {
    std::string bytes;
    std::wstring name; // "picture.png", or the file's own.
};

bool IsPictureFile(const std::wstring& path); // One that a page can show, by its name.
// None if there is text too, which is then what was copied.
std::vector<Picture> ClipboardPictures(HWND owner);

} // namespace mdpp::platform
