#include "print_window.h"

#include <commctrl.h>
#include <shlwapi.h>
#include <wrl/event.h>

#include <algorithm>

#include "../platform/win32.h"
#include "dialog.h"
#include "mode_switch.h"
#include "resources.h"
#include "web_view.h"

namespace mdpp::ui {
namespace {

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

constexpr UINT kPrinted = WM_APP + 1;
constexpr int kPreparing = 100, kWhat = 101;
constexpr wchar_t kPicturesHost[] = L"doc.mdpp.invalid"; // As View has it.

struct State {
    HINSTANCE instance;
    const PrintChoice& choice;
    const std::wstring& folder;
    bool pictures;
    bool viewing = true;
    int turn = 0; // Each preview has its own number.
    ModeSwitch mode;
    std::unique_ptr<Fonts> fonts;
    const convert::PrintPage& Page() const { return viewing && choice.view ? *choice.view : choice.edit; }
    bool failed = false;
    bool asked = false; // The preview has been opened.
    std::shared_ptr<bool> alive = std::make_shared<bool>(true); // Callbacks can come after the window.
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> web;
};

std::wstring Take(LPWSTR text) {
    std::wstring copy = text ? text : L"";
    CoTaskMemFree(text);
    return copy;
}

void Fail(HWND dialog, State& state) {
    state.failed = true;
    EndDialog(dialog, IDCANCEL);
}

// The choice at the top, if there is one, and the preview below it.
void Fit(HWND dialog, State& state) {
    RECT area;
    GetClientRect(dialog, &area);
    if (state.choice.view) {
        const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(GetDpiForWindow(dialog)), 96); };
        const int high = scale(38), words = scale(90);
        MoveWindow(GetDlgItem(dialog, kWhat), scale(16), scale(10), words, scale(20), TRUE);
        MoveWindow(state.mode.Window(), scale(16) + words, 0, state.mode.Width(), high, TRUE);
        area.top += high;
    }
    if (state.controller) state.controller->put_Bounds(area);
}

std::wstring Address(const State& state);

HRESULT Serve(State& state, ICoreWebView2WebResourceRequestedEventArgs* request) {
    ComPtr<ICoreWebView2WebResourceRequest> asked;
    LPWSTR uri = nullptr;
    request->get_Request(&asked);
    asked->get_Uri(&uri);
    std::wstring address = Take(uri);
    std::string_view bytes;
    std::wstring headers = L"Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n";
    bool found = false;
    const std::wstring files = platform::ToWide(convert::kPrintFiles);
    if (address == Address(state)) {
        bytes = state.Page().html;
        found = true;
        // Paper needs no scripts, frames, forms or network, so the document gets none. The
        // browser's own setting for scripts cannot be used: it would also silence the line
        // that says when the preview has closed.
        const std::wstring from = std::wstring(L" data: https://print.mdpp.invalid https://doc.mdpp.invalid") + (state.pictures ? L" https: http:" : L"");
        headers += L"Content-Type: text/html; charset=utf-8\r\nX-DNS-Prefetch-Control: off\r\nReferrer-Policy: no-referrer\r\n"
                   L"Content-Security-Policy: sandbox allow-scripts; default-src 'none'; script-src 'none'; style-src 'unsafe-inline'; font-src data:; img-src" + from + L"\r\n";
    } else if (address.starts_with(files)) {
        std::wstring name = address.substr(files.size());
        name = name.substr(0, name.find_first_of(L"?#"));
        DWORD length = static_cast<DWORD>(name.size()) + 1;
        std::wstring decoded(length, L'\0');
        if (SUCCEEDED(UrlUnescapeW(name.data(), decoded.data(), &length, URL_UNESCAPE_AS_UTF8))) {
            decoded.resize(length);
            if (const auto file = state.Page().files.find(platform::ToUtf8(decoded)); file != state.Page().files.end()) {
                bytes = file->second;
                found = true;
                if (decoded.ends_with(L".svg")) headers += L"Content-Type: image/svg+xml\r\n"; // Others are known by their first bytes.
            }
        }
        if (found && !decoded.ends_with(L".svg")) headers = L"Cache-Control: no-store\r\n";
    }
    ComPtr<IStream> stream;
    if (found) stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()), static_cast<UINT>(bytes.size())));
    ComPtr<ICoreWebView2WebResourceResponse> response;
    const HRESULT made = state.environment->CreateWebResourceResponse(stream.Get(), found ? 200 : 404, found ? L"OK" : L"Not Found", headers.c_str(), &response);
    return FAILED(made) ? made : request->put_Response(response.Get());
}

std::wstring Address(const State& state) { return platform::ToWide(convert::kPrintAddress) + L"?" + std::to_wstring(state.turn); }

void Open(State& state) {
    ++state.turn;
    state.asked = false;
    state.mode.Show(state.viewing, true);
    if (state.web) state.web->Navigate(Address(state).c_str()); // Also closes the preview that is open.
}

