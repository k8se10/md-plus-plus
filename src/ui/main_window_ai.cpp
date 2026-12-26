// Live editing with an AI: what mdpp-mcp.exe asks for, and the bar with which the
// user allows, pauses, keeps and undoes it.
#include <windows.h>

#include <Scintilla.h>
#include <shlwapi.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>

#include "commands.h"
#include "import_export.h"
#include "main_window.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

using mcp::Json;
using mcp::Reply;

// Kept low: the AI pays for every character of an answer.
constexpr std::size_t kWholeText = 12'000, kMostText = 40'000, kMostChange = 4'000, kMostSelected = 500, kMostOutline = 300;
constexpr ULONGLONG kUserPauseMs = 1000; // The user has finished a change.

std::string WithoutReturns(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\r') out += text[i];
        else if (i + 1 == text.size() || text[i + 1] != '\n') out += '\n';
    }
    return out;
}

// Where an offset in WithoutReturns(raw) is in raw.
std::size_t RawOffset(std::string_view raw, std::size_t offset) {
    std::size_t at = 0;
    for (; offset > 0 && at < raw.size(); --offset) at += raw.substr(at, 2) == "\r\n" ? 2 : 1;
    return at;
}

std::vector<std::string_view> Lines(std::string_view text) {
    std::vector<std::string_view> lines;
    for (std::size_t begin = 0; begin <= text.size();) {
        const std::size_t end = std::min(text.find('\n', begin), text.size());
        lines.push_back(text.substr(begin, end - begin));
        begin = end + 1;
    }
    return lines;
}

// A document without its packed files. Something may have added words below them.
struct VisibleWords {
    std::string text;
    std::size_t seam = 0; // Where the packed files were taken out,
    std::size_t gap = 0;  // and how long they are.
};

VisibleWords Words(std::string_view source) {
    const mdp::SplitDocument split = mdp::SplitDataBlock(source);
    VisibleWords words{std::string(split.body), split.body.size(), 0};
    // Not in one piece after a merge: then only what is above can be worked on.
    if (split.after.empty() || !source.ends_with(split.after)) return words;
    words.gap = source.size() - split.body.size() - split.after.size();
    words.text += split.after;
    return words;
}

bool Continues(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

std::string Cut(std::string text, std::size_t limit) {
    if (text.size() <= limit) return text;
    while (limit > 0 && Continues(text[limit])) --limit;
    text.resize(limit);
    return text + "...";
}

// Headings with their line numbers; code blocks are skipped.
std::string Outline(const std::vector<std::string_view>& lines) {
    std::string out;
    std::size_t count = 0;
    char fence = 0;
    for (std::size_t i = 0; i < lines.size() && count < kMostOutline; ++i) {
        const std::string_view line = lines[i];
        if (line.starts_with("```") || line.starts_with("~~~")) {
            if (!fence) fence = line[0];
            else if (fence == line[0]) fence = 0;
            continue;
        }
        const std::size_t level = line.find_first_not_of('#');
        if (fence || level == 0 || level > 6 || level == std::string_view::npos || line[level] != ' ') continue;
        out += std::to_string(i + 1) + " " + Cut(std::string(line), 120) + "\n";
        ++count;
    }
    return out;
}

Reply Wrong(std::string text) { return {std::move(text), true}; }

struct RunCommand {
    const char* name;
    int id;
    bool document; // Acts on the document on screen, so needs its user's yes.
};
constexpr RunCommand kRunCommands[] = {
    {"save", kSave, true}, {"save_as", kSaveAs, true}, {"export", kExport, true}, {"import", kImport, false}, {"expand_into_mdp", kConvert, true},
    {"history", kHistory, true}, {"packed_files", kAttachments, true}, {"next_tab", kNextTab, false}, {"previous_tab", kPreviousTab, false},
    {"word_wrap", kWrap, false}, {"show_spaces", kWhitespace, false}, {"command_deck", kGuide, false}, {"zoom_in", kZoomIn, false},
    {"zoom_out", kZoomOut, false}, {"zoom_reset", kZoomReset, false}, {"theme_light", kThemeLight, false}, {"theme_dark", kThemeDark, false},
    {"theme_system", kThemeSystem, false},
};

std::wstring ProgramBeside() {
    wchar_t path[MAX_PATH * 4] = {};
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path) - 1);
    return (std::filesystem::path(path).parent_path() / L"mdpp-mcp.exe").wstring();
}

} // namespace

