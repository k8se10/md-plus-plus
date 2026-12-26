#include "web_view.h"

#include <shellapi.h>
#include <shlwapi.h>
#include <wrl/event.h>

#include <algorithm>
#include <cwchar>
#include <filesystem>
#include <utility>

#include "../platform/win32.h"
#include "resources.h"

namespace mdpp::ui {
namespace {

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

// .invalid can never be a real site, so nothing here reaches the network.
constexpr std::wstring_view kApp = L"https://app.mdpp.invalid/";
// Sealed documents live at an unrelated address, so the browser gives them a process
// of their own and an endless script in one cannot hold up the app's page.
constexpr std::wstring_view kFrames = L"https://mdpp-frame.invalid/";
constexpr wchar_t kDocumentHost[] = L"doc.mdpp.invalid";
constexpr std::wstring_view kDocument = L"https://doc.mdpp.invalid/";
constexpr double kZoomStep = 0.1;

struct Page {
    const wchar_t* name;
    int resource;
    const wchar_t* type;
};
constexpr Page kPages[] = {
    {L"", IDR_VIEW_HTML, L"text/html; charset=utf-8"},
    {L"view.js", IDR_VIEW_JS, L"text/javascript; charset=utf-8"},
    {L"viewer.css", IDR_VIEWER_CSS, L"text/css; charset=utf-8"},
    {L"mdp-frame.html", IDR_FRAME_HTML, L"text/html; charset=utf-8"},
    {L"mdp-frame-run.html", IDR_FRAME_RUN_HTML, L"text/html; charset=utf-8"},
    {L"mdp-renderer.js", IDR_RENDERER_JS, L"text/javascript; charset=utf-8"},
    {L"mdp-worker.js", IDR_WORKER_JS, L"text/javascript; charset=utf-8"},
    {L"mdp-core.js", IDR_CORE_JS, L"text/javascript; charset=utf-8"},
    {L"mdp-draw.html", IDR_DRAW_HTML, L"text/html; charset=utf-8"},
    {L"mathjax.js", IDR_MATHJAX_JS, L"text/javascript; charset=utf-8"},
    {L"mermaid.js", IDR_MERMAID_JS, L"text/javascript; charset=utf-8"},
    {L"isotherm-regular.ttf", IDR_FONT_REGULAR, L"font/ttf"},
    {L"isotherm-italic.ttf", IDR_FONT_ITALIC, L"font/ttf"},
    {L"isotherm-bold.ttf", IDR_FONT_BOLD, L"font/ttf"},
};

// Takes ownership of a string returned by WebView2.
std::wstring Take(LPWSTR text) {
    std::wstring copy = text ? text : L"";
    CoTaskMemFree(text);
    return copy;
}

} // namespace

std::string_view LoadPage(int id) {
    const HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    const HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    if (!loaded) return {};
    return {static_cast<const char*>(LockResource(loaded)), SizeofResource(nullptr, found)};
}

HRESULT CreateBrowserEnvironment(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* made) {
    static const HMODULE loader = []() -> HMODULE { // Stays: whoever has a browser needs it.
        wchar_t path[MAX_PATH * 4];
        const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
        if (length == 0 || length == ARRAYSIZE(path)) return nullptr;
        const std::wstring dll = (std::filesystem::path(path).parent_path() / L"WebView2Loader.dll").wstring();
        return LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }();
    const auto create = loader ? reinterpret_cast<decltype(&CreateCoreWebView2EnvironmentWithOptions)>(GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions")) : nullptr;
    return create ? create(nullptr, (platform::LocalFolder() + L"\\WebView2").c_str(), nullptr, made) : E_FAIL;
}

WebView::~WebView() { Close(); }

void WebView::Close() {
    *alive_ = false;
    alive_ = std::make_shared<bool>(true);
    if (controller_) controller_->Close();
    web_.Reset();
    controller_.Reset();
    environment_.Reset();
    starting_ = ready_ = false;
}

void WebView::Fail() {
    Close();
    const bool shown = std::exchange(visible_, false);
    if (const auto drawn = std::exchange(drawn_, nullptr)) drawn({});
    if (shown && events_.failed) events_.failed();
}

void WebView::Show(HWND parent, Events events, std::string_view utf8, const std::wstring& folder, double position, bool html, bool pictures) {
    parent_ = parent;
    events_ = std::move(events);
    text_ = utf8;
    folder_ = folder;
    position_ = position;
    html_ = html;
    pictures_ = pictures;
    visible_ = true;
    ++id_;
    if (controller_) controller_->put_IsVisible(TRUE);
    if (ready_) Send();
    else if (!starting_) Start();
}

void WebView::Hide() {
    if (ready_ && visible_) web_->ExecuteScript(L"mdpHidden()", nullptr);
    visible_ = false;
    if (controller_) controller_->put_IsVisible(FALSE); // Also pauses animations.
}

void WebView::SetTheme(bool dark, COLORREF page, int tint) {
    tint_ = tint;
    dark_ = dark;
    page_ = page;
    if (!web_ || !controller_) return;
    ComPtr<ICoreWebView2_13> web13;
    ComPtr<ICoreWebView2Profile> profile;
    if (SUCCEEDED(web_.As(&web13)) && SUCCEEDED(web13->get_Profile(&profile))) {
        profile->put_PreferredColorScheme(dark ? COREWEBVIEW2_PREFERRED_COLOR_SCHEME_DARK : COREWEBVIEW2_PREFERRED_COLOR_SCHEME_LIGHT);
    }
    // Shown until the page has drawn itself, so dark mode does not flash white.
    ComPtr<ICoreWebView2Controller2> controller2;
    if (SUCCEEDED(controller_.As(&controller2))) controller2->put_DefaultBackgroundColor(tint < 100 ? COREWEBVIEW2_COLOR{0, 0, 0, 0} : COREWEBVIEW2_COLOR{255, GetRValue(page), GetGValue(page), GetBValue(page)});
    if (ready_) web_->ExecuteScript((L"mdpTint(" + std::to_wstring(tint) + L")").c_str(), nullptr);
}

void WebView::Start() {
    starting_ = true;
    const HRESULT result = CreateBrowserEnvironment(
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this, alive = alive_](HRESULT status, ICoreWebView2Environment* environment) -> HRESULT {
                if (!*alive) return S_OK;
                if (FAILED(status) || !environment) return Fail(), S_OK;
                environment_ = environment;
                const HRESULT creating = environment->CreateCoreWebView2Controller(parent_,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [this, alive](HRESULT made, ICoreWebView2Controller* controller) -> HRESULT {
                            if (!*alive) {
                                if (controller) controller->Close();
                                return S_OK;
                            }
                            if (FAILED(made) || !controller) return Fail(), S_OK;
                            controller_ = controller;
                            controller_->get_CoreWebView2(&web_);
                            Setup();
                            return S_OK;
                        }).Get());
                if (FAILED(creating)) Fail();
                return S_OK;
            }).Get());
    if (FAILED(result)) Fail();
}