void Setup(HWND dialog, State& state) {
    ComPtr<ICoreWebView2Settings> settings;
    state.web->get_Settings(&settings);
    settings->put_AreDevToolsEnabled(FALSE);
    settings->put_AreHostObjectsAllowed(FALSE);
    settings->put_AreDefaultContextMenusEnabled(FALSE);
    settings->put_AreDefaultScriptDialogsEnabled(FALSE);
    settings->put_IsStatusBarEnabled(FALSE);
    ComPtr<ICoreWebView2_3> web3;
    if (SUCCEEDED(state.web.As(&web3)) && !state.folder.empty()) web3->SetVirtualHostNameToFolderMapping(kPicturesHost, state.folder.c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);

    EventRegistrationToken token;
    const std::wstring address = platform::ToWide(convert::kPrintAddress);
    state.web->AddWebResourceRequestedFilter((address + L"*").c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    state.web->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
        [&state, alive = state.alive](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* request) { return *alive ? Serve(state, request) : S_OK; }).Get(), &token);
    state.web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [&state, alive = state.alive](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* navigation) -> HRESULT {
            LPWSTR uri = nullptr;
            navigation->get_Uri(&uri);
            return Take(uri) == (*alive ? Address(state) : L"") ? S_OK : navigation->put_Cancel(TRUE); // A click on a link, or a page that sends one on.
        }).Get(), &token);
    state.web->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
        [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* window) { return window->put_Handled(TRUE); }).Get(), &token);
    state.web->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
        [dialog, &state, alive = state.alive](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* message) -> HRESULT { // Only the line below can speak: the page's policy lets no other script run.
            LPWSTR turn = nullptr;
            // The other preview closes when the choice changes; only the end of this one is the end.
            if (*alive && SUCCEEDED(message->TryGetWebMessageAsString(&turn)) && Take(turn) == std::to_wstring(state.turn)) PostMessageW(dialog, kPrinted, 0, 0);
            return S_OK;
        }).Get(), &token);
    state.web->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
        [dialog, &state, alive = state.alive](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* done) -> HRESULT {
            BOOL good = FALSE;
            done->get_IsSuccess(&good);
            if (!*alive || !good || std::exchange(state.asked, true)) return S_OK; // Not good: the choice changed on the way.
            ShowWindow(GetDlgItem(dialog, kPreparing), SW_HIDE);
            state.web->ExecuteScript((L"addEventListener('afterprint', () => chrome.webview.postMessage('" + std::to_wstring(state.turn) + L"'))").c_str(), nullptr);
            ComPtr<ICoreWebView2_16> web16;
            if (FAILED(state.web.As(&web16)) || FAILED(web16->ShowPrintUI(COREWEBVIEW2_PRINT_DIALOG_KIND_BROWSER))) Fail(dialog, state);
            else state.controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
            return S_OK;
        }).Get(), &token);
    Fit(dialog, state);
    state.controller->put_IsVisible(TRUE);
    Open(state);
}

INT_PTR CALLBACK Procedure(HWND dialog, UINT message, WPARAM w, LPARAM l) {
    auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (message) {
    case WM_INITDIALOG: {
        SetWindowLongPtrW(dialog, DWLP_USER, l);
        state = reinterpret_cast<State*>(l);
        AddControl(dialog, WC_STATICW, L"Laying out the pages...", SS_NOPREFIX, {12, 40, 300, 12}, kPreparing);
        if (state->choice.view) {
            AddControl(dialog, WC_STATICW, L"Print this:", SS_NOPREFIX, {12, 6, 60, 12}, kWhat);
            state->fonts = std::make_unique<Fonts>(GetDpiForWindow(dialog));
            state->mode.Create(dialog, state->instance, [state] {
                state->viewing = !state->viewing;
                Open(*state);
            });
            state->mode.SetFonts(state->fonts.get(), GetDpiForWindow(dialog));
            state->mode.Show(true, true);
        }
        // Over the app's window, a little smaller: the preview wants room.
        RECT over;
        GetWindowRect(GetWindow(dialog, GW_OWNER), &over);
        InflateRect(&over, -(over.right - over.left) / 16, -(over.bottom - over.top) / 16);
        RECT now;
        GetWindowRect(dialog, &now);
        if (over.right - over.left > now.right - now.left && over.bottom - over.top > now.bottom - now.top) SetWindowPos(dialog, nullptr, over.left, over.top, over.right - over.left, over.bottom - over.top, SWP_NOZORDER | SWP_NOACTIVATE);
        const HRESULT started = CreateBrowserEnvironment(Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [dialog, state, alive = state->alive](HRESULT status, ICoreWebView2Environment* environment) -> HRESULT {
                if (!*alive) return S_OK;
                if (FAILED(status) || !environment) return Fail(dialog, *state), S_OK;
                state->environment = environment;
                if (FAILED(environment->CreateCoreWebView2Controller(dialog, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [dialog, state, alive](HRESULT made, ICoreWebView2Controller* controller) -> HRESULT {
                            if (!*alive) {
                                if (controller) controller->Close();
                                return S_OK;
                            }
                            if (FAILED(made) || !controller) return Fail(dialog, *state), S_OK;
                            state->controller = controller;
                            controller->get_CoreWebView2(&state->web);
                            Setup(dialog, *state);
                            return S_OK;
                        }).Get()))) Fail(dialog, *state);
                return S_OK;
            }).Get());
        if (FAILED(started)) Fail(dialog, *state);
        return TRUE;
    }
    case WM_SIZE:
        if (state) Fit(dialog, *state);
        return TRUE;
    case kPrinted:
        EndDialog(dialog, IDOK);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == IDCANCEL) EndDialog(dialog, IDCANCEL);
        return TRUE;
    default: return FALSE;
    }
}

} // namespace

bool PrintDocument(HWND parent, HINSTANCE instance, const PrintChoice& choice, const std::wstring& folder, bool pictures) {
    State state{instance, choice, folder, pictures};
    Dialog(L"Print", 380, 230).Run(instance, parent, Procedure, &state);
    *state.alive = false;
    if (state.controller) state.controller->Close();
    return !state.failed;
}

std::string_view PrintStyle() { return LoadPage(IDR_VIEWER_CSS); }

} // namespace mdpp::ui