// --- What the AI asks for -------------------------------------------------

void MainWindow::ServeAi() {
    while (const auto request = pipe_.Next()) {
        Reply reply = Wrong("Unreadable request.");
        if (const auto message = Json::Parse(request->line)) {
            // It chose this name, so it is shown short and on one line.
            std::wstring name = platform::ToWide((*message)["client"].AsText());
            std::erase_if(name, [](wchar_t c) { return !std::iswprint(c); });
            aiClient_ = name.empty() ? L"An AI" : name.substr(0, 40);
            reply = AnswerAi((*message)["tool"].AsText(), (*message)["arguments"]);
        }
        request->answer.set_value(Json::Object({{"text", Json::Text(reply.text)}, {"error", Json::Bool(reply.error)}, {"retry", Json::Bool(reply.retry)}}).Write());
    }
}

std::string MainWindow::AiName(const Tab& tab) const {
    return "doc " + std::to_string(tab.id) + " " + platform::ToUtf8(tab.name);
}

mcp::Reply MainWindow::AnswerAi(const std::string& tool, const mcp::Json& arguments) {
    if (tool == "docs") {
        std::string list;
        for (std::size_t i = 0; i < tabs_.size(); ++i) {
            const Tab& tab = *tabs_[i];
            const wchar_t* access = tab.aiAccess == AiAccess::Allowed ? L"allowed" : tab.aiAccess == AiAccess::Refused ? L"refused" : L"not asked";
            list += (i == current_ ? "*" : "") + std::to_string(tab.id) + " " + platform::ToUtf8(tab.name + (tab.Dirty() ? L", unsaved, " : L", ") + (tab.viewing ? L"view, " : L"edit, ") + access) + "\n";
        }
        return {list};
    }
    if (tool == "open") return AiOpen(arguments);
    if (tool == "run") return AiRun(arguments["command"].AsText());

    std::size_t index = current_;
    if (arguments.Has("doc")) {
        const auto id = arguments["doc"].AsInteger();
        index = id && *id > 0 ? IndexOf(static_cast<unsigned>(*id)) : tabs_.size();
        if (index == tabs_.size()) return Wrong("No such document. Use docs.");
    }
    Tab& tab = *tabs_[index];
    if (const auto refusal = AiRefusal(tab)) return *refusal;
    if (tool == "read") return AiRead(tab, arguments["lines"].AsText());
    if (tool == "edit") return AiEdit(tab, arguments);
    if (tool == "show") return AiShow(tab, arguments);
    if (tool == "wait") {
        if (!tab.aiKnows) Within(tab, [&] { tab.aiSeen = WithoutReturns(Words(editor_->Text()).text); }), tab.aiKnows = true;
        if (!tab.aiMissed || GetTickCount64() - tab.aiMissedAt < kUserPauseMs) return {"No changes.", false, true};
        const std::string changes = TakeUserChanges(tab);
        return {changes.empty() ? "No changes." : changes, false, changes.empty()};
    }
    return Wrong("Unknown tool.");
}

std::optional<mcp::Reply> MainWindow::AiRefusal(Tab& tab) {
    if (tab.aiMovedTo && IndexOf(tab.aiMovedTo) < tabs_.size()) return Wrong("The user continued this in MDP. Use doc " + std::to_string(tab.aiMovedTo) + " instead.");
    if (tab.loading) return Reply{"Still opening.", true, true};
    if (tab.large || tab.inexact) return Wrong("This file is too large or not valid text, so AI cannot use it.");
    if (tab.aiAccess == AiAccess::Allowed) {
        if (tab.aiPaused) return Reply{"The user paused you here. Nothing was read or changed.", true, true};
        return {};
    }
    if (tab.aiAccess == AiAccess::Refused) return Wrong("The user refused or stopped AI here. Ask them in chat; they can use AI > Allow AI in This Document.");
    if (tab.aiAccess == AiAccess::None) {
        tab.aiAccess = AiAccess::Asked;
        UpdateAiBar();
        FLASHWINFO flash{sizeof flash, window_, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0};
        FlashWindowEx(&flash);
    }
    return Reply{"Waiting for the user to allow this in MD++. Ask them to press Allow, then try again.", true, true};
}

