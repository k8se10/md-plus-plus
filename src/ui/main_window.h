// The app window: tabs, menus, find bar and status bar around one EditorView.
#pragma once

#include <windows.h>

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "../editor/change_set.h"
#include "../editor/editor_view.h"
#include "../editor/file_watcher.h"
#include "../editor/prose.h"
#include "../editor/spell_checker.h"
#include "../convert/formats.h"
#include "../convert/markdown_variants.h"
#include "../markup/mixed.h"
#include "../editor/text_file.h"
#include "../history/recorder.h"
#include "../learn/lessons.h"
#include "../mdp/document_type.h"
#include "../mdp/version.h"
#include "../mcp/pipe.h"
#include "../mcp/protocol.h"
#include "../mdp/data_block.h"
#include "../platform/clipboard_picture.h"
#include "../platform/spelling.h"
#include "../platform/win32.h"
#include "command_deck.h"
#include "key_bubble.h"
#include "command_finder.h"
#include "command_layers.h"
#include "quick_commands.h"
#include "lesson_panel.h"
#include "mode_switch.h"
#include "picker.h"
#include "session.h"
#include "side_bar.h"
#include "settings.h"
#include "../update/update.h"
#include "tab_strip.h"
#include "title_bar.h"
#include "tour.h"
#include "web_view.h"

namespace mdpp::ui {

inline constexpr wchar_t kMainWindowClass[] = L"MDPlusPlusMainWindow";
// WM_COPYDATA id used by a second launch to hand over its files, separated by
// newlines.
inline constexpr ULONG_PTR kOpenFilesMessage = 0x4D445050, kEditFilesMessage = 0x4D445045;

inline constexpr UINT kMixedMessage = WM_APP + 9; // Languages were found in a long text.
inline constexpr UINT kUpdateMessage = WM_APP + 7; // From the thread that updates the app.
inline constexpr UINT kAiMessage = WM_APP + 4; // An AI application asks for something.

struct Findable;

class MainWindow {
public:
    explicit MainWindow(HINSTANCE instance);
    ~MainWindow();
    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool Create(int showCommand);
    void OpenFiles(const std::vector<std::wstring>& paths, bool edit = false); // Edit: not in View mode.
    void RestoreSession(); // What was open last time. Before the others.
    // Reopens work that a crash or power cut left unsaved.
    void RecoverUnsaved();
    void ShowTourIfNew(); // What is new here, for someone who has not seen it.
    int Run();
    bool WantsRestart() const { return restart_; } // Into the version just installed.

private:
    enum class AiAccess { None, Asked, Allowed, Refused };
    struct Tab {
        unsigned id = 0;
        std::wstring path; // Empty until first saved.
        std::wstring name;
        std::wstring folder; // Of the file a new document was made from.
        bool formatChosen = false; // Whether to stay in this format has been settled.
        editor::TextBuffer buffer;
        editor::TextFormat format;
        mdp::DocumentType type; // What the document says it is.
        convert::VariantGuess variant;    // Which Markdown it is written in.
        bool variantChosen = false;       // By the user.
        convert::LanguageGuess language;  // What is in it, if its name does not say.
        const editor::Language* code = nullptr;       // The same for programs, from a #! line.
        const editor::Language* chosenCode = nullptr; // By the user, if
        bool codeChosen = false;                      // they chose. Nothing then means no colours.
        editor::FileStamp stamp;    // The version on disk this text came from.
        editor::FileStamp declined; // A newer version the user chose not to load.
        std::vector<std::string> unseen; // What is in a Word or OpenOffice file but not in this text.
        std::optional<SessionTab> restore; // While loading: how it was before.
        bool alwaysReload = false; // Load what other programs write without asking.
        bool modified = false;
        bool formatChanged = false; // Encoding changed since the last save.
        bool loading = false;
        bool large = false;
        bool opened = false; // Has been loaded before; keep its mode on reload.
        bool inexact = false; // Saving would change bytes the user never touched.
        bool viewing = false; // Rendered View mode instead of the editor.
        bool editFirst = false; // Asked for while it still loads,
        std::optional<editor::FileHit> goTo; // and where to go in it.
        double viewPosition = 0;
        history::Recorder history;
        AiAccess aiAccess = AiAccess::None;
        bool aiPaused = false;
        unsigned aiMovedTo = 0;       // The document its user went on in instead.
        editor::ChangeSet aiChanges;
        std::string aiSeen;           // The text as the AI last knew it.
        bool aiKnows = false;         // It has seen or written this text at all.
        bool aiMissed = false;        // It has changed since.
        ULONGLONG aiMissedAt = 0;
        bool aiMarksStale = false;
        bool Dirty() const { return modified || formatChanged; }
    };
    struct Loaded;

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT Handle(UINT message, WPARAM w, LPARAM l);
    bool CreateControls();
    void Layout();
    void UpdateGlass(); // After the tint or theme changed.
    void ShowTint(int tint);
    void ChooseTint();
    void UpdateLook(); // Fonts and colours, after a theme or DPI change.
    void OnCommand(int id, int code);
    LRESULT OnNotify(const NMHDR& header);
    void UpdateMenu(HMENU menu);

