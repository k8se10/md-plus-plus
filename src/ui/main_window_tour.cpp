// What the walkthrough shows. It works in a tab of its own with the real commands,
// so it can never show something the app does not do. The tab goes when it ends.
#include "main_window.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../convert/formats.h"
#include "../platform/win32.h"
#include "command_layers.h"
#include "commands.h"
#include "glass.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

using Step = Tour::Step;

RECT BoxOf(HWND window) {
    RECT box{};
    GetWindowRect(window, &box);
    return box;
}

constexpr std::string_view kPage = "# Hello!\n\nThis is my first page. It can be bold and colourful.\n\n- [x] Write something\n- [ ] Show it to a friend\n";
constexpr std::string_view kForum = "[size=150]My old forum post[/size]\n\n[b]Still here[/b] after all these years, in [color=#8250df]BBCode[/color].\n";

constexpr std::string_view kPlain = "# Night walk\n\nThe sky was green, and one star kept circling.\n";
// What Markdown Plus adds, a line at a time.
constexpr std::string_view kDrawing[] = {
    "\n```mdp-svg name=star alt=\"A star circling a planet\" width=360\n", "<svg viewBox=\"0 0 360 120\">\n",
    "<style>.star { animation: circle 5s linear infinite; transform-origin: 180px 60px }\n@keyframes circle { to { transform: rotate(360deg) } }</style>\n",
    "<rect width=\"360\" height=\"120\" rx=\"16\" fill=\"#10233f\"/>\n", "<circle cx=\"180\" cy=\"60\" r=\"22\" fill=\"#64b5ff\"/>\n",
    "<circle class=\"star\" cx=\"226\" cy=\"60\" r=\"7\" fill=\"#ffb067\"/>\n", "</svg>\n```\n"};

} // namespace

// What the other walkthroughs share.
struct MainWindow::TourKit {
    MainWindow& app;

    bool Ours() const { return app.IndexOf(app.tourTab_) == app.current_; } // Should the tab be left, nothing else may be touched.
    std::function<void()> Act(std::function<void()> work) const {
        return [kit = *this, work = std::move(work)] { if (kit.Ours()) work(); };
    }
    std::function<RECT()> Page() const { return [w = &app] { return BoxOf(w->editor_->Window()); }; }
    std::function<RECT()> Deck() const { return [w = &app] { return BoxOf(w->deck_.Window()); }; }
    Tour::Beat Do(int wait, std::function<void()> work, bool scenery = false) const { return {wait, Act(std::move(work)), scenery}; }
    void Show(bool page) const {
        if (app.Current().viewing != page) app.ToggleView();
        SetFocus(page ? app.window_ : app.editor_->Window()); // The page is another program and would take the keys.
    }
    // Another text, in the colours of its language.
    Tour::Beat Put(int wait, std::string text, editor::Highlight highlight = editor::Highlight::Markdown) const {
        return Do(wait, [kit = *this, text = std::move(text), highlight] {
            kit.Show(false);
            kit.app.editor_->ReplaceAllText(kit.app.editor_->WithLineEndings(text));
            kit.app.editor_->MoveCaret(0);
            kit.app.UpdateType();
            if (!kit.app.InComments(kit.app.Current())) kit.app.editor_->SetHighlight(highlight);
        });
    }
    Tour::Beat Select(int wait, std::string words) const {
        return Do(wait, [w = &app, words = std::move(words)] {
            w->editor_->MoveCaret(0);
            w->editor_->Find(words, {}, true);
        });
    }
    Tour::Beat Page(int wait) const { return Do(wait, [kit = *this] { kit.Show(true); }); }
    Tour::Beat Command(int wait, int id) const { return Do(wait, [w = &app, id] { w->OnCommand(id, 0); }); }
    void Type(std::vector<Tour::Beat>& beats, int wait, const std::string& text) const {
        for (const char c : text) beats.push_back(Do(std::exchange(wait, c == '\n' ? 140 : c == ' ' ? 42 : 24), [w = &app, c] { w->editor_->InsertText(std::string(1, c), {}); }));
    }
    // Types "/table 2x2" and lets it become one.
    void Say(std::vector<Tour::Beat>& beats, int wait, const std::string& words) const {
        Type(beats, wait, "/" + words);
        beats.push_back(Do(900, [w = &app, words] {
            const auto wanted = UnderstandQuick(platform::ToWide(words), true);
            const auto made = wanted.empty() ? std::nullopt : MakeQuick(wanted[0], {{}, true, false});
            const std::size_t caret = w->editor_->CaretOffset(), size = words.size() + 1;
            if (!made || caret < size) return;
            w->editor_->Replace(caret - size, caret, {});
            if (made->block) w->editor_->InsertBlock(made->text, {});
            else w->editor_->InsertText(made->text, {});
        }));
    }
    Step End(const wchar_t* text) const {
        Step end{L"That is all", text};
        end.next = L"Start writing";
        end.choices = {{L"Learn a language, step by step", {}, [w = &app] { PostMessageW(w->window_, WM_COMMAND, kLearn, 0); }},
                       {L"See what only MD++ does", [w = &app] { return w->OnlyHereSteps(); }, {}}};
        return end;
    }
};

