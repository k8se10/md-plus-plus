// Installing and removing MD++. No UI. Everything is for the current user, so no
// administrator is needed and updates can replace the files later.
#pragma once

#include <windows.h>

#include <filesystem>
#include <functional>
#include <string>

namespace mdpp::setup {

inline constexpr wchar_t kFileList[] = L"files.txt"; // What belongs to the app, so removing leaves everything else.

// Where Windows learns about the app. Tests use places of their own.
struct Places {
    std::filesystem::path startMenu, desktop;
    HKEY root = HKEY_CURRENT_USER;
    std::wstring software = L"Software"; // Under root.
};
Places UsualPlaces();
std::filesystem::path UsualFolder(); // %LOCALAPPDATA%\Programs\MD++
std::filesystem::path InstalledFolder(const Places& places); // Empty: not installed.

struct Options {
    std::filesystem::path folder;
    bool portable = false; // One folder with everything in it. Windows is told nothing.
    bool desktop = false;  // A shortcut there.
};
// Both give what went wrong, or nothing. Installing over an earlier version keeps its settings and works while it runs.
std::wstring Install(const std::filesystem::path& setup, const Options& options, const Places& places);
std::wstring Remove(const std::filesystem::path& folder, bool withData, const Places& places);
void NoteVersion(const std::filesystem::path& folder, int version, const Places& places); // After an update.

// Microsoft's WebView2 shows rendered documents. Part of Windows 11, not of every Windows 10.
bool HasWebView2();
std::wstring AddWebView2(const std::filesystem::path& work); // Downloads Microsoft's installer, checks its signature and runs it.
bool IsSignedByMicrosoft(const std::filesystem::path& file);

} // namespace mdpp::setup