void MainWindow::Within(Tab& tab, const std::function<void()>& work) {
    RecordChanges();
    const std::size_t before = current_, index = IndexOf(tab.id);
    if (index == before) {
        work();
        RecordChanges();
        return;
    }
    if (split_ && Other().tab == tab.id) { // It is on screen as well.
        SwitchPane();
        work();
        SwitchPane();
        UpdateTitle();
        return;
    }
    SendMessageW(editor_->Window(), WM_SETREDRAW, FALSE, 0);
    current_ = index;
    editor_->Show(tab.buffer);
    work();
    RecordChanges();
    current_ = before;
    editor_->Show(Current().buffer);
    SendMessageW(editor_->Window(), WM_SETREDRAW, TRUE, 0);
    InvalidateRect(editor_->Window(), nullptr, FALSE);
    UpdateTitle(); // Its first change put the other name there.
}

std::string MainWindow::TakeUserChanges(Tab& tab) {
    if (!std::exchange(tab.aiMissed, false)) return {};
    std::string now;
    Within(tab, [&] { now = WithoutReturns(Words(editor_->Text()).text); });
    const std::string before = std::exchange(tab.aiSeen, std::move(now));
    if (before == tab.aiSeen) return {};
    const auto old = Lines(before), lines = Lines(tab.aiSeen);
    std::size_t head = 0, tail = 0;
    while (head < std::min(old.size(), lines.size()) && old[head] == lines[head]) ++head;
    while (tail < std::min(old.size(), lines.size()) - head && old[old.size() - 1 - tail] == lines[lines.size() - 1 - tail]) ++tail;
    const std::size_t end = lines.size() - tail, removed = old.size() - tail - head;
    if (end == head) return "The user removed " + std::to_string(removed) + " line(s) at line " + std::to_string(head + 1) + ".";
    std::string text = "The user changed " + std::to_string(removed) + " line(s) at " + std::to_string(head + 1) + ", now lines " + std::to_string(head + 1) + "-" + std::to_string(end) + ":\n";
    std::string changed;
    for (std::size_t i = head; i < end && changed.size() <= kMostChange; ++i) changed.append(lines[i]) += '\n';
    return text + Cut(std::move(changed), kMostChange);
}

mcp::Reply MainWindow::AiRead(Tab& tab, const std::string& range) {
    std::size_t first = 0, last = 0;
    if (!range.empty() && sscanf_s(range.c_str(), "%zu-%zu", &first, &last) == 1) last = first;
    if (!range.empty() && (first == 0 || last < first)) return Wrong("lines must look like 10-40.");
    std::string selected;
    long long caretLine = 0;
    Within(tab, [&] {
        tab.aiSeen = WithoutReturns(Words(editor_->Text()).text);
        selected = editor_->SelectedText();
        caretLine = editor_->Caret().line;
    });
    tab.aiKnows = true;
    tab.aiMissed = false;
    const auto lines = Lines(tab.aiSeen);
    const auto language = LanguageOf(tab);
    std::string head = AiName(tab) + ", " + (language ? platform::ToUtf8(FormatName(*language)) + " markup" : InComments(tab) ? tab.type.type + " in " + tab.type.language + ", with MDP in its comments (mark, space, text)" : IsMarkdown(tab) ? tab.type.type.empty() ? "MDP" : "MDP " + tab.type.type : "plain text") + ", " + std::to_string(lines.size()) + " lines";
    if (!tab.viewing) head += ", cursor at line " + std::to_string(caretLine);
    if (!selected.empty()) head += ", selected: " + Cut(WithoutReturns(selected), kMostSelected);
    head += '\n';
    if (first == 0) {
        if (tab.aiSeen.size() <= kWholeText) return {head + tab.aiSeen};
        const std::string outline = IsMarkdown(tab) ? Outline(lines) : std::string();
        if (!outline.empty()) return {head + "Outline (line, heading); read with lines for text:\n" + outline};
        first = 1;
        last = lines.size();
    }
    if (first > lines.size()) return Wrong("It has only " + std::to_string(lines.size()) + " lines.");
    last = std::min(last, lines.size());
    std::string text;
    std::size_t i = first - 1;
    const std::size_t limit = range.empty() ? kWholeText : kMostText;
    for (; i < last && (text.empty() || text.size() + lines[i].size() <= limit); ++i) text.append(Cut(std::string(lines[i]), limit)) += '\n';
    if (i < last) text += "(continues at line " + std::to_string(i + 1) + ")\n";
    return {head + text};
}

