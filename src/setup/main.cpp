// The installer and, without the app's files in it, the uninstaller. One click
// installs and opens MD++.
//   --quiet            no window; the exit code is 0 if it worked
//   --to FOLDER        where; needed for --portable
//   --portable         one folder with everything in it, settings included
//   --desktop          also a shortcut there
//   --remove FOLDER    what the uninstaller's copy of itself is started with
#include <windows.h>

#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "../platform/win32.h"
#include "../ui/glass.h"
#include "../ui/painter.h"
#include "../ui/resources.h"
#include "../ui/theme.h"
#include "install.h"
#include "payload.h"

namespace {

namespace fs = std::filesystem;
using namespace mdpp;

constexpr wchar_t kClass[] = L"MDPlusPlusSetup";
constexpr int kWidth = 520, kHeight = 400;
enum { kGo = 1, kPortable = 3, kDesktop, kData, kClose = IDCANCEL };
constexpr UINT kStepMessage = WM_APP + 1, kDoneMessage = WM_APP + 2; // lParam of both: a std::wstring* to delete.

fs::path OwnPath() {
    std::wstring path(MAX_PATH, L'\0');
    DWORD length = 0;
    while ((length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()))) == path.size()) path.resize(path.size() * 2);
    path.resize(length);
    return path;
}

fs::path WorkFolder() {
    std::error_code error;
    return fs::temp_directory_path(error) / (L"mdpp-setup-" + std::to_wstring(GetCurrentProcessId()));
}

bool Start(const fs::path& program, const std::wstring& arguments = {}) {
    STARTUPINFOW start{sizeof start};
    PROCESS_INFORMATION process{};
    std::wstring command = L"\"" + program.wstring() + L"\" " + arguments;
    if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process)) return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

std::wstring FolderName(const std::wstring& path) { // Without a closing backslash, which would escape the quote after it.
    std::wstring name = path;
    while (name.size() > 3 && name.back() == L'\\') name.pop_back();
    return name;
}

// A folder of its own inside the chosen one, unless that is empty or already has MD++.
fs::path PortablePlace(const fs::path& chosen) {
    std::error_code error;
    return fs::is_empty(chosen, error) || fs::exists(chosen / L"mdpp.exe", error) ? chosen : chosen / L"MD++";
}

class Window {
public:
    Window(HINSTANCE instance, bool removing, fs::path folder) : instance_(instance), removing_(removing), folder_(std::move(folder)) {}
    int Run();

private:
    enum class Page { Start, Working, Done, Failed };
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT Handle(UINT message, WPARAM w, LPARAM l);
    int Scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
    void Show(Page page);
    void Arrange();
    void Paint(HDC dc);
    void Go(bool portable);
    void Work(setup::Options options);

    HINSTANCE instance_;
    bool removing_;
    fs::path folder_;
    HWND window_ = nullptr;
    UINT dpi_ = 96;
    std::unique_ptr<ui::Fonts> fonts_;
    platform::UniqueGdi<HFONT> title_;
    std::vector<std::pair<HWND, RECT>> buttons_; // With their places, unscaled.
    Page page_ = Page::Start;
    ULONGLONG since_ = 0; // When the page appeared.
    std::wstring step_, problem_;
    bool open_ = true; // Start the app at the end.
};

