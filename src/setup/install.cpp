#include "install.h"

#include <shlobj.h>
#include <softpub.h>
#include <wincrypt.h>
#include <wintrust.h>

#include <algorithm>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

#include "../platform/win32.h"
#include "../update/update.h"
#include "edit_menu.h"
#include "file_types.h"
#include "registry.h"

namespace mdpp::setup {
namespace {

namespace fs = std::filesystem;

constexpr wchar_t kApp[] = L"mdpp.exe", kRemover[] = L"mdpp-uninstall.exe", kShortcut[] = L"MD++.lnk";
constexpr wchar_t kWebView2Client[] = L"Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
constexpr wchar_t kWebView2Setup[] = L"https://go.microsoft.com/fwlink/p/?LinkId=2124703"; // Microsoft's permanent address for it.

fs::path Known(const KNOWNFOLDERID& id) {
    PWSTR path = nullptr;
    fs::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &path))) folder = path;
    CoTaskMemFree(path);
    return folder;
}

constexpr wchar_t kUninstall[] = L"Microsoft\\Windows\\CurrentVersion\\Uninstall\\MD++";
constexpr wchar_t kAppPath[] = L"Microsoft\\Windows\\CurrentVersion\\App Paths\\mdpp.exe";

bool Link(const fs::path& at, const fs::path& target) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)))) return false;
    link->SetPath(target.c_str());
    link->SetWorkingDirectory(target.parent_path().c_str());
    link->SetDescription(L"Write and read MDP, Markdown and other text");
    IPersistFile* file = nullptr;
    bool saved = false;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))) {
        std::error_code error;
        fs::create_directories(at.parent_path(), error);
        saved = SUCCEEDED(file->Save(at.c_str(), TRUE));
        file->Release();
    }
    link->Release();
    return saved;
}

void TellWindows(const Options& options, const Places& places) {
    const Registry registry(places);
    const std::wstring app = (options.folder / kApp).wstring(), remover = (options.folder / kRemover).wstring();
    const bool first = InstalledFolder(places).empty(); // Later, the user may have said no to some of this.
    if (first) OfferAll(places);
    if (first || HasEditMenu(app, places)) AddEditMenu(app, places);
    Register(app, places);
    Take(L".mdp", places); // Ours, so it opens here right away. The others are for the user to choose, in the app.
    registry.Set(kAppPath, nullptr, app);

    registry.Set(kUninstall, L"DisplayName", L"MD++");
    registry.Set(kUninstall, L"DisplayVersion", std::to_wstring(MDPP_VERSION));
    registry.Set(kUninstall, L"Publisher", L"Kye Savage");
    registry.Set(kUninstall, L"DisplayIcon", app);
    registry.Set(kUninstall, L"InstallLocation", options.folder.wstring());
    registry.Set(kUninstall, L"UninstallString", L"\"" + remover + L"\"");
    registry.Set(kUninstall, L"QuietUninstallString", L"\"" + remover + L"\" --quiet");
    registry.Set(kUninstall, L"NoModify", 1);
    registry.Set(kUninstall, L"NoRepair", 1);
    std::uint64_t bytes = 0;
    std::error_code error;
    for (fs::recursive_directory_iterator at(options.folder, error), end; !error && at != end; at.increment(error)) {
        std::error_code skipped;
        if (at->is_regular_file(skipped)) bytes += at->file_size(skipped);
    }
    registry.Set(kUninstall, L"EstimatedSize", static_cast<DWORD>(bytes / 1024));
}

// The app's own files, from its list. Nothing outside the folder, whatever the list says.
std::vector<fs::path> Listed(const fs::path& folder) {
    std::vector<fs::path> files;
    std::ifstream in(folder / kFileList);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const fs::path file = fs::path(platform::ToWide(line)).lexically_normal();
        if (!file.empty() && file.is_relative() && !file.has_root_path() && *file.begin() != L"..") files.push_back(file);
    }
    return files;
}

} // namespace

Places UsualPlaces() { return {Known(FOLDERID_Programs), Known(FOLDERID_Desktop)}; }

fs::path UsualFolder() { return Known(FOLDERID_LocalAppData) / L"Programs" / L"MD++"; }

fs::path InstalledFolder(const Places& places) {
    const fs::path folder = Registry(places).Get(kUninstall, L"InstallLocation");
    std::error_code error;
    return !folder.empty() && fs::exists(folder / kApp, error) ? folder : fs::path();
}

std::wstring Install(const fs::path& setup, const Options& options, const Places& places) {
    const fs::path& folder = options.folder;
    const fs::path staged = update::StagedFolder(folder);
    std::error_code error;
    if (!options.portable && fs::is_directory(folder / platform::kPortableData, error)) return L"There is a portable MD++ in this folder. Choose another one.";
    fs::remove_all(staged, error);
    fs::create_directories(staged, error);
    if (error) return L"This folder cannot be written to:\n" + folder.wstring();
    std::wstring problem;
    if (!update::UnpackSetup(setup, staged)) problem = L"The files could not be unpacked. Is there enough space?";
    else if (!update::IsApp(staged / kApp, MDPP_VERSION)) problem = L"This installer is damaged. Please download it again.";
    if (problem.empty()) {
        update::MarkReady(folder);
        if (!update::PutInPlace(folder)) problem = L"The files could not be put in place. Another program may be using them.";
    }
    if (!problem.empty()) {
        fs::remove_all(staged.parent_path(), error);
        fs::remove(folder, error); // Only if it is empty.
        return problem;
    }
    update::FinishEarlier(folder);
    if (options.portable) {
        fs::create_directories(folder / platform::kPortableData, error);
        return error ? L"The folder for settings could not be made." : L"";
    }
    TellWindows(options, places);
    Link(places.startMenu / kShortcut, folder / kApp);
    if (options.desktop) Link(places.desktop / kShortcut, folder / kApp);
    if (places.root == HKEY_CURRENT_USER) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return {};
}

