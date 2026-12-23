#include "edit_menu.h"

#include <windows.h>

#include <appmodel.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Management.Deployment.h>

#include <thread>

#include "registry.h"

namespace mdpp::setup {
namespace {

namespace fs = std::filesystem;
namespace deployment = winrt::Windows::Management::Deployment;

constexpr wchar_t kSecond[] = L"Classes\\*\\shell\\MDPlusPlus";
constexpr wchar_t kFolder[] = L"menu", kManifest[] = L"AppxManifest.xml"; // Beside the app. The names in it are the package's:
wchar_t packageName[] = L"MDPlusPlus", packagePublisher[] = L"CN=MDPlusPlus";

bool IsUsual(const Places& places) { return places.root == HKEY_CURRENT_USER && places.software == L"Software"; }

// Windows' package calls wait, which a thread with a window must not do in COM's eyes.
template <typename Work>
bool Aside(Work work) {
    bool good = false;
    std::thread([&] {
        try {
            winrt::init_apartment();
            good = work();
        } catch (...) { // Not possible on this PC. The caller has another way.
        }
        winrt::uninit_apartment();
    }).join();
    return good;
}

winrt::hstring Family() {
    PACKAGE_ID id{};
    id.processorArchitecture = PROCESSOR_ARCHITECTURE_AMD64;
    id.name = packageName;
    id.publisher = packagePublisher;
    wchar_t family[PACKAGE_FAMILY_NAME_MAX_LENGTH + 1] = {};
    UINT32 length = ARRAYSIZE(family);
    winrt::check_win32(PackageFamilyNameFromId(&id, &length, family));
    return family;
}

void DropPackage() {
    const deployment::PackageManager manager;
    for (const auto& package : manager.FindPackagesForUser(L"", Family())) manager.RemovePackageAsync(package.Id().FullName()).get();
}

bool AddPackage(const fs::path& folder) {
    DropPackage(); // It may be another copy's.
    const winrt::Windows::Foundation::Uri manifest((folder / kFolder / kManifest).wstring()), programs(folder.wstring());
    deployment::RegisterPackageOptions options;
    options.DeveloperMode(true); // Without a signature that Windows trusts, only a PC in developer mode takes it.
    options.ExternalLocationUri(programs);
    return deployment::PackageManager().RegisterPackageByUriAsync(manifest, options).get().IsRegistered();
}

std::wstring Command(const fs::path& app) { return L"\"" + app.wstring() + L"\" --edit \"%1\""; }

} // namespace

bool HasFirstMenu() {
    constexpr std::uint16_t kWindows11 = 14;
    return Aside([] { return winrt::Windows::Foundation::Metadata::ApiInformation::IsApiContractPresent(L"Windows.Foundation.UniversalApiContract", kWindows11); });
}

MenuPlace AddEditMenu(const fs::path& app, const Places& places) {
    const Registry registry(places);
    if (IsUsual(places) && HasFirstMenu() && Aside([&] { return AddPackage(app.parent_path()); })) {
        registry.Drop(kSecond); // Windows shows the first menu's entry there too.
        return MenuPlace::First;
    }
    registry.Set(kSecond, nullptr, L"Edit with MD++");
    registry.Set(kSecond, L"Icon", app.wstring());
    registry.Set(kSecond, L"MultiSelectModel", L"Player"); // Or it goes away when more than 15 files are chosen.
    registry.Set(std::wstring(kSecond) + L"\\command", nullptr, Command(app));
    return MenuPlace::Second;
}

void DropEditMenu(const Places& places) {
    Registry(places).Drop(kSecond);
    if (IsUsual(places)) Aside([] { return DropPackage(), true; });
}

bool HasEditMenu(const fs::path& app, const Places& places) {
    if (Registry(places).Get(std::wstring(kSecond) + L"\\command", nullptr) == Command(app)) return true;
    return IsUsual(places) && Aside([&] {
        for (const auto& package : deployment::PackageManager().FindPackagesForUser(L"", Family())) {
            std::error_code error;
            if (fs::equivalent(fs::path(std::wstring(package.InstalledPath())), app.parent_path() / kFolder, error)) return true;
        }
        return false;
    });
}

} // namespace mdpp::setup