HWND AddButton(HWND parent, int id, const wchar_t* text, DWORD style, HFONT font) {
    const HWND button = CreateWindowExW(0, WC_BUTTONW, text, WS_CHILD | WS_TABSTOP | style, 0, 0, 0, 0, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(button, WM_SETFONT, reinterpret_cast<WPARAM>(font), 0);
    return button;
}

int Window::Run() {
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = Procedure;
    wc.hInstance = instance_;
    wc.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_APP));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    POINT mouse;
    GetCursorPos(&mouse);
    MONITORINFO monitor{sizeof monitor};
    GetMonitorInfoW(MonitorFromPoint(mouse, MONITOR_DEFAULTTOPRIMARY), &monitor);
    constexpr DWORD kStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    window_ = CreateWindowExW(0, kClass, removing_ ? L"Remove MD++" : L"MD++ Setup", kStyle, monitor.rcWork.left, monitor.rcWork.top, 100, 100, nullptr, nullptr, instance_, this);
    if (!window_) return 1;
    dpi_ = GetDpiForWindow(window_);
    RECT box{0, 0, Scale(kWidth), Scale(kHeight)};
    AdjustWindowRectExForDpi(&box, kStyle, FALSE, 0, dpi_);
    const int width = box.right - box.left, height = box.bottom - box.top;
    SetWindowPos(window_, nullptr, (monitor.rcWork.left + monitor.rcWork.right - width) / 2, (monitor.rcWork.top + monitor.rcWork.bottom - height) / 2, width, height, SWP_NOZORDER);
    ui::ThemeFrame(window_, true);
    Show(Page::Start);
    ShowWindow(window_, SW_SHOW);
    ui::WakeGlass(window_);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (IsDialogMessageW(window_, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}

void Window::Show(Page page) {
    for (const auto& [button, place] : buttons_) DestroyWindow(button);
    buttons_.clear();
    page_ = page;
    since_ = GetTickCount64();
    const auto add = [&](int id, const wchar_t* text, DWORD style, RECT place) { buttons_.emplace_back(AddButton(window_, id, text, style, id == kGo ? fonts_->strong.get() : fonts_->text.get()), place); };
    if (page == Page::Start && removing_) {
        add(kGo, L"Remove", BS_DEFPUSHBUTTON, {150, 236, 370, 278});
        add(kData, L"Also delete settings and history", BS_AUTOCHECKBOX, {130, 290, 390, 320});
    } else if (page == Page::Start) {
        const bool there = !setup::InstalledFolder(setup::UsualPlaces()).empty();
        add(kGo, there ? L"Update" : L"Install", BS_DEFPUSHBUTTON, {150, 226, 370, 270});
        add(kDesktop, L"Desktop shortcut", BS_AUTOCHECKBOX, {110, 284, 254, 314});
        add(kPortable, L"Portable copy...", BS_PUSHBUTTON, {266, 284, 410, 314});
    } else if (page == Page::Failed) {
        add(kGo, L"Try again", BS_DEFPUSHBUTTON, {150, 270, 370, 310});
    } else if (page == Page::Done && !open_) {
        add(kClose, L"Close", BS_DEFPUSHBUTTON, {150, 270, 370, 310});
    }
    Arrange();
    for (const auto& [button, place] : buttons_) ShowWindow(button, SW_SHOW);
    if (!buttons_.empty()) SetFocus(buttons_.front().first);
    SetTimer(window_, 1, 15, nullptr);
    InvalidateRect(window_, nullptr, FALSE);
}

void Window::Arrange() {
    for (const auto& [button, place] : buttons_) {
        SetWindowPos(button, nullptr, Scale(place.left), Scale(place.top), Scale(place.right - place.left), Scale(place.bottom - place.top), SWP_NOZORDER);
    }
}

void Window::Go(bool portable) {
    setup::Options options{folder_, portable, IsDlgButtonChecked(window_, kDesktop) == BST_CHECKED};
    if (portable) {
        IFileOpenDialog* dialog = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return;
        dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        dialog->SetTitle(L"Where should the portable MD++ go?");
        IShellItem* chosen = nullptr;
        PWSTR path = nullptr;
        if (SUCCEEDED(dialog->Show(window_)) && SUCCEEDED(dialog->GetResult(&chosen))) {
            chosen->GetDisplayName(SIGDN_FILESYSPATH, &path);
            chosen->Release();
        }
        dialog->Release();
        if (!path) return;
        options.folder = PortablePlace(path);
        CoTaskMemFree(path);
    }
    folder_ = options.folder;
    const bool withData = IsDlgButtonChecked(window_, kData) == BST_CHECKED;
    step_ = removing_ ? L"Removing MD++..." : L"Putting MD++ in place...";
    Show(Page::Working);
    if (!removing_) {
        std::thread([this, options] { Work(options); }).detach();
        return;
    }
    std::thread([window = window_, folder = folder_, withData] {
        PostMessageW(window, kDoneMessage, 0, reinterpret_cast<LPARAM>(new std::wstring(setup::Remove(folder, withData, setup::UsualPlaces()))));
    }).detach();
}

void Window::Work(setup::Options options) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring problem = setup::Install(OwnPath(), options, setup::UsualPlaces());
    if (problem.empty() && !setup::HasWebView2()) {
        PostMessageW(window_, kStepMessage, 0, reinterpret_cast<LPARAM>(new std::wstring(L"Adding Microsoft's WebView2, which shows documents...")));
        const fs::path work = WorkFolder();
        setup::AddWebView2(work); // Without it the app still edits, and says so.
        std::error_code error;
        fs::remove_all(work, error);
    }
    if (SUCCEEDED(com)) CoUninitialize();
    PostMessageW(window_, kDoneMessage, 0, reinterpret_cast<LPARAM>(new std::wstring(problem)));
}