// Once ever, and after an update that brought something new. seen: the version
// whose walkthrough was last shown, 0 for none.
void MainWindow::ShowTourIfNew() {
    const int seen = settings_.tour;
    if (seen >= MDPP_VERSION) return;
    settings_.tour = MDPP_VERSION; // At the start, so it never comes twice.
    settings_.Save();
    std::vector<Step> steps = seen == 0 ? TourSteps() : NewsSteps(seen);
    if (steps.size() > 1) StartTour(std::move(steps));
}

void MainWindow::StartTour(std::vector<Step> steps) {
    LeaveLesson();
    if (tour_.Running() || (!tour_.Ready() && !tour_.Create(window_, instance_))) return;
    EndSplit(active_);
    ShowFindBar(false);
    tourFrom_ = Current().id;
    tourGuide_ = std::exchange(settings_.guide, true);
    tourSide_ = settings_.side;
    auto tab = std::make_unique<Tab>(); // Without history: nothing of it is kept.
    tab->name = L"Welcome";
    AddTab(std::move(tab));
    tourTab_ = Current().id;
    editor_->Load({}, Current().format.lineEnding, editor::Highlight::Markdown, false);
    tourLayer_ = std::exchange(layers_[ContextIndex(Context::Writing)], 0);
    UpdateDeck();
    SetFocus(editor_->Window());
    tour_.Start(std::move(steps), [this] { EndTour(); });
}

void MainWindow::EndTour() {
    bubble_.Dismiss();
    settings_.guide = tourGuide_;
    layers_[ContextIndex(Context::Writing)] = tourLayer_;
    if (settings_.side != tourSide_) ShowSide(tourSide_);
    if (GlassTint() != settings_.tint) UpdateGlass();
    if (const std::size_t index = IndexOf(tourTab_); index < tabs_.size()) {
        ShowTab(index);
        editor_->MarkSaved();
        Current().modified = Current().formatChanged = false;
        Current().viewing = false;
        CloseTab(index);
    }
    if (const std::size_t index = IndexOf(tourFrom_); index < tabs_.size()) ShowTab(index);
    UpdateDeck();
    FocusActiveView();
}

