// What the walkthrough shows. It works in a tab of its own with the real commands,
// so it can never show something the app does not do. The tab goes when it ends.
#include "main_window.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../convert/formats.h"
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
    if (tour_.Running() || (!tour_.Ready() && !tour_.Create(window_, instance_))) return;
    ShowFindBar(false);
    tourFrom_ = Current().id;
    tourGuide_ = std::exchange(settings_.guide, true);
    auto tab = std::make_unique<Tab>(); // Without history: nothing of it is kept.
    tab->name = L"Welcome";
    AddTab(std::move(tab));
    tourTab_ = Current().id;
    editor_.Load({}, Current().format.lineEnding, editor::Highlight::Markdown, false);
    tourLayer_ = std::exchange(layers_[ContextIndex(Context::Writing)], 0);
    UpdateDeck();
    SetFocus(editor_.Window());
    tour_.Start(std::move(steps), [this] { EndTour(); });
}

void MainWindow::EndTour() {
    bubble_.Dismiss();
    settings_.guide = tourGuide_;
    layers_[ContextIndex(Context::Writing)] = tourLayer_;
    if (GlassTint() != settings_.tint) UpdateGlass();
    if (const std::size_t index = IndexOf(tourTab_); index < tabs_.size()) {
        ShowTab(index);
        editor_.MarkSaved();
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
std::vector<Tour::Step> MainWindow::NewsSteps(int /*seen*/) {
    std::vector<Step> steps;
    steps.push_back({L"MD++ is now Version " + std::to_wstring(MDPP_VERSION), L"See what is new. It takes half a minute."});
    return steps; // Version 1 is the first, so there is nothing newer to show yet.
}

std::vector<Tour::Step> MainWindow::TourSteps() {
    const auto ours = [this] { return IndexOf(tourTab_) == current_; }; // Should the tab be left, nothing else may be touched.
    const auto act = [ours](std::function<void()> work) { return [ours, work = std::move(work)] { if (ours()) work(); }; };
    const auto page = [this] { return BoxOf(editor_.Window()); };
    const auto bold = static_cast<std::size_t>(std::ranges::find(Layers()[0].actions, L"Bold", [](const LayerAction& each) { return std::wstring_view(each.name); }) - Layers()[0].actions.begin());
    const auto italic = static_cast<std::size_t>(std::ranges::find(Layers()[0].actions, L"Italic", [](const LayerAction& each) { return std::wstring_view(each.name); }) - Layers()[0].actions.begin());
    const auto letter = [this](std::size_t action) { return std::wstring(1, static_cast<wchar_t>(keyMap_.Key(0, action))); };
    const auto select = [this](std::string_view words) {
        editor_.MoveCaret(0);
        editor_.Find(words, {}, true);
    };
    const auto view = [this](bool on) {
        if (Current().viewing != on) ToggleView();
        SetFocus(on ? window_ : editor_.Window()); // The page is another program and would take the keys.
    };
    std::vector<Step> steps;

    steps.push_back({L"Welcome to MD++", L"Write something simple. Get something beautiful.\n\nThis is the real app, and it takes a minute or two."});
    steps.back().next = L"Show me";

    Step type{L"Just type", L"A # makes a title, a - makes a list. That is all you need to start."};
    type.target = page;
    int wait = 700;
    for (const char c : kPage) {
        type.beats.push_back({wait, act([this, c] { editor_.InsertText(std::string(1, c), {}); })});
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
        {400, act([this] { editor_.ToggleMarks("<!--mdp color=#0969da-->", "<!--/mdp-->"); })},
        {500, act([this] { bubble_.Fall(WritingPlace()); })},
    };
    steps.push_back(std::move(loud));

    Step turn{L"Your turn", L"\"first page\" is selected. Hold Alt and press the key to make it slanted."};
    turn.keys = {L"Alt", letter(italic)};
    turn.target = page;
    turn.beats = {{300, act([=, this] { select("first page"); SetFocus(editor_.Window()); })}};
    turn.done = [this, ours] { return ours() && editor_.Text().find("*first page*") != std::string_view::npos; };
    steps.push_back(std::move(turn));

    Step see{L"See it finished", L"View shows the page as others will see it. Edit takes you back."};
    see.keys = {L"Ctrl", L"E"};
    see.target = [this] { return BoxOf(Current().viewing ? editor_.Window() : switch_.Window()); };
    see.beats = {
        // If the turn before was passed over, it is done here.
        {0, act([=, this] { if (editor_.Text().find("*first page*") == std::string_view::npos) { select("first page"); editor_.ToggleMarks("*", "*"); } })},
        {1300, act([=] { view(true); })},
    };
    steps.push_back(std::move(see));

    Step what{L"What is an .mdp file?", L"MDP is short for Markdown Plus. It is a text file like the one you just wrote, but it can also hold colours, moving drawings, whole web pages and other files."};
    what.target = page;
    what.beats = {
        {200, act([=, this] { view(false); editor_.ReplaceAllText(editor_.WithLineEndings(kPlain)); editor_.MoveCaret(0); })},
        {1800, act([=] { select("green"); })},
        {500, act([this] { editor_.ToggleMarks("<!--mdp color=#2da44e-->", "<!--/mdp-->"); })},
        {900, act([this] { editor_.MoveCaret(editor_.Text().size()); })},
    };
    for (const std::string_view line : kDrawing) what.beats.push_back({220, act([this, line] { editor_.InsertText(line, {}); })});
    steps.push_back(std::move(what));

    Step plus{L"One file, all of it", L"There is nothing else to send along. Every Markdown file already works as an .mdp, and any other text editor can still open it and read the words."};
    plus.target = page;
    plus.beats = {{500, act([=] { view(true); })}};
    steps.push_back(std::move(plus));

    Step say{L"Or just say it", L"On an empty line, type / and what you want: \"table Name, Price\" or \"checklist milk, eggs\". For everything else, such as \"dark\" or \"save\", press Ctrl and P."};
    say.keys = {L"/"};
    say.target = page;
    say.beats = {{200, act([=, this] { view(false); editor_.ReplaceAllText({}); editor_.MoveCaret(0); })}};
    const auto ask = [&](const char* words, const wchar_t* same) {
        int pause = 700;
        for (const char* c = words; *c; ++c) say.beats.push_back({std::exchange(pause, 55), act([this, c] { editor_.InsertText(std::string(1, *c), {}); })});
        say.beats.push_back({900, act([this, size = std::string_view(words).size(), same] {
            const auto made = MakeQuick(UnderstandQuick(same, true)[0], {});
            const std::size_t caret = editor_.CaretOffset();
            if (caret >= size) editor_.Replace(caret - size, caret, {});
            editor_.InsertBlock(made->text, {});
        })});
    };
    ask("/table Name, Price", L"table Name, Price");
    say.beats.push_back({1000, act([this] { editor_.InsertText("\n\n", {}); })});
    ask("/checklist milk, eggs", L"checklist milk, eggs");
    say.beats.push_back({1300, act([=] { view(true); })});
    steps.push_back(std::move(say));

    Step open{L"Bring what you have", L"Forum posts, web pages, wikis, RTF, settings files: open them, keep them as they are, or turn them into one MDP that can do it all."};
    open.target = page;
    open.beats = {
        {200, act([=, this] { view(false); editor_.ReplaceAllText(editor_.WithLineEndings(kForum)); editor_.MoveCaret(0); })},
        {2300, act([this] { editor_.ReplaceAllText(editor_.WithLineEndings(convert::ToMdp(kForum, convert::Format::BBCode).text)); editor_.MoveCaret(0); })},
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

    Step end{L"That is all", L"You know enough to start. File > Files That Open with MD++ makes your files open here. To see this again, choose Help > Show Me Around."};
    end.next = L"Start writing";
    steps.push_back(std::move(end));
    return steps;
}

} // namespace mdpp::ui