    Tab& Current() { return *tabs_[current_]; }
    void AddTab(std::unique_ptr<Tab> tab);
    void NewTab();
    void ShowTab(std::size_t index);
    void UpdateTabLabel(std::size_t index);
    void UpdateTitle();
    void UpdateStatus();
    bool CloseTab(std::size_t index);
    bool ConfirmClose(std::size_t index);
    std::size_t IndexOf(unsigned id) const;

    void OpenTab(const std::wstring& path, std::optional<SessionTab> restore);
    void ResumeTab(const std::wstring& log, const std::wstring& path, const std::wstring& name);
    bool OwnsSession() const { return sessionReady_ && settings_.session; }
    bool KeptForNextTime(const Tab& tab) const; // Its unsaved changes are safe without a question.
    void SaveSession(bool withPositions);
    void WatchFiles();
    void StartLoading(Tab& tab, std::optional<editor::TextFormat> encoding);
    void FinishLoading(std::unique_ptr<Loaded> loaded);
    void OpenDialog();
    bool Save(std::size_t index, bool askForName);
    void Reopen(editor::Encoding encoding);
    void SetEncoding(editor::Encoding encoding);
    void SetLineEnding(editor::LineEnding ending);
    void CheckForOutsideChanges(bool ask);
    void Reload(Tab& tab); // The shown one, from disk, keeping its place.
    std::optional<std::size_t> Choose(const std::wstring& title, const std::vector<Choice>& choices);

    void RecordChanges(); // Writes what changed in the current tab to its history.
    void StartHistory(Tab& tab, const SessionTab* before);
    void OpenHistory();
    void ClearHistory();

    void Import();
    void Export();
    void OpenAsMdp(const std::wstring& name, const convert::Converted& made, bool view); // In a new tab. Says what was left out.
    void ExpandIntoMdp(bool view); // A new document made from this one, which stays as it is.
    bool MayEdit(); // Before the first change to another format: keep it, or move to MDP? False if the change must not go on here.

    void HidePackedFiles();
    // Changes the files packed in the document and inserts text at the caret, as
    // one undo step. change returns false to leave everything as it is.
    bool ChangePackedFiles(const std::function<bool(std::vector<mdp::Attachment>&)>& change, const std::string& insert);
    void AttachFile();
    bool Pack(const std::wstring& file, std::string bytes); // And puts a link to it at the caret.
    bool HoldsFiles(const Tab& tab) const;
    bool PutPictures(std::vector<platform::Picture> pictures);
    void OpenAttachments();