// Each version adds what it brought, for people who come from an older one: a step
// for each new thing, with "if (seen < 2)" around those of Version 2, and so on.
std::vector<Tour::Step> MainWindow::NewsSteps(int seen) {
    const TourKit kit{*this};
    std::vector<Step> steps;
    if (seen >= 2) return steps;
    steps.push_back({L"What Version 2 brings", L"Everything you expect of a good editor, and pages that draw. It takes a minute."});

    Step drawn{L"Words become pictures", L"Describe a diagram or write a formula, and the page draws it. On paper too. Type /diagram on an empty line to begin."};
    drawn.target = kit.Page();
    drawn.beats = {kit.Put(200, "# Tea\n\n```mermaid\nflowchart LR\na[Boil water] --> b[Add tea]\nb --> c{Strong?}\nc -->|yes| d[Drink]\nc -->|no| b\n```\n\nHeat is $Q = m c \\Delta T$.\n"), kit.Page(1700)};
    steps.push_back(std::move(drawn));

    Step table{L"Tables without the fiddling", L"Tab goes to the next cell, Enter to the next row. The lines line themselves up."};
    table.keys = {L"Tab"};
    table.target = kit.Page();
    table.beats = {kit.Put(200, "|Name|Price|\n|-|-|\n|Tea|2|\n"), kit.Do(900, [this] { editor_->MoveCaret(1), editor_->ChangeTable(editor::TableEdit::NextCell); })};
    for (int i = 0; i < 3; ++i) table.beats.push_back(kit.Do(500, [this] { editor_->ChangeTable(editor::TableEdit::NextCell); }));
    kit.Type(table.beats, 300, "Honey");
    table.beats.push_back(kit.Do(350, [this] { editor_->ChangeTable(editor::TableEdit::NextCell); }));
    kit.Type(table.beats, 200, "4");
    table.beats.push_back(kit.Do(400, [this] { editor_->ChangeTable(editor::TableEdit::AlignRight); }));
    steps.push_back(std::move(table));

    Step words{L"Slips get a red line", L"Right-click one for a better word, or press F7 to go from slip to slip. The status bar counts your words."};
    words.keys = {L"F7"};
    words.target = kit.Page();
    words.beats = {kit.Put(200, "# My trip\n\nThe wether was good and the food was wonderfull.\n\n## Day one\n\nWe walked.\n\n## Day two\n\nIt rained.\n"), kit.Do(300, [this] { CheckSpelling(); })};
    steps.push_back(std::move(words));

    Step side{L"See where you are", L"The side bar shows the headings, a folder's files, or every place a word is found in them."};
    side.keys = {L"Ctrl", L"Shift", L"O"};
    side.target = [this] { return BoxOf(settings_.side ? side_.Window() : editor_->Window()); };
    side.beats = {kit.Do(700, [this] { ShowSide(true), side_.Show(SideBar::Page::Outline, false), SetFocus(editor_->Window()); }), kit.Do(1100, [this] { editor_->GoToLine(5); }), kit.Do(900, [this] { editor_->GoToLine(9); })};
    steps.push_back(std::move(side));

    Step code{L"Programs have colours", L"59 languages, with folding, brackets that close themselves, and one key to comment lines out."};
    code.keys = {L"Ctrl", L"/"};
    code.target = kit.Page();
    code.beats = {kit.Do(100, [this] { ShowSide(false); }), kit.Put(100, "def tea(cups):\n    for cup in range(cups):\n        print(\"Tea\", cup)  # hot\n    return cups\n\ntea(3)\n", editor::Highlight::None),
                  kit.Do(50, [this] { editor_->SetHighlight(editor::LanguageNamed("python")); }), kit.Select(1300, "tea(3)"), kit.Do(500, [this] { editor_->ToggleComment(); }), kit.Do(900, [this] { editor_->ToggleComment(); })};
    steps.push_back(std::move(code));

    steps.push_back(kit.End(L"Also new: paste a screenshot with Ctrl+V, put two documents side by side, and compare them. View > Two Documents has both, and Do Anything finds everything."));
    return steps;
}

