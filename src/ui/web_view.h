// View mode: shows a rendered document in a locked-down WebView2 control.
// Documents are untrusted. The page only ever loads its own files, and links open
// outside the app. A document using full HTML is shown in a sealed frame, and its
// scripts run there only after the user says so (docs/mdp-renderer.js).
#pragma once

#include <windows.h>

#include <ole2.h> // Left out by WIN32_LEAN_AND_MEAN, and WebView2.h needs it.

#include <WebView2.h>
#include <wrl/client.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace mdpp::ui {

// Every browser of the app shares one folder of data. Fails if WebView2 is not there.
HRESULT CreateBrowserEnvironment(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* made);
std::string_view LoadPage(int id); // A file compiled into the app.

class WebView {
public:
    struct Events {
        std::function<void()> failed;                          // Not available; use the editor instead.
        std::function<void(double)> scrolled;                  // 0 to 1.
        std::function<void(const std::wstring&)> openFile;     // A link to a file beside the document.
        std::function<void(const std::wstring&)> askLink;      // A running script may be behind this one: ask first, later.
        std::function<bool(UINT key)> shortcut;                // True if the app handles this key.
        std::function<void(bool down)> alt;
        std::function<void()> focused; // A click or a key brought the user here.
    };

    ~WebView();

    // Starts the browser in the background on first use.
    void Show(HWND parent, Events events, std::string_view utf8, const std::wstring& folder, double position, bool html, bool pictures);
    void Hide();
    void SetTheme(bool dark, COLORREF page, int tint); // tint: percent of the page colour over the glass; 100 is solid.
    void SetBounds(const RECT& bounds);
    void Focus();
    void Copy();
    void SelectAll();
    void Find(); // Opens the browser's own find box.
    void ShowHeading(const std::wstring& title, int occurrence); // Counting from 0 among equal titles.
    void Zoom(int steps);
    void ToggleScripts(); // The shown document's own. Off again whenever it is shown anew.
    void OpenLink(const std::wstring& address);
    // Draws the formulas and diagrams in a page for the printer. done gets the page, or nothing if that
    // cannot be. The browser starts for it if need be, but stays out of sight.
    void Draw(HWND parent, std::string html, std::function<void(std::string)> done);
    unsigned ShownDocument() const { return shown_; } // Changes once a document has been drawn.
    void Close();

private:
    void Start();
    void Fail();
    void Send();
    void Setup();
    HRESULT Serve(ICoreWebView2WebResourceRequestedEventArgs* request);
    void OnMessage(const std::wstring& message);

    HWND parent_ = nullptr;
    Events events_;
    RECT bounds_{};
    bool visible_ = false;
    bool dark_ = false;
    int tint_ = 100;
    COLORREF page_ = RGB(255, 255, 255);
    bool starting_ = false;
    bool ready_ = false;
    std::string text_;
    std::wstring folder_;
    double position_ = 0;
    bool html_ = false;   // The text is an HTML file, not MDP.
    bool pictures_ = false; // From other websites, without asking.
    bool copying_ = false; // The app asked for the selection.
    void SendDrawing();
    std::string drawing_; // The page to draw in,
    unsigned drawings_ = 0;
    std::function<void(std::string)> drawn_; // and who waits for it.
    unsigned id_ = 0;
    unsigned shown_ = 0;
    // Outlived by callbacks that may still be pending when this is destroyed.
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
    Microsoft::WRL::ComPtr<ICoreWebView2Environment> environment_;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller_;
    Microsoft::WRL::ComPtr<ICoreWebView2> web_;
};

} // namespace mdpp::ui