    Context CurrentContext() const;
    void UpdateDeck(); // Shows the active layer's commands and which of them apply here.
    bool CanRun(const LayerAction& action) const;
    bool Applies(const LayerAction& action) const;
    void RunLayerAction(std::size_t layer, std::size_t action);
    void KeysChanged();
    void MoveTab(std::size_t from, std::size_t to);
    void OpenStatusMenu(int part);
    void FindAnything();
    // Elements asked for in plain words. fromSlash: a "/" was typed for it.
    void QuickInsert(bool fromSlash);
    QuickPlace PlaceForQuick() const;
    std::vector<FinderItem> QuickItems(const std::wstring& typed, bool all);
    void RunQuick(const QuickRequest& request);
    std::vector<Findable> Findables();

    std::optional<convert::Format> PackedIn(const Tab& tab) const; // Its file is a Word or OpenOffice document; the text is MDP made from it.
    bool CanExpand(const Tab& tab) const; // Into an MDP document.
    bool IsMarkdown(const Tab& tab) const;
    bool InComments(const Tab& tab) const { return !tab.type.language.empty(); } // MDP in the comments of another language.
    void UpdateType(); // Reads it again from the current text.
    void ChooseType();
    bool HasVariant(const Tab& tab) const; // It is Markdown, but not MDP.
    void UpdateVariant();
    void ChooseVariant();
    // Languages mixed into MDP, in main_window_mixed.cpp.
    bool Mixes(const Tab& tab) const; // It is MDP, so other languages count in it.
    std::optional<std::string> WithVersion(const Tab& tab) const; // The shown text saying that it is MDP; nothing if it does.
    void ShowMixed(); // Marks where the language is a guess. For a long text a moment later.
    void PutQuestions(const std::vector<convert::MixedPart>& parts);
    void MixedOutdated() { ++mixedJob_, mixedParts_.reset(); }
    void MixedFound(unsigned job, std::unique_ptr<std::vector<convert::MixedPart>> parts);
    void OpenEditorMenu(POINT at, bool fromKeyboard);
    void ReadAs(convert::Markup language); // What the menu was opened on.
    std::wstring MixedStatus() const;      // For the caret; often empty.
    // Makes MDP of the shown tab, from whatever it is written in. It has a copy of the text,
    // so it can run on any thread and at any time.
    std::function<convert::Converted()> AsMdp(const Tab& tab) const;
    void ShowPage(std::string_view text, bool html);
    void Print(); // In View mode.
    // Programming languages, settings and what a search finds, in main_window_code.cpp.
    static constexpr UINT_PTR kFoundTimer = 14;
    void LoadLanguages();
    editor::Coloring ColoringOf(const Tab& tab) const;
    static editor::Highlight HighlightOfFormat(convert::Format format);
    void ApplyColoring();
    std::wstring CodeName(const Tab& tab) const;
    void ChooseLanguage();
    void OpenSettings();
    editor::SearchOptions FindOptions() const;
    void ShowFound();
    void ShowFoundCount(const wchar_t* note = nullptr);
    void FoundOutdated();
    // Two documents side by side, in main_window_panes.cpp.
    struct Pane {
        editor::EditorView editor; // Made when first needed.
        WebView web;
        unsigned tab = 0;          // The document in it.
        unsigned viewJob = 0;      // The page made for it last; one made for something else is dropped.
        bool viewPending = false;  // It is still being made.
        long long row = -1;        // How far it was scrolled when last seen.
    };
    struct Comparing {
        editor::Comparison result;
        std::size_t at = static_cast<std::size_t>(-1); // The difference gone to last.
        bool fresh = true;
    };
    Pane& Other() { return panes_[1 - active_]; }
    void SwitchPane();
    void ActivatePane(std::size_t pane);
    void PaneShown(); // Brings the rest of the window in line with the active pane.
    bool PreparePane(Pane& pane);
    void EachEditor(const std::function<void(editor::EditorView&)>& change);
    bool Wraps(const Tab& tab) const;
    void StartSplit(unsigned beside); // Goes to the right of the shown one.
    void EndSplit(std::size_t keep);  // Which pane stays.
    std::optional<unsigned> PickDocument(const wchar_t* question);
    void Beside();
    void Compare(unsigned with);
    void UpdateCompare(); // A moment after a change.
    void EndCompare();
    std::optional<std::size_t> DifferenceFrom(bool forward, bool here) const;
    void GoToDifference(bool forward, bool here);
    void TakeDifference();
    RECT PaneRect(std::size_t pane) const;
    RECT BetweenPanes() const;
    void LayoutPanes(const RECT& area);
    void ShowPaneBars();
    std::wstring CompareNote() const;
    void DrawPaneBar(const DRAWITEMSTRUCT& item) const;
    void ClickPaneBar(std::size_t pane);
    std::optional<LRESULT> DragBetweenPanes(UINT message, LPARAM l);
    void ScrollAlong(std::size_t from);
    LRESULT OnOtherEditor(std::size_t pane, const SCNotification& note);
    void PaneCommand(int id);
    void OpenTabMenu(POINT at);
    // Spelling, in main_window_spelling.cpp.
    static constexpr UINT kSpelledMessage = WM_APP + 13;
    bool Spells(const Tab& tab) const; // It is prose, and shown as text.
    void CheckSpelling();              // A moment after a change, and for another tab.
    void Spelled(unsigned job, std::unique_ptr<editor::SpellChecker::Places> places);
    UINT AddSuggestions(HMENU menu, std::size_t offset); // At its top. Returns how many entries.
    void NextMisspelled();
    void ChooseSpelling();
    void SpellingCommand(int id);
    // The outline and the count of words, in main_window_words.cpp.
    void UpdateOutline(); // A moment after a change, and for another tab.
    void MarkHeading();   // For every move of the caret.
    void GoToHeading(std::size_t index);
    bool Counts(const Tab& tab) const; // Its words are worth counting.
    void UpdateWords();
    std::wstring WordStatus();
    void ShowCounts();
    std::vector<std::size_t> headingLines_;
    std::optional<std::size_t> counted_; // Words in the shown text.
    // The side bar, in main_window_side.cpp.
    SideBar::Events SideEvents();
    int SideWidth(int clientWidth) const; // 0 while it is away.
    void ShowSide(bool shown);
    void OpenFolder(std::wstring path); // Empty: asks which.
    void FindInFiles();
    void OpenAt(const std::wstring& path, const editor::FileHit& hit);
    void SideCommand(int id);
    void HideEditor();
    std::optional<convert::Format> FormatOfTab(const Tab& tab) const; // By its name, or else by what is in it.
    void ShowAbout();

