// The command deck: a bar like a game's hotbar. The layers are on the left and
// the active layer's commands on the right, each with its key in the corner.
// Everything on it can also be clicked, and a right click changes a key. With
// the keyboard focus, arrows move over it and Enter runs a command.
#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "painter.h"
#include "theme.h"

namespace mdpp::ui {

class CommandDeck {
public:
    struct LayerTab {
        int number;
        const wchar_t* name;
        Icon icon;
        Tint tint;
        bool active;
        bool operator==(const LayerTab&) const = default;
    };
    struct Tile {
        std::size_t action;
        char key;
        const wchar_t* name;
        Icon icon;
        bool lit;     // Already applies to the text at the caret.
        bool enabled;
        bool operator==(const Tile&) const = default;
    };
    struct Events {
        std::function<void(int number)> showLayer;
        std::function<void(std::size_t action)> run;
        std::function<void(std::size_t action, char key)> assignKey;
        std::function<void()> resetKeys;
        std::function<void()> leave; // Give the focus back.
    };

    bool Create(HWND parent, HINSTANCE instance, Events events);
    HWND Window() const { return window_; }
    int Height() const { return Scale(68); }
    void SetFonts(const Fonts* fonts, UINT dpi);
    void Show(std::vector<LayerTab> layers, std::vector<Tile> tiles);
    void SetAltHeld(bool held); // Lights the keys that work right now.
    bool AltHeld() const { return altHeld_; }
    void TakeFocus();

    // Where things are, in screen coordinates; empty if they are not shown.
    RECT TilesBox() const;
    RECT KeyBox(char key) const; // Only of a command that can run.
    RECT LayerBox(int number) const;
    COLORREF Color() const; // Of the active layer.

    // Waiting for a letter to put on a tile. Every key goes to TakeKey meanwhile.
    bool Capturing() const { return capturing_.has_value(); }
    void TakeKey(UINT key);

private:
    struct Place {
        RECT box;
        bool layer;
        std::size_t index;
    };
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT Handle(UINT message, WPARAM w, LPARAM l);
    int Scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
    void Arrange();
    void Paint(HDC dc);
    std::optional<std::size_t> PlaceAt(POINT point) const;
    RECT OnScreen(RECT box) const;
    void SetHot(std::optional<std::size_t> place);
    bool HandleKey(UINT key);
    void MoveCursor(int steps);
    void Announce() const; // Tells screen readers which command the cursor is on.
    bool Focused() const { return GetFocus() == window_; }
    void OpenTileMenu(std::size_t action, POINT screen);

    HWND window_ = nullptr;
    HWND tip_ = nullptr;
    std::wstring tipText_;
    Events events_;
    const Fonts* fonts_ = nullptr;
    UINT dpi_ = 96;
    std::vector<LayerTab> layers_;
    std::vector<Tile> tiles_;
    std::vector<Place> places_;
    bool compact_ = false;    // Too narrow for the names of commands.
    bool layerNames_ = true;  // These go first; the active layer always has its name.
    bool altHeld_ = false;
    std::size_t cursor_ = 0; // The tile that Enter runs.
    std::optional<std::size_t> hot_, pressed_, capturing_;
};

} // namespace mdpp::ui
