// The strip above the text while a lesson runs: what to do, an example to copy, and how far
// along. Knows nothing of lessons; main_window_learn fills it in.
#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "painter.h"

namespace mdpp::ui {

class LessonPanel {
public:
    struct Page {
        std::wstring title, say, show; // show: an example, as code.
    };
    struct State {
        std::wstring note;   // A hint, or praise.
        bool good = false;   // It is praise.
        bool main = false;   // The way on is what comes next, not only possible.
        std::wstring back, help, next; // What the buttons say. Empty: not there.
    };

    // Its buttons send kLessonLeave, kLessonBack, kLessonHelp and kLessonNext to the parent.
    bool Create(HWND parent, HINSTANCE instance);
    HWND Window() const { return window_; }
    void SetFonts(const Fonts* fonts, UINT dpi);

    void Begin(std::wstring name, std::vector<Page> pages); // All of them, so the height stays.
    void Turn(std::size_t page, const State& state);        // Slides in if it is another one.
    int Height(int width) const;

private:
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT Handle(UINT message, WPARAM w, LPARAM l);
    int Scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
    int WordsWidth(int width, bool example) const;
    void Arrange();
    void Paint(HDC dc);

    HWND window_ = nullptr;
    HWND buttons_[4] = {}; // Leave, back, help, next.
    const Fonts* fonts_ = nullptr;
    platform::UniqueGdi<HFONT> title_, words_, code_;
    UINT dpi_ = 96;
    std::wstring name_;
    std::vector<Page> pages_;
    std::size_t page_ = 0;
    State state_;
    ULONGLONG since_ = 0; // When this page came.
    double bar_ = 0;      // How far the line on top has come, 0 to 1.
};

} // namespace mdpp::ui
