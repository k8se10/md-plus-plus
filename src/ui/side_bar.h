// The bar on the left: the files of a folder, and a search through all of them. It opens
// nothing itself but tells the main window what was chosen.
#pragma once

#include <windows.h>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../editor/file_search.h"
#include "painter.h"

namespace mdpp::ui {

class SideBar {
public:
    enum class Page { Files, Search };
    struct Events {
        std::function<void(const std::wstring& path)> open;
        std::function<void(const std::wstring& path, const editor::FileHit& hit)> openHit;
        std::function<void()> chooseFolder, close;
        std::function<void()> leave;           // Back to the text.
        std::function<void(int width)> resize; // While its edge is dragged, at 96 DPI.
        std::function<std::map<std::wstring, std::string>()> unsaved; // Open texts that differ from the disk, for SearchFolder.
    };

    SideBar();
    ~SideBar();
    bool Create(HWND parent, HINSTANCE instance, Events events);
    HWND Window() const { return window_; }
    void SetFonts(const Fonts* fonts, UINT dpi);
    void SetFolder(const std::wstring& folder); // Empty: none.
    const std::wstring& Folder() const { return folder_; }
    void Show(Page page, bool focus);
    Page Shown() const { return page_; }
    void SearchFor(const std::wstring& text); // Puts it in the box, and looks for it.
    void Mark(const std::wstring& path);      // The document that is shown.
    bool Step(bool forward);                  // To the next place found, going round. False if there is none.
    bool Key(const MSG& message);             // Its own keys. Call for every message.
    void Refresh();                           // Reads the open folders again.
    void Close();                             // Before the window goes, and before WM_QUIT is posted.

private:
    struct Row {
        std::wstring name, path;
        int depth = 0;
        bool folder = false, open = false;
    };
    struct Place { // A row of the results: a file, or a hit in it.
        std::size_t file = 0;
        std::size_t hit = 0;
        bool isFile = false;
    };
    struct Batch;
    class Watch;

    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l);
    static LRESULT CALLBACK List(HWND list, UINT message, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR self);
    LRESULT Handle(UINT message, WPARAM w, LPARAM l);
    int Scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
    void Arrange();
    void Paint(HDC dc);
    void DrawRow(const DRAWITEMSTRUCT& item);
    void DrawPlace(const DRAWITEMSTRUCT& item);
    void ReadFolder(const std::wstring& folder, int depth, const std::set<std::wstring>& open);
    void FillFiles(const std::wstring& select);
    void Toggle(int row);
    void Activate(HWND list, int row);
    void OpenMenu(HWND list, POINT at, bool fromKeyboard);
    void StartSearch();
    void StopSearch();
    void Take(Batch& batch);
    void Say(const std::wstring& text);

    HWND window_ = nullptr;
    HWND filesTab_ = nullptr, searchTab_ = nullptr, close_ = nullptr, folderButton_ = nullptr;
    HWND files_ = nullptr, text_ = nullptr, only_ = nullptr, options_[3] = {}, status_ = nullptr, results_ = nullptr;
    Events events_;
    const Fonts* fonts_ = nullptr;
    UINT dpi_ = 96;
    Page page_ = Page::Files;
    bool sizing_ = false;
    std::wstring folder_, marked_;
    std::vector<Row> rows_;
    std::unique_ptr<Watch> watch_;

    editor::FileQuery query_; // The last one started.
    unsigned job_ = 0;
    std::shared_ptr<std::atomic<bool>> stop_;
    std::vector<editor::FileHits> found_;
    std::vector<Place> places_;
};

} // namespace mdpp::ui
