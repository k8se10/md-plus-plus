// Languages mixed into MDP: a jagged yellow line where the language is a guess, and the
// menu that settles it. The guessing itself is in src/markup/mixed.
#include <algorithm>

#include "background.h"
#include "commands.h"
#include "main_window.h"

namespace mdpp::ui {
namespace {

constexpr const wchar_t* kNames[convert::kMarkups] = {L"Markdown", L"BBCode", L"Textile", L"MediaWiki", L"reStructuredText"};
constexpr std::size_t kQuickText = 128 * 1024; // Beyond this, looking would hold up typing, so it happens in the background.
constexpr std::string_view kCloses = "<!--/mdp-->";

bool IsEol(char c) { return c == '\n' || c == '\r'; }

std::wstring Quoted(std::string_view text) { // The first words, for a menu.
    constexpr std::size_t kMost = 32;
    std::wstring words = platform::ToWide(text.substr(0, text.find_first_of("\r\n")));
    if (words.size() > kMost || words.size() < platform::ToWide(text).size()) words = words.substr(0, kMost) + L"...";
    std::wstring safe; // "&" would underline a letter.
    for (const wchar_t c : words) safe += c == L'&' ? L"&&" : std::wstring(1, c == L'\t' ? L' ' : c);
    return safe;
}

} // namespace

std::optional<std::string> MainWindow::WithVersion(const Tab& tab) const {
    if (!Mixes(tab) || tab.type.version) return std::nullopt;
    std::string text(editor_->Text());
    if (const auto edit = mdp::StateVersion(text, "\n")) text.replace(edit->begin, edit->end - edit->begin, edit->text);
    return text;
}

void MainWindow::ShowMixed() {
    MixedOutdated();
    const Tab& tab = Current();
    if (tab.viewing || tab.loading || tab.large || !Mixes(tab)) {
        PutQuestions({});
    } else if (const std::string_view text = editor_->OpenText(); text.size() <= kQuickText) {
        mixedParts_ = convert::FindMixed(text);
        PutQuestions(*mixedParts_);
    } else if (mixedBusy_) {
        mixedAgain_ = true;
    } else {
        mixedBusy_ = true;
        InBackground([text = std::string(text), window = window_, job = mixedJob_] {
            std::unique_ptr<std::vector<convert::MixedPart>> parts;
            try {
                parts = std::make_unique<std::vector<convert::MixedPart>>(convert::FindMixed(text));
            } catch (const std::bad_alloc&) { // Then nothing is marked.
            }
            if (PostMessageW(window, kMixedMessage, job, reinterpret_cast<LPARAM>(parts.get()))) (void)parts.release();
        });
    }
}

void MainWindow::MixedFound(unsigned job, std::unique_ptr<std::vector<convert::MixedPart>> parts) {
    mixedBusy_ = false;
    if (job == mixedJob_ && parts) {
        mixedParts_ = std::move(*parts);
        PutQuestions(*mixedParts_);
    } else if (std::exchange(mixedAgain_, false) && !tabs_.empty()) {
        ShowMixed();
    }
}

void MainWindow::PutQuestions(const std::vector<convert::MixedPart>& parts) {
    std::vector<editor::EditorView::Question> questions;
    for (const auto& part : parts) {
        if (part.guessed) questions.push_back({part.begin, part.end, 1 + static_cast<int>(part.language)});
    }
    if (questions == questions_ && questionsIn_ == Current().id) return;
    editor_->ShowQuestions(questions);
    questions_ = std::move(questions);
    questionsIn_ = Current().id;
    UpdateStatus();
}

std::wstring MainWindow::MixedStatus() const {
    const int value = editor_->QuestionAt(editor_->CaretOffset());
    return value < 1 || value > static_cast<int>(convert::kMarkups) ? L"" : L"Read as " + std::wstring(kNames[value - 1]) + L" here. Not right? Right-click it.";
}

void MainWindow::OpenEditorMenu(POINT at, bool fromKeyboard) {
    constexpr int kEditMenu = 1;
    const HMENU menu = GetSubMenu(menu_, kEditMenu);
    UINT added = 0;
    if (const auto place = fromKeyboard ? std::optional(editor_->CaretOffset()) : editor_->OffsetAt(at); place && (added = AddSuggestions(menu, *place)) > 0) InsertMenuW(menu, added++, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);
    if (editor_->InTable()) {
        const HMENU table = CreatePopupMenu();
        for (const auto& [id, name] : {std::pair(kTableRow, L"Add a &Row Below"), {kTableColumn, L"Add a &Column to the Right"}, {kTableRowDelete, L"&Delete This Row"}, {kTableColumnDelete, L"Delete &This Column"},
                                       {kTableLeft, L"Column to the &Left"}, {kTableCenter, L"Column in the &Middle"}, {kTableRight, L"Column to the Ri&ght"}, {kTableTidy, L"Line Up the Colu&mns"}}) AppendMenuW(table, MF_STRING, static_cast<UINT_PTR>(id), name);
        InsertMenuW(menu, added++, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(table), L"Ta&ble");
        InsertMenuW(menu, added++, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);
    }
    asked_.reset();
    if (const Tab& tab = Current(); Mixes(tab) && !tab.large && !editor_->ReadOnly()) {
        const std::string_view text = editor_->OpenText();
        const auto [from, to] = editor_->Selection();
        const std::optional<std::size_t> place = fromKeyboard ? std::optional(editor_->CaretOffset()) : editor_->OffsetAt(at);
        if (!mixedParts_ && text.size() <= kQuickText) mixedParts_ = convert::FindMixed(text);
        for (const auto& part : mixedParts_.value_or(std::vector<convert::MixedPart>())) { // The innermost one there.
            if (place && part.begin <= *place && *place < part.end) asked_ = part;
        }
        // What the user selected goes before what was found.
        if (from < to && (!place || (from <= *place && *place <= to)) && !(asked_ && asked_->begin == from && asked_->end == to)) {
            asked_ = convert::MixedPart{from, to};
            const std::string_view chosen = text.substr(from, to - from);
            asked_->lines = chosen.find_first_of("\r\n") != std::string_view::npos;
            if (asked_->lines) { // Whole ones.
                while (asked_->end > from && IsEol(text[asked_->end - 1])) --asked_->end;
                while (asked_->begin > 0 && !IsEol(text[asked_->begin - 1])) --asked_->begin;
                while (asked_->end < text.size() && !IsEol(text[asked_->end])) ++asked_->end;
                asked_->begin = std::min(text.find_first_not_of(" \t>\r\n", asked_->begin), asked_->end);
            }
        }
        if (asked_ && asked_->begin < asked_->end) {
            askedText_ = text.substr(asked_->begin, asked_->end - asked_->begin);
            std::string_view words = askedText_;
            if (asked_->chosen) words.remove_prefix(std::min(words.find("-->") + 3, words.size()));
            words.remove_prefix(std::min(words.find_first_not_of("\r\n"), words.size()));
            InsertMenuW(menu, added++, MF_BYPOSITION | MF_STRING | MF_GRAYED, 0, ((asked_->guessed ? L"Is this right?  " : L"Read as:  ") + Quoted(words)).c_str());
            const bool known = asked_->guessed || asked_->chosen || asked_->language != convert::Markup::Markdown;
            for (std::size_t i = 0; i < convert::kMarkups; ++i) {
                const bool now = known && static_cast<std::size_t>(asked_->language) == i;
                InsertMenuW(menu, added++, MF_BYPOSITION | MF_STRING | (now ? MF_CHECKED : 0), kReadAs + i, kNames[i]);
            }
            InsertMenuW(menu, added++, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);
        }
    }
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, at.x, at.y, 0, window_, nullptr);
    while (added > 0) DeleteMenu(menu, --added, MF_BYPOSITION); // The command itself is on its way already.
}

void MainWindow::ReadAs(convert::Markup language) {
    if (!asked_ || editor_->ReadOnly()) return;
    const convert::MixedPart part = *std::exchange(asked_, std::nullopt);
    const std::string_view text = editor_->OpenText();
    if (part.end > text.size() || text.substr(part.begin, part.end - part.begin) != askedText_) return; // An AI may have changed it meanwhile.
    const std::string opens = "<!--mdp markup=" + std::string(convert::MarkupName(language)) + "-->";
    if (part.chosen) {
        editor_->Replace(part.begin, part.begin + askedText_.find("-->") + 3, opens);
    } else if (part.lines) {
        std::size_t line = part.begin;
        while (line > 0 && !IsEol(text[line - 1])) --line;
        const std::string head = "\n" + std::string(text.substr(line, part.begin - line));
        convert::ReplaceAll(askedText_, "\r\n", "\n"); // Replace writes the document's own line endings.
        editor_->Replace(part.begin, part.end, opens + head + askedText_ + head + std::string(kCloses));
    } else {
        editor_->Replace(part.begin, part.end, opens + askedText_ + std::string(kCloses));
    }
    ShowMixed();
}

} // namespace mdpp::ui
