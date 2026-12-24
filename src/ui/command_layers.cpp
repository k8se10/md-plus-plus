#include "command_layers.h"

#include <algorithm>
#include <utility>

#include "commands.h"

namespace mdpp::ui {
namespace {

using Kind = LayerAction::Kind;
using editor::LineStyle;

constexpr int kWriting = static_cast<int>(Context::Writing), kPlain = static_cast<int>(Context::PlainText), kReading = static_cast<int>(Context::Reading);

constexpr LayerAction kText[] = {
    {'B', L"Bold", Kind::Marks, Icon::Bold, L"strong heavy thick", "**", "**"},
    {'I', L"Italic", Kind::Marks, Icon::Italic, L"slanted emphasis", "*", "*"},
    {'U', L"Underline", Kind::Marks, Icon::Underline, L"line under", "<ins>", "</ins>"},
    {'S', L"Strike", Kind::Marks, Icon::Strike, L"strikethrough cross out crossed", "~~", "~~"},
    {'C', L"Code", Kind::Marks, Icon::Code, L"monospace inline", "`", "`"},
    {'K', L"Link", Kind::Link, Icon::Link, L"url web address hyperlink"},
    {'T', L"Colour", Kind::Color, Icon::Color, L"color text red blue green"},
    {'M', L"Highlight", Kind::Background, Icon::Highlight, L"marker background colour color yellow"},
    {'X', L"Size", Kind::Size, Icon::Size, L"bigger smaller larger font text"},
    {'N', L"Font", Kind::Font, Icon::Font, L"typeface family letters"},
    {'P', L"Raised", Kind::Marks, Icon::Raised, L"superscript power above", "<sup>", "</sup>"},
    {'D', L"Lowered", Kind::Marks, Icon::Lowered, L"subscript below", "<sub>", "</sub>"},
};

constexpr LayerAction kBlocks[] = {
    {'A', L"Heading 1", Kind::Lines, Icon::Heading1, L"title header h1 big", "", "", LineStyle::Heading1},
    {'S', L"Heading 2", Kind::Lines, Icon::Heading2, L"subtitle header h2 section", "", "", LineStyle::Heading2},
    {'D', L"Heading 3", Kind::Lines, Icon::Heading3, L"header h3 section", "", "", LineStyle::Heading3},
    {'P', L"Paragraph", Kind::Lines, Icon::Paragraph, L"normal plain text remove clear", "", "", LineStyle::Paragraph},
    {'B', L"Bullets", Kind::Lines, Icon::Bullets, L"list unordered points dots", "", "", LineStyle::Bullets},
    {'N', L"Numbers", Kind::Lines, Icon::Numbers, L"list ordered numbered steps", "", "", LineStyle::Numbers},
    {'T', L"Tasks", Kind::Lines, Icon::Tasks, L"todo checkbox checklist tick list", "", "", LineStyle::Tasks},
    {'Q', L"Quote", Kind::Lines, Icon::Quote, L"blockquote citation", "", "", LineStyle::Quote},
};

constexpr LayerAction Does(char key, const wchar_t* name, int command, Icon icon, const wchar_t* words) {
    LayerAction action{key, name, Kind::Command, icon, words};
    action.command = command;
    return action;
}

constexpr LayerAction kInsert[] = {
    {'A', L"Attach file", Kind::Attach, Icon::Attach, L"pack add picture attachment embed"},
    {'T', L"Table", Kind::Block, Icon::Table, L"grid rows columns cells", "| Column 1 | Column 2 |\n| --- | --- |\n|  |  |", "Column 1"},
    {'C', L"Code block", Kind::Block, Icon::CodeBlock, L"fence program source snippet", "```text\n\n```", "text"},
    {'I', L"Image", Kind::Block, Icon::Image, L"picture photo", "![description](address)", "address"},
    {'N', L"Note", Kind::Block, Icon::Note, L"alert callout tip warning box info", "> [!NOTE]\n> Text", "Text"},
    {'D', L"Spoiler", Kind::Block, Icon::Spoiler, L"hide hidden fold collapse details", "<details>\n<summary>Title</summary>\n\nHidden text\n\n</details>", "Title"},
    {'R', L"Line", Kind::Block, Icon::Rule, L"divider separator horizontal rule", "---", ""},
    {'G', L"Drawing", Kind::Block, Icon::Drawing, L"svg animation shape diagram",
     "```mdp-svg\n<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 200 60\" width=\"200\">\n"
     "  <circle cx=\"30\" cy=\"30\" r=\"20\" fill=\"#0969da\">\n"
     "    <animate attributeName=\"cx\" values=\"30;170;30\" dur=\"3s\" repeatCount=\"indefinite\"/>\n  </circle>\n</svg>\n```",
     "#0969da"},
    Does('Q', L"Quick", kQuick, Icon::Insert, L"commands slash ask say type words element anything add make create put in"),
};

constexpr LayerAction kLines[] = {
    Does('U', L"Move up", kLineMoveUp, Icon::MoveUp, L"line swap above"),
    Does('N', L"Move down", kLineMoveDown, Icon::MoveDown, L"line swap below"),
    Does('D', L"Duplicate", kLineDuplicate, Icon::Duplicate, L"line copy repeat"),
    Does('X', L"Delete", kLineDelete, Icon::Delete, L"line remove erase"),
    Does('J', L"Join", kLineJoin, Icon::Join, L"lines merge combine"),
    Does('S', L"Sort", kLineSort, Icon::Sort, L"lines order alphabetical"),
    Does('I', L"Indent", kLineIndent, Icon::Indent, L"right tab nest"),
    Does('W', L"Unindent", kLineOutdent, Icon::Outdent, L"left outdent"),
    Does('K', L"Upper case", kLineUpper, Icon::Upper, L"capitals caps uppercase"),
    Does('L', L"Lower case", kLineLower, Icon::Lower, L"small lowercase"),
    Does('T', L"Trim ends", kLineTrim, Icon::Trim, L"spaces trailing whitespace clean"),
};

constexpr LayerAction kFile[] = {
    Does('N', L"New", kNew, Icon::New, L"document tab create blank"),
    Does('D', L"Open", kOpen, Icon::Open, L"file document browse"),
    Does('S', L"Save", kSave, Icon::Save, L"keep store"),
    Does('A', L"Save as", kSaveAs, Icon::SaveAs, L"rename copy"),
    Does('R', L"History", kHistory, Icon::History, L"versions undo restore recover old"),
    Does('P', L"Packed files", kAttachments, Icon::Packed, L"attachments embedded inside"),
    Does('I', L"Import", kImport, Icon::Import, L"word docx openoffice libreoffice odt bbcode html textile wiki rst rtf xml convert"),
    Does('X', L"Export", kExport, Icon::Export, L"word docx openoffice libreoffice odt bbcode html textile wiki rst rtf xml convert"),
    Does('C', L"To MDP", kConvert, Icon::Convert, L"convert format change"),
};

constexpr LayerAction kRead[] = {
    Does('D', L"Edit", kToggleView, Icon::Edit, L"write change type"),
    Does('S', L"Find", kFind, Icon::Find, L"search text"),
    Does('C', L"Copy", kCopy, Icon::Copy, L"clipboard"),
    Does('A', L"Select all", kSelectAll, Icon::SelectAll, L"everything"),
    Does('I', L"Zoom in", kZoomIn, Icon::ZoomIn, L"bigger larger"),
    Does('U', L"Zoom out", kZoomOut, Icon::ZoomOut, L"smaller"),
    Does('R', L"Actual size", kZoomReset, Icon::ActualSize, L"zoom reset normal 100"),
};

constexpr Layer kLayers[] = {
    {1, L"Text", kWriting, Icon::Text, Tint::Text, kText},
    {2, L"Blocks", kWriting, Icon::Blocks, Tint::Blocks, kBlocks},
    {3, L"Insert", kWriting, Icon::Insert, Tint::Insert, kInsert},
    {4, L"Lines", kWriting | kPlain, Icon::Lines, Tint::Lines, kLines},
    {5, L"File", kWriting | kPlain | kReading, Icon::File, Tint::File, kFile},
    {1, L"Reading", kReading, Icon::View, Tint::Reading, kRead},
};

// Alt with these belongs to the menus (File, Edit, Format, Help, View) and to word wrap (Z).
constexpr std::string_view kTaken = "EFHOVZ";

constexpr bool KeysAreFree() {
    for (const Layer& layer : kLayers) {
        for (const LayerAction& action : layer.actions) {
            if (kTaken.find(action.key) != std::string_view::npos) return false;
        }
    }
    return true;
}
static_assert(KeysAreFree(), "a command would block a menu");

} // namespace

std::span<const Layer> Layers() { return kLayers; }

std::optional<std::size_t> LayerNumbered(int number, Context context) {
    for (std::size_t i = 0; i < std::size(kLayers); ++i) {
        if (kLayers[i].number == number && kLayers[i].OfferedIn(context)) return i;
    }
    return {};
}

KeyMap::KeyMap() { Reset(); }

bool KeyMap::Usable(char key) { return key >= 'A' && key <= 'Z' && kTaken.find(key) == std::string_view::npos; }

void KeyMap::Reset() {
    keys_.clear();
    for (const Layer& layer : kLayers) {
        auto& keys = keys_.emplace_back();
        for (const LayerAction& action : layer.actions) keys.push_back(action.key);
    }
}

std::optional<std::size_t> KeyMap::Find(std::size_t layer, char key) const {
    const auto found = std::ranges::find(keys_[layer], key);
    return found == keys_[layer].end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - keys_[layer].begin()));
}