std::vector<Tour::Step> MainWindow::TourSteps() {
    const auto ours = [this] { return IndexOf(tourTab_) == current_; }; // Should the tab be left, nothing else may be touched.
    const auto act = [ours](std::function<void()> work) { return [ours, work = std::move(work)] { if (ours()) work(); }; };
    const auto page = [this] { return BoxOf(editor_->Window()); };
    const auto bold = static_cast<std::size_t>(std::ranges::find(Layers()[0].actions, L"Bold", [](const LayerAction& each) { return std::wstring_view(each.name); }) - Layers()[0].actions.begin());
    const auto italic = static_cast<std::size_t>(std::ranges::find(Layers()[0].actions, L"Italic", [](const LayerAction& each) { return std::wstring_view(each.name); }) - Layers()[0].actions.begin());
    const auto letter = [this](std::size_t action) { return std::wstring(1, static_cast<wchar_t>(keyMap_.Key(0, action))); };
    const auto select = [this](std::string_view words) {
        editor_->MoveCaret(0);
        editor_->Find(words, {}, true);
    };
    const auto view = [this](bool on) {
        if (Current().viewing != on) ToggleView();
        SetFocus(on ? window_ : editor_->Window()); // The page is another program and would take the keys.
    };
    std::vector<Step> steps;

    steps.push_back({L"Welcome to MD++", L"Write something simple. Get something beautiful.\n\nThis is the real app, and it takes a minute or two. Where do you come from?"});
    steps.back().next = L"Show me";
    steps.back().choices = {
        {L"I am new to all this", [this] {
            std::vector<Step> all = TourSteps();
            all.erase(all.begin());
            return all;
        }, {}},
        {L"From Word", [this] { return WordSteps(); }, {}},
        {L"From Notepad++ or another editor", [this] { return NotepadSteps(); }, {}},
        {L"From forums, wikis or websites", [this] { return WebSteps(); }, {}},
    };

    Step type{L"Just type", L"A # makes a title, a - makes a list. That is all you need to start."};
    type.target = page;
    int wait = 700;
    for (const char c : kPage) {
        type.beats.push_back({wait, act([this, c] { editor_->InsertText(std::string(1, c), {}); })});
        wait = c == '\n' ? 160 : c == ' ' ? 45 : 24;
    }
    steps.push_back(std::move(type));

    Step loud{L"Make words stand out", L"Hold Alt. The bubble shows every key that works now. Press one, and it is done."};
    loud.keys = {L"Alt", letter(bold)};
    loud.target = [this] { // Down to the line that changes.
        RECT box = BoxOf(deck_.Window());
        box.bottom = std::max(box.bottom, WritingPlace().bottom + MulDiv(14, static_cast<int>(dpi_), 96));
        return box;
    };
    loud.beats = {
        {500, act([=] { select("bold"); })},
        {500, act([this] { bubble_.Rise(WritingPlace(), deck_.TilesBox(), deck_.Color()); })},
        {1300, act([this, bold] { OnCommand(kLayerKey + keyMap_.Key(0, bold), 0); })},
        {1100, act([=] { select("colourful"); })},
        {400, act([this] { editor_->ToggleMarks("<!--mdp color=#0969da-->", "<!--/mdp-->"); })},
        {500, act([this] { bubble_.Fall(WritingPlace()); })},
    };
    steps.push_back(std::move(loud));

    Step turn{L"Your turn", L"\"first page\" is selected. Hold Alt and press the key to make it slanted."};
    turn.keys = {L"Alt", letter(italic)};
    turn.target = page;
    turn.beats = {{300, act([=, this] { select("first page"); SetFocus(editor_->Window()); })}};
    turn.done = [this, ours] { return ours() && editor_->Text().find("*first page*") != std::string_view::npos; };
    steps.push_back(std::move(turn));

    Step see{L"See it finished", L"View shows the page as others will see it. Edit takes you back."};
    see.keys = {L"Ctrl", L"E"};
    see.target = [this] { return BoxOf(Current().viewing ? editor_->Window() : switch_.Window()); };
    see.beats = {
        // If the turn before was passed over, it is done here.
        {0, act([=, this] { if (editor_->Text().find("*first page*") == std::string_view::npos) { select("first page"); editor_->ToggleMarks("*", "*"); } })},
        {1300, act([=] { view(true); })},
    };
    steps.push_back(std::move(see));

    Step what{L"What is an .mdp file?", L"MDP is short for Markdown Plus. It is a text file like the one you just wrote, but it can also hold colours, moving drawings, whole web pages and other files."};
    what.target = page;
    what.beats = {
        {200, act([=, this] { view(false); editor_->ReplaceAllText(editor_->WithLineEndings(kPlain)); editor_->MoveCaret(0); })},
        {1800, act([=] { select("green"); })},
        {500, act([this] { editor_->ToggleMarks("<!--mdp color=#2da44e-->", "<!--/mdp-->"); })},
        {900, act([this] { editor_->MoveCaret(editor_->Text().size()); })},
    };
    for (const std::string_view line : kDrawing) what.beats.push_back({220, act([this, line] { editor_->InsertText(line, {}); })});
    steps.push_back(std::move(what));

    Step plus{L"One file, all of it", L"There is nothing else to send along. Every Markdown file already works as an .mdp, and any other text editor can still open it and read the words."};
    plus.target = page;
    plus.beats = {{500, act([=] { view(true); })}};
    steps.push_back(std::move(plus));

    Step say{L"Or just say it", L"On an empty line, type / and what you want: \"table Name, Price\" or \"checklist milk, eggs\". For everything else, such as \"dark\" or \"save\", press Alt and /."};
    say.keys = {L"/"};
    say.target = page;
    say.beats = {{200, act([=, this] { view(false); editor_->ReplaceAllText({}); editor_->MoveCaret(0); })}};
    const auto ask = [&](const char* words, const wchar_t* same) {
        int pause = 700;
        for (const char* c = words; *c; ++c) say.beats.push_back({std::exchange(pause, 55), act([this, c] { editor_->InsertText(std::string(1, *c), {}); })});
        say.beats.push_back({900, act([this, size = std::string_view(words).size(), same] {
            const auto made = MakeQuick(UnderstandQuick(same, true)[0], {});
            const std::size_t caret = editor_->CaretOffset();
            if (caret >= size) editor_->Replace(caret - size, caret, {});
            editor_->InsertBlock(made->text, {});
        })});
    };
    ask("/table Name, Price", L"table Name, Price");
    say.beats.push_back({1000, act([this] { editor_->InsertText("\n\n", {}); })});
    ask("/checklist milk, eggs", L"checklist milk, eggs");
    say.beats.push_back({1300, act([=] { view(true); })});
    steps.push_back(std::move(say));

    Step open{L"Bring what you have", L"Forum posts, web pages, wikis, RTF, settings files: open them, keep them as they are, or turn them into one MDP that can do it all."};
    open.target = page;
    open.beats = {
        {200, act([=, this] { view(false); editor_->ReplaceAllText(editor_->WithLineEndings(kForum)); editor_->MoveCaret(0); })},
        {2300, act([this] { editor_->ReplaceAllText(editor_->WithLineEndings(convert::ToMdp(kForum, convert::Format::BBCode).text)); editor_->MoveCaret(0); })},
        {1300, act([=] { view(true); })},
    };
    steps.push_back(std::move(open));

    Step safe{L"Nothing gets lost", L"Every version is kept, so you can bring back any part of it. Close MD++ whenever you like: even unsaved text is there next time."};
    const std::size_t files = *LayerNumbered(5, Context::Writing);
    const auto history = static_cast<std::size_t>(std::ranges::find(Layers()[files].actions, L"History", [](const LayerAction& each) { return std::wstring_view(each.name); }) - Layers()[files].actions.begin());
    safe.target = [this, files, history] {
        const RECT key = layers_[ContextIndex(CurrentContext())] == files ? deck_.KeyBox(keyMap_.Key(files, history)) : RECT{};
        return IsRectEmpty(&key) ? BoxOf(deck_.Window()) : key;
    };
    safe.beats = {{0, act([=] { view(false); })}, {500, act([this] { OnCommand(kLayerFirst + 5 - 1, 0); })}};
    steps.push_back(std::move(safe));

    Step glass{L"Make it yours", L"This is real glass. View > Theme > Glass Tint sets how much shines through, and there is a light and a dark look."};
    glass.target = page;
    if (GlassTint() < kSolid) {
        constexpr int kFrames = 60;
        for (int i = 1; i <= kFrames; ++i) {
            const double way = std::sin(static_cast<double>(i) / kFrames * 2 * 3.14159265); // Clearer, firmer, and back.
            const int tint = i == kFrames ? settings_.tint : std::clamp(settings_.tint - static_cast<int>(way * 40), 5, 95);
            glass.beats.push_back({i == 1 ? 700 : 40, [this, tint] { ShowTint(tint); }, i < kFrames});
        }
    }
    steps.push_back(std::move(glass));

    steps.push_back(TourKit{*this}.End(L"You know enough to start. File > Files That Open with MD++ makes your files open here. To see this again, choose Help > Show Me Around."));
    return steps;
}