void WebView::Setup() {
    ComPtr<ICoreWebView2Settings> settings;
    web_->get_Settings(&settings);
    settings->put_AreDevToolsEnabled(FALSE);
    settings->put_AreHostObjectsAllowed(FALSE);
    settings->put_IsStatusBarEnabled(FALSE);
    settings->put_AreDefaultScriptDialogsEnabled(FALSE);
    settings->put_IsBuiltInErrorPageEnabled(FALSE);
    ComPtr<ICoreWebView2Settings3> settings3;
    if (SUCCEEDED(settings.As(&settings3))) settings3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
    ComPtr<ICoreWebView2Settings4> settings4;
    if (SUCCEEDED(settings.As(&settings4))) {
        settings4->put_IsGeneralAutofillEnabled(FALSE);
        settings4->put_IsPasswordAutosaveEnabled(FALSE);
    }
    SetTheme(dark_, page_, tint_);

    EventRegistrationToken token;
    web_->AddWebResourceRequestedFilter((std::wstring(kApp) + L"*").c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    web_->AddWebResourceRequestedFilter((std::wstring(kFrames) + L"*").c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    web_->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
        [this](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* request) { return Serve(request); }).Get(), &token);
    web_->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
        [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* message) -> HRESULT {
            LPWSTR text = nullptr, source = nullptr;
            message->get_Source(&source);
            const std::wstring from = Take(source); // Only the app's own page may speak, never a frame in it.
            if (from != kApp && !from.starts_with(std::wstring(kApp) + L"#")) return S_OK;
            if (SUCCEEDED(message->TryGetWebMessageAsString(&text))) OnMessage(Take(text));
            return S_OK;
        }).Get(), &token);
    web_->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* navigation) -> HRESULT {
            LPWSTR uri = nullptr;
            navigation->get_Uri(&uri);
            const std::wstring address = Take(uri);
            if (address == kApp || address.starts_with(std::wstring(kApp) + L"#")) return S_OK;
            navigation->put_Cancel(TRUE);
            BOOL clicked = FALSE;
            navigation->get_IsUserInitiated(&clicked);
            if (clicked) OpenLink(address);
            return S_OK;
        }).Get(), &token);
    // The page's policy keeps its frames on the app's own pages; this is the second lock.
    web_->add_FrameNavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* navigation) -> HRESULT {
            LPWSTR uri = nullptr;
            navigation->get_Uri(&uri);
            const std::wstring address = Take(uri);
            const bool own = address == std::wstring(kFrames) + L"mdp-frame.html" || address == std::wstring(kFrames) + L"mdp-frame-run.html" || address == std::wstring(kFrames) + L"mdp-draw.html" || address.starts_with(L"about:srcdoc") || address == L"about:blank";
            return own ? S_OK : navigation->put_Cancel(TRUE);
        }).Get(), &token);
    web_->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
        [this](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* window) -> HRESULT {
            window->put_Handled(TRUE);
            LPWSTR uri = nullptr;
            BOOL clicked = FALSE;
            window->get_Uri(&uri);
            window->get_IsUserInitiated(&clicked);
            const std::wstring address = Take(uri);
            if (clicked) OpenLink(address);
            return S_OK;
        }).Get(), &token);
    web_->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
        [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* permission) {
            return permission->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
        }).Get(), &token);
    web_->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
        [this, alive = alive_](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* failure) -> HRESULT {
            COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
            failure->get_ProcessFailedKind(&kind);
            const bool fatal = kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ||
                               kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED;
            if (*alive && fatal) Fail();
            return S_OK;
        }).Get(), &token);
    controller_->add_GotFocus(Callback<ICoreWebView2FocusChangedEventHandler>([this](ICoreWebView2Controller*, IUnknown*) -> HRESULT {
        if (events_.focused) events_.focused();
        return S_OK;
    }).Get(), &token);
    controller_->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
        [this](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* press) -> HRESULT {
            COREWEBVIEW2_KEY_EVENT_KIND kind{};
            UINT key = 0;
            press->get_KeyEventKind(&kind);
            press->get_VirtualKey(&key);
            const bool down = kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN || kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN;
            if (key == VK_MENU && events_.alt) events_.alt(down);
            if (down && events_.shortcut && events_.shortcut(key)) press->put_Handled(TRUE);
            return S_OK;
        }).Get(), &token);

    // WebRTC could send a document's text out past the page's policy. Nothing here uses it.
    web_->AddScriptToExecuteOnDocumentCreated(
        L"for (const name of ['RTCPeerConnection', 'webkitRTCPeerConnection']) Object.defineProperty(window, name, { value: undefined, writable: false, configurable: false });", nullptr);
    controller_->put_Bounds(bounds_);
    controller_->put_IsVisible(visible_);
    web_->Navigate(std::wstring(kApp).c_str());
}

