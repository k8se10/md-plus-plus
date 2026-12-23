// Which files Windows opens with MD++. No UI. For the current user only, and every
// type goes back to what it was when it is given up.
#pragma once

#include <windows.h>

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "install.h"

namespace mdpp::setup {

struct FileKind {
    const wchar_t* name;
    std::vector<const wchar_t*> extensions; // With their dot.
};
std::span<const FileKind> FileKinds(); // MDP first.

void Register(const std::filesystem::path& app, const Places& places); // Tells Windows that there is such an app.
// Lists MD++ under "Open with" and in Windows' settings for every kind. Where no other
// app knows a type, Windows then opens it here without being asked to.
void OfferAll(const Places& places);
void Unregister(const Places& places);                                 // Gives every type back too.

void Take(const std::wstring& extension, const Places& places);
void GiveBack(const std::wstring& extension, const Places& places); // Takes the offer back too, or it would still open here.
std::vector<std::wstring> Taken(const Places& places);
// What Windows does now. An app the user once chose in Windows wins over Take, and
// only the user can change that, in Windows' settings.
bool OpensHere(const std::wstring& extension, const Places& places);

// The extensions in a text such as "log, .cfg *.nfo", in small letters and with their dot. Types
// that Windows runs are left out: a PC whose .exe files open in an editor is broken.
std::vector<std::wstring> ReadExtensions(std::wstring_view text);

} // namespace mdpp::setup
