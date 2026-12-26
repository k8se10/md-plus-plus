// Lessons in the window: the panel on top, what the learner types on the left and the
// finished page on the right. They work in a tab of their own with the real editor and the
// real page, like the walkthrough. src/learn knows what is taught.
#include "main_window.h"

#include <algorithm>
#include <filesystem>

#include "command_search.h"
#include "commands.h"
#include "import_export.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr UINT_PTR kPageTimer = 10, kHintTimer = 11, kTypeTimer = 12, kCheckTimer = 13; // Of the main window.
constexpr UINT kPageDelayMs = 180, kCheckDelayMs = 650, kHintDelayMs = 4500; // After the last key. Nobody is praised in the middle of a word.
constexpr UINT kTypeEveryMs = 16;
constexpr int kLongestShow = 140; // Steps until an answer has been typed, however long it is.

struct Walk {
    const wchar_t* name;
    const wchar_t* about;
    const wchar_t* words;
};
constexpr Walk kWalks[] = {
    {L"First steps", L"Never written anything like this? Start here", L"tour walkthrough beginner new start basics introduction show me around"},
    {L"Coming from Word", L"What you know, and where it is", L"tour walkthrough office openoffice docx documents"},
    {L"Coming from Notepad++", L"Lines, search, settings files, backups", L"tour walkthrough editor code programmer developer"},
    {L"Forums, wikis and websites", L"One text, written in any of their languages", L"tour walkthrough bbcode html wiki blog posts"},
    {L"Only in MD++", L"What makes MD++ different", L"tour walkthrough special unique features new"},
    {L"New in Version 2", L"Diagrams, tables, spelling, colours for programs", L"tour walkthrough news what is new changes update version"},
};

Icon IconOf(learn::Subject subject) {
    using enum learn::Subject;
    switch (subject) {
    case MarkdownPlus: return Icon::Color;
    case Markdown: return Icon::Heading1;
    case Html: case Xml: return Icon::Code;
    case Css: return Icon::Theme;
    case Svg: return Icon::Drawing;
    case BBCode: return Icon::Quote;
    case MediaWiki: return Icon::Page;
    case Textile: return Icon::Text;
    case ReStructuredText: return Icon::Document;
    case Diagrams: return Icon::Blocks;
    case Formulas: return Icon::Raised;
    case Json: case Yaml: return Icon::Bullets;
    case Ini: return Icon::Settings;
    case Patterns: return Icon::Find;
    }
    return Icon::Document;
}

} // namespace

bool MainWindow::LessonHere() const { return learning_ && current_ < tabs_.size() && tabs_[current_]->id == learning_->tab; }

// What can be learned, walkthroughs first. Chosen ones start by a message: this may be
// asked for in the middle of an edit.
std::vector<FinderItem> MainWindow::LearnItems(const std::wstring& typed) {
    std::vector<std::pair<int, FinderItem>> fits;
    const auto offer = [&](std::wstring name, std::wstring about, const std::wstring& words, std::wstring progress, Icon icon, Tint tint, WPARAM what) {
        const int score = MatchScore(typed, name, words);
        FinderItem item{std::move(name), std::move(about), std::move(progress), icon, CurrentTheme().Of(tint), [this, what] { PostMessageW(window_, kLearnMessage, what, 0); }};
        if (score >= 0) fits.emplace_back(score, std::move(item));
    };
    for (std::size_t i = 0; i < std::size(kWalks); ++i) offer(std::wstring(L"Walkthrough: ") + kWalks[i].name, kWalks[i].about, kWalks[i].words, L"", Icon::View, Tint::Reading, kFirstWalk + i);
    const auto& courses = learn::Courses();
    for (std::size_t i = 0; i < courses.size(); ++i) {
        const learn::Course& course = courses[i];
        const auto kept = settings_.lessons.find(platform::ToWide(course.id));
        const int done = kept == settings_.lessons.end() ? 0 : kept->second, all = static_cast<int>(course.tasks.size());
        offer(L"Learn " + platform::ToWide(course.name), platform::ToWide(course.about), L"lesson teach tutorial course " + platform::ToWide(course.words),
              done >= all ? L"\x2713 done" : done > 0 ? std::to_wstring(done) + L" of " + std::to_wstring(all) : std::to_wstring(all) + L" steps", IconOf(course.subject), Tint::Insert, i);
    }
    std::ranges::stable_sort(fits, std::greater{}, [](const auto& each) { return each.first; });
    std::vector<FinderItem> items;
    for (auto& [score, item] : fits) items.push_back(std::move(item));
    return items;
}

