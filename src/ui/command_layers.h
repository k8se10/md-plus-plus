// The command layers. A few keys (Alt+letter) reach many commands, because what
// each key does depends on the active layer, and the layers on offer depend on
// what the user is doing. The command deck shows the active one.
#pragma once

#include <span>
#include <string>
#include <optional>
#include <vector>

#include "../editor/markdown_edits.h"
#include "icons.h"
#include "theme.h"

namespace mdpp::ui {

enum class Context { Writing = 1, PlainText = 2, Reading = 4 }; // Editing MDP or Markdown, editing anything else, or View mode.

struct LayerAction {
    enum class Kind { Marks, Lines, Block, Link, Color, Background, Size, Font, Attach, Command };
    char key; // Until the user picks another.
    const wchar_t* name;
    Kind kind;
    Icon icon;
    const wchar_t* words = L"";     // What else someone may call it when searching.
    const char* text = "";          // Marks: before the words. Block: what to insert.
    const char* second = "";        // Marks: after the words. Block: what to select in it.
    editor::LineStyle style = editor::LineStyle::Paragraph;
    int command = 0;
};

struct Layer {
    int number; // Alt+number shows it.
    const wchar_t* name;
    int contexts; // Of Context.
    Icon icon;
    Tint tint;
    std::span<const LayerAction> actions;
    bool OfferedIn(Context context) const { return (contexts & static_cast<int>(context)) != 0; }
};

inline std::size_t ContextIndex(Context context) { return context == Context::Writing ? 0 : context == Context::PlainText ? 1 : 2; }
std::span<const Layer> Layers();
std::optional<std::size_t> LayerNumbered(int number, Context context);

// Which letter runs which command. No letter is used twice in one layer.
class KeyMap {
public:
    KeyMap();
    static bool Usable(char key); // Not a menu's letter.
    char Key(std::size_t layer, std::size_t action) const { return keys_[layer][action]; }
    std::optional<std::size_t> Find(std::size_t layer, char key) const;
    void Assign(std::size_t layer, std::size_t action, char key); // Swaps with whatever had it.
    void Reset();
    // One "Layer.Command=K" for each change from the defaults.
    std::vector<std::wstring> Changes() const;
    void Apply(const std::wstring& change); // Ignores anything it does not know.

private:
    std::vector<std::vector<char>> keys_;
};

} // namespace mdpp::ui