    // The walkthrough, in main_window_tour.cpp.
    void StartTour(std::vector<Tour::Step> steps);
    void EndTour();
    std::vector<Tour::Step> TourSteps();
    std::vector<Tour::Step> NewsSteps(int seen);
    std::vector<Tour::Step> WordSteps();
    std::vector<Tour::Step> NotepadSteps();
    std::vector<Tour::Step> WebSteps();
    std::vector<Tour::Step> OnlyHereSteps();
    struct TourKit; // What they all need.

    // Lessons, in main_window_learn.cpp.
    static constexpr UINT kLearnMessage = WM_APP + 11; // Start this one, by its number:
    static constexpr WPARAM kFirstWalk = 1000;         // a walkthrough from here on, a lesson before.
    static constexpr std::size_t kLongestLesson = 100000;
    struct Lesson {
        const learn::Course* course = nullptr;
        unsigned tab = 0, from = 0; // Its own tab, and the one to go back to.
        std::size_t at = 0;         // The task; past the last one it is over.
        std::string begin;          // The text the task began with.
        bool done = false, helped = false;
        std::wstring note;
        std::string typing;         // The answer, while it is typed for the learner,
        std::size_t typed = 0;      // and how much of it is there.
    };
    bool LessonHere() const; // In the shown tab.
    std::vector<FinderItem> LearnItems(const std::wstring& typed);
    void OpenLearn();
    void Learn(std::size_t what);
    void StartLesson(const learn::Course& course);
    void LeaveLesson();
    void KeepLesson();
    void GoToTask(std::size_t at, bool on);
    void LoadLesson(const std::string& text, std::size_t caret);
    void BeginTask();
    void TurnLesson();
    void LessonChanged();
    bool LessonTimer(UINT_PTR timer);
    void ShowLessonPage();
    void ShowAnswer();
    void TypeOn(bool all);
    void StopTyping();
    void LessonCommand(int id);
    bool LessonKey(const MSG& message);
    static editor::Coloring HighlightOfName(const std::wstring& name);

