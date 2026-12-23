// Entry point: hands files to a running window, or opens a new one.
#include <windows.h>

#include <commctrl.h>
#include <objbase.h>
#include <ole2.h>
#include <shellapi.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "editor/editor_view.h"
#include "platform/win32.h"
#include "ui/background.h"
#include "ui/main_window.h"
#include "ui/painter.h"
#include "update/update.h"

namespace {

constexpr wchar_t kNewWindow[] = L"--new-window", kEdit[] = L"--edit"; // Edit: ready to type in, not rendered.

bool SendToRunningWindow(const std::vector<std::wstring>& paths, bool edit) {
    const HWND other = FindWindowW(mdpp::ui::kMainWindowClass, nullptr);
    if (!other) return false;
    std::wstring all;
    for (const std::wstring& path : paths) all += path + L"\n";
    COPYDATASTRUCT data{edit ? mdpp::ui::kEditFilesMessage : mdpp::ui::kOpenFilesMessage, static_cast<DWORD>(all.size() * sizeof(wchar_t)), all.data()};
    DWORD process = 0;
    GetWindowThreadProcessId(other, &process);
    AllowSetForegroundWindow(process);
    DWORD_PTR accepted = 0;
    if (!SendMessageTimeoutW(other, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, 5000, &accepted)) return false;
    SetForegroundWindow(other);
    return accepted != 0;
}

std::wstring OwnPath() {
    std::wstring path(32768, L'\0'); // The longest there is.
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
}

void StartAgain() {
    STARTUPINFOW start{sizeof start};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(OwnPath().c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process)) return;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    std::vector<std::wstring> paths;
    bool newWindow = false, edit = false;
    int count = 0;
    const std::unique_ptr<wchar_t*, decltype(&LocalFree)> arguments(CommandLineToArgvW(GetCommandLineW(), &count), LocalFree);
    for (int i = 1; arguments && i < count; ++i) {
        const std::wstring argument = arguments.get()[i];
        if (argument == kNewWindow) {
            newWindow = true;
        } else if (argument == kEdit) {
            edit = true;
        } else {
            std::error_code error;
            paths.push_back(std::filesystem::absolute(argument, error).wstring());
        }
    }
    // Windows starts MD++ once for each of several chosen files. The first makes the window, the others wait for it.
    constexpr DWORD kLongestStart = 10000;
    mdpp::platform::UniqueHandle starting(newWindow || paths.empty() ? nullptr : CreateMutexW(nullptr, FALSE, L"Local\\MDPlusPlusStart"));
    if (starting) WaitForSingleObject(starting.get(), kLongestStart);
    if (!newWindow && !paths.empty() && SendToRunningWindow(paths, edit)) return 0;

    mdpp::update::FinishEarlier(std::filesystem::path(OwnPath()).parent_path());

    if (FAILED(OleInitialize(nullptr))) return 1;
    int result = 1;
    bool again = false;
    {
        const INITCOMMONCONTROLSEX controls{sizeof controls, ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&controls);
        const mdpp::ui::DrawingSession drawing;
        mdpp::ui::MainWindow window(instance);
        if (mdpp::editor::EditorView::RegisterWindowClass(instance) && window.Create(showCommand)) {
            window.RestoreSession();
            window.RecoverUnsaved();
            window.OpenFiles(paths, edit);
            if (starting) ReleaseMutex(starting.get());
            if (paths.empty()) window.ShowTourIfNew(); // Whoever opened a file wants that file.
            result = window.Run();
            again = window.WantsRestart();
        }
        mdpp::editor::EditorView::UnregisterWindowClass();
    }
    OleUninitialize();
    if (again) StartAgain(); // Only now is the list of open documents free.
    if (mdpp::ui::BackgroundBusy()) ExitProcess(static_cast<UINT>(result)); // Work that nobody waits for any more.
    return result;
}