std::vector<Tour::Step> MainWindow::WordSteps() {
    const TourKit kit{*this};
    std::vector<Step> steps;

    Step keys{L"The keys you know", L"Ctrl+B, Ctrl+I and Ctrl+U do what they always did. Bold words get two stars on each side: that is how plain text says bold."};
    keys.keys = {L"Ctrl", L"B"};
    keys.target = kit.Page();
    keys.beats = {kit.Put(200, "Garden party\n\nBring a warm coat.\n"), kit.Select(1300, "warm coat"), kit.Do(700, [this] { editor_->ToggleMarks("**", "**"); })};
    steps.push_back(std::move(keys));

    Step styles{L"Styles are one key away", L"Heading 1 is in the second set of commands. Hold Alt and press 2, then the letter you see."};
    styles.keys = {L"Alt", L"2"};
    styles.target = kit.Deck();
    styles.beats = {kit.Command(300, kLayerFirst + 2 - 1), kit.Select(1200, "Garden party"), kit.Do(500, [this] { editor_->Restyle(editor::LineStyle::Heading1); })};
    steps.push_back(std::move(styles));

    Step table{L"Insert > Table, but quicker", L"On an empty line, type / and say what you want. A list shows what you will get. This works for pictures, links, letters and whole pages too."};
    table.keys = {L"/"};
    table.target = kit.Page();
    table.beats = {kit.Do(300, [this] { editor_->MoveCaret(editor_->Text().size()); editor_->InsertText("\n", {}); })};
    kit.Say(table.beats, 700, "table Who, Brings");
    steps.push_back(std::move(table));

    Step finished{L"Print view, always one key away", L"You write on this side and look at the finished page on the other. Ctrl+E goes back and forth."};
    finished.keys = {L"Ctrl", L"E"};
    finished.target = kit.Page();
    finished.beats = {kit.Page(600)};
    steps.push_back(std::move(finished));

    Step files{L"Your Word files", L"Open a .docx like any other file. Only what you change is written back, and MD++ says first if something would get lost. File > Save As makes a new one."};
    files.keys = {L"Ctrl", L"O"};
    files.target = kit.Page();
    steps.push_back(std::move(files));

    Step versions{L"No more final_final_2", L"MD++ keeps every version of what you write. History shows them side by side and brings back any part."};
    versions.keys = {L"Ctrl", L"Shift", L"H"};
    versions.target = kit.Deck();
    versions.beats = {kit.Do(200, [kit] { kit.Show(false); }), kit.Command(500, kLayerFirst + 5 - 1)};
    steps.push_back(std::move(versions));

    steps.push_back(kit.End(L"The rest is as you would expect. Not sure where something is? Press Alt+/ and type what you are looking for."));
    return steps;
}