mcp::Reply MainWindow::AiEdit(Tab& tab, const mcp::Json& arguments) {
    if (arguments["new"].Type() != Json::Kind::String) return Wrong("new must be text.");
    const std::string note = TakeUserChanges(tab);
    const auto with = [&](std::string text) { return note.empty() ? text : text + "\n" + note; };
    std::string text = WithoutReturns(arguments["new"].AsText());
    const std::string old = WithoutReturns(arguments["old"].AsText());
    std::string problem;
    std::size_t begin = 0, end = 0;
    Within(tab, [&] {
        const VisibleWords words = Words(editor_->Text());
        const std::string& raw = words.text;
        const std::string plain = WithoutReturns(raw);
        if (!old.empty()) {
            begin = plain.find(old);
            if (begin == std::string::npos) {
                problem = "old was not found, so nothing was changed. Read those lines again.";
                return;
            }
            if (plain.find(old, begin + 1) != std::string::npos) {
                problem = "old occurs more than once, so nothing was changed. Include more of the text around it.";
                return;
            }
            // Only what differs is changed, so only that is marked.
            std::size_t same = 0, tail = 0;
            const std::size_t most = std::min(old.size(), text.size());
            while (same < most && old[same] == text[same]) ++same;
            while (same > 0 && ((same < old.size() && Continues(old[same])) || (same < text.size() && Continues(text[same])))) --same;
            while (tail < most - same && old[old.size() - 1 - tail] == text[text.size() - 1 - tail]) ++tail;
            while (tail > 0 && Continues(old[old.size() - tail])) --tail;
            begin += same;
            end = RawOffset(raw, begin + old.size() - same - tail);
            begin = RawOffset(raw, begin);
            text = text.substr(same, text.size() - same - tail);
        } else {
            begin = end = arguments["at"].AsText() == "cursor" ? std::min(editor_->CaretOffset(), raw.size()) : raw.size();
            // Packed files must stay on lines of their own.
            if (begin == raw.size() && !words.gap && raw.size() < editor_->Text().size() && !text.ends_with('\n')) text += '\n';
        }
        if (words.gap && begin < words.seam && end > words.seam) {
            problem = "old goes from above the packed files to below them, so nothing was changed. Change each side by itself.";
            return;
        }
        if (words.gap && begin >= words.seam) begin += words.gap, end += words.gap;
        if (begin == end && text.empty()) return;
        const std::string inserted = editor_->WithLineEndings(text);
        tab.aiChanges.AiEdit(editor_->Text(), begin, end, inserted.size());
        editor_->SetReadOnly(false);
        aiEditing_ = true;
        editor_->Group([&] { editor_->Replace(begin, end, text); });
        aiEditing_ = false;
        editor_->SetReadOnly(tab.viewing);
        end = begin + inserted.size();
        HidePackedFiles();
        tab.aiSeen = WithoutReturns(Words(editor_->Text()).text);
        tab.aiKnows = true;
        ShowAiMarks();
    });
    if (!problem.empty()) return Wrong(with(problem));
    AiChanged(tab);
    // Follows the AI, unless the user is busy somewhere else in the text.
    if (&tab == &Current() && !tab.viewing && !UserTyping()) editor_->ScrollTo(begin, end);
    return {with("Done.")};
}