void NoteVersion(const fs::path& folder, int version, const Places& places) {
    std::error_code error;
    if (const fs::path installed = InstalledFolder(places); !installed.empty() && fs::equivalent(installed, folder, error)) Registry(places).Set(kUninstall, L"DisplayVersion", std::to_wstring(version));
}

std::wstring Remove(const fs::path& folder, bool withData, const Places& places) {
    std::error_code error;
    const std::vector<fs::path> files = Listed(folder);
    if (files.empty() || !fs::exists(folder / kApp, error)) return L"MD++ was not found in\n" + folder.wstring();
    // The app first: while it runs its file cannot be deleted, and then nothing is.
    if (!fs::remove(folder / kApp, error)) return L"MD++ is still open. Close it and try again.";
    const Registry registry(places);
    const std::wstring installed = registry.Get(kUninstall, L"InstallLocation");
    const bool known = !installed.empty() && fs::path(installed) == folder; // Not a portable copy.
    if (known) DropEditMenu(places); // Before its files go.
    for (const fs::path& file : files) {
        // The uninstaller that started this one may take a moment to end.
        for (int tries = 0; !fs::remove(folder / file, error) && error && tries < 30; ++tries) Sleep(100);
        fs::remove(folder / (file.wstring() + L".mdpp-old"), error);
    }
    fs::remove(folder / kFileList, error);
    fs::remove_all(folder / L"mdpp_update", error);
    for (const fs::path& file : files) {
        if (file.has_parent_path()) fs::remove(folder / file.parent_path(), error); // If empty.
    }
    fs::remove(folder, error);

    if (known) {
        for (const fs::path& link : {places.startMenu / kShortcut, places.desktop / kShortcut}) fs::remove(link, error);
        Unregister(places);
        registry.Drop(kAppPath);
        registry.Drop(kUninstall);
        if (places.root == HKEY_CURRENT_USER) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    }
    if (withData) {
        for (const std::wstring& data : {platform::RoamingFolder(), platform::LocalFolder()}) fs::remove_all(data, error);
    }
    return {};
}

bool HasWebView2() {
    const auto there = [](HKEY root, const std::wstring& key) {
        wchar_t version[64] = {};
        DWORD size = sizeof version;
        return RegGetValueW(root, key.c_str(), L"pv", RRF_RT_REG_SZ, nullptr, version, &size) == ERROR_SUCCESS && *version && wcscmp(version, L"0.0.0.0") != 0;
    };
    return there(HKEY_LOCAL_MACHINE, std::wstring(L"SOFTWARE\\WOW6432Node\\") + kWebView2Client) || there(HKEY_CURRENT_USER, std::wstring(L"Software\\") + kWebView2Client);
}

bool IsSignedByMicrosoft(const fs::path& file) {
    WINTRUST_FILE_INFO about{sizeof about, file.c_str()};
    WINTRUST_DATA data{sizeof data};
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &about;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const HWND none = static_cast<HWND>(INVALID_HANDLE_VALUE);
    bool good = WinVerifyTrust(none, &action, &data) == ERROR_SUCCESS;
    if (good) {
        const auto* provider = WTHelperProvDataFromStateData(data.hWVTStateData);
        auto* signer = provider ? WTHelperGetProvSignerFromChain(const_cast<CRYPT_PROVIDER_DATA*>(provider), 0, FALSE, 0) : nullptr;
        const auto* certificate = signer ? WTHelperGetProvCertFromChain(signer, 0) : nullptr;
        wchar_t name[256] = {};
        if (certificate) CertGetNameStringW(certificate->pCert, CERT_NAME_ATTR_TYPE, 0, const_cast<char*>(szOID_ORGANIZATION_NAME), name, ARRAYSIZE(name));
        good = wcscmp(name, L"Microsoft Corporation") == 0;
    }
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(none, &action, &data);
    return good;
}

std::wstring AddWebView2(const fs::path& work) {
    constexpr std::uint64_t kMost = 64ull * 1024 * 1024;
    constexpr DWORD kLongest = 15 * 60 * 1000;
    std::error_code error;
    fs::create_directories(work, error);
    const fs::path file = work / L"MicrosoftEdgeWebview2Setup.exe";
    if (!update::Save(kWebView2Setup, file, kMost, {})) return L"Microsoft's WebView2 could not be downloaded.";
    std::wstring problem;
    {
        // Held open without write sharing, so what was checked is what runs.
        const platform::UniqueHandle held(CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
        STARTUPINFOW start{sizeof start};
        PROCESS_INFORMATION process{};
        std::wstring command = L"\"" + file.wstring() + L"\" /silent /install";
        if (held.get() == INVALID_HANDLE_VALUE || !IsSignedByMicrosoft(file)) problem = L"The WebView2 download is not signed by Microsoft, so it was not used.";
        else if (!CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process)) problem = L"The WebView2 installer did not start.";
        else {
            const platform::UniqueHandle thread(process.hThread), running(process.hProcess);
            WaitForSingleObject(running.get(), kLongest);
            if (!HasWebView2()) problem = L"WebView2 could not be installed.";
        }
    }
    fs::remove(file, error);
    return problem;
}

} // namespace mdpp::setup