std::vector<Tour::Step> MainWindow::NotepadSteps() {
    const TourKit kit{*this};
    std::vector<Step> steps;

    Step home{L"You are at home here", L"Tabs, encodings, line endings, search with regular expressions, huge files. And whatever was open comes back, saved or not."};
    home.target = kit.Page();
    home.beats = {kit.Put(200, "pears\napples\nplums\napples\ncherries\n", editor::Highlight::None)};
    steps.push_back(std::move(home));

    Step lines{L"Work on whole lines", L"The Lines set sorts, moves, joins, copies and trims. Alt and 4 opens it, and each command shows its letter."};
    lines.keys = {L"Alt", L"4"};
    lines.target = kit.Page();
    lines.beats = {kit.Command(300, kLayerFirst + 4 - 1), kit.Do(900, [this] { editor_->SelectAll(); }), kit.Command(700, kLineSort), kit.Do(1300, [this] { editor_->MoveCaret(0); }), kit.Command(500, kLineDuplicate), kit.Command(600, kLineMoveDown)};
    steps.push_back(std::move(lines));

    Step all{L"One box for everything", L"Alt and / finds every command, open tab, recent file, heading and line number. Nobody has to remember a menu."};
    all.keys = {L"Alt", L"/"};
    all.target = [this] { return BoxOf(finderButton_); };
    steps.push_back(std::move(all));

    Step config{L"A settings file that explains itself", L"This is a working INI file: programs read it as ever. Its comments are Markdown Plus."};
    config.target = kit.Page();
    config.beats = {kit.Put(200, "; <!--mdp-type config lang=ini mdp=1-->\n; # Game settings\n;\n; **Restart the game** after any change.\n\n[screen]\nwidth=1920\nfullscreen=1\n\n; ## Sound\n\n[sound]\nvolume=80\n")};
    steps.push_back(std::move(config));

    Step page{L"The same file, as a page", L"Ctrl+E shows the finished page of Markdown, HTML, BBCode, wikis and files like this one."};
    page.keys = {L"Ctrl", L"E"};
    page.target = kit.Page();
    page.beats = {kit.Page(500)};
    steps.push_back(std::move(page));

    Step safe{L"Backups you never think about", L"Every version of every file is kept. If another program changes an open file, MD++ asks which one you want."};
    safe.keys = {L"Ctrl", L"Shift", L"H"};
    safe.target = kit.Deck();
    safe.beats = {kit.Do(200, [kit] { kit.Show(false); }), kit.Command(400, kLayerFirst + 5 - 1)};
    steps.push_back(std::move(safe));

    steps.push_back(kit.End(L"File > Files That Open with MD++ sets which files open here, and adds Edit with MD++ to the right-click menu."));
    return steps;
}