mcp::Reply MainWindow::AiOpen(const mcp::Json& arguments) {
    if (UserTyping()) return {"The user is typing, so nothing was opened.", true, true}; // Their keys must not land in another document.
    const std::wstring path = platform::ToWide(arguments["path"].AsText()), name = platform::ToWide(arguments["name"].AsText());
    if (!path.empty()) {
        // Network addresses would sign the user in to whatever computer they name.
        if (path.size() < 4 || !std::iswalpha(path[0]) || path[1] != L':' || (path[2] != L'\\' && path[2] != L'/')) return Wrong("path must be a full path on this computer.");
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return Wrong("No such file.");
        OpenFiles({path});
    } else {
        std::wstring stem = std::filesystem::path(name).stem().wstring();
        std::erase_if(stem, [](wchar_t c) { return c < L' ' || std::wstring_view(L"<>:\"/\\|?*").find(c) != std::wstring_view::npos; });
        NewTab();
        Current().name = (stem.empty() ? L"new" : stem.substr(0, 80)) + L".mdp";
        Current().aiAccess = AiAccess::Allowed; // It holds nothing but the AI's own text.
        UpdateTabLabel(current_);
        ShowActiveView();
    }
    return {"Opened " + AiName(Current()) + "."};
}

mcp::Reply MainWindow::AiShow(Tab& tab, const mcp::Json& arguments) {
    if (UserTyping()) return {"The user is typing, so the screen was left alone.", true, true};
    if (&tab != &Current()) ShowTab(IndexOf(tab.id));
    const std::string& mode = arguments["mode"].AsText();
    if (!mode.empty() && (mode == "view") != tab.viewing) {
        if (!tab.viewing && !CanView(tab)) return Wrong("This document has no rendered view.");
        ToggleView();
    }
    if (const auto line = arguments["line"].AsInteger(); line && *line > 0 && !tab.viewing) editor_->GoToLine(*line);
    return {"Shown."};
}

mcp::Reply MainWindow::AiRun(const std::string& name) {
    const auto command = std::ranges::find_if(kRunCommands, [&](const RunCommand& each) { return name == each.name; });
    if (command == std::end(kRunCommands)) return Wrong("Unknown command.");
    if (command->document) {
        if (const auto refusal = AiRefusal(Current())) return *refusal;
    }
    if (UserTyping()) return {"The user is typing, so nothing was run.", true, true};
    // Posted: it may ask the user something, which must not hold up this answer.
    PostMessageW(window_, WM_COMMAND, static_cast<WPARAM>(command->id), 0);
    return {name == "save" || name == "save_as" ? "Asked to save. The user picks the place if it has none; docs shows unsaved until it is done." : "Started."};
}

// --- What the user sees and decides ---------------------------------------

void MainWindow::NoteForAi(const SCNotification& change) {
    const bool inserted = (change.modificationType & SC_MOD_INSERTTEXT) != 0;
    if (aiEditing_ || (!inserted && !(change.modificationType & SC_MOD_DELETETEXT))) return;
    Tab& tab = Current();
    const auto at = static_cast<std::size_t>(change.position), length = static_cast<std::size_t>(change.length);
    bool marked = !tab.aiChanges.All().empty();
    using By = editor::ChangeSet::By;
    const By by = change.modificationType & SC_PERFORMED_UNDO ? By::Undo : change.modificationType & SC_PERFORMED_REDO ? By::Redo : By::Typing;
    const bool last = (change.modificationType & SC_LASTSTEPINUNDOREDO) != 0;
    if (inserted) tab.aiChanges.Inserted(at, {change.text, length}, by, last);
    else tab.aiChanges.Removed(at, length, by, last);
    marked |= !tab.aiChanges.All().empty();
    if (tab.aiKnows) {
        tab.aiMissed = true;
        tab.aiMissedAt = GetTickCount64();
    }
    tab.aiMarksStale |= marked;
}