void KeyMap::Assign(std::size_t layer, std::size_t action, char key) {
    if (!Usable(key)) return;
    if (const auto other = Find(layer, key)) keys_[layer][*other] = keys_[layer][action];
    keys_[layer][action] = key;
}

std::vector<std::wstring> KeyMap::Changes() const {
    std::vector<std::wstring> changes;
    for (std::size_t i = 0; i < std::size(kLayers); ++i) {
        for (std::size_t j = 0; j < keys_[i].size(); ++j) {
            const LayerAction& action = kLayers[i].actions[j];
            if (keys_[i][j] != action.key) changes.push_back(std::wstring(kLayers[i].name) + L"." + action.name + L"=" + static_cast<wchar_t>(keys_[i][j]));
        }
    }
    return changes;
}

void KeyMap::Apply(const std::wstring& change) {
    if (change.size() < 3 || change[change.size() - 2] != L'=' || change.back() > L'Z') return;
    const std::wstring name = change.substr(0, change.size() - 2);
    for (std::size_t i = 0; i < std::size(kLayers); ++i) {
        for (std::size_t j = 0; j < keys_[i].size(); ++j) {
            if (name == std::wstring(kLayers[i].name) + L"." + kLayers[i].actions[j].name) Assign(i, j, static_cast<char>(change.back()));
        }
    }
}

} // namespace mdpp::ui