void MainWindow::OpenLearn() {
    RECT client;
    GetClientRect(window_, &client);
    POINT top{client.right / 2, MulDiv(60, static_cast<int>(dpi_), 96)};
    ClientToScreen(window_, &top);
    const FinderAnswer answer = ShowFinder(window_, instance_, {top, false, L"What do you want to learn?", [this](const std::wstring& typed) { return LearnItems(typed); }, {}});
    FocusActiveView();
    if (answer.run) answer.run();
}

void MainWindow::Learn(std::size_t what) {
    if (what < learn::Courses().size()) {
        StartLesson(learn::Courses()[what]);
        return;
    }
    switch (what - kFirstWalk) {
    case 0: {
        std::vector<Tour::Step> steps = TourSteps();
        steps.erase(steps.begin()); // It asks what was just chosen.
        StartTour(std::move(steps));
        break;
    }
    case 1: StartTour(WordSteps()); break;
    case 2: StartTour(NotepadSteps()); break;
    case 3: StartTour(WebSteps()); break;
    case 4: StartTour(OnlyHereSteps()); break;
    case 5: StartTour(NewsSteps(1)); break;
    default: break;
    }
}

void MainWindow::StartLesson(const learn::Course& course) {
    tour_.Stop();
    LeaveLesson();
    EndSplit(active_);
    if (findVisible_) ShowFindBar(false);
    const auto kept = settings_.lessons.find(platform::ToWide(course.id));
    const std::size_t before = kept == settings_.lessons.end() ? 0 : static_cast<std::size_t>(std::max(0, kept->second));

    std::vector<LessonPanel::Page> pages;
    for (const learn::Task& task : course.tasks) pages.push_back({platform::ToWide(task.title), platform::ToWide(task.say), platform::ToWide(task.show)});
    pages.push_back({L"You did it!", platform::ToWide(course.end) + L" What you made can stay: Keep my page puts it into a document of your own.", L""});
    lesson_.Begin(platform::ToWide(course.name), std::move(pages));

    learning_ = Lesson{&course};
    learning_->from = Current().id;
    learning_->tab = nextId_; // The one it gets now.
    auto tab = std::make_unique<Tab>(); // Without history: nothing of it is kept.
    tab->name = platform::ToWide(course.name) + L" " + platform::ToWide(course.file);
    tab->formatChosen = true;
    AddTab(std::move(tab));
    GoToTask(before < course.tasks.size() ? before : 0, false);
}

// on: from the task before it, with what the learner wrote there.
void MainWindow::GoToTask(std::size_t at, bool on) {
    Lesson& lesson = *learning_;
    const auto& tasks = lesson.course->tasks;
    std::string text;
    if (on) text = editor_->Text();
    else {
        for (std::size_t i = 0; i < at && i < tasks.size(); ++i) text = learn::Solved(tasks[i], learn::Beginning(tasks[i], text));
    }
    std::erase(text, '\r');
    lesson.at = at;
    lesson.done = lesson.helped = false;
    lesson.note.clear();
    StopTyping();
    if (at < tasks.size()) {
        lesson.begin = learn::Beginning(tasks[at], text);
        BeginTask();
    } else if (!on) LoadLesson(text, text.size());
    int& kept = settings_.lessons[platform::ToWide(lesson.course->id)];
    if (static_cast<int>(at) > kept) {
        kept = static_cast<int>(at);
        settings_.Save();
    }
    TurnLesson();
}

void MainWindow::LoadLesson(const std::string& text, std::size_t caret) {
    const std::size_t to = editor_->WithLineEndings(std::string_view(text).substr(0, caret)).size();
    editor_->Load(editor_->WithLineEndings(text), Current().format.lineEnding, HighlightOfName(Current().name), false);
    editor_->MoveCaret(to);
    UpdateType();
    ShowLessonPage();
    SetFocus(editor_->Window());
}