    void CheckForUpdates(bool asked); // asked: by the user, who then also hears that there is none.
    void OnUpdateNews(int kind, int value);
    void OfferUpdate();
    void StartInstalling(int version);
    void SetUpdateText(std::wstring text); // In the status bar, until the next one.
    // The other markup language a tab is written in; nothing for MDP and code.
    std::optional<convert::Format> LanguageOf(const Tab& tab) const;
    bool Expressible(convert::Format format, const LayerAction& action) const;
    void NewTabIn(convert::Format format);
    bool CanView(const Tab& tab) const;
    void ToggleView();
    void ShowActiveView(); // The editor or the rendered page, whichever the tab uses.
    void FocusActiveView();
    bool HandleShortcut(UINT key);

    // Live editing with an AI, in main_window_ai.cpp.
    void ServeAi(); // Only from the main message loop, so never while a question is open.
    mcp::Reply AnswerAi(const std::string& tool, const mcp::Json& arguments);
    mcp::Reply AiRead(Tab& tab, const std::string& lines);
    mcp::Reply AiEdit(Tab& tab, const mcp::Json& arguments);
    mcp::Reply AiOpen(const mcp::Json& arguments);
    mcp::Reply AiShow(Tab& tab, const mcp::Json& arguments);
    mcp::Reply AiRun(const std::string& command);
    std::optional<mcp::Reply> AiRefusal(Tab& tab); // Why the AI may not use this document, asking the user if need be.
    std::string TakeUserChanges(Tab& tab);         // What the user changed since the AI last looked.
    std::string AiName(const Tab& tab) const;
    void Within(Tab& tab, const std::function<void()>& work); // With this tab's text in the editor, unseen if it is not on screen.
    void AiCommand(int id);
    void AllowAi(std::size_t index);
    void UndoAi(std::optional<std::size_t> only);
    void AiChanged(Tab& tab); // Redraws after its text or marks changed.
    void NoteForAi(const SCNotification& change);
    void ShowAiMarks();
    std::size_t AiSubject() const; // The tab the AI bar is about; none if there is no bar.
    void UpdateAiBar();
    bool UserTyping() const { return GetTickCount64() - lastKey_ < 3000; }

    void ShowFindBar(bool visible);
    void RunFind(int command);
    void GoToLine();
    int Ask(const std::wstring& text, UINT flags) const;