std::vector<Tour::Step> MainWindow::WebSteps() {
    const TourKit kit{*this};
    const std::string text = "## Tea house\n\nOpen **every day**, with [a garden](https://example.org).\n\n- Green tea\n- Cake\n";
    const auto in = [&](convert::Format format) { return convert::FromMdp(text, format).text; };
    std::vector<Step> steps;

    Step post{L"A post for a forum", L"This is BBCode, the language of forums. MD++ colours it, shows it as a page and saves it as it is."};
    post.target = kit.Page();
    post.beats = {kit.Put(200, in(convert::Format::BBCode), editor::Highlight::BBCode)};
    steps.push_back(std::move(post));

    Step wiki{L"The same, for a wiki", L"MD++ translates between all of them. This is what Wikipedia uses. File > Export writes a file in any of these languages."};
    wiki.target = kit.Page();
    wiki.beats = {kit.Put(200, in(convert::Format::MediaWiki), editor::Highlight::MediaWiki)};
    steps.push_back(std::move(wiki));

    Step web{L"And for a website", L"HTML, without typing a single tag yourself."};
    web.target = kit.Page();
    web.beats = {kit.Put(200, in(convert::Format::Html), editor::Highlight::Html)};
    steps.push_back(std::move(web));

    Step hub{L"One home for all of it", L"In Markdown Plus you write it once, the short way. From here it goes anywhere."};
    hub.target = kit.Page();
    hub.beats = {kit.Put(200, text), kit.Page(2200)};
    steps.push_back(std::move(hub));

    Step say{L"Any language, just by asking", L"Type / and add the language: \"red Hello in BBCode\". Tab goes through the languages, so there is nothing to look up."};
    say.keys = {L"/"};
    say.target = kit.Page();
    say.beats = {kit.Put(200, "")};
    kit.Say(say.beats, 600, "bold Welcome in HTML");
    say.beats.push_back(kit.Do(900, [this] { editor_->InsertText("\n\n", {}); }));
    kit.Say(say.beats, 400, "red Hello in BBCode");
    steps.push_back(std::move(say));

    steps.push_back(kit.End(L"You can also learn to write these languages yourself. Each lesson takes a few minutes, and you see the result while you type."));
    return steps;
}