// As the task starts, with the caret where something is to be written.
void MainWindow::BeginTask() {
    const learn::Task& task = learning_->course->tasks[learning_->at];
    const std::string solved = learn::Solved(task, learning_->begin);
    LoadLesson(learning_->begin, static_cast<std::size_t>(std::ranges::mismatch(learning_->begin, solved).in1 - learning_->begin.begin()));
}

void MainWindow::TurnLesson() {
    const Lesson& lesson = *learning_;
    const bool end = lesson.at == lesson.course->tasks.size();
    LessonPanel::State state;
    state.good = lesson.done;
    state.main = end || lesson.done;
    state.note = end ? L"" : lesson.done && !lesson.helped ? L"\x2713 That's it! Look at the page on the right." : lesson.helped ? L"This is one way to do it." : !lesson.note.empty() ? lesson.note : L"Type on the left. The page on the right follows.   F1: show me   Esc: leave";
    state.back = lesson.at > 0 ? L"Back" : L"";
    state.help = end ? L"Keep my page" : lesson.helped ? L"Let me try" : L"Show me";
    state.next = end ? L"More lessons" : lesson.done ? L"Next" : L"Skip";
    lesson_.Turn(lesson.at, state);
}

// After every change of the lesson's text.
void MainWindow::LessonChanged() {
    if (!LessonHere()) return;
    SetTimer(window_, kPageTimer, kPageDelayMs, nullptr);
    SetTimer(window_, kCheckTimer, kCheckDelayMs, nullptr);
    SetTimer(window_, kHintTimer, kHintDelayMs, nullptr);
}

bool MainWindow::LessonTimer(UINT_PTR timer) {
    if (timer != kPageTimer && timer != kCheckTimer && timer != kHintTimer && timer != kTypeTimer) return false;
    if (timer != kTypeTimer) KillTimer(window_, timer);
    if (!LessonHere()) {
        KillTimer(window_, timer);
        return true;
    }
    Lesson& lesson = *learning_;
    if (timer == kTypeTimer) TypeOn(false);
    else if (timer == kPageTimer) ShowLessonPage();
    else if (timer == kCheckTimer) {
        if (lesson.at < lesson.course->tasks.size() && !lesson.done && lesson.typing.empty() && learn::Done(*lesson.course, lesson.course->tasks[lesson.at], editor_->Text())) {
            lesson.done = true;
            TurnLesson();
        }
    } else if (lesson.at < lesson.course->tasks.size() && !lesson.done && lesson.typing.empty() && lesson.note.empty()) {
        std::string text(editor_->Text());
        std::erase(text, '\r');
        if (text == lesson.begin) return true; // Nothing tried yet.
        lesson.note = platform::ToWide(lesson.course->tasks[lesson.at].hint);
        TurnLesson();
    }
    return true;
}

void MainWindow::ShowLessonPage() {
    if (webFailed_ || editor_->Text().size() > kLongestLesson) return;
    const learn::Page page = learn::PageOf(*learning_->course, editor_->Text());
    ShowPage(page.text, page.html);
}

// Types the answer, letter by letter, over the text as the task began.
void MainWindow::ShowAnswer() {
    Lesson& lesson = *learning_;
    const std::string from = editor_->WithLineEndings(lesson.begin), to = editor_->WithLineEndings(learn::Solved(lesson.course->tasks[lesson.at], lesson.begin));
    std::size_t same = static_cast<std::size_t>(std::ranges::mismatch(from, to).in1 - from.begin()), tail = 0;
    if (same > 0 && from[same - 1] == '\r') --same;
    while (tail < from.size() - same && tail < to.size() - same && from[from.size() - 1 - tail] == to[to.size() - 1 - tail]) ++tail;
    if (tail > 0 && from[from.size() - tail] == '\n') --tail;
    LoadLesson(lesson.begin, 0);
    if (from.size() - tail > same) editor_->Replace(same, from.size() - tail, {});
    editor_->MoveCaret(same);
    lesson.typing = to.substr(same, to.size() - tail - same);
    std::erase(lesson.typing, '\r'); // The editor puts its own line endings in.
    lesson.typed = 0;
    lesson.helped = lesson.done = true;
    TurnLesson();
    BOOL animated = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animated, 0);
    if (animated) SetTimer(window_, kTypeTimer, kTypeEveryMs, nullptr);
    else TypeOn(true);
}