    HINSTANCE instance_;
    HWND window_ = nullptr;
    HWND tabControl_ = nullptr;
    HWND status_ = nullptr;
    std::vector<std::wstring> statusTexts_; // On it now.
    CommandDeck deck_;
    KeyBubble bubble_;
    ULONGLONG altSince_ = 0;
    void HoldAlt(bool down);
    RECT WritingPlace() const; // Where the eye is: the caret, or the middle of the page.
    Tour tour_;
    LessonPanel lesson_;
    SideBar side_;
    std::optional<Lesson> learning_;
    bool lessonShown_ = false; // The window is laid out for it.
    unsigned tourTab_ = 0, tourFrom_ = 0; // Its own tab, and the one to go back to.
    std::size_t tourLayer_ = 0;
    bool tourGuide_ = true, tourSide_ = false; // As they were.
    ModeSwitch switch_;
    TitleBar titleBar_;
    TabStrip tabStrip_;
    KeyMap keyMap_;
    std::size_t layers_[3] = {}; // The active layer in each Context.
    bool deckVisible_ = false;
    mutable std::map<std::pair<convert::Format, const LayerAction*>, bool> expressible_; // Asked for on every caret move.
    bool altTapped_ = false; // Alt went down and nothing else happened since.
    HWND finderButton_ = nullptr;
    std::vector<std::wstring> lastFound_; // Names, newest first; offered before anything is typed.
    COLORREF lastColor_ = RGB(207, 34, 46);
    std::vector<HWND> findControls_;
    std::vector<HWND> aiControls_;
    bool aiVisible_ = false;
    std::vector<editor::EditorView::Question> questions_; // As shown, in the tab questionsIn_.
    unsigned questionsIn_ = 0;
    std::optional<convert::MixedPart> asked_; // What the editor's menu was opened on,
    std::string askedText_;                   // and its text then.
    std::wstring aiClient_; // The name it gave itself.
    bool aiEditing_ = false;
    ULONGLONG lastKey_ = 0;
    // Filled in by the thread that checks or installs. It is never waited for,
    // so it holds this and not the window.
    struct UpdateNews {
        std::mutex lock;
        update::Result result;
        std::wstring problem;
    };
    std::shared_ptr<UpdateNews> news_ = std::make_shared<UpdateNews>();
    std::wstring updateText_;
    int offered_ = 0;    // The version to ask about at a quiet moment,
    int installed_ = 0;  // and the one to restart into.
    bool updating_ = false;
    bool restart_ = false;
    HMENU menu_ = nullptr; // Shown by the title bar.
    HMENU recentMenu_ = nullptr;
    std::vector<ACCEL> keys_;
    HACCEL accelerators_ = nullptr;
    std::unique_ptr<Fonts> fonts_;
    UINT dpi_ = 96;
    bool findVisible_ = false;
    std::wstring foundNote_; // What the find bar says.
    editor::WritingOptions shownWriting_;
    bool checkingFiles_ = false;

    Settings settings_;
    platform::UniqueHandle sessionLock_; // One window owns the session.
    struct PowerNoticeCloser {
        using pointer = HPOWERNOTIFY;
        void operator()(HPOWERNOTIFY notice) const { UnregisterPowerSettingNotification(notice); }
    };
    std::unique_ptr<HPOWERNOTIFY, PowerNoticeCloser> screensNotice_; // When the PC's screens go on or off.
    bool sessionReady_ = false;
    std::wstring savedSession_;
    editor::FileWatcher watcher_;
    editor::SpellChecker speller_;
    bool spellsStarted_ = false;
    unsigned spellJob_ = 0; // Counts texts, as mixedJob_ does.
    std::optional<platform::Speller> suggester_; // For this thread.
    struct Misspelled {
        std::size_t at = 0;
        std::string word;
        std::vector<std::wstring> better;
    };
    std::optional<Misspelled> misspelled_; // What a menu was opened on.
    Pane panes_[2];
    std::size_t active_ = 0, left_ = 0; // Which of them.
    editor::EditorView* editor_ = &panes_[0].editor; // Of the active one.
    WebView* web_ = &panes_[0].web;
    bool split_ = false;    // Both are there.
    bool together_ = false; // Scrolling one scrolls the other,
    long long apart_ = 0;   // which is so many rows further.
    bool resizing_ = false;
    double splitAt_ = 0.5;
    RECT paneArea_{};
    HWND paneBars_[2] = {}; // What each shows, above it.
    std::optional<Comparing> comparing_;
    unsigned lastTab_ = 0;  // Shown before this one.
    unsigned mixedJob_ = 0; // Counts texts, so that what was found in an older one is dropped.
    bool mixedBusy_ = false, mixedAgain_ = false; // One search at a time.
    std::optional<std::vector<convert::MixedPart>> mixedParts_; // In the shown text as it is now, once found.
    unsigned viewJobs_ = 0;
    bool webFailed_ = false;
    std::wstring askedLink_; // Waiting for the user's answer.
    std::vector<std::unique_ptr<Tab>> tabs_;
    std::size_t current_ = 0;
    unsigned nextId_ = 1;
    unsigned nextUntitled_ = 1;
    std::vector<std::jthread> loaders_;
    mcp::PipeServer pipe_;
};

} // namespace mdpp::ui