std::vector<Tour::Step> MainWindow::OnlyHereSteps() {
    const TourKit kit{*this};
    std::vector<Step> steps;

    Step mix{L"Languages mix in one line", L"Forum bold, wiki bold and HTML, side by side. Where one mark could mean two things, a jagged yellow line asks. Right-click it to choose."};
    mix.target = kit.Page();
    mix.beats = {kit.Put(200, "")};
    kit.Type(mix.beats, 500, "From a [b]forum[/b], from a '''wiki''', from <mark>a website</mark>.\n");
    mix.beats.push_back(kit.Page(1500));
    steps.push_back(std::move(mix));

    Step say{L"Say it, and it is there", L"Not only tables. A progress bar that fills, a calendar, a whole recipe to fill in."};
    say.keys = {L"/"};
    say.target = kit.Page();
    say.beats = {kit.Put(200, "")};
    kit.Say(say.beats, 600, "progress 70 Painting the shed");
    say.beats.push_back(kit.Page(1100));
    steps.push_back(std::move(say));

    Step draw{L"Drawings that move, in the text", L"No picture file, no program to draw with: the drawing is words in your document, and it plays right on the page."};
    draw.target = kit.Page();
    std::string drawing = "# Night walk\n";
    for (const std::string_view line : kDrawing) drawing += line;
    draw.beats = {kit.Put(200, std::move(drawing)), kit.Page(1800)};
    steps.push_back(std::move(draw));

    Step pack{L"Everything travels along", L"Pack pictures and other files into the .mdp. One file to send, and nothing is ever missing at the other end."};
    pack.target = kit.Deck();
    pack.beats = {kit.Do(200, [kit] { kit.Show(false); }), kit.Command(400, kLayerFirst + 3 - 1)};
    steps.push_back(std::move(pack));

    Step part{L"Take back one part, not everything", L"History can bring back a single paragraph from last week and leave the rest of today alone."};
    part.keys = {L"Ctrl", L"Shift", L"H"};
    part.target = kit.Deck();
    part.beats = {kit.Command(200, kLayerFirst + 5 - 1)};
    steps.push_back(std::move(part));

    Step ai{L"Write together with an AI", L"An AI app can write in the same document while you watch, and you keep or undo each change. It is off until you allow it in the AI menu."};
    ai.target = [this] { return BoxOf(window_); };
    steps.push_back(std::move(ai));

    Step learn{L"It teaches, too", L"Sixteen short courses: HTML, wiki text, JSON, drawings and more. You type, and see right away what it does."};
    learn.next = L"Start writing";
    learn.choices = {{L"Choose something to learn", {}, [this] { PostMessageW(window_, WM_COMMAND, kLearn, 0); }}};
    steps.push_back(std::move(learn));
    return steps;
}

} // namespace mdpp::ui