HRESULT WebView::Serve(ICoreWebView2WebResourceRequestedEventArgs* request) {
    ComPtr<ICoreWebView2WebResourceRequest> asked;
    LPWSTR uri = nullptr;
    request->get_Request(&asked);
    asked->get_Uri(&uri);
    const std::wstring address = Take(uri);
    const bool frames = address.starts_with(kFrames); // Only ever gets the frame pages.
    std::wstring name = address.substr(frames ? kFrames.size() : kApp.size());
    const std::wstring query = name.find(L'?') == std::wstring::npos ? L"" : name.substr(name.find(L'?') + 1);
    name = name.substr(0, name.find_first_of(L"?#"));

    std::string_view bytes;
    const wchar_t* type = nullptr;
    if (!frames && name == L"document" && query == std::to_wstring(id_)) {
        bytes = text_;
        type = L"text/plain; charset=utf-8";
    }
    if (!frames && name == L"drawing" && query == std::to_wstring(drawings_)) {
        bytes = drawing_;
        type = L"text/plain; charset=utf-8";
    }
    for (const Page& page : kPages) {
        const bool framePage = page.resource == IDR_FRAME_HTML || page.resource == IDR_FRAME_RUN_HTML || page.resource == IDR_DRAW_HTML;
        if (name == page.name && framePage == frames) bytes = LoadPage(page.resource), type = page.type;
    }
    ComPtr<IStream> stream;
    if (type) stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()), static_cast<UINT>(bytes.size())));
    ComPtr<ICoreWebView2WebResourceResponse> response;
    const std::wstring headers = type ? std::wstring(L"Content-Type: ") + type + L"\r\nCache-Control: no-store" : L"";
    const HRESULT made = environment_->CreateWebResourceResponse(stream.Get(), type ? 200 : 404, type ? L"OK" : L"Not Found", headers.c_str(), &response);
    return FAILED(made) ? made : request->put_Response(response.Get());
}

