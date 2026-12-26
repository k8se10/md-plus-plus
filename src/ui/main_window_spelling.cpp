// Spelling: red lines below misspelled words, better ones a right-click or F7 away. The
// checking itself is in src/editor/spell_checker.
#include <windows.h>

#include <shlwapi.h>

#include <algorithm>

#include "command_search.h"
#include "commands.h"
#include "main_window.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr std::size_t kMostChecked = 2 * 1024 * 1024; // It would take minutes at first, and memory twice over.
constexpr std::size_t kMostSuggestions = 5;

std::wstring Shown(const std::wstring& word) { // "&" would underline a letter of the menu.
    std::wstring safe;
    for (const wchar_t c : word) safe += c == L'&' ? L"&&" : std::wstring(1, c);
    return safe;
}

} // namespace

bool MainWindow::Spells(const Tab& tab) const {
    if (tab.viewing || tab.loading || tab.large || LessonHere()) return false;
    const editor::Coloring coloring = ColoringOf(tab);
    const std::wstring& name = tab.path.empty() ? tab.name : tab.path;
    if (coloring.kind == editor::Highlight::None) return !tab.codeChosen && PathMatchSpecW(name.c_str(), L"*.txt"); // A log or data file is no prose.
    if (coloring.kind == editor::Highlight::Html) return FormatOfTab(tab) == convert::Format::Html;
    return editor::HasProse(coloring.kind);
}

void MainWindow::CheckSpelling() {
    ++spellJob_;
    const Tab& tab = Current();
    const std::string_view text = editor_->OpenText();
    if (!settings_.spelling || !Spells(tab) || text.size() > kMostChecked) return editor_->ShowMisspelled({});
    if (!spellsStarted_) {
        speller_.SetLanguage(settings_.spellingLanguage);
        speller_.Start(window_, kSpelledMessage);
        spellsStarted_ = true;
    }
    speller_.Check(spellJob_, std::string(text), ColoringOf(tab).kind, editor_->OnScreen());
}

void MainWindow::Spelled(unsigned job, std::unique_ptr<editor::SpellChecker::Places> places) {
    if (job == spellJob_ && places && !tabs_.empty()) editor_->ShowMisspelled(std::move(*places));
}

UINT MainWindow::AddSuggestions(HMENU menu, std::size_t offset) {
    misspelled_.reset();
    const auto word = editor_->MisspelledAt(offset);
    if (!word || editor_->ReadOnly()) return 0;
    if (!suggester_) suggester_.emplace(settings_.spellingLanguage);
    misspelled_ = {word->first, std::string(editor_->OpenText().substr(word->first, word->second - word->first)), {}};
    misspelled_->better = suggester_->Suggestions(platform::ToWide(misspelled_->word));
    if (misspelled_->better.size() > kMostSuggestions) misspelled_->better.resize(kMostSuggestions);
    UINT added = 0;
    const auto add = [&](int id, const std::wstring& text, UINT flags = 0) { InsertMenuW(menu, added++, MF_BYPOSITION | MF_STRING | flags, static_cast<UINT_PTR>(id), text.c_str()); };
    for (std::size_t i = 0; i < misspelled_->better.size(); ++i) add(kSuggestion + static_cast<int>(i), Shown(misspelled_->better[i]));
    if (added == 0) add(0, L"Nothing better is known", MF_GRAYED);
    InsertMenuW(menu, added++, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);
    add(kSpellAdd, L"&Add \"" + Shown(platform::ToWide(misspelled_->word)) + L"\" to Windows' Dictionary");
    add(kSpellIgnore, L"&Ignore It for Now");
    return added;
}

void MainWindow::NextMisspelled() {
    if (!Spells(Current())) return (void)MessageBeep(MB_OK);
    if (!settings_.spelling) return SpellingCommand(kSpelling); // First they have to be found.
    const auto word = editor_->NextMisspelled();
    if (!word) return (void)Ask(L"No misspelled words here.", MB_OK | MB_ICONINFORMATION);
    editor_->Select(word->first, word->second);
    const HMENU menu = CreatePopupMenu();
    AddSuggestions(menu, word->first);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kNextMisspelled, L"&Next Misspelled Word\tF7");
    const POINT at = editor_->CaretPoint();
    TrackPopupMenu(menu, TPM_LEFTALIGN, at.x, at.y, 0, window_, nullptr);
    DestroyMenu(menu);
}

void MainWindow::ChooseSpelling() {
    const auto choose = [this](const std::wstring& tag) {
        return [this, tag] {
            settings_.spellingLanguage = tag;
            settings_.spelling = true;
            settings_.Save();
            suggester_.reset();
            speller_.SetLanguage(tag);
            if (!tabs_.empty()) CheckSpelling();
        };
    };
    RECT client;
    GetClientRect(window_, &client);
    POINT top{client.right / 2, MulDiv(60, static_cast<int>(dpi_), 96)};
    ClientToScreen(window_, &top);
    const auto languages = platform::SpellingLanguages();
    const auto search = [&](const std::wstring& typed) {
        std::vector<std::pair<int, FinderItem>> fits;
        const auto offer = [&](const std::wstring& name, const std::wstring& about, const std::wstring& tag) {
            if (const int score = MatchScore(typed, name, tag); score >= 0) fits.emplace_back(score + (tag == settings_.spellingLanguage), FinderItem{name, about, L"", Icon::Spelling, CurrentTheme().Of(Tint::Text), choose(tag)});
        };
        offer(L"The usual one", platform::Speller({}).Language(), L"");
        for (const auto& [tag, name] : languages) offer(name, tag, tag);
        std::ranges::stable_sort(fits, std::greater{}, [](const auto& each) { return each.first; });
        std::vector<FinderItem> items;
        for (auto& [score, item] : fits) items.push_back(std::move(item));
        return items;
    };
    const FinderAnswer answer = ShowFinder(window_, instance_, {top, false, L"Which language do you write in?", search, {}});
    FocusActiveView();
    if (answer.run) answer.run();
}

void MainWindow::SpellingCommand(int id) {
    if (id == kSpelling) {
        settings_.spelling = !settings_.spelling;
        settings_.Save();
        return CheckSpelling();
    }
    if (id == kNextMisspelled) return NextMisspelled();
    if (id == kSpellLanguage) return ChooseSpelling();
    // From the menu on a word. An AI may have changed the text meanwhile.
    if (!misspelled_ || editor_->OpenText().substr(std::min(misspelled_->at, editor_->OpenText().size()), misspelled_->word.size()) != misspelled_->word) return;
    const Misspelled word = *std::exchange(misspelled_, std::nullopt);
    if (id == kSpellAdd) {
        if (suggester_) suggester_->Add(platform::ToWide(word.word));
        speller_.Forget();
    } else if (id == kSpellIgnore) {
        speller_.Ignore(platform::ToWide(word.word));
    } else if (const auto chosen = static_cast<std::size_t>(id - kSuggestion); chosen < word.better.size() && MayEdit()) {
        const std::string better = platform::ToUtf8(word.better[chosen]);
        editor_->Replace(word.at, word.at + word.word.size(), better);
        editor_->MoveCaret(word.at + better.size());
    }
    CheckSpelling();
}

} // namespace mdpp::ui