void MainWindow::TypeOn(bool all) {
    Lesson& lesson = *learning_;
    const std::size_t end = all ? lesson.typing.size() : std::min(lesson.typing.size(), lesson.typed + 1 + lesson.typing.size() / kLongestShow);
    editor_->InsertText(lesson.typing.substr(lesson.typed, end - lesson.typed), {});
    lesson.typed = end;
    if (end == lesson.typing.size()) StopTyping();
}

void MainWindow::StopTyping() {
    learning_->typing.clear();
    KillTimer(window_, kTypeTimer);
}

void MainWindow::LessonCommand(int id) {
    if (!LessonHere()) return;
    Lesson& lesson = *learning_;
    const std::size_t all = lesson.course->tasks.size();
    if (!lesson.typing.empty()) TypeOn(true);
    if (id == kLessonLeave) {
        LeaveLesson();
        return;
    }
    if (id == kLessonBack && lesson.at > 0) GoToTask(lesson.at - 1, false);
    else if (id == kLessonHelp && lesson.at == all) KeepLesson();
    else if (id == kLessonHelp && lesson.helped) {
        lesson.helped = lesson.done = false;
        lesson.note.clear();
        BeginTask();
        TurnLesson();
    } else if (id == kLessonHelp) ShowAnswer();
    else if (id == kLessonNext && lesson.at == all) {
        OpenLearn();
        return;
    } else if (id == kLessonNext) {
        // Passed over: it is done here, as later steps build on it.
        if (!lesson.done && !learn::Done(*lesson.course, lesson.course->tasks[lesson.at], editor_->Text())) {
            const std::string solved = learn::Solved(lesson.course->tasks[lesson.at], lesson.begin);
            LoadLesson(solved, solved.size());
        }
        GoToTask(lesson.at + 1, true);
    }
    FocusActiveView();
}

// Keys that belong to the lesson. True if it was one.
bool MainWindow::LessonKey(const MSG& message) {
    if (!LessonHere() || GetAncestor(message.hwnd, GA_ROOT) != window_) return false;
    const bool down = message.message == WM_KEYDOWN, control = GetKeyState(VK_CONTROL) < 0;
    const bool typed = message.hwnd == editor_->Window() && (down || message.message == WM_CHAR);
    if (down && message.wParam == VK_ESCAPE && !findVisible_) LessonCommand(kLessonLeave);
    else if (down && message.wParam == VK_F1) LessonCommand(kLessonHelp);
    else if (down && message.wParam == VK_RETURN && control) LessonCommand(kLessonNext);
    else if (GetParent(message.hwnd) == lesson_.Window() && IsDialogMessageW(lesson_.Window(), const_cast<MSG*>(&message))) return true;
    else return typed && !learning_->typing.empty(); // It would garble what is being shown.
    return true;
}

void MainWindow::KeepLesson() {
    const std::string text(editor_->Text());
    const std::wstring name = L"My " + platform::ToWide(learning_->course->name) + std::filesystem::path(Current().name).extension().wstring();
    LeaveLesson();
    NewTab();
    Current().name = name; // Offered when saving.
    editor_->SetHighlight(HighlightOfName(name));
    editor_->ReplaceAllText(text, Current().format.lineEnding);
    RecordChanges();
    UpdateTabLabel(current_);
    ShowTab(current_);
}

void MainWindow::LeaveLesson() {
    if (!learning_) return;
    for (const UINT_PTR timer : {kPageTimer, kCheckTimer, kHintTimer, kTypeTimer}) KillTimer(window_, timer);
    const Lesson lesson = std::move(*learning_);
    learning_.reset();
    const std::size_t index = IndexOf(lesson.tab);
    if (index < tabs_.size()) {
        ShowTab(index);
        if (!Current().path.empty()) { // Saved in the meantime, so it is the user's own.
            if (settings_.history) StartHistory(Current(), nullptr);
        } else {
            editor_->MarkSaved();
            Current().modified = Current().formatChanged = false;
            CloseTab(index);
            if (const std::size_t from = IndexOf(lesson.from); from < tabs_.size()) ShowTab(from);
        }
    }
    FocusActiveView();
}

} // namespace mdpp::ui