void WebView::Send() {
    ComPtr<ICoreWebView2_3> web3;
    if (SUCCEEDED(web_.As(&web3))) {
        // Images beside the document load from here; nothing above its folder can.
        web3->ClearVirtualHostNameToFolderMapping(kDocumentHost);
        if (!folder_.empty()) {
            web3->SetVirtualHostNameToFolderMapping(kDocumentHost, folder_.c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
        }
    }
    wchar_t message[320];
    swprintf_s(message, L"{\"id\":%u,\"base\":\"%s\",\"frames\":\"%s\",\"html\":%s,\"pictures\":%s,\"position\":%.6f}", id_, std::wstring(kDocument).c_str(), std::wstring(kFrames).c_str(), html_ ? L"true" : L"false", pictures_ ? L"true" : L"false", std::clamp(position_, 0.0, 1.0));
    web_->PostWebMessageAsJson(message);
}

void WebView::OnMessage(const std::wstring& message) {
    if (message == L"ready") {
        ready_ = true;
        starting_ = false;
        web_->ExecuteScript((L"mdpTint(" + std::to_wstring(tint_) + L")").c_str(), nullptr);
        if (visible_) Send();
        if (drawn_) SendDrawing();
    } else if (message.starts_with(L"drawn:")) {
        const std::size_t end = message.find(L':', 6);
        if (end != std::wstring::npos && drawn_ && wcstoul(message.c_str() + 6, nullptr, 10) == drawings_) std::exchange(drawn_, nullptr)(platform::ToUtf8(std::wstring_view(message).substr(end + 1)));
    } else if (message.starts_with(L"shown:")) {
        shown_ = static_cast<unsigned>(wcstoul(message.c_str() + 6, nullptr, 10));
    } else if (message.starts_with(L"open:")) {
        OpenLink(message.substr(5));
    } else if (message.starts_with(L"ask:")) {
        if (events_.askLink) events_.askLink(message.substr(4));
    } else if (message.starts_with(L"copied:")) {
        if (std::exchange(copying_, false)) platform::CopyText(parent_, message.substr(7));
    } else if (message.starts_with(L"position:") && visible_ && shown_ == id_) {
        position_ = std::clamp(wcstod(message.c_str() + 9, nullptr), 0.0, 1.0);
        if (events_.scrolled) events_.scrolled(position_);
    }
}

void WebView::Draw(HWND parent, std::string html, std::function<void(std::string)> done) {
    parent_ = parent;
    drawing_ = std::move(html);
    drawn_ = std::move(done);
    ++drawings_;
    if (ready_) SendDrawing();
    else if (!starting_) Start();
}

void WebView::SendDrawing() {
    web_->ExecuteScript((L"mdpDraw(" + std::to_wstring(drawings_) + L", '" + std::wstring(kFrames) + L"')").c_str(), nullptr);
}

void WebView::OpenLink(const std::wstring& address) {
    if (address.starts_with(kDocument) && !folder_.empty()) {
        std::wstring name = address.substr(kDocument.size());
        name = name.substr(0, name.find_first_of(L"?#"));
        DWORD length = static_cast<DWORD>(name.size()) + 1;
        std::wstring decoded(length, L'\0');
        if (FAILED(UrlUnescapeW(name.data(), decoded.data(), &length, URL_UNESCAPE_AS_UTF8))) return;
        decoded.resize(length);
        if (!decoded.empty() && events_.openFile) events_.openFile((std::filesystem::path(folder_) / decoded).lexically_normal().wstring());
        return;
    }
    if (address.starts_with(L"https://") || address.starts_with(L"http://") || address.starts_with(L"mailto:")) {
        ShellExecuteW(parent_, L"open", address.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void WebView::SetBounds(const RECT& bounds) {
    bounds_ = bounds;
    if (controller_) controller_->put_Bounds(bounds);
}

void WebView::Focus() {
    if (controller_ && visible_) controller_->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void WebView::Copy() {
    copying_ = true;
    if (web_) web_->ExecuteScript(L"mdpCopy()", nullptr);
}

void WebView::SelectAll() {
    if (web_) web_->ExecuteScript(L"mdpSelectAll()", nullptr);
}

void WebView::Find() {
    ComPtr<ICoreWebView2_28> web28;
    ComPtr<ICoreWebView2Environment15> environment15;
    ComPtr<ICoreWebView2Find> find;
    ComPtr<ICoreWebView2FindOptions> options;
    if (!web_ || FAILED(web_.As(&web28)) || FAILED(environment_.As(&environment15)) || FAILED(web28->get_Find(&find)) ||
        FAILED(environment15->CreateFindOptions(&options))) {
        return;
    }
    options->put_ShouldHighlightAllMatches(TRUE);
    find->Start(options.Get(), nullptr);
}

void WebView::ShowHeading(const std::wstring& title, int occurrence) {
    if (!web_) return;
    // The title comes from the document, so it goes in as numbers, never as code.
    std::wstring codes;
    for (const wchar_t c : title) codes += (codes.empty() ? L"" : L",") + std::to_wstring(static_cast<unsigned>(c));
    const std::wstring script = L"mdpHeading(String.fromCharCode(" + codes + L"), " + std::to_wstring(occurrence) + L")";
    web_->ExecuteScript(script.c_str(), nullptr);
}

void WebView::ToggleScripts() {
    if (web_) web_->ExecuteScript(L"mdpToggleScripts()", nullptr);
}

void WebView::Zoom(int steps) {
    if (!controller_) return;
    double zoom = 1;
    controller_->get_ZoomFactor(&zoom);
    controller_->put_ZoomFactor(steps == 0 ? 1.0 : std::clamp(zoom + steps * kZoomStep, 0.3, 5.0));
}

} // namespace mdpp::ui
