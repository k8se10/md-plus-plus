// Installs the real installer's files into scratch folders and a scratch registry
// key, checks them and removes them again. This PC's own MD++ is never touched.
#include <windows.h>

#include <objbase.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "../src/setup/install.h"
#include "../src/update/update.h"

namespace fs = std::filesystem;
using namespace mdpp;

int failures = 0;
void True(const char* name, bool good) {
    if (!good) ++failures, std::printf("FAIL %s\n", name);
}

std::wstring Value(const setup::Places& places, const std::wstring& key, const wchar_t* name) {
    wchar_t text[1024] = {};
    DWORD size = sizeof text;
    return RegGetValueW(places.root, (places.software + L"\\" + key).c_str(), name, RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS ? text : L"";
}

int wmain(int count, wchar_t** arguments) {
    if (count < 2) return 2;
    const fs::path setup = fs::absolute(arguments[1]);
    if (FAILED(CoInitialize(nullptr))) return 2;
    const std::wstring name = L"mdpp setup test " + std::to_wstring(GetCurrentProcessId());
    const fs::path root = fs::temp_directory_path() / name, folder = root / L"Programs" / L"MD++";
    const setup::Places places{root / L"start", root / L"desktop", HKEY_CURRENT_USER, L"Software\\" + name};
    const auto exists = [](const fs::path& path) { return fs::exists(path); };

    True("not installed at first", setup::InstalledFolder(places).empty());
    True("installs", setup::Install(setup, {folder, false, true}, places).empty());
    for (const wchar_t* file : {L"mdpp.exe", L"mdpp-mcp.exe", L"mdpp-uninstall.exe", L"WebView2Loader.dll", L"files.txt", L"LICENSE.txt", L"licenses/scintilla-License.txt",
                                L"fonts/IsothermSans-Regular.ttf", L"fonts/OFL.txt"}) {
        True(fs::path(file).string().c_str(), exists(folder / file));
    }
    True("leaves nothing of its own behind", !exists(folder / L"mdpp_update"));
    True("shortcuts", exists(places.startMenu / L"MD++.lnk") && exists(places.desktop / L"MD++.lnk"));
    True("Windows knows it", setup::InstalledFolder(places) == folder && Value(places, L"Microsoft\\Windows\\CurrentVersion\\Uninstall\\MD++", L"DisplayVersion") == std::to_wstring(MDPP_VERSION));
    True("opens .mdp", Value(places, L"Classes\\.mdp", nullptr) == L"MDPlusPlus.Document");
    True("leaves .md to the user", Value(places, L"Classes\\.md", nullptr).empty());

    std::ofstream(folder / L"my notes.md") << "mine";
    True("installs over itself", setup::Install(setup, {folder, false, false}, places).empty() && exists(folder / L"my notes.md"));
    setup::NoteVersion(folder, 7, places);
    True("notes an update", Value(places, L"Microsoft\\Windows\\CurrentVersion\\Uninstall\\MD++", L"DisplayVersion") == L"7");

    std::ofstream(root / L"outside.txt") << "outside";
    std::ofstream(folder / L"files.txt", std::ios::app) << "..\\..\\outside.txt\n" << (root / L"outside.txt").string() << "\n";
    {
        const HANDLE running = CreateFileW((folder / L"mdpp.exe").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        True("an open app stays whole", !setup::Remove(folder, false, places).empty() && exists(folder / L"mdpp-mcp.exe"));
        CloseHandle(running);
    }
    True("removes", setup::Remove(folder, false, places).empty() && !exists(folder / L"mdpp.exe") && !exists(folder / L"licenses") && !exists(folder / L"fonts"));
    True("but nothing of the user's", exists(folder / L"my notes.md") && exists(root / L"outside.txt"));
    True("and is forgotten", setup::InstalledFolder(places).empty() && !exists(places.startMenu / L"MD++.lnk") && Value(places, L"Classes\\.mdp", nullptr).empty());

    const fs::path stick = root / L"stick";
    True("portable", setup::Install(setup, {stick, true, false}, places).empty() && exists(stick / L"mdpp.exe") && fs::is_directory(stick / L"data"));
    True("tells Windows nothing", setup::InstalledFolder(places).empty() && !exists(places.startMenu / L"MD++.lnk"));
    True("is not turned into an installed one", !setup::Install(setup, {stick, false, false}, places).empty());
    True("not from a file that is no installer", !setup::Install(stick / L"mdpp.exe", {root / L"wrong", false, false}, places).empty() && !exists(root / L"wrong"));

    True("Microsoft's signature", setup::IsSignedByMicrosoft(stick / L"WebView2Loader.dll"));
    True("not on our files", !setup::IsSignedByMicrosoft(stick / L"mdpp.exe"));

    RegDeleteTreeW(places.root, places.software.c_str());
    std::error_code error;
    fs::remove_all(root, error);
    CoUninitialize();
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
