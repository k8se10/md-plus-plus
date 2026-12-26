// The outline of the document, and how long it is.
#include <windows.h>

#include <algorithm>
#include <map>

#include "commands.h"
#include "main_window.h"

namespace mdpp::ui {
namespace {

constexpr std::size_t kMostRead = 2 * 1024 * 1024;       // A longer text is only counted when asked.
constexpr std::size_t kMostSelected = 200 * 1024;        // Counted on every move of the caret.
constexpr std::size_t kWordsAMinute = 230;

std::wstring Number(std::size_t number) {
    std::wstring text = std::to_wstring(number);
    for (std::size_t at = text.size(); at > 3; at -= 3) text.insert(at - 3, 1, L',');
    return text;
}

} // namespace

void MainWindow::UpdateOutline() {
    if (!settings_.side || side_.Shown() != SideBar::Page::Outline || tabs_.empty()) return;
    const std::string_view text = editor_->OpenText();
    std::vector<editor::Heading> headings;
    if (!Current().loading && text.size() <= kMostRead) headings = editor::FindHeadings(text, ColoringOf(Current()).kind);
    headingLines_.clear();
    for (const editor::Heading& each : headings) headingLines_.push_back(each.line);
    side_.SetOutline(std::move(headings));
    MarkHeading();
}

void MainWindow::MarkHeading() {
    if (!settings_.side || side_.Shown() != SideBar::Page::Outline) return;
    if (Current().viewing) return side_.MarkHeading(-1);
    const auto below = std::ranges::upper_bound(headingLines_, static_cast<std::size_t>(editor_->Caret().line - 1));
    side_.MarkHeading(static_cast<int>(below - headingLines_.begin()) - 1);
}

void MainWindow::GoToHeading(std::size_t index) {
    const std::vector<editor::Heading> headings = editor::FindHeadings(editor_->OpenText(), ColoringOf(Current()).kind);
    if (index >= headings.size()) return;
    const std::string& title = headings[index].title;
    const auto before = std::ranges::count(headings.begin(), headings.begin() + static_cast<std::ptrdiff_t>(index), title, &editor::Heading::title);
    if (Current().viewing) web_->ShowHeading(platform::ToWide(title), static_cast<int>(before));
    else editor_->GoToLine(static_cast<long long>(headings[index].line) + 1);
    FocusActiveView();
}

bool MainWindow::Counts(const Tab& tab) const {
    const editor::Coloring coloring = ColoringOf(tab);
    return !tab.loading && !tab.large && coloring.kind != editor::Highlight::Code && coloring.kind != editor::Highlight::Rtf;
}

void MainWindow::UpdateWords() {
    counted_.reset();
    if (!tabs_.empty() && Counts(Current()) && editor_->OpenText().size() <= kMostRead) counted_ = editor::CountWords(editor_->OpenText(), ColoringOf(Current()).kind).words;
    UpdateStatus();
}

std::wstring MainWindow::WordStatus() {
    if (!counted_ || *counted_ == 0) return {};
    const std::wstring all = Number(*counted_) + (*counted_ == 1 ? L" word" : L" words");
    const auto [from, to] = editor_->Selection();
    if (Current().viewing || from == to || to - from > kMostSelected) return all;
    return Number(editor::CountWords(editor_->OpenText().substr(from, to - from), ColoringOf(Current()).kind).words) + L" of " + all;
}

void MainWindow::ShowCounts() {
    const Tab& tab = Current();
    if (tab.loading) return;
    const std::string_view text = editor_->OpenText();
    const editor::Highlight kind = Counts(tab) ? ColoringOf(tab).kind : editor::Highlight::None;
    const auto say = [](const editor::Counted& counted) {
        return Number(counted.words) + (counted.words == 1 ? L" word\n" : L" words\n") + Number(counted.letters) + L" letters, " + Number(counted.withSpaces) + L" with spaces\n" +
               Number(counted.paragraphs) + (counted.paragraphs == 1 ? L" paragraph" : L" paragraphs");
    };
    const editor::Counted all = editor::CountWords(text, kind);
    std::wstring said = say(all) + L"\n" + Number(static_cast<std::size_t>(editor_->LineCount())) + L" lines";
    if (const std::size_t minutes = (all.words + kWordsAMinute / 2) / kWordsAMinute; all.words > 0) said += L"\n\n" + (minutes < 1 ? std::wstring(L"Read in less than a minute.") : L"About " + Number(minutes) + (minutes == 1 ? L" minute to read." : L" minutes to read."));
    if (const auto [from, to] = editor_->Selection(); from < to && !tab.viewing) said = L"Selected:\n" + say(editor::CountWords(text.substr(from, to - from), kind)) + L"\n\nAll of it:\n" + said;
    if (kind != editor::Highlight::None) said += L"\n\nCode, addresses and marks do not count.";
    Ask(said, MB_OK | MB_ICONINFORMATION);
}

} // namespace mdpp::ui