void MainWindow::ShowAiMarks() {
    Current().aiMarksStale = false;
    std::vector<std::pair<std::size_t, std::size_t>> ranges;
    for (const editor::AiChange& each : Current().aiChanges.All()) ranges.emplace_back(each.begin, each.end);
    editor_->ShowAiText(ranges, CurrentTheme().accent);
}

void MainWindow::AiChanged(Tab& tab) {
    UpdateTabLabel(IndexOf(tab.id));
    if (&tab == &Current()) {
        if (tab.viewing) ShowActiveView();
        UpdateStatus();
    }
    UpdateAiBar();
}

std::size_t MainWindow::AiSubject() const {
    // A question goes first, about another document too: the AI is waiting for it.
    const bool shown = current_ < tabs_.size() && tabs_[current_];
    if (shown && tabs_[current_]->aiAccess == AiAccess::Asked) return current_;
    const auto asking = std::ranges::find_if(tabs_, [](const auto& tab) { return tab && tab->aiAccess == AiAccess::Asked; });
    if (asking != tabs_.end()) return static_cast<std::size_t>(asking - tabs_.begin());
    return shown && (tabs_[current_]->aiAccess == AiAccess::Allowed || !tabs_[current_]->aiChanges.All().empty()) ? current_ : tabs_.size();
}

void MainWindow::UpdateAiBar() {
    const std::size_t subject = AiSubject();
    const bool visible = subject < tabs_.size();
    bool moved = visible != aiVisible_;
    if (visible) {
        const Tab& tab = *tabs_[subject];
        const std::wstring who = aiClient_.empty() ? L"AI" : aiClient_;
        const std::size_t changes = tab.aiChanges.All().size();
        const bool asking = tab.aiAccess == AiAccess::Asked, allowed = tab.aiAccess == AiAccess::Allowed;
        std::wstring text;
        if (asking) text = who + L" wants to read and change " + tab.name;
        else if (!allowed) text = L"AI stopped.";
        else text = tab.aiPaused ? who + L" is paused." : who + L" can edit this with you.";
        if (!asking) text += changes == 0 ? L"" : changes == 1 ? L"  1 change to look at" : L"  " + std::to_wstring(changes) + L" changes to look at";
        const auto set = [&](int id, const std::wstring& label, bool shown) {
            const HWND control = GetDlgItem(window_, id);
            wchar_t now[200] = {};
            GetWindowTextW(control, now, ARRAYSIZE(now));
            if (label != now) SetWindowTextW(control, label.c_str());
            moved |= (ShowWindow(control, shown ? SW_SHOWNA : SW_HIDE) != 0) != shown;
        };
        set(kAiText, text, true);
        set(kAiAllow, L"Allow", asking);
        set(kAiNext, L"Show next", !asking && changes > 0 && !tab.viewing);
        set(kAiKeepAll, L"Keep all", !asking && changes > 0);
        set(kAiUndoAll, L"Undo all", !asking && changes > 0);
        set(kAiPause, tab.aiPaused ? L"Resume" : L"Pause", allowed);
        set(kAiStop, asking ? L"Not now" : L"Stop", asking || allowed);
    } else {
        for (const HWND control : aiControls_) ShowWindow(control, SW_HIDE);
    }
    aiVisible_ = visible;
    if (!moved) return;
    Layout();
    InvalidateRect(window_, nullptr, FALSE);
}

void MainWindow::AllowAi(std::size_t index) {
    if (index != current_) ShowTab(index);
    if (!settings_.ai) AiCommand(kAiConnect);
    Tab& asked = Current();
    // The AI's edits change the file as much as the user's do, so the same
    // question comes first.
    if (!MayEdit()) {
        if (Current().id == asked.id) return; // Still undecided.
        asked.aiAccess = AiAccess::Refused;
        asked.aiMovedTo = Current().id;
    }
    Current().aiAccess = AiAccess::Allowed;
    Current().aiPaused = false;
    UpdateAiBar();
    FocusActiveView();
}

