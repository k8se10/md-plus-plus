// A bubble of glass that shows where the keyboard goes. Holding Alt lifts it from
// the caret to the command deck; a key snaps it onto that command; letting go
// brings it back. It lies over everything, never takes the focus or a click, and
// runs on a timer, so typing never waits for it.
#pragma once

#include <windows.h>

#include <functional>

namespace mdpp::ui {

class KeyBubble {
public:
    ~KeyBubble();
    // lost: the bubble noticed that Alt no longer belongs to the deck, such as when a menu opened.
    bool Create(HWND owner, HINSTANCE instance, std::function<void()> lost);

    // All boxes are in screen coordinates.
    void Rise(const RECT& from, const RECT& over, COLORREF color); // After a moment, so quick key presses stay calm.
    void Rest(const RECT& over, COLORREF color); // Where it waits for a key; it may move while it is up.
    void Press(const RECT& key, COLORREF color); // Works without Rise too.
    void Fall(const RECT& to);
    void Dismiss(); // Fades where it is.
    bool Up() const { return state_ != State::Hidden; }

private:
    enum class State { Hidden, Waiting, Resting, Pressed, Leaving };
    struct Edge { // Each side of the bubble is on a spring of its own, so it stretches as it flies.
        double at = 0, speed = 0, target = 0, stiffness = 0;
    };
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l);
    void Place(const RECT& box);
    void Head(const RECT& box);
    void Step();
    void Draw();
    void Hide();
    void Run(UINT interval);

    HWND window_ = nullptr, owner_ = nullptr;
    std::function<void()> lost_;
    State state_ = State::Hidden;
    Edge edges_[4]; // Left, top, right, bottom.
    RECT rest_{};
    COLORREF color_ = 0;
    double opacity_ = 0, pulse_ = 0; // 0 to 1.
    bool held_ = false;              // Alt is down, so it goes back to rest after a key.
    ULONGLONG since_ = 0;            // When the state began.
    LONGLONG last_ = 0;              // The last step, in performance counter ticks.
    UINT interval_ = 0;
};

} // namespace mdpp::ui
