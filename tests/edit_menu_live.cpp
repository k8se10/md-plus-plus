// Tries "Edit with MD++" with Windows itself, which no scratch place can stand in for:
//   edit_menu_live FOLDER_WITH_mdpp-menu.dll [--wait]
// It adds the entry for a stand-in app in the temporary folder, calls it as Explorer does
// and removes it again. --wait keeps it for 20 seconds, to look at the menu. Not part of ctest, because it
// changes this PC while it runs. Stops if the PC has the entry already.
#include <windows.h>

#include <appmodel.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "../src/setup/edit_menu.h"

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

namespace {

int failures = 0;
void True(const char* what, bool good) {
    std::cout << (good ? "ok      " : "FAILED  ") << what << std::endl;
    failures += !good;
}

std::wstring Own() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    return path;
}

} // namespace

int wmain(int count, wchar_t** arguments) {
    const fs::path own = Own();
    if (own.filename() == L"mdpp.exe") { // The stand-in: notes how it was started.
        UINT32 length = 0;
        const bool packaged = GetCurrentPackageFullName(&length, nullptr) != APPMODEL_ERROR_NO_PACKAGE;
        const std::wstring note = (own.parent_path() / (L"started " + std::to_wstring(GetCurrentProcessId()))).wstring();
        std::wofstream(note + L".tmp") << (packaged ? L"inside " : L"outside ") << (count > 1 ? arguments[1] : L"") << L" " << (count > 2 && fs::exists(arguments[2]) && fs::exists(arguments[count - 1]) ? count - 2 : 0);
        MoveFileExW((note + L".tmp").c_str(), (note + L".txt").c_str(), MOVEFILE_REPLACE_EXISTING);
        return 0;
    }
    if (count < 2) return 2;
    const fs::path built = arguments[1], folder = fs::temp_directory_path() / L"mdpp menu test";
    const mdpp::setup::Places places = mdpp::setup::UsualPlaces();
    if (mdpp::setup::HasEditMenu(built / L"mdpp.exe", places) || (!mdpp::setup::InstalledFolder(places).empty() && mdpp::setup::HasEditMenu(mdpp::setup::InstalledFolder(places) / L"mdpp.exe", places))) {
        std::cout << "This PC has the entry already. Nothing was tested.\n";
        return 2;
    }
    fs::remove_all(folder);
    fs::create_directories(folder / L"files");
    fs::copy(own, folder / L"mdpp.exe");
    fs::copy(built / L"mdpp-menu.dll", folder);
    fs::copy(built / L"menu", folder / L"menu");
    constexpr int kFiles = 600; // More than one command line holds.
    for (int i = 0; i < kFiles; ++i) std::ofstream(folder / L"files" / (L"a file " + std::to_wstring(100 + i) + L".md")) << "text";

    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    const ULONGLONG begin = GetTickCount64();
    const mdpp::setup::MenuPlace place = mdpp::setup::AddEditMenu(folder / L"mdpp.exe", places);
    std::cout << "added in " << GetTickCount64() - begin << " ms\n";
    True("it is in the first menu (needs Windows 11 in developer mode)", place == mdpp::setup::MenuPlace::First);
    True("it is there", mdpp::setup::HasEditMenu(folder / L"mdpp.exe", places) && !mdpp::setup::HasEditMenu(built / L"mdpp.exe", places));
    {
        CLSID id{};
        ComPtr<IExplorerCommand> command;
        True("Windows starts it", SUCCEEDED(CLSIDFromString(L"{9B1A7FF2-53A7-48FF-B36B-7A05238369B9}", &id)) && SUCCEEDED(CoCreateInstance(id, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&command))));
        PWSTR title = nullptr;
        if (command && SUCCEEDED(command->GetTitle(nullptr, &title))) True("its name", std::wstring(title) == L"Edit with MD++");
        CoTaskMemFree(title);
        ComPtr<IShellItem> from;
        ComPtr<IEnumShellItems> each;
        ComPtr<IShellItemArray> items;
        PIDLIST_ABSOLUTE ids[kFiles] = {};
        for (int i = 0; i < kFiles; ++i) ids[i] = ILCreateFromPathW((folder / L"files" / (L"a file " + std::to_wstring(100 + i) + L".md")).c_str());
        SHCreateShellItemArrayFromIDLists(kFiles, const_cast<PCIDLIST_ABSOLUTE*>(ids), &items);
        for (PIDLIST_ABSOLUTE each_id : ids) ILFree(each_id);
        True("it runs", command && items && SUCCEEDED(command->Invoke(items.Get(), nullptr)));
        int starts = 0, files = 0;
        bool outside = true;
        for (int tries = 0; tries < 100 && files < kFiles; ++tries) {
            Sleep(100);
            starts = files = 0;
            for (const fs::directory_entry& entry : fs::directory_iterator(folder)) {
                if (entry.path().extension() != L".txt") continue;
                std::ifstream in(entry.path());
                std::string where, edit;
                int each_files = 0;
                in >> where >> edit >> each_files;
                outside = outside && where == "outside" && edit == "--edit";
                files += each_files;
                ++starts;
            }
        }
        std::cout << files << " files in " << starts << " starts\n";
        True("all files arrive", files == kFiles);
        True("outside the package", outside);
    }
    if (count > 2) Sleep(20000);
    mdpp::setup::DropEditMenu(places);
    True("it is gone again", !mdpp::setup::HasEditMenu(folder / L"mdpp.exe", places));
    std::error_code error;
    for (int tries = 0; tries < 50 && (fs::remove_all(folder, error), error); ++tries) Sleep(100);
    True("and holds no file", !fs::exists(folder));
    CoUninitialize();
    std::cout << (failures ? "Failed\n" : "All passed\n");
    return failures != 0;
}
