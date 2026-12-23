// "Edit with MD++" in Windows 11's right-click menu. Windows loads this DLL into a process
// of its own, never into Explorer, because of AppxManifest.xml beside it.
#include <windows.h>

#include <exdisp.h>
#include <shldisp.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <wrl/module.h>

#include <string>

using Microsoft::WRL::ComPtr;

namespace mdpp::shell {
namespace {

HMODULE own = nullptr;

std::wstring App() { // Beside this DLL.
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(own, path.data(), static_cast<DWORD>(path.size())));
    return path.substr(0, path.find_last_of(L'\\') + 1) + L"mdpp.exe";
}

// Explorer itself starts it. What this process starts would belong to the package too, even
// with Explorer as its parent, and Windows could then give MD++ settings and file types of its own in there.
bool Start(const std::wstring& app, const std::wstring& arguments) {
    ComPtr<IShellWindows> windows;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&windows)))) return false;
    VARIANT desktop{}, none{};
    desktop.vt = VT_I4;
    desktop.lVal = CSIDL_DESKTOP;
    long window = 0;
    ComPtr<IDispatch> found, background;
    ComPtr<IServiceProvider> services;
    ComPtr<IShellBrowser> browser;
    ComPtr<IShellView> view;
    ComPtr<IShellFolderViewDual> folder;
    ComPtr<IDispatch> application;
    ComPtr<IShellDispatch2> shell;
    if (windows->FindWindowSW(&desktop, &none, SWC_DESKTOP, &window, SWFO_NEEDDISPATCH, &found) != S_OK || FAILED(found.As(&services)) ||
        FAILED(services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser))) || FAILED(browser->QueryActiveShellView(&view)) ||
        FAILED(view->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&background))) || FAILED(background.As(&folder)) || FAILED(folder->get_Application(&application)) || FAILED(application.As(&shell))) return false;
    CoAllowSetForegroundWindow(shell.Get(), nullptr);
    const BSTR file = SysAllocString(app.c_str());
    VARIANT given{}, show{};
    given.vt = VT_BSTR;
    given.bstrVal = SysAllocString(arguments.c_str());
    show.vt = VT_I4;
    show.lVal = SW_SHOWNORMAL;
    const HRESULT result = file && given.bstrVal ? shell->ShellExecute(file, given, none, none, show) : E_OUTOFMEMORY;
    SysFreeString(given.bstrVal);
    SysFreeString(file);
    return SUCCEEDED(result);
}

} // namespace

class __declspec(uuid("9B1A7FF2-53A7-48FF-B36B-7A05238369B9")) EditCommand : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IExplorerCommand> {
public:
    IFACEMETHODIMP GetTitle(IShellItemArray*, PWSTR* title) override { return SHStrDupW(L"Edit with MD++", title); }
    IFACEMETHODIMP GetIcon(IShellItemArray*, PWSTR* icon) override { return SHStrDupW(App().c_str(), icon); }
    IFACEMETHODIMP GetToolTip(IShellItemArray*, PWSTR* tip) override {
        *tip = nullptr;
        return E_NOTIMPL;
    }
    IFACEMETHODIMP GetCanonicalName(GUID* name) override {
        *name = __uuidof(EditCommand);
        return S_OK;
    }
    IFACEMETHODIMP GetState(IShellItemArray*, BOOL, EXPCMDSTATE* state) override {
        *state = ECS_ENABLED;
        return S_OK;
    }
    IFACEMETHODIMP GetFlags(EXPCMDFLAGS* flags) override {
        *flags = ECF_DEFAULT;
        return S_OK;
    }
    IFACEMETHODIMP EnumSubCommands(IEnumExplorerCommand** commands) override {
        *commands = nullptr;
        return E_NOTIMPL;
    }
    IFACEMETHODIMP Invoke(IShellItemArray* items, IBindCtx*) override try {
        constexpr std::size_t kLongest = 32000; // Windows takes 32767. MD++ puts files from several starts in one window.
        DWORD count = 0;
        if (!items || FAILED(items->GetCount(&count))) return E_INVALIDARG;
        const std::wstring app = App(), first = L"--edit";
        std::wstring command = first;
        bool good = true;
        for (DWORD i = 0; i < count; ++i) {
            ComPtr<IShellItem> item;
            PWSTR path = nullptr;
            if (FAILED(items->GetItemAt(i, &item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) continue; // Not a file on a disk.
            const std::wstring next = L" \"" + std::wstring(path) + L"\"";
            CoTaskMemFree(path);
            if (command.size() + next.size() > kLongest && command != first) {
                good = Start(app, command) && good;
                command = first;
            }
            command += next;
        }
        if (command != first) good = Start(app, command) && good;
        return good ? S_OK : E_FAIL;
    } catch (...) {
        return E_FAIL;
    }
};
CoCreatableClass(EditCommand);

} // namespace mdpp::shell

#pragma comment(linker, "/EXPORT:DllGetClassObject,PRIVATE")
#pragma comment(linker, "/EXPORT:DllCanUnloadNow,PRIVATE")

STDAPI DllGetClassObject(REFCLSID id, REFIID type, void** object) { return Microsoft::WRL::Module<Microsoft::WRL::InProc>::GetModule().GetClassObject(id, type, object); }
STDAPI DllCanUnloadNow() { return Microsoft::WRL::Module<Microsoft::WRL::InProc>::GetModule().Terminate() ? S_OK : S_FALSE; }

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        mdpp::shell::own = self;
        DisableThreadLibraryCalls(self);
    }
    return TRUE;
}