void Window::Paint(HDC dc) {
    const ui::Theme& theme = ui::CurrentTheme();
    RECT client;
    GetClientRect(window_, &client);
    ui::Painter painter(dc, client, window_);
    painter.Fill(client, theme.bar);
    // Everything rises into place and fades in when a page appears.
    const double age = static_cast<double>(GetTickCount64() - since_), in = 1 - std::pow(1 - std::min(1.0, age / 380), 3);
    const int rise = static_cast<int>((1 - in) * Scale(18)), strength = static_cast<int>(in * 100);
    const auto line = [&](const std::wstring& text, int top, int height, HFONT font, COLORREF color) {
        painter.Text(text, {Scale(24), Scale(top) + rise, client.right - Scale(24), Scale(top + height) + rise}, font, ui::Mix(color, theme.bar, strength), DT_CENTER | DT_NOPREFIX);
    };
    const int middle = client.right / 2;
    const auto icon = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, Scale(72), Scale(72), LR_SHARED));
    painter.Picture(icon, {0, Scale(34), client.right, Scale(106)}, Scale(72));
    line(page_ == Page::Done ? (removing_ ? L"MD++ is removed" : L"Ready") : page_ == Page::Failed ? L"That did not work" : removing_ ? L"Remove MD++?" : L"MD++", 118, 44, title_.get(), theme.text);
    if (page_ == Page::Start) {
        line(removing_ ? L"Your own documents stay where they are." : L"One place for MDP, Markdown and every other text.", 166, 24, fonts_->text.get(), theme.text);
        if (!removing_) {
            line(L"Version " + std::to_wstring(MDPP_VERSION) + L". Free, and no administrator needed.", 190, 22, fonts_->caption.get(), theme.muted);
            line(setup::HasWebView2() ? L"Portable keeps everything in one folder, such as on a USB stick." : L"Also adds Microsoft's WebView2, which shows documents.", 330, 22, fonts_->caption.get(), theme.muted);
        }
    } else if (page_ == Page::Working) {
        line(step_, 172, 24, fonts_->text.get(), theme.text);
        const RECT track{middle - Scale(130), Scale(226), middle + Scale(130), Scale(234)};
        painter.Round(track, Scale(4), theme.hover, theme.hover);
        // A drop that runs along the track and stretches in the middle.
        const double turn = std::fmod(age / 1300, 1.0), ease = turn < 0.5 ? 2 * turn * turn : 1 - std::pow(-2 * turn + 2, 2) / 2;
        const int length = Scale(40) + static_cast<int>(std::sin(turn * 3.14159265) * Scale(70));
        const int from = track.left + static_cast<int>(ease * (track.right - track.left + length)) - length;
        const RECT drop{std::max<LONG>(track.left, from), track.top, std::min<LONG>(track.right, from + length), track.bottom};
        if (drop.right - drop.left > Scale(4)) painter.Round(drop, Scale(4), theme.accent, theme.accent);
    } else if (page_ == Page::Done) {
        line(removing_ ? L"Thank you for trying it." : open_ ? L"Opening MD++..." : folder_.wstring(), 172, 24, fonts_->text.get(), theme.muted);
    } else {
        int top = 172;
        for (std::size_t from = 0; from <= problem_.size();) {
            const std::size_t end = std::min(problem_.find(L'\n', from), problem_.size());
            line(problem_.substr(from, end - from), top, 24, fonts_->text.get(), theme.text);
            top += 24;
            from = end + 1;
        }
    }
    if (page_ != Page::Working && age > 400) KillTimer(window_, 1);
}

LRESULT Window::Handle(UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_CREATE:
    case WM_DPICHANGED: {
        dpi_ = GetDpiForWindow(window_);
        fonts_ = std::make_unique<ui::Fonts>(dpi_);
        LOGFONTW font{};
        GetObjectW(fonts_->strong.get(), sizeof font, &font);
        font.lfHeight = -Scale(30);
        title_.reset(CreateFontIndirectW(&font));
        for (const auto& [button, place] : buttons_) SendMessageW(button, WM_SETFONT, reinterpret_cast<WPARAM>(fonts_->text.get()), 0);
        if (message == WM_CREATE) return 0;
        const RECT& box = *reinterpret_cast<const RECT*>(l);
        SetWindowPos(window_, nullptr, box.left, box.top, box.right - box.left, box.bottom - box.top, SWP_NOZORDER | SWP_NOACTIVATE);
        Arrange();
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    }
    case WM_NCACTIVATE: return DefWindowProcW(window_, message, ui::HasGlass(window_) ? TRUE : w, l);
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        Paint(BeginPaint(window_, &paint));
        EndPaint(window_, &paint);
        return 0;
    }
    case WM_NOTIFY:
        if (const auto drawn = ui::DrawButton(*reinterpret_cast<const NMHDR*>(l))) return *drawn;
        break;
    case WM_COMMAND:
        if (LOWORD(w) == kGo) Go(false);
        if (LOWORD(w) == kPortable) Go(true);
        if (LOWORD(w) == kClose) SendMessageW(window_, WM_CLOSE, 0, 0);
        return 0;
    case kStepMessage:
        step_ = *std::unique_ptr<std::wstring>(reinterpret_cast<std::wstring*>(l));
        return 0;
    case kDoneMessage:
        problem_ = *std::unique_ptr<std::wstring>(reinterpret_cast<std::wstring*>(l));
        open_ = problem_.empty() && !removing_;
        Show(problem_.empty() ? Page::Done : Page::Failed);
        if (!open_) return 0;
        Start(folder_ / L"mdpp.exe");
        std::thread([window = window_] { // Long enough to be read, and until the app is there.
            Sleep(1400);
            PostMessageW(window, WM_CLOSE, 0, 0);
        }).detach();
        return 0;
    case WM_CLOSE:
        if (page_ == Page::Working) return 0; // It takes seconds, and half of it is worse than waiting.
        DestroyWindow(window_);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(problem_.empty() ? 0 : 1);
        return 0;
    default: break;
    }
    return DefWindowProcW(window_, message, w, l);
}