void MainWindow::UndoAi(std::optional<std::size_t> only) {
    Tab& tab = Current();
    if (tab.loading || tab.inexact) return;
    RecordChanges();
    editor_->SetReadOnly(false);
    editor_->Group([&] {
        if (only) {
            const editor::AiChange change = tab.aiChanges.All()[*only];
            tab.aiChanges.Forget(*only);
            editor_->Replace(change.begin, change.end, WithoutReturns(change.original));
        } else {
            const auto all = tab.aiChanges.TakeAll();
            for (auto each = all.rbegin(); each != all.rend(); ++each) editor_->Replace(each->begin, each->end, WithoutReturns(each->original));
        }
    });
    editor_->SetReadOnly(tab.viewing);
    HidePackedFiles();
    RecordChanges();
    ShowAiMarks();
    AiChanged(tab);
}

void MainWindow::AiCommand(int id) {
    const std::size_t subject = AiSubject();
    Tab& tab = subject < tabs_.size() ? *tabs_[subject] : Current();
    const auto& changes = Current().aiChanges.All();
    const auto atCaret = [&]() -> std::optional<std::size_t> {
        const std::size_t caret = editor_->CaretOffset();
        const auto here = std::ranges::find_if(changes, [&](const editor::AiChange& each) { return each.begin <= caret && caret <= each.end; });
        return here == changes.end() ? std::nullopt : std::optional(static_cast<std::size_t>(here - changes.begin()));
    };
    switch (id) {
    case kAiConnect:
        settings_.ai = !settings_.ai;
        settings_.Save();
        if (settings_.ai) {
            pipe_.Start(window_, kAiMessage);
        } else {
            pipe_.Stop();
            for (auto& each : tabs_) each->aiAccess = AiAccess::None;
            UpdateAiBar();
        }
        break;
    case kAiHelp: {
        const std::wstring program = ProgramBeside(), command = L"claude mcp add mdpp -- \"" + program + L"\"";
        if (Ask(L"Add this program to your AI app as a local (stdio) MCP server:\n\n" + program + L"\n\nFor Claude Code, run:\n" + command +
                    L"\n\nIt works while AI > Let AI Apps Connect is on, and asks you before it uses each document.\n\nPress OK to copy the Claude Code command.",
                MB_OKCANCEL | MB_ICONINFORMATION) == IDOK) {
            platform::CopyText(window_, command);
        }
        break;
    }
    case kAiAllow: AllowAi(tab.aiAccess == AiAccess::Asked ? subject : current_); return;
    case kAiStop:
        tab.aiAccess = AiAccess::Refused;
        tab.aiPaused = false;
        UpdateAiBar();
        break;
    case kAiPause:
        if (Current().aiAccess == AiAccess::Allowed) Current().aiPaused = !Current().aiPaused;
        UpdateAiBar();
        break;
    case kAiNext: {
        if (changes.empty() || Current().viewing) break;
        const std::size_t caret = editor_->CaretOffset();
        const auto next = std::ranges::find_if(changes, [&](const editor::AiChange& each) { return each.begin > caret; });
        const editor::AiChange& change = next == changes.end() ? changes.front() : *next;
        editor_->MoveCaret(change.begin);
        editor_->ScrollTo(change.begin, change.end);
        break;
    }
    case kAiKeepAll:
        Current().aiChanges.Clear();
        ShowAiMarks();
        UpdateAiBar();
        break;
    case kAiUndoAll:
        if (!changes.empty()) UndoAi({});
        break;
    case kAiKeepOne:
        if (const auto here = atCaret()) {
            Current().aiChanges.Forget(*here);
            ShowAiMarks();
            UpdateAiBar();
        }
        break;
    case kAiUndoOne:
        if (const auto here = atCaret(); here && !Current().viewing) UndoAi(here);
        break;
    default: return;
    }
    if (id != kAiConnect && id != kAiHelp) FocusActiveView();
}

} // namespace mdpp::ui
