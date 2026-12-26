// Programming languages, writing settings and the count of what a search finds.
#include <windows.h>

#include <commctrl.h>
#include <shlwapi.h>

#include <algorithm>
#include <filesystem>

#include "command_search.h"
#include "commands.h"
#include "import_export.h"
#include "main_window.h"
#include "settings_window.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr UINT kFoundDelayMs = 200;

std::wstring WithCommas(long long number) {
    std::wstring text = std::to_wstring(number);
    for (std::size_t at = text.size(); at > 3; at -= 3) text.insert(at - 3, 1, L',');
    return text;
}

} // namespace

// Files in the folder "languages" beside the settings describe the user's own.
void MainWindow::LoadLanguages() {
    std::error_code error;
    std::wstring problems;
    for (const auto& each : std::filesystem::directory_iterator(platform::RoamingFolder() + L"\\languages", error)) {
        constexpr std::size_t kLargest = 256 * 1024;
        if (!PathMatchSpecW(each.path().c_str(), L"*.ini")) continue;
        const std::string bytes = editor::ReadWholeFile(each.path().wstring()).bytes;
        const std::string wrong = bytes.size() > kLargest ? "It is too large." : editor::AddLanguage(editor::Decode(bytes).utf8);
        if (!wrong.empty()) problems += L"\n" + each.path().filename().wstring() + L": " + platform::ToWide(wrong);
    }
    if (!problems.empty()) Ask(L"Some of your own languages can't be used:\n" + problems, MB_OK | MB_ICONINFORMATION);
}

editor::Coloring MainWindow::ColoringOf(const Tab& tab) const {
    using editor::Highlight;
    if (tab.large) return Highlight::None;
    if (tab.codeChosen) return tab.chosenCode;
    if (InComments(tab)) {
        if (tab.type.language == "html" || tab.type.language == "xml") return Highlight::Html;
        return editor::LanguageNamed(tab.type.language);
    }
    if (IsMarkdown(tab)) return Highlight::Markdown;
    const std::wstring& name = tab.path.empty() ? tab.name : tab.path;
    if (const auto format = FormatOfTab(tab); format && *format != convert::Format::PlainText) return HighlightOfFormat(*format);
    if (const editor::Language* code = editor::LanguageOfFile(platform::ToUtf8(name))) return code;
    return tab.code; // From its first line.
}

void MainWindow::ApplyColoring() {
    editor_->SetHighlight(ColoringOf(Current()));
    UpdateStatus();
}

std::wstring MainWindow::CodeName(const Tab& tab) const {
    const editor::Coloring coloring = ColoringOf(tab);
    return coloring.language ? platform::ToWide(coloring.language->name) : std::wstring();
}

void MainWindow::ChooseLanguage() {
    if (Current().loading || Current().large) return;
    const unsigned id = Current().id;
    const auto choose = [this, id](bool chosen, const editor::Language* language) {
        return [this, id, chosen, language] {
            if (current_ >= tabs_.size() || Current().id != id) return;
            Current().codeChosen = chosen;
            Current().chosenCode = language;
            if (Current().viewing) ToggleView(); // The colours are in the text.
            ApplyColoring();
        };
    };
    RECT client;
    GetClientRect(window_, &client);
    POINT top{client.right / 2, MulDiv(60, static_cast<int>(dpi_), 96)};
    ClientToScreen(window_, &top);
    const auto search = [&](const std::wstring& typed) {
        std::vector<std::pair<int, FinderItem>> fits;
        const auto offer = [&](const std::wstring& name, const std::wstring& about, const std::wstring& words, bool chosen, const editor::Language* language) {
            if (const int score = MatchScore(typed, name, words); score >= 0) fits.emplace_back(score, FinderItem{name, about, L"", Icon::Code, CurrentTheme().Of(Tint::Text), choose(chosen, language)});
        };
        offer(L"By the file's name", L"The usual way", L"automatic default auto", false, nullptr);
        offer(L"No colours", L"Plain text", L"none off text", true, nullptr);
        for (const editor::Language& each : editor::Languages()) offer(platform::ToWide(each.name), platform::ToWide(each.files), platform::ToWide(each.id), true, &each);
        std::ranges::stable_sort(fits, std::greater{}, [](const auto& each) { return each.first; });
        std::vector<FinderItem> items;
        for (auto& [score, item] : fits) items.push_back(std::move(item));
        return items;
    };
    const FinderAnswer answer = ShowFinder(window_, instance_, {top, false, L"Which language is this?", search, {}});
    FocusActiveView();
    if (answer.run) answer.run();
}

void MainWindow::OpenSettings() {
    const auto show = [this](const editor::WritingOptions& options) {
        const bool look = options.font != shownWriting_.font || options.points != shownWriting_.points;
        shownWriting_ = options;
        EachEditor([&](editor::EditorView& view) { view.SetWriting(options); });
        if (!look) return;
        EachEditor([&](editor::EditorView& view) { view.ApplyTheme(CurrentTheme().editor, dpi_); });
        ShowAiMarks();
    };
    if (ShowSettings(window_, instance_, settings_.writing, show)) settings_.Save();
}

// --- What a search finds --------------------------------------------------

editor::SearchOptions MainWindow::FindOptions() const {
    const auto checked = [&](int id) { return IsDlgButtonChecked(window_, id) == BST_CHECKED; };
    return {checked(kMatchCase), checked(kWholeWord), checked(kRegex)};
}

void MainWindow::ShowFound() {
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(GetDlgItem(window_, kFindText))) + 1, L'\0');
    text.resize(static_cast<std::size_t>(GetWindowTextW(GetDlgItem(window_, kFindText), text.data(), static_cast<int>(text.size()))));
    editor_->ShowFound(findVisible_ && !tabs_.empty() && !Current().viewing ? platform::ToUtf8(text) : std::string(), FindOptions());
    ShowFoundCount();
}

void MainWindow::ShowFoundCount(const wchar_t* note) {
    KillTimer(window_, kFoundTimer);
    if (!findVisible_) return;
    const editor::EditorView::FoundCount found = editor_->CountFound();
    std::wstring text;
    if (found.badPattern) {
        text = L"That regex is not valid.";
    } else if (found.count > 0) {
        const std::wstring all = WithCommas(found.count) + (found.more ? L"+" : L"");
        text = found.current ? WithCommas(found.current) + L" of " + all : all + L" found";
        if (note && *note) text += std::wstring(L". ") + note;
    } else if (GetWindowTextLengthW(GetDlgItem(window_, kFindText)) > 0) {
        text = L"Not found";
    }
    if (text != foundNote_) SetWindowTextW(GetDlgItem(window_, kFindStatus), (foundNote_ = text).c_str());
}

void MainWindow::FoundOutdated() {
    editor_->FoundOutdated();
    if (findVisible_) SetTimer(window_, kFoundTimer, kFoundDelayMs, nullptr);
}

} // namespace mdpp::ui