LRESULT CALLBACK Window::Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        auto* self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->Handle(message, w, l) : DefWindowProcW(window, message, w, l);
}

// A program cannot delete its own file, so a copy in the temporary folder does the
// work, and Windows' command line deletes that once it has ended.
bool HandOver(const fs::path& own, bool quiet) {
    const fs::path copy = WorkFolder().wstring() + L".exe";
    return CopyFileW(own.c_str(), copy.c_str(), FALSE) && Start(copy, L"--remove \"" + FolderName(own.parent_path().wstring()) + L"\"" + (quiet ? L" --quiet" : L""));
}

void DeleteCopy(const fs::path& own) {
    std::error_code error;
    if (!own.filename().wstring().starts_with(L"mdpp-setup-") || !fs::equivalent(own.parent_path(), fs::temp_directory_path(error), error)) return;
    wchar_t system[MAX_PATH] = {};
    GetSystemDirectoryW(system, ARRAYSIZE(system));
    const fs::path shell = fs::path(system) / L"cmd.exe";
    std::wstring command = L"\"" + shell.wstring() + L"\" /d /c \"ping -n 3 127.0.0.1 >nul & del \"" + own.wstring() + L"\"\"";
    STARTUPINFOW start{sizeof start};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(shell.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, system, &start, &process)) return;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    bool quiet = false, portable = false, desktop = false;
    std::wstring to, remove;
    int count = 0;
    const std::unique_ptr<LPWSTR, decltype(&LocalFree)> arguments(CommandLineToArgvW(GetCommandLineW(), &count), &LocalFree);
    for (int i = 1; i < count; ++i) {
        const std::wstring argument = arguments.get()[i];
        if (argument == L"--quiet") quiet = true;
        else if (argument == L"--portable") portable = true;
        else if (argument == L"--desktop") desktop = true;
        else if (argument == L"--to" && i + 1 < count) to = arguments.get()[++i];
        else if (argument == L"--remove" && i + 1 < count) remove = arguments.get()[++i];
    }
    const bool installer = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_PAYLOAD), RT_RCDATA) != nullptr;
    if (!installer && remove.empty()) return HandOver(OwnPath(), quiet) ? 0 : 1;
    if (FAILED(OleInitialize(nullptr))) return 1;
    int result = 0;
    const setup::Places places = setup::UsualPlaces();
    if (!installer && quiet) {
        result = setup::Remove(remove, false, places).empty() ? 0 : 1;
    } else if (installer && quiet) {
        std::error_code error;
        setup::Options options{to.empty() ? (setup::InstalledFolder(places).empty() ? setup::UsualFolder() : setup::InstalledFolder(places)) : fs::absolute(to, error), portable, desktop};
        result = (portable && to.empty()) || !setup::Install(OwnPath(), options, places).empty() ? 1 : 0;
        if (result == 0 && !setup::HasWebView2()) setup::AddWebView2(WorkFolder());
    } else {
        const INITCOMMONCONTROLSEX controls{sizeof controls, ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&controls);
        const ui::DrawingSession drawing;
        ui::ChooseTheme(ui::ThemeChoice::System);
        ui::SetGlassTint(55);
        fs::path folder = installer ? setup::InstalledFolder(places) : fs::path(remove);
        if (folder.empty()) folder = setup::UsualFolder();
        result = Window(instance, !installer, folder).Run();
    }
    OleUninitialize();
    if (!installer) DeleteCopy(OwnPath());
    return result;
}
