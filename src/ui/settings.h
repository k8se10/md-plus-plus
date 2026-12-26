// The app's small remembered state: recent files, window position, view options.
#pragma once

#include <windows.h>

#include <map>
#include <string>
#include <vector>

#include "../editor/editor_view.h"

namespace mdpp::ui {

class Settings {
public:
    Settings(); // Loads from the roaming folder.

    const std::vector<std::wstring>& RecentFiles() const { return recent_; }
    void AddRecentFile(const std::wstring& path);
    void RemoveRecentFile(const std::wstring& path);

    bool wrap = true;
    bool whitespace = false;
    bool history = true;
    bool session = true; // Bring back what was open, unsaved text included.
    bool slash = true;   // "/" on an empty line asks what to put there.
    bool gpu = true;   // The graphics card draws the editor's text on glass. Only in the file, for a bad driver.
    bool guide = true; // The command deck.
    bool ai = false;   // AI applications may connect. Each document still needs its own yes.
    bool pictures = false;     // Load pictures from the web without asking.
    bool updates = true;       // Look for a new version at each start.
    int tour = 0;              // The version whose walkthrough was shown.
    std::map<std::wstring, int> lessons; // How many steps of each are done.
    int skippedVersion = 0;    // The user does not want this one.
    std::wstring versionStatus; // Of this version when last checked, "1 LTS" for example.
    editor::WritingOptions writing; // Font, tabs and typing help.
    bool spelling = true;
    std::wstring spellingLanguage; // "en-GB". Empty: the user's own.
    std::wstring folder;       // In the side bar.
    bool side = false;         // The side bar is there,
    int sideWidth = 280;       // this wide at 96 DPI.
    int tint = 55;     // Of the glass: 0 is clear, 100 solid.
    int theme = 0;     // A ThemeChoice.
    std::vector<std::wstring> keys; // KeyMap's changes.
    std::map<std::wstring, bool> toMdp; // By format: always move to MDP before editing, or never. Not there: ask.

    bool RestoreWindow(HWND window, int showCommand) const;
    void SaveWindow(HWND window);
    void Save() const;

private:
    std::wstring file_;
    std::vector<std::wstring> recent_;
    RECT window_{};
    bool maximized_ = false;
};

} // namespace mdpp::ui
