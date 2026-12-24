// A walkthrough of the real app: the window darkens around one thing at a time, a
// card says what it is, and small scripts show it working, live. Nothing here knows
// what is shown; main_window_tour.cpp does.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../platform/win32.h"

namespace mdpp::ui {

class Tour {
public:
    struct Beat {
        int wait; // Milliseconds after the one before.
        std::function<void()> act;
        bool scenery = false; // Nothing later needs it, so it is left out when someone goes on early.
    };
    struct Step;
    struct Choice { // Instead of going on: other steps, or an end with something after it.
        std::wstring text;
        std::function<std::vector<Step>()> steps;
        std::function<void()> after;
    };
    struct Step {
        std::wstring title, text;
        std::vector<std::wstring> keys;  // Drawn as key caps.
        std::function<RECT()> target;    // On screen; asked again as things move. Empty: the card stands alone in the middle.
        std::vector<Beat> beats;
        std::function<bool()> done;      // The user's turn: Alt keys and the mouse reach the app until this says yes.
        std::wstring next = L"Next";
        std::vector<Choice> choices;     // One below the other. The keys 1 to 9 choose too.
    };

    Tour();
    ~Tour();
    bool Create(HWND owner, HINSTANCE instance);
    // finished: after the last step, and when it is skipped.
    void Start(std::vector<Step> steps, std::function<void()> finished);
    void Stop();
    bool Ready() const { return card_ != nullptr; }
    bool Running() const { return running_; }
    bool Handle(const MSG& message); // Every message of the main loop first. True: the tour used it up.

private:
    struct Drawing; // GDI+ needs its own copy of the app's fonts.
    struct Spring {
        double at = 0, speed = 0;
        bool Move(double target, double seconds); // False once it has arrived.
    };
    enum class Hit { None, Next, Skip, First }; // First and up: the choices.
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT Handle(UINT message, WPARAM w, LPARAM l);
    void Go(std::size_t step);
    void Next();
    void Choose(std::size_t choice);
    void Tick();
    RECT Around() const; // The app's window, on screen.
    RECT Target() const;
    SIZE Measure();
    POINT Place(const RECT& target, SIZE card) const;
    void DrawVeil(const RECT& area);
    void DrawCard();
    float Scale() const;
    Hit HitAt(POINT point) const;

    HWND owner_ = nullptr, veil_ = nullptr, card_ = nullptr;
    std::unique_ptr<Drawing> drawing_;
    std::vector<Step> steps_;
    std::function<void()> finished_;
    bool running_ = false, leaving_ = false, praised_ = false;
    std::size_t step_ = 0, beat_ = 0;
    ULONGLONG stepAt_ = 0, beatAt_ = 0, praiseAt_ = 0;
    LONGLONG last_ = 0;
    Spring hole_[4], place_[2], opacity_, words_;
    SIZE size_{};
    RECT next_{}, skip_{}; // In the card.
    std::vector<RECT> choices_;
    Hit hot_ = Hit::None;
    RECT veiled_{};
};

} // namespace mdpp::ui
