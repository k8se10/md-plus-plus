#include "main_window.h"
#include "menu_style.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <wrl/client.h>

#include <Scintilla.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <utility>

#include "../convert/native_format.h"
#include "../markdown/gfm.h"
#include "attachments_window.h"
#include "background.h"
#include "command_finder.h"
#include "command_layers.h"
#include "command_search.h"
#include "commands.h"
#include "dialog.h"
#include "field.h"
#include "file_types_window.h"
#include "glass.h"
#include "history_window.h"
#include "import_export.h"
#include "picker.h"
#include "print_window.h"
#include "resources.h"
#include "status_bar.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

using editor::Encoding;
using editor::LineEnding;
using editor::SearchResult;
using Microsoft::WRL::ComPtr;

constexpr UINT kLoadedMessage = WM_APP + 1;
constexpr UINT kFilesChangedMessage = WM_APP + 6;
constexpr UINT kAskLinkMessage = WM_APP + 5;
constexpr UINT kViewStateMessage = WM_APP + 3;
constexpr UINT kPageMadeMessage = WM_APP + 8;
constexpr UINT kSlashMessage = WM_APP + 10;
constexpr UINT_PTR kHistoryTimer = 1, kMixedTimer = 2;
constexpr UINT kMixedDelayMs = 250; // After the last key.
constexpr UINT kHistoryDelayMs = 1000; // The most typing a crash can lose.
constexpr int kTabId = 1;
constexpr int kStatusId = 2;
constexpr std::size_t kHeadSize = 2048; // Enough to read what a document says about itself.
constexpr std::size_t kLargeFile = 20 * 1024 * 1024; // No wrapping or highlighting above this.
constexpr std::size_t kQuickPage = 200 * 1024; // Another format's page is made at once up to this, and beside the window above.
constexpr int kStatusParts = 5;
constexpr std::size_t kLargeAttachment = 10 * 1024 * 1024; // Text, history and rendering all carry it.

constexpr ACCEL kKeys[] = {
    {FCONTROL | FVIRTKEY, 'N', kNew}, {FCONTROL | FVIRTKEY, 'O', kOpen}, {FCONTROL | FVIRTKEY, 'S', kSave},
    {FCONTROL | FSHIFT | FVIRTKEY, 'S', kSaveAll}, {FCONTROL | FALT | FVIRTKEY, 'S', kSaveAs}, {FCONTROL | FVIRTKEY, 'W', kClose},
    {FCONTROL | FVIRTKEY, 'F', kFind}, {FCONTROL | FVIRTKEY, 'H', kReplace}, {FVIRTKEY, VK_F3, kFindNext},
    {FSHIFT | FVIRTKEY, VK_F3, kFindPrevious}, {FCONTROL | FVIRTKEY, 'G', kGoToLine}, {FVIRTKEY, VK_F5, kReload},
    {FCONTROL | FVIRTKEY, VK_TAB, kNextTab}, {FCONTROL | FSHIFT | FVIRTKEY, VK_TAB, kPreviousTab},
    {FCONTROL | FVIRTKEY, VK_OEM_PLUS, kZoomIn}, {FCONTROL | FVIRTKEY, VK_OEM_MINUS, kZoomOut}, {FCONTROL | FVIRTKEY, '0', kZoomReset},
    {FALT | FVIRTKEY, 'Z', kWrap},
    {FCONTROL | FVIRTKEY, 'E', kToggleView},
    {FCONTROL | FVIRTKEY, 'P', kPrint},
    {FALT | FVIRTKEY, VK_OEM_2, kFindAnything}, // The / key; SlashKey finds it on other keyboards.
    {FCONTROL | FSHIFT | FVIRTKEY, 'H', kHistory},
    {FCONTROL | FVIRTKEY, VK_OEM_2, kComment}, // The / key too.
    {FCONTROL | FVIRTKEY, VK_OEM_COMMA, kSettings},
    {FCONTROL | FSHIFT | FVIRTKEY, 'F', kFindInFiles}, {FVIRTKEY, VK_F4, kNextPlace}, {FSHIFT | FVIRTKEY, VK_F4, kPreviousPlace},
    {FCONTROL | FSHIFT | FVIRTKEY, 'E', kSideBar}, {FCONTROL | FSHIFT | FVIRTKEY, 'O', kOutline}, {FVIRTKEY, VK_F7, kNextMisspelled},
    {FCONTROL | FVIRTKEY, VK_OEM_5, kBeside}, {FVIRTKEY, VK_F6, kOtherPane}, {FVIRTKEY, VK_F8, kNextDifference}, {FSHIFT | FVIRTKEY, VK_F8, kPreviousDifference}, // VK_OEM_5: the \ key.
    {FCONTROL | FSHIFT | FVIRTKEY, VK_OEM_4, kFold}, {FCONTROL | FSHIFT | FVIRTKEY, VK_OEM_6, kUnfold}, // [ and ]
    {FCONTROL | FVIRTKEY, VK_F2, kBookmark}, {FVIRTKEY, VK_F2, kNextBookmark}, {FSHIFT | FVIRTKEY, VK_F2, kPreviousBookmark},
};

// Everywhere the same. A rendered page has its own, which also work in its forms.
constexpr ACCEL kEditKeys[] = {
    {FCONTROL | FVIRTKEY, 'Z', kUndo}, {FCONTROL | FVIRTKEY, 'Y', kRedo}, {FCONTROL | FSHIFT | FVIRTKEY, 'Z', kRedo}, {FCONTROL | FVIRTKEY, 'X', kCut},
    {FCONTROL | FVIRTKEY, 'C', kCopy}, {FCONTROL | FVIRTKEY, 'V', kPaste}, {FCONTROL | FVIRTKEY, 'A', kSelectAll},
};

// Alt or Ctrl and the key that types /. On many keyboards that takes Shift, or is another key.
ACCEL SlashKey(BYTE modifier, WORD command) {
    const SHORT typed = VkKeyScanW(L'/');
    const int held = HIBYTE(typed);
    if (typed == -1 || held > 1) return {static_cast<BYTE>(modifier | FVIRTKEY), VK_OEM_2, command};
    return {static_cast<BYTE>(modifier | FVIRTKEY | (held ? FSHIFT : 0)), LOBYTE(typed), command};
}

bool SamePath(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
}

editor::TableEdit TableEditOf(int command) {
    using editor::TableEdit;
    switch (command) {
    case kTableRow: return TableEdit::AddRow;
    case kTableRowDelete: return TableEdit::DeleteRow;
    case kTableColumn: return TableEdit::AddColumn;
    case kTableColumnDelete: return TableEdit::DeleteColumn;
    case kTableLeft: return TableEdit::AlignLeft;
    case kTableCenter: return TableEdit::AlignCenter;
    case kTableRight: return TableEdit::AlignRight;
    default: return TableEdit::Tidy;
    }
}

std::wstring FileName(const std::wstring& path) { return std::filesystem::path(path).filename().wstring(); }

editor::Highlight HighlightOf(convert::Format format) {
    switch (format) {
    case convert::Format::BBCode: return editor::Highlight::BBCode;
    case convert::Format::Html: case convert::Format::Xml: return editor::Highlight::Html;
    case convert::Format::Textile: return editor::Highlight::Textile;
    case convert::Format::MediaWiki: return editor::Highlight::MediaWiki;
    case convert::Format::ReStructuredText: return editor::Highlight::ReStructuredText;
    case convert::Format::Rtf: return editor::Highlight::Rtf;
    case convert::Format::Docx: case convert::Format::Odt: return editor::Highlight::Markdown; // Edited as MDP.
    case convert::Format::PlainText: break;
    }
    return editor::Highlight::None;
}

editor::Coloring HighlightFor(const std::wstring& path, bool large) {
    std::wstring extension = std::filesystem::path(path).extension().wstring();
    CharLowerW(extension.data());
    const bool markdown = path.empty() || // New documents are MDP until saved as something else.
                          extension == L".md" || extension == L".markdown" || extension == L".mdp";
    if (large) return editor::Highlight::None;
    if (markdown) return editor::Highlight::Markdown;
    const auto format = FormatOf(path);
    if (format && *format != convert::Format::PlainText) return HighlightOf(*format);
    return editor::LanguageOfFile(platform::ToUtf8(path));
}

constexpr wchar_t kDataFiles[] = L"*.json;*.yaml;*.yml;*.ini;*.toml;*.csv"; // Never Markdown, saved or not.

constexpr convert::Format kLanguages[] = {convert::Format::BBCode, convert::Format::Html, convert::Format::Textile, convert::Format::MediaWiki, convert::Format::ReStructuredText};

// A new document can have a language before it has a file.
const std::wstring& NameOf(const auto& tab) { return tab.path.empty() ? tab.name : tab.path; }

// "Config (INI)"
std::wstring DescribeType(const mdp::DocumentType& type) {
    std::wstring name = platform::ToWide(type.type), language = platform::ToWide(type.language);
    CharUpperBuffW(name.data(), 1);
    CharUpperBuffW(language.data(), language.size() > 4 ? 1 : static_cast<DWORD>(language.size()));
    return language.empty() ? name : name + L" (" + language + L")";
}

bool IsMdp(const std::wstring& name) { return PathMatchSpecW(name.c_str(), L"*.mdp") != FALSE; }

std::wstring DescribeVersion(const mdp::DocumentType& type) {
    return type.version > mdp::kFormatVersion ? L"Markdown Plus v" + std::to_wstring(type.version) + L" (newer)" : L"Markdown Plus v" + std::to_wstring(std::max(1, type.version));
}

// "Obsidian 97%". Several may be about as likely; then what counts is that it is not GitHub's.
std::wstring DescribeVariant(const convert::VariantGuess& guess, bool chosen) {
    const convert::Variant best = guess.Best();
    const std::wstring name = platform::ToWide(convert::VariantName(best));
    if (chosen) return name + (best == convert::Variant::GitHub ? L" Markdown" : L"");
    if (guess.Percent(best) < 60 && best != convert::Variant::GitHub) return L"Extended " + std::to_wstring(100 - guess.Percent(convert::Variant::GitHub)) + L"%";
    return name + L" " + std::to_wstring(guess.Percent(best)) + L"%";
}

std::wstring WindowText(HWND window) {
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(window)), L'\0');
    GetWindowTextW(window, text.data(), static_cast<int>(text.size()) + 1);
    return text;
}

} // namespace

// Something the finder can reach.
struct Findable {
    FinderItem item;
    std::wstring words;  // Other names for it.
    int usual = 0;       // Offered before anything is typed; higher first.
    int weight = 0;      // Settles ties between equally good matches.
};

struct MainWindow::Loaded {
    unsigned id = 0;
    std::wstring error;
    editor::FileStamp stamp;
    editor::DecodedText text;
    std::vector<std::string> unseen;
};

MainWindow::MainWindow(HINSTANCE instance) : instance_(instance) {}

MainWindow::~MainWindow() {
    loaders_.clear(); // Joins them.
    if (accelerators_) DestroyAcceleratorTable(accelerators_);
    if (menu_) DestroyMenu(menu_);
}

bool MainWindow::Create(int showCommand) {
    ChooseTheme(static_cast<ThemeChoice>(settings_.theme));
    for (const std::wstring& change : settings_.keys) keyMap_.Apply(change);
    layers_[2] = *LayerNumbered(1, Context::Reading);
    layers_[1] = *LayerNumbered(4, Context::PlainText);

    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wc.lpszClassName = kMainWindowClass;
    if (!RegisterClassExW(&wc)) return false;

    keys_.assign(std::begin(kKeys), std::end(kKeys));
    *std::ranges::find(keys_, kFindAnything, &ACCEL::cmd) = SlashKey(FALT, kFindAnything);
    *std::ranges::find(keys_, kComment, &ACCEL::cmd) = SlashKey(FCONTROL, kComment);
    keys_.insert(keys_.end(), std::begin(kEditKeys), std::end(kEditKeys));
    for (char key = 'A'; key <= 'Z'; ++key) {
        if (KeyMap::Usable(key)) keys_.push_back({FALT | FVIRTKEY, static_cast<WORD>(key), static_cast<WORD>(kLayerKey + key)});
    }
    // The usual shortcuts work whichever layer is active.
    for (const char key : std::string_view("BIUK")) keys_.push_back({FCONTROL | FVIRTKEY, static_cast<WORD>(key), static_cast<WORD>(kTextKey + key)});
    // Alt+Shift alone can switch the Windows keyboard layout, so plain Alt works too.
    int lastNumber = 0;
    for (const Layer& layer : Layers()) lastNumber = std::max(lastNumber, layer.number);
    for (int number = 1; number <= lastNumber; ++number) {
        for (const int shift : {0, static_cast<int>(FSHIFT)}) {
            keys_.push_back({static_cast<BYTE>(FALT | FVIRTKEY | shift), static_cast<WORD>('0' + number), static_cast<WORD>(kLayerFirst + number - 1)});
        }
    }
    accelerators_ = CreateAcceleratorTableW(keys_.data(), static_cast<int>(keys_.size()));

    const HMENU menu = menu_ = CreateMenu();
    const auto popup = [&](const wchar_t* title, std::initializer_list<std::pair<int, const wchar_t*>> items) {
        const HMENU sub = CreatePopupMenu();
        for (const auto& [id, text] : items) {
            if (id) AppendMenuW(sub, MF_STRING, static_cast<UINT_PTR>(id), text);
            else AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
        }
        if (title) AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), title);
        return sub;
    };
    const HMENU fileMenu = popup(L"&File", {{kNew, L"&New\tCtrl+N"}, {kOpen, L"&Open...\tCtrl+O"}, {kOpenFolder, L"Open Folder in Side &Bar..."}, {0, nullptr}, {kSave, L"&Save\tCtrl+S"},
        {kSaveAs, L"Save &As...\tCtrl+Alt+S"}, {kSaveAll, L"Save A&ll\tCtrl+Shift+S"}, {kReload, L"&Reload from Disk\tF5"}, {0, nullptr},
        {kImport, L"&Import into MDP..."}, {kConvert, L"Conver&t This File to MDP"}, {kExport, L"&Export a Copy..."}, {kAttachments, L"Packe&d Files..."}, {0, nullptr},
        {kPrint, L"&Print...\tCtrl+P"}, {0, nullptr},
        {kHistory, L"&History...\tCtrl+Shift+H"}, {kKeepHistory, L"&Keep History"}, {kClearHistory, L"Clear History of This &File"}, {0, nullptr},
        {kFileTypes, L"Files That Open wit&h MD++..."}, {0, nullptr},
        {kClose, L"&Close Tab\tCtrl+W"}, {kExit, L"E&xit\tAlt+F4"}});
    recentMenu_ = CreatePopupMenu();
    const HMENU newIn = CreatePopupMenu();
    for (const convert::Format each : kLanguages) AppendMenuW(newIn, MF_STRING, static_cast<UINT_PTR>(kNewFormat) + static_cast<UINT_PTR>(each), FormatName(each).c_str());
    InsertMenuW(fileMenu, 1, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(newIn), L"Ne&w in Another Format");
    InsertMenuW(fileMenu, 3, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(recentMenu_), L"Open &Recent");
    const HMENU editMenu = popup(L"&Edit", {{kUndo, L"&Undo\tCtrl+Z"}, {kRedo, L"&Redo\tCtrl+Y"}, {0, nullptr}, {kCut, L"Cu&t\tCtrl+X"}, {kCopy, L"&Copy\tCtrl+C"},
        {kPaste, L"&Paste\tCtrl+V"}, {kSelectAll, L"Select &All\tCtrl+A"}, {0, nullptr}, {kQuick, L"&Insert by Asking..."}, {kQuickSlash, L"As&k After / on an Empty Line"}, {0, nullptr}, {kFind, L"&Find...\tCtrl+F"},
        {kReplace, L"R&eplace...\tCtrl+H"}, {kFindNext, L"Find &Next\tF3"}, {kFindPrevious, L"Find Pre&vious\tShift+F3"},
        {kFindInFiles, L"Find in F&iles...\tCtrl+Shift+F"}, {kNextPlace, L"Next Place Foun&d\tF4"}, {kPreviousPlace, L"Previous Place Found\tShift+F4"},
        {kGoToLine, L"&Go to Line...\tCtrl+G"}, {0, nullptr}, {kComment, L"Comment &Out or Back\tCtrl+/"}, {0, nullptr}, {kSettings, L"&Settings for Writing...\tCtrl+,"}});
    const HMENU bookmarks = popup(nullptr, {{kBookmark, L"&Set or Remove a Bookmark\tCtrl+F2"}, {kNextBookmark, L"&Next Bookmark\tF2"}, {kPreviousBookmark, L"&Previous Bookmark\tShift+F2"}, {kClearBookmarks, L"&Remove All Bookmarks"}});
    const HMENU spelling = popup(nullptr, {{kSpelling, L"&Check Spelling"}, {kNextMisspelled, L"&Next Misspelled Word\tF7"}, {kSpellLanguage, L"&Language of the Dictionary..."}});
    InsertMenuW(editMenu, GetMenuItemCount(editMenu) - 4, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(spelling), L"Spe&lling");
    InsertMenuW(editMenu, GetMenuItemCount(editMenu) - 4, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(bookmarks), L"Book&marks"); // Below Go to Line.
    popup(L"&View", {{kFindAnything, L"&Do Anything...\tAlt+/"}, {kToggleView, L"&Rendered View\tCtrl+E"}, {0, nullptr}, {kWrap, L"&Word Wrap\tAlt+Z"}, {kWhitespace, L"Show White&space"}, {kGuide, L"&Command Deck"}, {kSideBar, L"Side &Bar\tCtrl+Shift+E"}, {kOutline, L"O&utline\tCtrl+Shift+O"}, {kCounts, L"Word &Count..."}, {kResetKeys, L"Reset Command &Keys"}, {kAskFormats, L"Ask About &Formats Again"}, {kSession, L"Reopen Documents at Star&t"}, {kRunScripts, L"Run or Stop This Document's Scr&ipts"}, {kWebPictures, L"Always &Load Pictures from the Web"}, {0, nullptr}, {kZoomIn, L"Zoom &In\tCtrl++"},
        {kZoomOut, L"Zoom &Out\tCtrl+-"}, {kZoomReset, L"R&eset Zoom\tCtrl+0"}, {0, nullptr}, {kNextTab, L"&Next Tab\tCtrl+Tab"},
        {kPreviousTab, L"&Previous Tab\tCtrl+Shift+Tab"}});
    popup(L"AI", {{kAiConnect, L"&Let AI Apps Connect"}, {kAiHelp, L"&How to Connect an AI App..."}, {0, nullptr}, {kAiAllow, L"&Allow AI in This Document"},
        {kAiPause, L"&Pause AI"}, {kAiStop, L"&Stop AI in This Document"}, {0, nullptr}, {kAiNext, L"Show &Next AI Change"}, {kAiKeepOne, L"&Keep This AI Change"},
        {kAiUndoOne, L"&Undo This AI Change"}, {kAiKeepAll, L"Keep All AI &Changes"}, {kAiUndoAll, L"Undo All AI Chan&ges"}});
    const HMENU themes = popup(nullptr, {{kThemeSystem, L"Same as &Windows"}, {kThemeLight, L"&Light"}, {kThemeDark, L"&Dark"}, {0, nullptr}, {kGlass, L"&Glass Tint..."}});
    const HMENU folding = popup(nullptr, {{kFold, L"&Fold Here\tCtrl+Shift+["}, {kUnfold, L"&Unfold Here\tCtrl+Shift+]"}, {kFoldAll, L"Fold &All"}, {kUnfoldAll, L"Unfold A&ll"}});
    const HMENU beside = popup(nullptr, {{kBeside, L"&Side by Side\tCtrl+\\"}, {kOtherPane, L"Go to the &Other One\tF6"}, {kScrollTogether, L"Scroll Both &Together"}, {0, nullptr},
        {kCompare, L"&Compare Two Documents..."}, {kNextDifference, L"&Next Difference\tF8"}, {kPreviousDifference, L"&Previous Difference\tShift+F8"}, {kTakeDifference, L"Take the Other &Version Here"}});
    constexpr int kViewMenu = 2;
    InsertMenuW(GetSubMenu(menu, kViewMenu), 5, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(beside), L"T&wo Documents");
    InsertMenuW(GetSubMenu(menu, kViewMenu), 5, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(folding), L"F&old");
    InsertMenuW(GetSubMenu(menu, kViewMenu), 2, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(themes), L"&Theme");
    const HMENU format = popup(L"F&ormat", {{kDocumentType, L"&Document Type..."}, {kVariant, L"Which Mar&kdown Is This..."}, {kLanguage, L"Lan&guage for Colours..."}, {0, nullptr}, {kEolCrLf, L"Line Endings: &Windows (CRLF)"}, {kEolLf, L"Line Endings: &Unix (LF)"},
        {kEolCr, L"Line Endings: &Mac (CR)"}});
    popup(L"&Help", {{kLearn, L"&Learn..."}, {kTour, L"&Show Me Around"}, {0, nullptr}, {kCheckUpdates, L"&Check for Updates..."}, {kAutoUpdate, L"Check at &Every Start"}, {0, nullptr}, {kAbout, L"&About MD++"}});
    const HMENU reopen = popup(nullptr, {{kReopenUtf8, L"UTF-&8"}, {kReopenUtf16Le, L"UTF-16 &LE"}, {kReopenUtf16Be, L"UTF-16 &BE"},
        {kReopenAnsi, L"&ANSI"}});
    const HMENU encode = popup(nullptr, {{kEncodeUtf8, L"UTF-&8"}, {kEncodeUtf8Bom, L"UTF-8 with BO&M"}, {kEncodeUtf16Le, L"UTF-16 &LE"},
        {kEncodeUtf16Be, L"UTF-16 &BE"}, {kEncodeAnsi, L"&ANSI"}});
    InsertMenuW(format, 0, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(reopen), L"&Reopen with Encoding");
    InsertMenuW(format, 1, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(encode), L"&Save with Encoding");
    InsertMenuW(format, 2, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);
    const HMENU table = popup(nullptr, {{kTableRow, L"Add a &Row Below"}, {kTableColumn, L"Add a &Column to the Right"}, {kTableRowDelete, L"&Delete This Row"}, {kTableColumnDelete, L"Delete &This Column"}, {0, nullptr},
        {kTableLeft, L"Column to the &Left"}, {kTableCenter, L"Column in the &Middle"}, {kTableRight, L"Column to the Ri&ght"}, {0, nullptr}, {kTableTidy, L"Line Up the Colu&mns"}});
    InsertMenuW(format, 0, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(table), L"Ta&ble");
    InsertMenuW(format, 1, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);
    // The deck's commands are in the menu too, which screen readers can use.
    UINT place = 0;
    for (std::size_t i = 0; i < Layers().size(); ++i) {
        const Layer& layer = Layers()[i];
        if (!layer.OfferedIn(Context::Writing) || layer.OfferedIn(Context::Reading)) continue; // Files have their own menu.
        const HMENU sub = CreatePopupMenu();
        for (std::size_t j = 0; j < layer.actions.size(); ++j) {
            AppendMenuW(sub, MF_STRING, static_cast<UINT_PTR>(kLayerItem) + i * kLayerSize + j, layer.actions[j].name);
        }
        InsertMenuW(format, place++, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(sub), layer.name);
    }
    InsertMenuW(format, place, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);

    window_ = CreateWindowExW(WS_EX_ACCEPTFILES, kMainWindowClass, L"MD++", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                              CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, instance_, this);
    if (!window_) return false;
    if (!settings_.RestoreWindow(window_, showCommand)) ShowWindow(window_, showCommand);
    return true;
}

LRESULT CALLBACK MainWindow::WindowProc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        auto* self = static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->Handle(message, w, l) : DefWindowProcW(window, message, w, l);
}

bool MainWindow::CreateControls() {
    dpi_ = GetDpiForWindow(window_);
    if (!titleBar_.Create(window_, instance_, menu_, [this] { FocusActiveView(); })) return false;
    tabControl_ = tabStrip_.Create(window_, instance_, kTabId, {
        [this](std::size_t tab) { CloseTab(tab); }, [this] { NewTab(); FocusActiveView(); }, [this](std::size_t from, std::size_t to) { MoveTab(from, to); }});
    status_ = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, window_,
                              reinterpret_cast<HMENU>(static_cast<INT_PTR>(kStatusId)), instance_, nullptr);
    CommandDeck::Events events;
    events.showLayer = [this](int number) { OnCommand(kLayerFirst + number - 1, 0); };
    events.run = [this](std::size_t action) { RunLayerAction(layers_[ContextIndex(CurrentContext())], action); };
    events.assignKey = [this](std::size_t action, char key) {
        keyMap_.Assign(layers_[ContextIndex(CurrentContext())], action, key);
        KeysChanged();
    };
    events.resetKeys = [this] { OnCommand(kResetKeys, 0); };
    events.leave = [this] { FocusActiveView(); };
    finderButton_ = CreateWindowExW(0, WC_BUTTONW, L"Do anything", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | BS_OWNERDRAW, 0, 0, 0, 0, window_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(kFindAnything)), instance_, nullptr);
    if (!tabControl_ || !status_ || !deck_.Create(window_, instance_, std::move(events)) || !bubble_.Create(window_, instance_, [this] { deck_.SetAltHeld(false); }) || !switch_.Create(window_, instance_, [this] { OnCommand(kToggleView, 0); }) || !lesson_.Create(window_, instance_) || !side_.Create(window_, instance_, SideEvents()) ||
        !editor_->Create(window_, instance_)) {
        return false;
    }
    for (int i = 0; i < 2; ++i) {
        paneBars_[i] = CreateWindowExW(0, WC_BUTTONW, L"", WS_CHILD | WS_CLIPSIBLINGS | BS_OWNERDRAW, 0, 0, 0, 0, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kPaneFirst + i)), instance_, nullptr);
    }
    StyleStatusBar(status_);
    screensNotice_.reset(RegisterPowerSettingNotification(window_, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE));
    // Scintilla only accepts dropped text. Without its drop target, files
    // dropped on the text reach this window instead.
    RevokeDragDrop(editor_->Window());

    const auto add = [&](const wchar_t* type, const wchar_t* text, DWORD style, int id) {
        const HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_TABSTOP | style, 0, 0, 0, 0,
                                             window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        findControls_.push_back(control);
        return control;
    };
    const HWND find = add(WC_EDITW, L"", ES_AUTOHSCROLL, kFindText);
    add(WC_BUTTONW, L"&Next", BS_DEFPUSHBUTTON, kFindNextButton);
    add(WC_BUTTONW, L"&Previous", BS_PUSHBUTTON, kFindPreviousButton);
    add(WC_BUTTONW, L"Match &case", BS_AUTOCHECKBOX, kMatchCase);
    add(WC_BUTTONW, L"&Whole word", BS_AUTOCHECKBOX, kWholeWord);
    add(WC_BUTTONW, L"Rege&x", BS_AUTOCHECKBOX, kRegex);
    const HWND replace = add(WC_EDITW, L"", ES_AUTOHSCROLL, kReplaceText);
    add(WC_BUTTONW, L"&Replace", BS_PUSHBUTTON, kReplaceButton);
    add(WC_BUTTONW, L"Replace &all", BS_PUSHBUTTON, kReplaceAllButton);
    add(WC_BUTTONW, L"Close", BS_PUSHBUTTON, kFindClose);
    add(WC_STATICW, L"", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, kFindStatus);
    SendMessageW(find, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Find"));
    SendMessageW(replace, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Replace with"));

    const auto addAi = [&](const wchar_t* type, DWORD style, int id) {
        aiControls_.push_back(CreateWindowExW(0, type, L"", WS_CHILD | style, 0, 0, 0, 0, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr));
    };
    addAi(WC_STATICW, SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX | SS_ENDELLIPSIS, kAiText);
    addAi(WC_BUTTONW, WS_TABSTOP | BS_DEFPUSHBUTTON, kAiAllow);
    for (const int id : {kAiNext, kAiKeepAll, kAiUndoAll, kAiPause, kAiStop}) addAi(WC_BUTTONW, WS_TABSTOP | BS_PUSHBUTTON, id);

    for (const HWND control : findControls_) {
        wchar_t type[16] = {};
        GetClassNameW(control, type, ARRAYSIZE(type));
        if (_wcsicmp(type, WC_EDITW) == 0) KeepSolid(control), DressField(control);
        else if (_wcsicmp(type, WC_STATICW) == 0) DrawLabel(control);
    }
    DrawLabel(aiControls_[0]);
    LoadLanguages();
    editor_->SetWriting(shownWriting_ = settings_.writing);
    UpdateLook();
    editor_->SetWrap(settings_.wrap);
    editor_->SetShowWhitespace(settings_.whitespace);
    side_.SetFolder(settings_.folder);
    side_.Show(SideBar::Page::Files, false);
    NewTab();
    SetTimer(window_, kHistoryTimer, kHistoryDelayMs, nullptr);
    if (settings_.ai) pipe_.Start(window_, kAiMessage);
    watcher_.Start(window_, kFilesChangedMessage);
    if (settings_.updates) CheckForUpdates(false);
    return true;
}

void MainWindow::UpdateGlass() { ShowTint(settings_.tint); }

void MainWindow::ShowTint(int tint) {
    const Theme& theme = CurrentTheme();
    SetGlassTint(tint);
    ThemeFrame(window_, true);
    const bool glass = HasGlass(window_);
    if (IsWindowVisible(window_)) WakeGlass(window_);
    for (Pane& pane : panes_) {
    if (!pane.editor.Window()) continue;
    if (glass) pane.editor.SetGlass({theme.page, PageTint()}, settings_.gpu, [page = theme.page, tint = PageTint()](std::uint32_t* pixels, std::size_t count) { TintPixels(pixels, count, page, tint); });
    else pane.editor.SetSolid();
    pane.web.SetTheme(theme.dark, theme.page, glass ? PageTint() : kSolid);
    }
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

void MainWindow::ChooseTint() {
    struct State {
        MainWindow& window;
        int before;
    } state{*this, settings_.tint};
    const auto procedure = [](HWND dialog, UINT message, WPARAM w, LPARAM l) -> INT_PTR {
        constexpr int kSlider = 10, kAmount = 11;
        const auto show = [&](State& s, int tint) {
            s.window.settings_.tint = tint;
            SetDlgItemTextW(dialog, kAmount, (std::to_wstring(tint) + L"%").c_str());
            s.window.UpdateGlass();
        };
        if (message == WM_INITDIALOG) {
            SetWindowLongPtrW(dialog, DWLP_USER, l);
            auto& s = *reinterpret_cast<State*>(l);
            AddControl(dialog, WC_STATICW, L"More tint is easier to read, less shows more of what is behind.", 0, {10, 8, 230, 10}, -1);
            AddControl(dialog, WC_STATICW, L"Clear", 0, {10, 27, 24, 10}, -1);
            const HWND slider = AddControl(dialog, TRACKBAR_CLASSW, L"Tint", WS_TABSTOP | TBS_NOTICKS, {34, 24, 150, 16}, kSlider);
            AddControl(dialog, WC_STATICW, L"Solid", 0, {188, 27, 22, 10}, -1);
            AddControl(dialog, WC_STATICW, L"", SS_RIGHT, {212, 27, 28, 10}, kAmount);
            AddControl(dialog, WC_BUTTONW, L"Done", WS_TABSTOP | BS_DEFPUSHBUTTON, {136, 48, 50, 14}, IDOK);
            AddControl(dialog, WC_BUTTONW, L"Cancel", WS_TABSTOP, {190, 48, 50, 14}, IDCANCEL);
            RECT box, over; // Low in the window, so the change can be seen above it.
            GetWindowRect(dialog, &box);
            GetWindowRect(GetWindow(dialog, GW_OWNER), &over);
            SetWindowPos(dialog, nullptr, (over.left + over.right - box.right + box.left) / 2, std::max(over.top, over.bottom - (over.bottom - over.top) / 6 - (box.bottom - box.top)), 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            SendMessageW(slider, TBM_SETRANGE, FALSE, MAKELPARAM(0, kSolid));
            SendMessageW(slider, TBM_SETPAGESIZE, 0, 10);
            SendMessageW(slider, TBM_SETPOS, TRUE, s.before);
            SetDlgItemTextW(dialog, kAmount, (std::to_wstring(s.before) + L"%").c_str());
            SetFocus(slider);
            return FALSE;
        }
        auto* s = reinterpret_cast<State*>(GetWindowLongPtrW(dialog, DWLP_USER));
        if (message == WM_HSCROLL && s) {
            show(*s, static_cast<int>(SendDlgItemMessageW(dialog, kSlider, TBM_GETPOS, 0, 0)));
            return TRUE;
        }
        if (message != WM_COMMAND || !s || (LOWORD(w) != IDOK && LOWORD(w) != IDCANCEL)) return FALSE;
        if (LOWORD(w) == IDCANCEL) show(*s, s->before);
        else s->window.settings_.Save();
        EndDialog(dialog, 0);
        return TRUE;
    };
    Dialog(L"Glass Tint", 250, 70).Run(instance_, window_, procedure, &state);
}

void MainWindow::UpdateLook() {
    auto fonts = std::make_unique<Fonts>(dpi_);
    titleBar_.SetFonts(fonts.get(), dpi_);
    tabStrip_.SetFonts(fonts.get(), dpi_);
    deck_.SetFonts(fonts.get(), dpi_);
    switch_.SetFonts(fonts.get(), dpi_);
    lesson_.SetFonts(fonts.get(), dpi_);
    side_.SetFonts(fonts.get(), dpi_);
    StyleMenus(side_.Window(), fonts.get());
    SetStatusBarFonts(status_, fonts.get());
    StyleMenus(window_, fonts.get());
    StyleMenus(deck_.Window(), fonts.get());
    for (HWND control : findControls_) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(fonts->text.get()), TRUE);
        ThemeControl(control);
    }
    for (HWND control : aiControls_) SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(fonts->text.get()), TRUE);
    fonts_ = std::move(fonts); // Only now: the old ones are no longer in use.
    const Theme& theme = CurrentTheme();
    UpdateGlass();
    EachEditor([&](editor::EditorView& view) {
        ThemeControl(view.Window());
        view.ApplyTheme(theme.editor, dpi_);
    });
    if (!tabs_.empty()) ShowAiMarks();
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

void MainWindow::Layout() {
    RECT client;
    GetClientRect(window_, &client);
    const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(dpi_), 96); };
    SendMessageW(status_, WM_SIZE, 0, 0);
    RECT bar;
    GetWindowRect(status_, &bar);
    const int statusHeight = bar.bottom - bar.top;
    int parts[kStatusParts] = {0, client.right - scale(460), client.right - scale(300), client.right - scale(150), -1};
    parts[0] = std::max(0, static_cast<int>(client.right) - scale(710));
    SendMessageW(status_, SB_SETPARTS, kStatusParts, reinterpret_cast<LPARAM>(parts));

    RECT inside{0, 0, client.right, client.bottom};
    TabCtrl_AdjustRect(tabControl_, FALSE, &inside);
    const int titleHeight = titleBar_.Height(), tabHeight = std::max<int>(inside.top - scale(2), scale(34)), tabEnd = titleHeight + tabHeight;
    const int findHeight = findVisible_ ? scale(80) : 0;
    const int deckHeight = deckVisible_ ? deck_.Height() : 0, switchWidth = std::min(switch_.Width(), static_cast<int>(client.right));
    const int aiHeight = aiVisible_ ? scale(44) : 0;
    const bool lesson = LessonHere();
    const int lessonHeight = lesson ? std::min(lesson_.Height(client.right), static_cast<int>(client.bottom) / 2) : 0;
    const int editorTop = tabEnd + deckHeight + aiHeight + lessonHeight;
    const int sideWidth = SideWidth(client.right);
    const int editorWidth = lesson && !webFailed_ ? client.right / 2 - scale(1) : client.right - sideWidth; // The page is beside it.
    const int editorHeight = std::max(0, static_cast<int>(client.bottom) - editorTop - statusHeight - findHeight);
    const int finderWidth = client.right > scale(860) ? scale(210) : scale(44); // Only its icon in a narrow window.
    titleBar_.Layout();
    MoveWindow(tabControl_, 0, titleHeight, std::max(0, static_cast<int>(client.right) - switchWidth - finderWidth), tabHeight, TRUE);
    MoveWindow(finderButton_, client.right - switchWidth - finderWidth, titleHeight, finderWidth, tabHeight, TRUE);
    InvalidateRect(finderButton_, nullptr, FALSE);
    MoveWindow(switch_.Window(), client.right - switchWidth, titleHeight, switchWidth, tabHeight, TRUE);
    MoveWindow(deck_.Window(), 0, tabEnd, client.right, deckHeight, TRUE);
    if (lesson) MoveWindow(lesson_.Window(), 0, editorTop - lessonHeight, client.right, lessonHeight, TRUE);
    if (sideWidth) MoveWindow(side_.Window(), 0, editorTop, sideWidth, editorHeight, TRUE);
    if (const bool shown = GetWindowLongW(side_.Window(), GWL_STYLE) & WS_VISIBLE; shown != (sideWidth > 0)) ShowWindow(side_.Window(), sideWidth ? SW_SHOWNA : SW_HIDE);
    const RECT area{sideWidth, editorTop, client.right, editorTop + editorHeight};
    if (lesson) MoveWindow(editor_->Window(), sideWidth, editorTop, editorWidth, editorHeight, TRUE);
    else LayoutPanes(area);
    const RECT page{lesson ? editorWidth + scale(2) : sideWidth, editorTop, client.right, editorTop + editorHeight};
    if (lesson) RedrawWindow(window_, &page, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW | RDW_NOCHILDREN); // Before the see-through page covers it.
    if (lesson) web_->SetBounds(page);

    int right = client.right - scale(8);
    for (std::size_t i = aiControls_.size(); aiVisible_ && i-- > 0;) {
        const bool text = i == 0;
        if (!text && !(GetWindowLongW(aiControls_[i], GWL_STYLE) & WS_VISIBLE)) continue;
        const int left = text ? scale(12) : right - scale(88);
        MoveWindow(aiControls_[i], left, tabEnd + deckHeight + scale(8), std::max(0, right - left), scale(28), TRUE);
        right = left - scale(8);
    }

    const int gap = scale(8), row = scale(28), top = editorTop + editorHeight + gap;
    const int edit = std::clamp(static_cast<int>(client.right) - scale(520), scale(120), scale(420));
    const int widths[] = {edit, scale(80), scale(80), scale(100), scale(100), scale(70), edit, scale(80), scale(90), scale(70), 0};
    int x = gap, y = top;
    for (std::size_t i = 0; i < findControls_.size(); ++i) {
        if (GetDlgCtrlID(findControls_[i]) == kReplaceText) x = gap, y = top + row + gap;
        const int width = widths[i] ? widths[i] : std::max(0, static_cast<int>(client.right) - x - gap);
        MoveWindow(findControls_[i], x, y, width, row, TRUE);
        x += width + gap;
    }
}

LRESULT MainWindow::Handle(UINT message, WPARAM w, LPARAM l) {
    if (const auto brush = ColorControls(message, w, l)) return *brush;
    if (const auto done = DragBetweenPanes(message, l)) return *done;
    if (message != WM_SYSCOMMAND) { // Alt may belong to the deck; see below.
        if (const auto done = titleBar_.Handle(message, w, l)) return *done;
    }
    switch (message) {
    case WM_NCACTIVATE:
        // Windows makes glass solid in windows it thinks are inactive.
        return DefWindowProcW(window_, message, HasGlass(window_) ? TRUE : w, l);
    case WM_SYSCOMMAND:
        // Tapping Alt goes to the deck, where the arrow keys take over. F10 still opens the menu.
        if ((w & 0xFFF0) == SC_KEYMENU && l == 0 && deckVisible_ && GetKeyState(VK_F10) >= 0) {
            if (std::exchange(altTapped_, false)) OnCommand(kDeckFocus, 0);
            return 0;
        }
        if (const auto done = titleBar_.Handle(message, w, l)) return *done;
        break;
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(l);
        if (fonts_ && (item.hwndItem == paneBars_[0] || item.hwndItem == paneBars_[1])) return DrawPaneBar(item), TRUE;
        if (item.hwndItem != finderButton_ || !fonts_) break;
        const Theme& theme = CurrentTheme();
        const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(dpi_), 96); };
        const RECT all = item.rcItem, box{all.left + scale(4), all.top + scale(4), all.right - scale(4), all.bottom - scale(5)};
        Painter painter(item.hDC, all);
        painter.Fill(all, theme.bar);
        painter.Fill({all.left, all.bottom - 1, all.right, all.bottom}, theme.line);
        painter.Round(box, scale(7), theme.page, item.itemState & ODS_SELECTED ? theme.accent : theme.line);
        painter.Symbol(Icon::Find, {box.left + scale(8), box.top, box.left + scale(26), box.bottom}, scale(17), theme.accent, Mix(theme.accent, theme.page, 25), theme.page);
        if (box.right - box.left > scale(100)) {
            painter.Text(L"Do anything", {box.left + scale(34), box.top, box.right, box.bottom}, fonts_->text.get(), theme.text, DT_LEFT);
            painter.Text(L"Alt+/", {box.left, box.top, box.right - scale(10), box.bottom}, fonts_->caption.get(), theme.muted, DT_RIGHT);
        }
        return TRUE;
    }
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {MulDiv(560, static_cast<int>(dpi_), 96), MulDiv(360, static_cast<int>(dpi_), 96)};
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        // Only the title and find bars show the window itself.
        PAINTSTRUCT paint;
        const HDC dc = BeginPaint(window_, &paint);
        {
            const Theme& theme = CurrentTheme();
            Painter painter(dc, paint.rcPaint);
            painter.Fill(paint.rcPaint, theme.bar);
            if (paint.rcPaint.top < titleBar_.Height()) titleBar_.Paint(painter);
        }
        EndPaint(window_, &paint);
        return 0;
    }
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
        ChooseTheme(static_cast<ThemeChoice>(settings_.theme));
        UpdateLook();
        return 0;
    case WM_CREATE:
        return CreateControls() ? 0 : -1;
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) Layout();
        return 0;
    case WM_DPICHANGED: {
        dpi_ = HIWORD(w);
        UpdateLook();
        const RECT& next = *reinterpret_cast<const RECT*>(l);
        SetWindowPos(window_, nullptr, next.left, next.top, next.right - next.left, next.bottom - next.top, SWP_NOZORDER | SWP_NOACTIVATE);
        Layout();
        return 0;
    }
    case WM_POWERBROADCAST:
        // The screens went on or off. A solid editor drawn while they were off was never shown.
        if (w == PBT_POWERSETTINGCHANGE) EachEditor([](editor::EditorView& view) { InvalidateRect(view.Window(), nullptr, FALSE); });
        return TRUE;
    case WM_SETFOCUS:
        FocusActiveView();
        return 0;
    case WM_SHOWWINDOW:
        if (w && HasGlass(window_)) PostMessageW(window_, WM_NCACTIVATE, TRUE, 0); // It may open behind another window.
        break;
    case WM_ACTIVATE:
        deck_.SetAltHeld(false);
        bubble_.Dismiss();
        if (LOWORD(w) != WA_INACTIVE) PostMessageW(window_, WM_APP + 2, 0, 0);
        break;
    case WM_APP + 2:
        CheckForOutsideChanges(true);
        return 0;
    case kFilesChangedMessage: {
        GUITHREADINFO gui{sizeof gui};
        GetGUIThreadInfo(GetCurrentThreadId(), &gui);
        const bool busy = !IsWindowEnabled(window_) || gui.flags & (GUI_INMENUMODE | GUI_INMOVESIZE | GUI_POPUPMENUMODE);
        // Never in the way of typing or of another window: it is asked again within a second.
        if (!busy) CheckForOutsideChanges(GetForegroundWindow() == window_ && !UserTyping());
        return 0;
    }
    case WM_COMMAND:
        OnCommand(LOWORD(w), HIWORD(w));
        return 0;
    case WM_TIMER:
        if (LessonTimer(w)) return 0;
        if (w == kFoundTimer) {
            ShowFoundCount();
        } else if (w == kMixedTimer) {
            KillTimer(window_, kMixedTimer);
            if (!tabs_.empty()) editor_->UpdateFolds(), ShowMixed(), CheckSpelling(), UpdateCompare(), UpdateOutline(), UpdateWords();
        } else if (w == kHistoryTimer) {
            RecordChanges();
            UpdateType();
            SaveSession(false);
            WatchFiles();
            if ((offered_ || installed_) && !tour_.Running() && IsWindowEnabled(window_) && GetForegroundWindow() == window_ && !UserTyping()) OfferUpdate();
        }
        return 0;
    case WM_NOTIFY:
        return OnNotify(*reinterpret_cast<const NMHDR*>(l));
    case WM_INITMENUPOPUP:
        UpdateMenu(reinterpret_cast<HMENU>(w));
        return 0;
    case WM_CONTEXTMENU: {
        POINT at{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (reinterpret_cast<HWND>(w) == tabControl_) return OpenTabMenu(at), 0;
        if (split_ && reinterpret_cast<HWND>(w) == Other().editor.Window()) ActivatePane(1 - active_);
        if (reinterpret_cast<HWND>(w) != editor_->Window()) break;
        const bool fromKeyboard = at.x == -1 && at.y == -1;
        OpenEditorMenu(fromKeyboard ? editor_->CaretPoint() : at, fromKeyboard);
        return 0;
    }
    case WM_DROPFILES: {
        const auto drop = reinterpret_cast<HDROP>(w);
        std::vector<std::wstring> paths;
        for (UINT i = 0, count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0); i < count; ++i) {
            std::wstring path(DragQueryFileW(drop, i, nullptr, 0), L'\0');
            DragQueryFileW(drop, i, path.data(), static_cast<UINT>(path.size()) + 1);
            paths.push_back(std::move(path));
        }
        POINT at{};
        DragQueryPoint(drop, &at);
        DragFinish(drop);
        // Pictures dropped on the text go into it. Anything else is opened.
        RECT text;
        GetWindowRect(editor_->Window(), &text);
        MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&text), 2);
        if (!paths.empty() && PtInRect(&text, at) && !Current().viewing && IsMarkdown(Current()) && std::ranges::all_of(paths, platform::IsPictureFile) && MayEdit()) {
            std::vector<platform::Picture> pictures;
            for (const std::wstring& path : paths) {
                editor::ReadResult file = editor::ReadWholeFile(path);
                if (file.error.empty()) pictures.push_back({std::move(file.bytes), FileName(path)});
            }
            if (PutPictures(std::move(pictures))) return 0;
        }
        OpenFiles(paths);
        return 0;
    }
    case WM_COPYDATA: {
        const auto& data = *reinterpret_cast<const COPYDATASTRUCT*>(l);
        if ((data.dwData != kOpenFilesMessage && data.dwData != kEditFilesMessage) || !data.lpData) return FALSE;
        const std::wstring all(static_cast<const wchar_t*>(data.lpData), data.cbData / sizeof(wchar_t));
        std::vector<std::wstring> paths;
        for (std::size_t begin = 0; begin < all.size();) {
            const std::size_t end = std::min(all.find(L'\n', begin), all.size());
            if (end > begin) paths.push_back(all.substr(begin, end - begin));
            begin = end + 1;
        }
        if (IsIconic(window_)) ShowWindow(window_, SW_RESTORE);
        OpenFiles(paths, data.dwData == kEditFilesMessage);
        return TRUE;
    }
    case kSlashMessage:
        if (!tabs_.empty()) QuickInsert(true);
        return 0;
    case kViewStateMessage: // For the tests: which render is on screen.
        return Current().viewing || LessonHere() ? static_cast<LRESULT>(web_->ShownDocument()) : 0;
    case kLearnMessage:
        Learn(w);
        return 0;
    case kUpdateMessage:
        OnUpdateNews(static_cast<int>(w), static_cast<int>(l));
        return 0;
    case kAskLinkMessage: {
        const std::wstring link = std::exchange(askedLink_, {});
        if (!link.empty() && Ask(L"This document wants to open:\n\n" + link + L"\n\nIts scripts are running, so check that this is where you want to go.", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) == IDOK) web_->OpenLink(link);
        return 0;
    }
    case kLoadedMessage:
        FinishLoading(std::unique_ptr<Loaded>(reinterpret_cast<Loaded*>(l)));
        return 0;
    case kMixedMessage:
        MixedFound(static_cast<unsigned>(w), std::unique_ptr<std::vector<convert::MixedPart>>(reinterpret_cast<std::vector<convert::MixedPart>*>(l)));
        return 0;
    case kSpelledMessage:
        Spelled(static_cast<unsigned>(w), std::unique_ptr<editor::SpellChecker::Places>(reinterpret_cast<editor::SpellChecker::Places*>(l)));
        return 0;
    case kPageMadeMessage: {
        const std::unique_ptr<std::string> page(reinterpret_cast<std::string*>(l));
        const auto pane = std::ranges::find_if(panes_, [&](const Pane& each) { return each.viewPending && each.viewJob == w; });
        if (pane == std::end(panes_)) return 0; // Something else is shown by now.
        pane->viewPending = false;
        const bool other = split_ && &*pane != &panes_[active_];
        if (other) SwitchPane();
        if (page) {
            const bool focused = GetFocus() == window_;
            ShowPage(*page, false);
            if (focused) web_->Focus();
        } else {
            ToggleView();
            Ask(L"There is not enough memory to show this document as a page.", MB_OK | MB_ICONERROR);
        }
        if (other) SwitchPane();
        UpdateStatus();
        return 0;
    }
    case WM_CLOSE:
        if (!IsWindowEnabled(window_)) return 0; // A question is open, and whoever asked it goes on afterwards.
        RecordChanges();
        tour_.Stop();
        LeaveLesson();
        SaveSession(true);
        for (std::size_t i = 0; i < tabs_.size(); ++i) {
            if (!KeptForNextTime(*tabs_[i]) && !ConfirmClose(i)) return 0;
        }
        RecordChanges();
        for (auto& tab : tabs_) {
            // The user said not to save it, or it was emptied again.
            if (tab->Dirty() ? !KeptForNextTime(*tab) : tab->path.empty()) tab->history.Discard();
            else if (!tab->Dirty()) tab->history.DropLeftBehind(); // Everything was undone again.
        }
        SaveSession(false); // Again only if an answer changed something.
        settings_.SaveWindow(window_);
        settings_.Save();
        DestroyWindow(window_);
        return 0;
    case WM_QUERYENDSESSION:
        tour_.Stop();
        LeaveLesson();
        RecordChanges();
        SaveSession(true);
        for (std::size_t i = 0; i < tabs_.size(); ++i) {
            if (!KeptForNextTime(*tabs_[i]) && !ConfirmClose(i)) return FALSE;
        }
        return TRUE;
    case WM_DESTROY: {
        pipe_.Stop();
        watcher_.Stop();
        speller_.Stop();
        for (Pane& pane : panes_) pane.web.Close();
        side_.Close();
        loaders_.clear();
        MSG pending;
        while (PeekMessageW(&pending, window_, kLoadedMessage, kLoadedMessage, PM_REMOVE)) delete reinterpret_cast<Loaded*>(pending.lParam);
        while (PeekMessageW(&pending, window_, kPageMadeMessage, kPageMadeMessage, PM_REMOVE)) delete reinterpret_cast<std::string*>(pending.lParam);
        while (PeekMessageW(&pending, window_, kMixedMessage, kMixedMessage, PM_REMOVE)) delete reinterpret_cast<std::vector<convert::MixedPart>*>(pending.lParam);
        while (PeekMessageW(&pending, window_, kSpelledMessage, kSpelledMessage, PM_REMOVE)) delete reinterpret_cast<editor::SpellChecker::Places*>(pending.lParam);
        for (auto& tab : tabs_) EachEditor([&](editor::EditorView& view) { view.Forget(tab->buffer); });
        tabs_.clear();
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(window_, message, w, l);
}

namespace {

// Keys that change the text. Commands and shortcuts are checked where they run.
bool StartsChange(const MSG& message) {
    if (message.message == WM_CHAR) return message.wParam >= L' ' && message.wParam != 0x7F; // 0x7F: Ctrl+Backspace.
    if (message.message != WM_KEYDOWN) return false;
    const bool shift = GetKeyState(VK_SHIFT) < 0;
    return message.wParam == VK_BACK || message.wParam == VK_DELETE || message.wParam == VK_RETURN || message.wParam == VK_TAB ||
           message.wParam == VK_PROCESSKEY || (message.wParam == VK_INSERT && shift);
}

} // namespace

int MainWindow::Run() {
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (tour_.Handle(message) || LessonKey(message)) continue;
        ServeAi(); // On every message: one posted while a question was open is gone.
        if (message.message == WM_KEYDOWN && message.hwnd == editor_->Window()) lastKey_ = GetTickCount64();
        // Deleting the line break above packed files would damage them.
        if (message.message == WM_KEYDOWN && message.wParam == VK_DELETE && message.hwnd == editor_->Window() && editor_->CaretBeforeHidden()) continue;
        const bool down = message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN;
        if (deck_.Capturing() && down) {
            deck_.TakeKey(static_cast<UINT>(message.wParam));
            continue;
        }
        if (down) altTapped_ = message.wParam == VK_MENU;
        else if (message.message == WM_LBUTTONDOWN || message.message == WM_RBUTTONDOWN || message.message == WM_MOUSEWHEEL) altTapped_ = false, bubble_.Dismiss();
        if (message.wParam == VK_MENU && (down || message.message == WM_KEYUP || message.message == WM_SYSKEYUP)) HoldAlt(down);
        // AltGr types letters on many keyboards, and Windows reports it as Ctrl+Alt.
        const bool typing = GetKeyState(VK_RMENU) < 0 && GetKeyState(VK_CONTROL) < 0;
        const bool inSide = IsChild(side_.Window(), message.hwnd);
        if (inSide && side_.Key(message)) continue;
        const bool inFindBar = std::ranges::find(findControls_, GetFocus()) != findControls_.end() || std::ranges::find(aiControls_, GetFocus()) != aiControls_.end();
        // Scintilla and the other controls would drop these: Windows looks for a menu bar, and ours is drawn.
        if (message.message == WM_SYSCHAR && GetAncestor(message.hwnd, GA_ROOT) == window_ && (message.wParam == L' ' || titleBar_.HasMenu(static_cast<wchar_t>(message.wParam)))) {
            SendMessageW(window_, WM_SYSCOMMAND, SC_KEYMENU, static_cast<LPARAM>(message.wParam));
            continue;
        }
        const bool forFindBar = inFindBar && message.message == WM_SYSKEYDOWN && message.wParam >= 'A' && message.wParam <= 'Z'; // Its own underlined letters.
        if (!typing && !forFindBar && TranslateAcceleratorW(window_, accelerators_, &message)) continue;
        // Alt belongs to something else now: a menu, a column selection, a number for a character.
        if (down && message.wParam != VK_MENU && message.wParam != VK_SHIFT) bubble_.Dismiss();
        if (message.hwnd == editor_->Window() && !tabs_.empty() && StartsChange(message) && !MayEdit()) continue;
        if (message.hwnd == editor_->Window() && message.message == WM_KEYDOWN && message.wParam == VK_BACK && GetKeyState(VK_CONTROL) >= 0 && editor_->DeletePair()) continue;
        if (message.hwnd == editor_->Window() && message.message == WM_KEYDOWN && (message.wParam == VK_TAB || message.wParam == VK_RETURN) && GetKeyState(VK_CONTROL) >= 0 && editor_->TableKey(message.wParam, GetKeyState(VK_SHIFT) < 0)) continue;
        if ((inFindBar && IsDialogMessageW(window_, &message)) || (inSide && IsDialogMessageW(side_.Window(), &message))) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}

RECT MainWindow::WritingPlace() const {
    const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(dpi_), 96); };
    RECT area;
    GetWindowRect(editor_->Window(), &area);
    POINT at{(area.left + area.right) / 2, (area.top + area.bottom) / 2};
    if (IsWindowVisible(editor_->Window())) {
        at = editor_->CaretPoint();
        at = {std::clamp(at.x, area.left, area.right), std::clamp(at.y, area.top, area.bottom)}; // It may be scrolled away.
    }
    return {at.x - scale(6), at.y - scale(18), at.x + scale(6), at.y};
}

void MainWindow::HoldAlt(bool down) {
    if (deck_.AltHeld() == down) return; // Repeats while held.
    deck_.SetAltHeld(down);
    if (down) {
        altSince_ = GetTickCount64();
        const bool inFindBar = std::ranges::find(findControls_, GetFocus()) != findControls_.end();
        if (deckVisible_ && !inFindBar && GetKeyState(VK_CONTROL) >= 0) bubble_.Rise(WritingPlace(), deck_.TilesBox(), deck_.Color());
        return;
    }
    constexpr ULONGLONG kTap = 300;
    if (GetTickCount64() - altSince_ > kTap) altTapped_ = false; // Held and let go: nothing was wanted.
    bubble_.Fall(WritingPlace());
}

int MainWindow::Ask(const std::wstring& text, UINT flags) const { return ShowMessage(window_, instance_, text, flags); }

// --- Tabs -----------------------------------------------------------------

editor::Coloring MainWindow::HighlightOfName(const std::wstring& name) { return HighlightFor(name, false); }
editor::Highlight MainWindow::HighlightOfFormat(convert::Format format) { return HighlightOf(format); }

std::size_t MainWindow::IndexOf(unsigned id) const {
    const auto it = std::ranges::find_if(tabs_, [&](const auto& tab) { return tab->id == id; });
    return static_cast<std::size_t>(it - tabs_.begin());
}

void MainWindow::AddTab(std::unique_ptr<Tab> tab) {
    tab->id = nextId_++;
    tab->buffer = editor_->CreateBuffer(0);
    TCITEMW item{TCIF_TEXT};
    item.pszText = tab->name.data();
    TabCtrl_InsertItem(tabControl_, static_cast<int>(tabs_.size()), &item);
    tabs_.push_back(std::move(tab));
    ShowTab(tabs_.size() - 1);
}

void MainWindow::NewTab() {
    auto tab = std::make_unique<Tab>();
    tab->name = L"new " + std::to_wstring(nextUntitled_++);
    AddTab(std::move(tab));
    editor_->Load({}, Current().format.lineEnding, editor::Highlight::Markdown, false);
    if (settings_.history) Current().history.StartUntitled();
}

void MainWindow::NewTabIn(convert::Format format) {
    NewTab();
    Current().name += FormatExtension(format);
    editor_->SetHighlight(HighlightOf(format));
    UpdateTabLabel(current_);
    ShowTab(current_);
}

void MainWindow::ShowTab(std::size_t index) {
    const unsigned id = tabs_[index]->id;
    if (split_ && Other().tab == id) return ActivatePane(1 - active_);
    if (unsigned& shown = panes_[active_].tab; shown != id) {
        EndCompare(); // It was with the one that goes.
        lastTab_ = shown;
        RecordChanges();
        shown = id;
    } else {
        RecordChanges();
    }
    current_ = index;
    if (split_) ShowPaneBars();
    TabCtrl_SetCurSel(tabControl_, static_cast<int>(index));
    editor_->Show(Current().buffer);
    editor_->SetWrap(Wraps(Current()));
    ShowActiveView();
    UpdateTitle();
    UpdateStatus();
    UpdateAiBar();
    if (Current().alwaysReload) PostMessageW(window_, kFilesChangedMessage, 0, 0);
}

void MainWindow::MoveTab(std::size_t from, std::size_t to) {
    const unsigned shown = Current().id;
    if (from < to) std::rotate(tabs_.begin() + static_cast<std::ptrdiff_t>(from), tabs_.begin() + static_cast<std::ptrdiff_t>(from) + 1, tabs_.begin() + static_cast<std::ptrdiff_t>(to) + 1);
    else std::rotate(tabs_.begin() + static_cast<std::ptrdiff_t>(to), tabs_.begin() + static_cast<std::ptrdiff_t>(from), tabs_.begin() + static_cast<std::ptrdiff_t>(from) + 1);
    current_ = IndexOf(shown);
    if (split_) tabStrip_.SetBeside(static_cast<int>(IndexOf(Other().tab)));
    for (std::size_t i = std::min(from, to); i <= std::max(from, to); ++i) UpdateTabLabel(i);
    TabCtrl_SetCurSel(tabControl_, static_cast<int>(current_));
}

// The parts of the status bar that describe the file also change it.
void MainWindow::OpenStatusMenu(int part) {
    constexpr int kWordsPart = 0, kFormatPart = 2, kEndingPart = 3, kEncodingPart = 4;
    if (part == kWordsPart) return counted_ ? ShowCounts() : void();
    const HMENU menu = CreatePopupMenu();
    const bool packed = PackedIn(Current()).has_value();
    const auto add = [&](int id, const wchar_t* text) { AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(id), text); };
    if (part == kFormatPart) {
        add(kToggleView, L"&Rendered View");
        if (!packed) add(kDocumentType, L"&Document Type...");
        if (HasVariant(Current())) add(kVariant, L"&Which Markdown...");
        if (!packed) add(kLanguage, L"&Language for Colours...");
        add(kConvert, L"Conver&t This File to MDP");
        add(kExport, L"&Export a Copy...");
    } else if (packed) { // It has no encoding or line endings.
    } else if (part == kEndingPart) {
        add(kEolCrLf, L"&Windows (CRLF)");
        add(kEolLf, L"&Unix (LF)");
        add(kEolCr, L"&Mac (CR)");
    } else if (part == kEncodingPart) {
        add(kEncodeUtf8, L"UTF-&8");
        add(kEncodeUtf8Bom, L"UTF-8 with BO&M");
        add(kEncodeUtf16Le, L"UTF-16 &LE");
        add(kEncodeUtf16Be, L"UTF-16 &BE");
        add(kEncodeAnsi, L"&ANSI");
    }
    RECT box{};
    SendMessageW(status_, SB_GETRECT, static_cast<WPARAM>(part), reinterpret_cast<LPARAM>(&box));
    MapWindowPoints(status_, nullptr, reinterpret_cast<POINT*>(&box), 2);
    if (GetMenuItemCount(menu) > 0) TrackPopupMenu(menu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, box.left, box.top, 0, window_, nullptr);
    DestroyMenu(menu);
}

void MainWindow::UpdateTabLabel(std::size_t index) {
    const Tab& tab = *tabs_[index];
    std::wstring label = (tab.Dirty() ? L"* " : L"") + tab.name;
    // A lone & would underline the next letter.
    for (std::size_t at = 0; (at = label.find(L'&', at)) != std::wstring::npos; at += 2) label.insert(at, 1, L'&');
    TCITEMW item{TCIF_TEXT};
    item.pszText = label.data();
    TabCtrl_SetItem(tabControl_, static_cast<int>(index), &item);
    if (split_) ShowPaneBars();
    if (index == current_) UpdateTitle();
}

void MainWindow::UpdateTitle() {
    const Tab& tab = Current();
    SetWindowTextW(window_, ((tab.Dirty() ? L"* " : L"") + (tab.path.empty() ? tab.name : tab.path) + L" - MD++").c_str());
    side_.Mark(tab.path);
    titleBar_.SetDocument((tab.Dirty() ? L"\x25CF  " : L"") + tab.name, tab.path.empty() ? L"" : std::filesystem::path(tab.path).parent_path().wstring());
}

void MainWindow::UpdateStatus() {
    const Tab& tab = Current();
    const editor::CaretInfo caret = editor_->Caret();
    std::wstring position = L"Line " + std::to_wstring(caret.line) + L", column " + std::to_wstring(caret.column);
    if (caret.selected) position += L" (" + std::to_wstring(caret.selected) + (caret.inBytes ? L" bytes)" : L" selected)");
    const std::wstring texts[kStatusParts] = {
        !updateText_.empty() ? updateText_ : tab.loading ? L"Loading..." : panes_[active_].viewPending ? L"Making the page..." : tab.viewing ? (WordStatus().empty() ? L"Viewing" : L"Viewing, " + WordStatus()) + L". Press Ctrl+E to edit." : tab.inexact ? L"Read-only: some bytes are not valid in this encoding" : editor_->ReadOnly() ? L"Read-only"
            : PackedIn(tab) && !tab.unseen.empty() ? L"Not shown, but kept when you save: " + platform::ToWide(tab.unseen[0]) + (tab.unseen.size() > 1 ? L" and more" : L"")
            : LanguageOf(tab) ? L"Alt+/, mdp: turn into MDP" : MixedStatus().empty() ? WordStatus() : MixedStatus(),
        tab.viewing ? L"" : position,
        !tab.type.type.empty() ? DescribeType(tab.type) : IsMdp(NameOf(tab)) && IsMarkdown(tab) ? DescribeVersion(tab.type) : PackedIn(tab) ? FormatName(*PackedIn(tab)) : HasVariant(tab) ? DescribeVariant(tab.variant, tab.variantChosen) : IsMarkdown(tab) ? L"Markdown" : tab.language.format ? FormatName(*tab.language.format) + L" " + std::to_wstring(tab.language.percent) + L"%" : !CodeName(tab).empty() ? CodeName(tab) : FormatOfTab(tab) ? FormatName(*FormatOfTab(tab)) : L"Plain text",
        PackedIn(tab) ? std::wstring() : editor::DescribeLineEnding(tab.format),
        PackedIn(tab) ? std::wstring() : editor::DescribeEncoding(tab.format)};
    statusTexts_.resize(kStatusParts);
    for (int i = 0; i < kStatusParts; ++i) { // Each one is drawn at once, and most stay the same from key to key.
        if (statusTexts_[i] != texts[i]) SendMessageW(status_, SB_SETTEXTW, i, reinterpret_cast<LPARAM>((statusTexts_[i] = texts[i]).c_str()));
    }
}

bool MainWindow::ConfirmClose(std::size_t index) {
    if (!tabs_[index]->Dirty()) return true;
    ShowTab(index);
    const int answer = Ask(L"Save changes to " + tabs_[index]->name + L"?", MB_YESNOCANCEL | MB_ICONWARNING);
    return answer == IDNO || (answer == IDYES && Save(index, false));
}

bool MainWindow::CloseTab(std::size_t index) {
    if (learning_ && tabs_[index]->id == learning_->tab) {
        LeaveLesson(); // Nothing of it is kept, so there is nothing to ask.
        return true;
    }
    if (!ConfirmClose(index)) return false;
    RecordChanges();
    if (const unsigned id = tabs_[index]->id; split_ && (panes_[0].tab == id || panes_[1].tab == id)) EndSplit(panes_[0].tab == id ? 1 : 0); // The other one gets all the room.
    if (tabs_[index]->Dirty()) tabs_[index]->history.Discard();
    else tabs_[index]->history.DropLeftBehind(); // Everything was undone again.
    if (tabs_.size() == 1) {
        if (tabs_[0]->path.empty() && !tabs_[0]->Dirty() && editor_->Text().empty()) return true;
        NewTab();
    }
    const std::size_t next = index < current_ ? current_ - 1 : current_ == index ? (index + 1 < tabs_.size() ? index : index - 1) : current_;
    std::unique_ptr<Tab> closing = std::move(tabs_[index]);
    if (index == current_) editor_->Forget(closing->buffer);
    tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(index));
    TabCtrl_DeleteItem(tabControl_, static_cast<int>(index));
    ShowTab(next);
    return true;
}

// --- Files ----------------------------------------------------------------

void MainWindow::OpenFiles(const std::vector<std::wstring>& paths, bool edit) {
    for (const std::wstring& given : paths) {
        std::error_code error;
        const std::wstring path = std::filesystem::absolute(given, error).wstring();
        if (std::filesystem::is_directory(path, error)) {
            OpenFolder(path);
            continue;
        }
        const auto open = std::ranges::find_if(tabs_, [&](const auto& tab) { return SamePath(tab->path, path); });
        if (open != tabs_.end()) {
            ShowTab(static_cast<std::size_t>(open - tabs_.begin()));
            if (edit && Current().viewing) ToggleView();
        } else {
            OpenTab(path, {});
        }
        Current().editFirst = edit && Current().loading;
    }
}

void MainWindow::OpenTab(const std::wstring& path, std::optional<SessionTab> restore) {
    // An untouched empty tab is replaced instead of left behind.
    const bool reuse = tabs_.size() == 1 && Current().path.empty() && !Current().Dirty() && !Current().loading && editor_->Text().empty();
    auto tab = std::make_unique<Tab>();
    tab->path = path;
    tab->name = FileName(path);
    tab->restore = std::move(restore);
    AddTab(std::move(tab));
    if (reuse) CloseTab(0);
    StartLoading(Current(), std::nullopt);
}

// --- Session ---------------------------------------------------------------

namespace {

std::wstring SessionFile() { return platform::LocalFolder() + L"\\session.ini"; }

} // namespace

void MainWindow::RestoreSession() {
    sessionLock_ = platform::UniqueHandle(CreateFileW((platform::LocalFolder() + L"\\session.lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr));
    if (sessionLock_.get() == INVALID_HANDLE_VALUE) return; // Another window has it. This one asks before closing.
    sessionReady_ = true;
    if (!settings_.session) return;
    unsigned shown = 0;
    for (const SessionTab& tab : ReadSession(platform::ToWide(editor::ReadWholeFile(SessionFile()).bytes))) {
        if (tab.path.empty()) ResumeTab(tab.log, {}, tab.name);
        else if (editor::StampOf(tab.path).exists) OpenTab(tab.path, tab); // One that is gone but has unsaved text comes back in RecoverUnsaved.
        else continue;
        if (tab.current) shown = Current().id;
        if (tab.path.empty() && !Current().loading) editor_->SetBookmarks(tab.bookmarks), editor_->MoveCaret(std::min(tab.caret, editor_->Text().size()));
    }
    if (const std::size_t index = IndexOf(shown); index < tabs_.size()) ShowTab(index);
}

bool MainWindow::KeptForNextTime(const Tab& tab) const {
    if (!tab.Dirty()) return true;
    if (!OwnsSession() || !settings_.history || tab.large || tab.inexact || !tab.history.Unsaved()) return false;
    // An encoding chosen but not saved yet is not in the history.
    return tab.path.empty() ? tab.format.SameEncoding(editor::TextFormat{}) : !tab.formatChanged;
}

void MainWindow::SaveSession(bool withPositions) {
    if (!OwnsSession()) return;
    std::vector<SessionTab> open;
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        const Tab& tab = *tabs_[i];
        SessionTab entry;
        if (tab.restore) entry = *tab.restore; // Not loaded yet.
        else if (const bool other = split_ && Other().tab == tab.id; other) entry = {tab.path, tab.path.empty() ? tab.history.File() : L"", tab.name, tab.stamp, Other().editor.CaretOffset(), tab.viewPosition, tab.viewing || tab.loading, false, Other().editor.Bookmarks()};
        else entry = {tab.path, tab.path.empty() ? tab.history.File() : L"", tab.name, tab.stamp, i == current_ ? editor_->CaretOffset() : tab.buffer.Caret(), tab.viewPosition, tab.viewing || tab.loading, false, i == current_ ? editor_->Bookmarks() : tab.buffer.Bookmarks()};
        entry.path = tab.path;
        entry.name = tab.name;
        entry.current = i == current_;
        if (entry.path.empty() && (entry.log.empty() || !tab.Dirty())) continue;
        open.push_back(std::move(entry));
    }
    const std::wstring all = WriteSession(open);
    for (SessionTab& entry : open) entry.caret = 0, entry.viewPosition = 0;
    const std::wstring without = WriteSession(open);
    if (!withPositions && without == savedSession_) return; // Moving the caret is not worth a write every second.
    if (editor::WriteFileAtomically(SessionFile(), platform::ToUtf8(all)).empty()) savedSession_ = without;
}

namespace {

// The container of old Word files, and of new ones with a password.
bool IsOldOffice(std::string_view file) { return file.starts_with("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1"); }

std::wstring WhyUnreadable(std::string_view file, convert::Format packed) {
    if (file.size() > kLargeFile) return L"Word and OpenOffice files over 20 MB cannot be opened.";
    if (convert::CanRead(file, packed)) return {};
    return IsOldOffice(file) ? L"It is protected with a password, or it is an old Word document (.doc) under a new name. MD++ cannot read either."
                             : L"It is damaged, protected with a password, or not a document that " + FormatName(packed) + L" would open.";
}

} // namespace

void MainWindow::StartLoading(Tab& tab, std::optional<editor::TextFormat> encoding) {
    tab.loading = true;
    editor_->SetReadOnly(true);
    UpdateStatus();
    loaders_.emplace_back([window = window_, id = tab.id, path = tab.path, encoding, packed = PackedIn(tab)] {
        auto loaded = std::make_unique<Loaded>();
        loaded->id = id;
        try {
            editor::ReadResult file = editor::ReadWholeFile(path);
            loaded->error = file.error;
            loaded->stamp = file.stamp;
            if (!file.error.empty()) {
                // Said when it arrives.
            } else if (packed) {
                loaded->error = WhyUnreadable(file.bytes, *packed);
                if (loaded->error.empty()) {
                    convert::Converted made = convert::ToMdp(file.bytes, *packed);
                    loaded->text.utf8 = std::move(made.text);
                    loaded->text.format.lineEnding = LineEnding::Lf;
                    loaded->unseen = std::move(made.simplified);
                }
            } else if (IsOldOffice(file.bytes) && PathMatchSpecW(path.c_str(), L"*.doc;*.dot")) {
                loaded->error = L"This is a document of an old Word (.doc). MD++ reads .docx: open it in Word or LibreOffice and save it as that first.";
            } else {
                loaded->text = editor::Decode(file.bytes, encoding);
            }
        } catch (const std::bad_alloc&) {
            loaded->error = L"Not enough memory.";
        }
        if (PostMessageW(window, kLoadedMessage, 0, reinterpret_cast<LPARAM>(loaded.get()))) loaded.release();
    });
}

void MainWindow::FinishLoading(std::unique_ptr<Loaded> loaded) {
    const std::size_t index = IndexOf(loaded->id);
    if (index == tabs_.size()) return; // Closed while loading.
    Tab& tab = *tabs_[index];
    const std::size_t before = current_;
    tab.loading = false;
    const std::optional<SessionTab> restore = std::exchange(tab.restore, std::nullopt);
    if (!loaded->error.empty()) {
        ShowTab(index);
        Ask(L"Could not open " + tab.path + L"\n\n" + loaded->error, MB_OK | MB_ICONERROR);
        settings_.RemoveRecentFile(tab.path);
        if (!tab.stamp.exists) CloseTab(index); // Never loaded: nothing to keep.
        else editor_->SetReadOnly(tab.inexact);
        return;
    }
    if (index != before) ShowTab(index);
    tab.format = loaded->text.format;
    tab.stamp = loaded->stamp;
    tab.inexact = !loaded->text.exact;
    tab.large = loaded->text.utf8.size() > kLargeFile;
    tab.formatChanged = false;
    tab.unseen = std::move(loaded->unseen);
    editor_->SetWrap(Wraps(tab));
    editor_->Load(loaded->text.utf8, tab.format.lineEnding, HighlightFor(tab.path, tab.large), tab.inexact);
    HidePackedFiles();
    tab.aiChanges.Clear(); // Those were changes to another text.
    ShowAiMarks();
    tab.modified = false;
    if (!restore) settings_.AddRecentFile(tab.path);
    tab.type = {};
    tab.language = {};
    tab.code = tab.large ? nullptr : editor::LanguageOfFirstLine(editor_->Head(kHeadSize));
    if (const std::filesystem::path name(tab.path); !tab.large && !tab.code && (!name.has_extension() || PathMatchSpecW(tab.path.c_str(), L"*.txt"))) {
        constexpr int kSure = 90;
        const convert::LanguageGuess guess = convert::GuessLanguage(editor_->Text());
        if (guess.percent >= kSure && (guess.markdown || guess.format)) {
            tab.language = guess;
        }
    }
    UpdateType();
    editor_->SetHighlight(ColoringOf(tab));
    UpdateVariant();
    // A file that only looks like Markdown is still a text file first.
    if (!tab.opened) tab.viewing = !tab.editFirst && !tab.language.markdown && (IsMarkdown(tab) || InComments(tab)) && CanView(tab);
    if (restore) {
        tab.viewing = !tab.editFirst && restore->viewing && CanView(tab);
        tab.viewPosition = restore->viewPosition;
    }
    tab.opened = true;
    tab.editFirst = false;
    ShowActiveView();
    StartHistory(tab, restore ? &*restore : nullptr);
    if (restore) editor_->SetBookmarks(restore->bookmarks), editor_->MoveCaret(std::min(restore->caret, editor_->Text().size()));
    if (const auto place = std::exchange(tab.goTo, std::nullopt); place && !tab.viewing) editor_->SelectPlace(place->line, place->column, place->size);
    if (index != before) ShowTab(before);
    UpdateTabLabel(index);
    UpdateStatus();
    UpdateCompare();
}

void MainWindow::OpenDialog() {
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return;
    const COMDLG_FILTERSPEC filters[] = {{L"All files", L"*.*"}, {L"MDP and Markdown", L"*.mdp;*.md;*.markdown"}, {L"Word, OpenOffice and Rich Text", L"*.docx;*.docm;*.dotx;*.dotm;*.odt;*.ott;*.rtf"}};
    dialog->SetFileTypes(static_cast<UINT>(std::size(filters)), filters);
    dialog->SetOptions(FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
    ComPtr<IShellItemArray> items;
    if (dialog->Show(window_) != S_OK || FAILED(dialog->GetResults(&items))) return;
    DWORD count = 0;
    items->GetCount(&count);
    std::vector<std::wstring> paths;
    for (DWORD i = 0; i < count; ++i) {
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        if (SUCCEEDED(items->GetItemAt(i, &item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) paths.emplace_back(path);
        CoTaskMemFree(path);
    }
    OpenFiles(paths);
}

namespace {

std::wstring AsList(const std::vector<std::string>& items) {
    std::wstring list;
    for (const std::string& each : items) list += L"\n- " + platform::ToWide(each);
    return list;
}

// MDP in another format, or as it is. Lists all that was lost on the way.
convert::Converted Written(convert::Converted mdp, std::optional<convert::Format> to) {
    if (!to) return mdp;
    convert::Converted written = convert::FromMdp(mdp.text, *to);
    written.simplified.insert(written.simplified.begin(), mdp.simplified.begin(), mdp.simplified.end());
    return written;
}

} // namespace

bool MainWindow::Save(std::size_t index, bool askForName) {
    if (index != current_) ShowTab(index);
    Tab& tab = *tabs_[index];
    if (tab.loading) return false;
    std::wstring path = tab.path;
    if (path.empty() || askForName) {
        ComPtr<IFileSaveDialog> dialog;
        if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return false;
        OfferFormats(*dialog.Get(), tab.name, tab.path.empty());
        ComPtr<IShellItem> beside; // Next to the file it was made from.
        if (tab.path.empty() && !tab.folder.empty() && SUCCEEDED(SHCreateItemFromParsingName(tab.folder.c_str(), nullptr, IID_PPV_ARGS(&beside)))) dialog->SetFolder(beside.Get());
        ComPtr<IShellItem> item;
        PWSTR chosen = nullptr;
        if (dialog->Show(window_) != S_OK || FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &chosen))) return false;
        path = chosen;
        CoTaskMemFree(chosen);
        const bool elsewhere = std::ranges::any_of(tabs_, [&](const auto& other) { return other.get() != &tab && SamePath(other->path, path); });
        if (elsewhere) {
            Ask(path + L" is open in another tab. Close it first.", MB_OK | MB_ICONWARNING);
            return false;
        }
    }
    const bool sameFile = SamePath(path, tab.path);
    // A name in another markup language can mean two things, so ask.
    Tab target;
    target.path = path;
    const auto packedFrom = PackedIn(tab), packedTo = PackedIn(target);
    const auto from = LanguageOf(tab), to = packedFrom ? FormatOf(path) : LanguageOf(target);
    bool sameKind = false; // Templates and files with macros also say inside that they are.
    if (packedTo) {
        std::wstring kind = std::filesystem::path(path).extension().wstring(), now = std::filesystem::path(tab.path).extension().wstring();
        CharLowerW(kind.data());
        CharLowerW(now.data());
        sameKind = kind == now;
        if (!sameKind && kind != FormatExtension(*packedTo)) {
            Ask(L"MD++ writes new " + FormatName(*packedTo) + L" documents as " + FormatExtension(*packedTo) + L", not " + kind + L".", MB_OK | MB_ICONINFORMATION);
            return false;
        }
    }
    if (!sameFile) UpdateVariant();
    const bool variant = HasVariant(tab) && tab.variant.Best() != convert::Variant::GitHub; // Has marks that MDP does not.
    const bool changesLanguage = !sameFile && !tab.large && (from || IsMarkdown(tab)) && (to || IsMarkdown(target)) && (from != to || (variant && !HasVariant(target)));
    bool converted = false;
    if (packedFrom && !packedTo) { // The text is MDP already.
        const unsigned id = tab.id;
        auto made = Meanwhile(window_, instance_, L"Converting " + tab.name + L"...", [work = AsMdp(tab), to] { return Written(work(), to); });
        if (!made || Current().id != id) return false;
        if (!made->simplified.empty() && Ask(FileName(path) + L" will not have everything that is in " + tab.name + L":\n" + AsList(made->simplified) + L"\n\nSave it anyway? " + tab.name + L" itself stays as it is.",
                                             MB_OKCANCEL | MB_ICONWARNING) != IDOK) {
            return false;
        }
        if (to) {
            RecordChanges();
            editor_->ReplaceAllText(made->text, tab.format.lineEnding);
            converted = true;
        }
    } else if (changesLanguage && !packedTo) {
        auto made = Meanwhile(window_, instance_, L"Converting " + tab.name + L"...", [work = AsMdp(tab), to] { return Written(work(), to); });
        if (!made || Current().id != tab.id) return false;
        const convert::Converted text = std::move(*made);
        const std::wstring now = from ? FormatName(*from) : variant ? platform::ToWide(convert::VariantName(tab.variant.Best())) + L" Markdown" : L"MDP", next = to ? FormatName(*to) : L"MDP";
        std::wstring question = L"This document is written in " + now + L". Convert it to " + next + L"?\n\nNo saves the text exactly as it is.";
        if (!text.simplified.empty()) {
            question += L"\n\n" + next + L" cannot hold everything:\n";
            for (const std::string& each : text.simplified) question += L"\n- " + platform::ToWide(each);
        }
        const int answer = Ask(question, MB_YESNOCANCEL | MB_ICONQUESTION);
        if (answer != IDYES && answer != IDNO) return false;
        if (answer == IDYES) {
            RecordChanges();
            editor_->ReplaceAllText(text.text, tab.format.lineEnding);
            converted = true;
        }
    }
    bool stated = false;
    const auto giveUp = [&] { // The document goes back to what it was.
        if (stated) editor_->Undo();
        if (converted) editor_->Undo();
        return false;
    };
    if (sameFile && tab.inexact &&
        Ask(tab.name + L" has bytes that are not valid " + editor::DescribeEncoding(tab.format) + L". Saving will change them.\n\nSave anyway?",
            MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return false;
    }
    if (sameFile && tab.stamp.exists) {
        const editor::FileStamp now = editor::StampOf(path);
        if (now.exists && !(now == tab.stamp) &&
            Ask(tab.name + L" was changed by another program. Replace it with your version?", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
            tab.declined = now;
            return false;
        }
    }
    std::optional<std::string> packed; // The file, if it is not text.
    std::optional<std::string> reread; // What is in it as text, where that may not be what is here.
    if (packedTo) {
        RecordChanges();
        struct Made {
            convert::Converted file;
            std::string text;
        };
        const unsigned id = tab.id;
        const std::wstring name = FormatName(*packedTo);
        auto made = Meanwhile(window_, instance_, L"Saving " + FileName(path) + L"...", [work = AsMdp(tab), to = *packedTo, into = sameKind ? tab.path : std::wstring()] {
            Made result;
            convert::Converted mdp = work();
            const editor::ReadResult before = into.empty() ? editor::ReadResult{} : editor::ReadWholeFile(into);
            // Into the file as it is, so that what is not shown here stays.
            if (convert::CanRead(before.bytes, to)) result.file = convert::SaveInto(before.bytes, mdp.text, to);
            else result.file = Written(std::move(mdp), to);
            if (!result.file.text.empty()) result.text = convert::ToMdp(result.file.text, to).text;
            return result;
        });
        if (!made || Current().id != id) return false;
        if (made->file.text.empty()) {
            Ask(L"Could not make a " + name + L" document of this text.", MB_OK | MB_ICONERROR);
            return false;
        }
        const bool loses = !made->file.simplified.empty();
        if (loses && Ask(name + L" cannot hold everything in this document:\n" + AsList(made->file.simplified) + L"\n\nSave it anyway? The document here then becomes what is in the file.", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return false;
        if (loses || !sameKind) reread = std::move(made->text);
        packed = std::move(made->file.text);
    }
    // Every MDP document says which version of the format it is written in.
    if (!packed && !tab.inexact && (IsMdp(path) || !tab.type.type.empty())) {
        if (const auto edit = mdp::StateVersion(editor_->Head(kHeadSize), "\n")) {
            RecordChanges();
            const bool readOnly = editor_->ReadOnly();
            editor_->SetReadOnly(false);
            editor_->Replace(edit->begin, edit->end, edit->text);
            editor_->SetReadOnly(readOnly);
            stated = true;
        }
    }
    auto bytes = packed ? std::move(packed) : editor::Encode(editor_->Text(), tab.format);
    if (!bytes) {
        if (Ask(tab.name + L" has characters that " + editor::DescribeEncoding(tab.format) + L" cannot store.\n\nSave as UTF-8 instead?",
                MB_YESNO | MB_ICONWARNING) != IDYES) {
            return giveUp();
        }
        tab.format.encoding = Encoding::Utf8;
        tab.format.bom = false;
        tab.format.codePage = 0;
        bytes = editor::Encode(editor_->Text(), tab.format);
    }
    const std::wstring error = editor::WriteFileAtomically(path, *bytes);
    if (!error.empty()) {
        Ask(L"Could not save " + path + L"\n\n" + error, MB_OK | MB_ICONERROR);
        return giveUp();
    }
    if (reread) {
        tab.format = {};
        tab.format.lineEnding = LineEnding::Lf;
        editor_->ReplaceAllText(*reread, tab.format.lineEnding);
    }
    if (!sameFile) {
        if (!packedTo || !sameKind) tab.unseen.clear();
        tab.path = path;
        tab.name = FileName(path);
        tab.formatChosen = true; // By the name just given.
        tab.language = {};
        tab.variantChosen = false;
        UpdateVariant();
        tab.codeChosen = false;
        editor_->SetHighlight(ColoringOf(tab));
        UpdateDeck();
    }
    tab.stamp = editor::StampOf(path);
    tab.modified = tab.formatChanged = tab.inexact = false;
    editor_->MarkSaved();
    RecordChanges();
    if (settings_.history && !tab.large) tab.history.Saved(path, editor_->Text());
    settings_.AddRecentFile(path);
    UpdateTabLabel(index);
    if (converted || reread) HidePackedFiles();
    if (stated || packedFrom || packedTo) UpdateType();
    if ((changesLanguage || reread || (packedFrom && !sameFile)) && tab.viewing) ShowActiveView(); // The page is made from the new language.
    UpdateStatus();
    return true;
}

// --- Other formats ----------------------------------------------------------

void MainWindow::OpenAsMdp(const std::wstring& name, const convert::Converted& made, bool view) {
    NewTab();
    Tab& tab = Current();
    tab.name = std::filesystem::path(name).stem().wstring() + L".mdp"; // Offered when saving.
    editor_->ReplaceAllText(made.text, tab.format.lineEnding);
    HidePackedFiles();
    RecordChanges();
    if (view && CanView(tab)) ToggleView();
    UpdateTabLabel(current_);
    if (!made.simplified.empty()) Ask(name + L" is now an MDP document, but not everything came along:\n" + AsList(made.simplified) + L"\n\nThe original file is not changed.", MB_OK | MB_ICONINFORMATION);
}

void MainWindow::Import() {
    const auto path = PickImport(window_);
    if (!path) return;
    editor::ReadResult file = editor::ReadWholeFile(*path);
    if (!file.error.empty() || file.bytes.size() > kLargeFile) {
        Ask(L"Could not import " + *path + L"\n\n" + (file.error.empty() ? L"Files over 20 MB cannot be converted." : file.error), MB_OK | MB_ICONERROR);
        return;
    }
    const convert::Format format = FormatOf(*path).value_or(convert::Format::PlainText);
    if (convert::IsPacked(format)) {
        if (const std::wstring why = WhyUnreadable(file.bytes, format); !why.empty()) {
            Ask(L"Could not import " + *path + L"\n\n" + why, MB_OK | MB_ICONERROR);
            return;
        }
    }
    // RTF states its own encoding and the packed ones are not text; the rest is ordinary text.
    const auto made = Meanwhile(window_, instance_, L"Converting " + FileName(*path) + L"...", [bytes = std::move(file.bytes), format] { return convert::ToMdp(format == convert::Format::Rtf || convert::IsPacked(format) ? bytes : editor::Decode(bytes, std::nullopt).utf8, format); });
    if (!made) return;
    OpenAsMdp(FileName(*path), *made, true);
    Current().folder = std::filesystem::path(*path).parent_path().wstring();
    if (Current().viewing) ShowActiveView(); // Now it can find the pictures beside the file.
}

void MainWindow::Export() {
    Tab& tab = Current();
    if (tab.loading || tab.large) return;
    const auto target = PickExport(window_, tab.name);
    if (!target) return;
    const auto made = Meanwhile(window_, instance_, L"Converting " + tab.name + L" to " + FormatName(target->format) + L"...", [work = AsMdp(tab), to = target->format] { return Written(work(), to); });
    if (!made) return;
    const convert::Converted& result = *made;
    if (!result.simplified.empty()) {
        if (Ask(FormatName(target->format) + L" cannot hold everything in this document:\n" + AsList(result.simplified) + L"\n\nExport it anyway? The document itself is not changed.",
                MB_OKCANCEL | MB_ICONWARNING) != IDOK) {
            return;
        }
    }
    const std::wstring error = editor::WriteFileAtomically(target->path, result.text);
    if (!error.empty()) Ask(L"Could not write " + target->path + L"\n\n" + error, MB_OK | MB_ICONERROR);
}

// --- Formatting -------------------------------------------------------------

Context MainWindow::CurrentContext() const {
    const Tab& tab = *tabs_[current_];
    return tab.viewing ? Context::Reading : IsMarkdown(tab) || LanguageOf(tab) ? Context::Writing : Context::PlainText;
}

bool MainWindow::CanRun(const LayerAction& action) const {
    const Tab& tab = *tabs_[current_];
    const bool settled = !tab.loading && !tab.large;
    if (action.kind != LayerAction::Kind::Command) {
        if (tab.viewing || editor_->ReadOnly()) return false;
        const auto language = LanguageOf(tab);
        return language ? Expressible(*language, action) : IsMarkdown(tab);
    }
    if (action.command >= kLineDuplicate && action.command <= kLineOutdent) return !tab.viewing && !editor_->ReadOnly();
    switch (action.command) {
    case kHistory: return tab.history.History() != nullptr;
    case kAttachments: return settled && IsMarkdown(tab);
    case kPrint: return settled && !tab.large;
    case kConvert: return settled && CanExpand(tab);
    case kExport: return settled;
    default: return true;
    }
}

bool MainWindow::Expressible(convert::Format format, const LayerAction& action) const {
    const auto [known, added] = expressible_.try_emplace({format, &action}, false);
    if (!added) return known->second;
    const auto style = [&](const char* setting) { return convert::MarksIn(format, std::string("<!--mdp ") + setting + "-->", "<!--/mdp-->").has_value(); };
    switch (action.kind) {
    case LayerAction::Kind::Marks: known->second = convert::MarksIn(format, action.text, action.second).has_value(); break;
    case LayerAction::Kind::Lines: known->second = convert::RestyleLinesIn(format, "words", action.style).has_value(); break;
    case LayerAction::Kind::Block: known->second = convert::BlockIn(format, action.text).has_value(); break;
    case LayerAction::Kind::Link: known->second = convert::WordsIn(format, "[text](https://address)").has_value(); break;
    case LayerAction::Kind::Color: known->second = style("color=#d1242f"); break;
    case LayerAction::Kind::Background: known->second = style("background=#fff18a"); break;
    case LayerAction::Kind::Size: known->second = style("size=20"); break;
    case LayerAction::Kind::Font: known->second = style("font=\"Georgia\""); break;
    case LayerAction::Kind::Attach: // Only MDP can hold files.
    case LayerAction::Kind::Command: break;
    }
    return known->second;
}

bool MainWindow::Applies(const LayerAction& action) const {
    if (editor_->ReadOnly()) return false;
    if (const auto language = LanguageOf(*tabs_[current_])) {
        if (action.kind == LayerAction::Kind::Marks) {
            const auto marks = convert::MarksIn(*language, action.text, action.second);
            return marks && editor_->InsideMarks(marks->open, marks->close);
        }
        return action.kind == LayerAction::Kind::Lines && convert::StyleOfLineIn(*language, editor_->LineAtCaret()) == action.style;
    }
    if (action.kind == LayerAction::Kind::Marks) return editor_->InsideMarks(action.text, action.second);
    return action.kind == LayerAction::Kind::Lines && editor_->StyleAtCaret() == action.style;
}

void MainWindow::UpdateDeck() {
    if (tabs_.empty()) return;
    switch_.Show(Current().viewing, CanView(Current()));
    if (deckVisible_ != settings_.guide) {
        deckVisible_ = settings_.guide;
        ShowWindow(deck_.Window(), deckVisible_ ? SW_SHOW : SW_HIDE);
        Layout();
    }
    if (!deckVisible_) return;
    const Context context = CurrentContext();
    const std::size_t active = layers_[ContextIndex(context)];
    std::vector<CommandDeck::LayerTab> layers;
    for (std::size_t i = 0; i < Layers().size(); ++i) {
        if (Layers()[i].OfferedIn(context)) layers.push_back({Layers()[i].number, Layers()[i].name, Layers()[i].icon, Layers()[i].tint, i == active});
    }
    std::ranges::sort(layers, {}, &CommandDeck::LayerTab::number);
    std::vector<CommandDeck::Tile> tiles;
    for (std::size_t i = 0; i < Layers()[active].actions.size(); ++i) {
        const LayerAction& action = Layers()[active].actions[i];
        const bool enabled = CanRun(action);
        tiles.push_back({i, keyMap_.Key(active, i), action.name, action.icon, enabled && Applies(action), enabled});
    }
    deck_.Show(std::move(layers), std::move(tiles));
    bubble_.Rest(deck_.TilesBox(), deck_.Color());
}

void MainWindow::KeysChanged() {
    settings_.keys = keyMap_.Changes();
    settings_.Save();
    UpdateDeck();
}

// --- The finder -----------------------------------------------------------------

namespace {

// Commands about how a text file is stored; Word and OpenOffice documents are not text files.
bool IsForText(int id) {
    return id == kDocumentType || (id >= kReopenUtf8 && id <= kReopenAnsi) || (id >= kEncodeUtf8 && id <= kEncodeAnsi) || (id >= kEolCrLf && id <= kEolCr);
}

} // namespace

std::vector<Findable> MainWindow::Findables() {
    struct Extra {
        int id;
        const wchar_t* name;
        const wchar_t* words;
        const wchar_t* keys;
        Icon icon;
        bool editing; // Not in View mode.
    };
    // What the layers do not have, or only have while reading. tests/guide_test.py checks
    // that nothing in the menus is missing here.
    static constexpr Extra kExtras[] = {
        {kFind, L"Find", L"search text", L"Ctrl+F", Icon::Find, true},
        {kFindNext, L"Find next", L"search again", L"F3", Icon::Find, true},
        {kFindPrevious, L"Find previous", L"search back again", L"Shift+F3", Icon::Find, true},
        {kCut, L"Cut", L"clipboard move", L"Ctrl+X", Icon::Copy, true},
        {kCopy, L"Copy", L"clipboard", L"Ctrl+C", Icon::Copy, true},
        {kPaste, L"Paste", L"clipboard insert", L"Ctrl+V", Icon::Copy, true},
        {kSelectAll, L"Select all", L"everything", L"Ctrl+A", Icon::SelectAll, true},
        {kZoomIn, L"Zoom in", L"bigger larger text", L"Ctrl++", Icon::ZoomIn, true},
        {kZoomOut, L"Zoom out", L"smaller text", L"Ctrl+-", Icon::ZoomOut, true},
        {kZoomReset, L"Actual size", L"zoom reset normal 100", L"Ctrl+0", Icon::ActualSize, true},
        {kNextTab, L"Next tab", L"switch document", L"Ctrl+Tab", Icon::Document, false},
        {kPreviousTab, L"Previous tab", L"switch document back", L"Ctrl+Shift+Tab", Icon::Document, false},
        {kExit, L"Exit MD++", L"quit close window leave", L"Alt+F4", Icon::Close, false},
        {kReplace, L"Find and replace", L"search change text", L"Ctrl+H", Icon::Find, true},
        {kOpenFolder, L"Open a folder", L"directory project files tree workspace explorer side bar", L"", Icon::File, false},
        {kSideBar, L"Side bar", L"folder files tree panel show hide on off", L"Ctrl+Shift+E", Icon::File, false},
        {kFindInFiles, L"Find in files", L"search folder all everywhere project grep", L"Ctrl+Shift+F", Icon::Find, false},
        {kNextPlace, L"Next place found", L"search result files forward", L"F4", Icon::Find, false},
        {kPreviousPlace, L"Previous place found", L"search result files back", L"Shift+F4", Icon::Find, false},
        {kNextMisspelled, L"Next misspelled word", L"spelling mistake typo correct check spell", L"F7", Icon::Spelling, true},
        {kSpelling, L"Check spelling", L"spell mistake typo red line on off dictionary", L"", Icon::Spelling, false},
        {kSpellLanguage, L"Language of the dictionary", L"spelling spell check english german french dictionary", L"", Icon::Spelling, false},
        {kBeside, L"Side by side", L"two documents split window panes columns beside both on off", L"Ctrl+\\", Icon::Beside, false},
        {kOtherPane, L"Go to the other document beside", L"switch pane side focus", L"F6", Icon::Beside, false},
        {kScrollTogether, L"Scroll both together", L"sync synchronise side by side on off", L"", Icon::Beside, false},
        {kCompare, L"Compare two documents", L"difference differences diff versions merge side by side on off", L"", Icon::Beside, false},
        {kNextDifference, L"Next difference", L"compare jump change", L"F8", Icon::Beside, false},
        {kPreviousDifference, L"Previous difference", L"compare jump back change", L"Shift+F8", Icon::Beside, false},
        {kTakeDifference, L"Take the other version here", L"compare merge copy difference replace accept", L"", Icon::Beside, false},
        {kOutline, L"Outline", L"headings contents structure sections table of contents side bar", L"Ctrl+Shift+O", Icon::Heading, false},
        {kCounts, L"Word count", L"count words letters characters paragraphs length reading time statistics", L"", Icon::Text, false},
        {kTableRow, L"Table: add a row below", L"insert line new", L"", Icon::Table, true},
        {kTableColumn, L"Table: add a column to the right", L"insert new", L"", Icon::Table, true},
        {kTableRowDelete, L"Table: delete this row", L"remove line", L"", Icon::Table, true},
        {kTableColumnDelete, L"Table: delete this column", L"remove", L"", Icon::Table, true},
        {kTableLeft, L"Table: column to the left", L"align", L"", Icon::Table, true},
        {kTableCenter, L"Table: column in the middle", L"align center centre", L"", Icon::Table, true},
        {kTableRight, L"Table: column to the right", L"align numbers", L"", Icon::Table, true},
        {kTableTidy, L"Table: line up the columns", L"tidy format align pretty clean", L"", Icon::Table, true},
        {kGoToLine, L"Go to line", L"jump number", L"Ctrl+G", Icon::Lines, true},
        {kComment, L"Comment out or back", L"toggle comment uncomment code disable line", L"Ctrl+/", Icon::Code, true},
        {kBookmark, L"Set or remove a bookmark", L"mark line remember place pin flag", L"Ctrl+F2", Icon::Bookmark, true},
        {kNextBookmark, L"Next bookmark", L"jump go mark place", L"F2", Icon::Bookmark, true},
        {kPreviousBookmark, L"Previous bookmark", L"jump go back mark place", L"Shift+F2", Icon::Bookmark, true},
        {kClearBookmarks, L"Remove all bookmarks", L"clear delete marks", L"", Icon::Bookmark, true},
        {kFold, L"Fold here", L"collapse hide section heading block close", L"Ctrl+Shift+[", Icon::Fold, true},
        {kUnfold, L"Unfold here", L"expand show section heading block open", L"Ctrl+Shift+]", Icon::Fold, true},
        {kFoldAll, L"Fold all", L"collapse everything outline overview", L"", Icon::Fold, true},
        {kUnfoldAll, L"Unfold all", L"expand everything show", L"", Icon::Fold, true},
        {kSettings, L"Settings for writing", L"preferences options font size tab width spaces indent indentation brackets lists", L"Ctrl+,", Icon::Settings, false},
        {kLanguage, L"Language for colours", L"syntax highlighting programming code python json colour color choose", L"", Icon::Code, false},
        {kUndo, L"Undo", L"back mistake revert", L"Ctrl+Z", Icon::History, true},
        {kRedo, L"Redo", L"again forward", L"Ctrl+Y", Icon::Convert, true},
        {kSaveAll, L"Save all", L"every file", L"Ctrl+Shift+S", Icon::Save, false},
        {kReload, L"Reload from disk", L"refresh revert", L"F5", Icon::Convert, false},
        {kClose, L"Close this tab", L"file document shut", L"Ctrl+W", Icon::Close, false},
        {kDocumentType, L"Document type", L"kind config configuration ini toml yaml settings script python code webpage website text mixed metadata file language", L"", Icon::Document, false},
        {kCheckUpdates, L"Check for updates", L"new version upgrade install download", L"", Icon::Import, false},
        {kAutoUpdate, L"Check for updates at every start", L"automatic version on off", L"", Icon::Import, false},
        {kVariant, L"Which Markdown is this", L"variant flavor flavour dialect obsidian pandoc multimarkdown kramdown quarto mdx mkdocs gitlab discord reddit slack github", L"", Icon::Document, true},
        {kPrint, L"Print", L"paper printer pdf save as pdf page preview", L"Ctrl+P", Icon::Page, false},
        {kLearn, L"Learn a language or feature", L"lesson lessons tutorial teach course practice help how walkthrough", L"", Icon::Heading, false},
        {kTour, L"Show me around", L"tour walkthrough tutorial help learn how start guide demo introduction", L"", Icon::Document, false},
        {kAbout, L"About MD++", L"version number help", L"", Icon::Document, false},
        {kGlass, L"Glass tint", L"transparency transparent opacity blur liquid see through solid slider appearance white stain", L"", Icon::Theme, false},
        {kThemeDark, L"Dark theme", L"mode night black colours appearance", L"", Icon::Theme, false},
        {kThemeLight, L"Light theme", L"mode day white colours appearance", L"", Icon::Theme, false},
        {kThemeSystem, L"Same theme as Windows", L"mode system automatic appearance", L"", Icon::Theme, false},
        {kWrap, L"Word wrap", L"long lines on off", L"Alt+Z", Icon::Join, true},
        {kWhitespace, L"Show spaces", L"whitespace tabs invisible on off", L"", Icon::Settings, true},
        {kGuide, L"Command deck", L"bar toolbar hide show on off", L"", Icon::Settings, false},
        {kWebPictures, L"Always load pictures from the web", L"images remote privacy tracking internet online show", L"", Icon::Image, false},
        {kRunScripts, L"Run or stop this document's scripts", L"javascript html interactive", L"", Icon::Code, false},
        {kQuickSlash, L"Ask after / on an empty line", L"slash quick commands on off", L"", Icon::Insert, true},
        {kSession, L"Reopen documents at start", L"session remember last opened files tabs restore", L"", Icon::Document, false},
        {kFileTypes, L"Files that open with MD++", L"default app associate association file type extension double click windows assign", L"", Icon::Document, false},
        {kAskFormats, L"Ask about formats again", L"keep original expand mdp choice remember", L"", Icon::Convert, false},
        {kResetKeys, L"Reset command keys", L"shortcuts default", L"", Icon::Settings, false},
        {kAiAllow, L"Allow AI in this document", L"claude assistant mcp collaborate edit together", L"", Icon::Ai, false},
        {kAiConnect, L"Let AI apps connect", L"claude assistant mcp collaborate on off", L"", Icon::Ai, false},
        {kAiHelp, L"How to connect an AI app", L"claude assistant mcp server setup", L"", Icon::Ai, false},
        {kAiPause, L"Pause or resume AI", L"wait hold continue", L"", Icon::Ai, false},
        {kAiStop, L"Stop AI in this document", L"end refuse", L"", Icon::Ai, false},
        {kAiNext, L"Show next AI change", L"review jump", L"", Icon::Ai, true},
        {kAiKeepOne, L"Keep this AI change", L"accept", L"", Icon::Ai, true},
        {kAiUndoOne, L"Undo this AI change", L"reject remove", L"", Icon::Ai, true},
        {kAiKeepAll, L"Keep all AI changes", L"accept", L"", Icon::Ai, false},
        {kAiUndoAll, L"Undo all AI changes", L"reject remove", L"", Icon::Ai, false},
        {kKeepHistory, L"Keep history", L"versions record on off", L"", Icon::History, false},
        {kClearHistory, L"Clear history of this file", L"delete versions forget", L"", Icon::Delete, false},
        {kEolCrLf, L"Windows line endings", L"crlf eol", L"", Icon::Settings, true},
        {kEolLf, L"Unix line endings", L"lf eol linux", L"", Icon::Settings, true},
        {kEolCr, L"Old Mac line endings", L"cr eol", L"", Icon::Settings, true},
        {kEncodeUtf8, L"Save as UTF-8", L"encoding unicode", L"", Icon::Settings, true},
        {kEncodeUtf8Bom, L"Save as UTF-8 with BOM", L"encoding unicode", L"", Icon::Settings, true},
        {kEncodeUtf16Le, L"Save as UTF-16 LE", L"encoding unicode", L"", Icon::Settings, true},
        {kEncodeUtf16Be, L"Save as UTF-16 BE", L"encoding unicode", L"", Icon::Settings, true},
        {kEncodeAnsi, L"Save as ANSI", L"encoding codepage", L"", Icon::Settings, true},
        {kReopenUtf8, L"Reopen as UTF-8", L"encoding wrong letters strange characters", L"", Icon::Settings, false},
        {kReopenUtf16Le, L"Reopen as UTF-16 LE", L"encoding wrong letters strange characters", L"", Icon::Settings, false},
        {kReopenUtf16Be, L"Reopen as UTF-16 BE", L"encoding wrong letters strange characters", L"", Icon::Settings, false},
        {kReopenAnsi, L"Reopen as ANSI", L"encoding wrong letters strange characters codepage", L"", Icon::Settings, false},
    };
    constexpr int kBeforeFiles = 100'000; // "mdp" also fits every .mdp file.
    constexpr int kSwitchUsual = 90, kTabUsual = 80, kRecentUsual = 60, kLayerUsual = 40;
    constexpr std::size_t kMostHeadings = 2000, kSearchableText = 4 * 1024 * 1024;
    const Theme& theme = CurrentTheme();
    const Context context = CurrentContext();
    const bool viewing = Current().viewing;
    std::vector<Findable> all;
    const auto command = [this](int id) { return [this, id] { OnCommand(id, 0); }; };

    if (viewing || CanView(Current())) {
        all.push_back({{viewing ? L"Edit this document" : L"View this document", viewing ? L"Start writing" : L"See how it looks", L"Ctrl+E", viewing ? Icon::Edit : Icon::View,
                        theme.accent, command(kToggleView)}, L"mode preview rendered write change read look", kSwitchUsual, 3});
    }
    for (std::size_t i = 0; i < Layers().size(); ++i) {
        const Layer& layer = Layers()[i];
        if (!layer.OfferedIn(context)) continue;
        for (std::size_t j = 0; j < layer.actions.size(); ++j) {
            const LayerAction& action = layer.actions[j];
            if (!CanRun(action) || action.command == kToggleView || action.command == kConvert) continue;
            const std::wstring keys = L"Alt+" + std::to_wstring(layer.number) + L", Alt+" + static_cast<wchar_t>(keyMap_.Key(i, j));
            all.push_back({{action.name, layer.name, keys, action.icon, theme.Of(layer.tint), [this, i, j] { RunLayerAction(i, j); }}, action.words,
                           i == layers_[ContextIndex(context)] ? kLayerUsual : 0, 2});
        }
    }
    if (const Tab& tab = Current(); !tab.loading && !tab.large && CanExpand(tab)) { // As in the menu.
        all.push_back({{L"Turn this into MDP", L"Everything in one format; this file stays as it is", L"", Icon::Convert, theme.accent, command(kConvert)},
                       L"convert to change format markdown", LanguageOf(Current()) || PackedIn(Current()) ? kSwitchUsual + 5 : 0, kBeforeFiles});
    }
    for (const convert::Format each : kLanguages) {
        all.push_back({{L"New " + FormatName(each) + L" document", L"", L"", Icon::Page, theme.Of(Tint::File), command(kNewFormat + static_cast<int>(each))}, L"create blank file", 0, 0});
    }
    for (const Extra& extra : kExtras) {
        if ((extra.editing && viewing) || (extra.id == kRunScripts && !viewing) || (extra.id == kVariant && !HasVariant(Current())) ||
            (extra.id >= kReopenUtf8 && extra.id <= kReopenAnsi && Current().path.empty()) || (PackedIn(Current()) && IsForText(extra.id))) continue;
        all.push_back({{extra.name, L"", extra.keys, extra.icon, theme.muted, command(extra.id)}, extra.words, 0, 2});
    }
    for (FinderItem& item : LearnItems(L"")) all.push_back({std::move(item), L"lesson learn tutorial walkthrough tour", 0, 0});
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        if (i == current_) continue;
        all.push_back({{tabs_[i]->name, L"Open tab", L"", IsMarkdown(*tabs_[i]) ? Icon::Document : Icon::Page, theme.Of(Tint::File), [this, id = tabs_[i]->id] {
            if (const std::size_t index = IndexOf(id); index < tabs_.size()) ShowTab(index), FocusActiveView();
        }}, L"tab switch", kTabUsual, 1});
    }
    int newest = kRecentUsual;
    for (const std::wstring& path : settings_.RecentFiles()) {
        if (std::ranges::any_of(tabs_, [&](const auto& tab) { return SamePath(tab->path, path); })) continue;
        all.push_back({{FileName(path), std::filesystem::path(path).parent_path().wstring(), L"", Icon::Page, theme.Of(Tint::File), [this, path] { OpenFiles({path}); }},
                       L"recent open file", newest > kRecentUsual - 5 ? newest-- : 0, 1});
    }

    const std::string_view text = editor_->OpenText();
    if (Current().large || text.size() > kSearchableText) return all;
    std::vector<editor::Heading> headings = editor::FindHeadings(text, ColoringOf(Current()).kind);
    if (headings.size() > kMostHeadings) headings.resize(kMostHeadings);
    for (std::size_t i = 0; i < headings.size(); ++i) {
        all.push_back({{platform::ToWide(headings[i].title), L"Heading", L"", Icon::Heading, theme.Of(Tint::Blocks), [this, i] { GoToHeading(i); }}, L"heading section jump go", 0, 0});
    }
    return all;
}

void MainWindow::FindAnything() {
    constexpr std::size_t kMostResults = 100, kMostRemembered = 4;
    const std::vector<Findable> all = Findables();
    const auto search = [&](const std::wstring& typed) {
        std::vector<std::pair<int, const Findable*>> fits;
        const bool blank = typed.find_first_not_of(L' ') == std::wstring::npos;
        for (const Findable& each : all) {
            int score = each.usual;
            if (blank) {
                const auto used = std::ranges::find(lastFound_, each.item.name);
                if (used != lastFound_.end()) score = 200 - static_cast<int>(used - lastFound_.begin());
            } else {
                const int fit = MatchScore(typed, each.item.name, each.words);
                score = fit < 0 ? 0 : fit * 4 + each.weight;
            }
            if (score > 0) fits.push_back({score, &each});
        }
        std::ranges::stable_sort(fits, std::greater{}, [](const auto& fit) { return fit.first; });
        std::vector<FinderItem> items;
        if (!blank) {
            // Something to put in comes first, unless what was typed is the name of a command.
            std::vector<FinderItem> quick = QuickItems(typed, false);
            const auto words = std::ranges::count(typed.substr(0, typed.find_last_not_of(L' ') + 1).substr(typed.find_first_not_of(L' ')), L' ') + 1;
            const bool command = std::ranges::any_of(all, [&](const Findable& each) { return MatchScore(typed, each.item.name, L"") > (words * 100 - 1) * 100; });
            if (!command) items = std::move(quick);
        }
        if (!blank && !Current().viewing && typed.size() < 10 && std::ranges::all_of(typed, [](wchar_t c) { return c >= L'0' && c <= L'9'; })) {
            const long long line = std::stoll(typed);
            items.push_back({L"Go to line " + typed, L"", L"", Icon::Lines, CurrentTheme().Of(Tint::Lines), [this, line] { editor_->GoToLine(line); FocusActiveView(); }});
        }
        for (const auto& [score, each] : fits) {
            if (items.size() < kMostResults) items.push_back(each->item);
        }
        return items;
    };
    RECT client;
    GetClientRect(window_, &client);
    POINT top{client.right / 2, MulDiv(6, static_cast<int>(dpi_), 96)};
    ClientToScreen(window_, &top);
    const FinderAnswer answer = ShowFinder(window_, instance_, {top, false, L"What do you want to do?", search, {}});
    FocusActiveView();
    if (!answer.run) return;
    if (std::ranges::any_of(all, [&](const Findable& each) { return each.item.name == answer.name; })) {
        std::erase(lastFound_, answer.name);
        lastFound_.insert(lastFound_.begin(), answer.name);
        if (lastFound_.size() > kMostRemembered) lastFound_.pop_back();
    }
    answer.run();
}

// --- Quick commands -------------------------------------------------------------

QuickPlace MainWindow::PlaceForQuick() const {
    const Tab& tab = *tabs_[current_];
    const auto language = LanguageOf(tab);
    return {language, Mixes(tab), !language && !IsMarkdown(tab)};
}

std::vector<FinderItem> MainWindow::QuickItems(const std::wstring& typed, bool all) {
    std::vector<FinderItem> items;
    for (const wchar_t* asks : {L"learn", L"teach me", L"teach", L"lesson", L"tutorial"}) { // "learn html"
        const std::size_t size = wcslen(asks);
        if (_wcsnicmp(typed.c_str(), asks, size) == 0 && (typed.size() == size || typed[size] == L' ')) return LearnItems(typed.substr(size));
    }
    if (Current().viewing || Current().loading || editor_->ReadOnly()) return items;
    const QuickPlace place = PlaceForQuick();
    for (const QuickRequest& request : UnderstandQuick(typed, all)) {
        const auto made = MakeQuick(request, place);
        if (!made || (made->text.empty() && !request.named && request.words.empty())) continue; // Not in this language, and not asked for by name.
        std::function<void()> run;
        if (!made->text.empty()) run = [this, request] { RunQuick(request); };
        items.push_back({made->name, made->detail, L"", made->icon, CurrentTheme().Of(run ? Tint::Insert : Tint::File), std::move(run)});
    }
    return items;
}

void MainWindow::RunQuick(const QuickRequest& request) {
    if (!MayEdit()) return;
    const auto made = MakeQuick(request, PlaceForQuick()); // Again: the document may have become an MDP just now.
    if (!made || made->text.empty()) {
        MessageBeep(MB_OK);
        return;
    }
    if (!LanguageOf(Current())) editor_->SelectAfter(mdp::WriteDocumentType(editor_->Head(kHeadSize), {}, {}).end);
    if (made->block) editor_->InsertBlock(made->text, made->select);
    else if (!made->open.empty() && editor_->HasSelection()) editor_->ToggleMarks(made->open, made->close);
    else editor_->InsertText(made->text, made->select);
}

void MainWindow::QuickInsert(bool fromSlash) {
    if (Current().viewing || Current().loading || editor_->ReadOnly()) return;
    const auto slash = [this] { // On a line of its own, just before the caret.
        const std::size_t caret = editor_->CaretOffset();
        return caret > 0 && !editor_->HasSelection() && editor_->LineAtCaret() == "/" && editor_->Text()[caret - 1] == '/';
    };
    if (fromSlash && !slash()) return; // Typed on already.
    const POINT below = editor_->CaretPoint();
    const FinderAnswer answer = ShowFinder(window_, instance_, {{below.x, below.y + MulDiv(4, static_cast<int>(dpi_), 96)}, true, L"What do you want to put here?",
        [this](const std::wstring& typed) { return QuickItems(typed, true); }, [](const std::wstring& typed) { return NextQuickLanguage(typed); }});
    FocusActiveView();
    editor_->Group([&] {
        if (fromSlash && (answer.run || answer.erased) && slash()) editor_->Replace(editor_->CaretOffset() - 1, editor_->CaretOffset(), {});
        if (answer.run) answer.run();
        else if (fromSlash && !answer.typed.empty()) editor_->InsertText(platform::ToUtf8(answer.typed), {}); // It was meant to be text.
    });
}

// --- Packed files -------------------------------------------------------------

void MainWindow::HidePackedFiles() {
    std::size_t body = editor_->Text().size();
    if (IsMarkdown(Current()) && !Current().large) {
        const mdp::SplitDocument split = mdp::SplitDataBlock(editor_->Text());
        if (split.after.empty()) body = split.body.size(); // Otherwise words would be hidden with them.
    }
    editor_->HideFrom(body < editor_->Text().size() ? std::optional(body) : std::nullopt);
}

bool MainWindow::ChangePackedFiles(const std::function<bool(std::vector<mdp::Attachment>&)>& change, const std::string& insert) {
    const Tab& tab = Current();
    if (tab.viewing || tab.large || editor_->ReadOnly()) return false;
    mdp::SplitDocument split = mdp::SplitDataBlock(editor_->Text());
    if (!split.warnings.empty()) {
        std::wstring problems;
        for (const std::string& warning : split.warnings) problems += L"\n- " + platform::ToWide(warning);
        Ask(L"The packed files in this document have problems, and changing them now would lose data:\n" + problems, MB_OK | MB_ICONWARNING);
        return false;
    }
    const std::size_t begin = split.body.size(), end = editor_->Text().size();
    const bool lineOpen = begin > 0 && split.body.back() != '\n' && split.body.back() != '\r';
    if (!change(split.attachments)) return false;
    std::string block = mdp::WriteDataBlock(split.attachments);
    if (!block.empty() && begin == end) block = (lineOpen ? "\n\n" : "\n") + block; // The first one gets a line of its own.
    if (!split.after.empty()) { // Words that something added below the block go above it.
        std::string words = split.after;
        std::erase(words, '\r'); // Written with \n here, like the block.
        block = words + (words.ends_with('\n') ? "\n" : "\n\n") + block;
    }
    editor_->Group([&] {
        editor_->Replace(begin, end, block);
        if (!insert.empty()) editor_->InsertText(insert, {});
    });
    HidePackedFiles();
    return true;
}

void MainWindow::AttachFile() {
    const Tab& tab = Current();
    std::wstring extension = std::filesystem::path(tab.path).extension().wstring();
    CharLowerW(extension.data());
    if (!tab.path.empty() && extension != L".mdp" && !PackedIn(tab)) { // Those can have pictures.
        Ask(L"Only .mdp documents can hold packed files. Use File > Save As to make this one an .mdp first.", MB_OK | MB_ICONINFORMATION);
        return;
    }
    const auto path = PickAttachment(window_);
    if (!path) return;
    editor::ReadResult file = editor::ReadWholeFile(*path);
    if (!file.error.empty() || file.bytes.size() > kLargeAttachment) {
        Ask(L"Could not pack " + *path + L"\n\n" + (file.error.empty() ? L"Files over 10 MB are too large to pack." : file.error), MB_OK | MB_ICONERROR);
        return;
    }
    Pack(std::filesystem::path(*path).filename().wstring(), std::move(file.bytes));
}

namespace {

std::string AsAddress(const std::string& name) {
    std::string address;
    for (const char c : name) {
        const bool plain = isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_';
        char code[4];
        snprintf(code, sizeof code, "%%%02X", static_cast<unsigned char>(c));
        address += plain ? std::string(1, c) : std::string(code);
    }
    return address;
}

std::string AsLabel(std::string words) {
    std::erase_if(words, [](char c) { return c == '[' || c == ']' || c == '\\'; });
    return words;
}

} // namespace

bool MainWindow::Pack(const std::wstring& file, std::string bytes) {
    const std::filesystem::path source(file);
    const std::string stem = platform::ToUtf8(source.stem().wstring()), type = platform::ToUtf8(source.extension().wstring());
    std::string name = stem + type;
    if (!mdp::IsSafePath(name)) name = "file" + type;
    const mdp::SplitDocument now = mdp::SplitDataBlock(editor_->Text());
    for (int i = 2; std::ranges::any_of(now.attachments, [&](const auto& each) { return mdp::FoldCase(each.path) == mdp::FoldCase(name); }); ++i) {
        name = stem + "-" + std::to_string(i) + type;
    }
    const bool picture = platform::IsPictureFile(file);
    const std::string label = AsLabel(picture ? stem : name);
    return ChangePackedFiles([&](auto& files) {
        files.push_back({name, std::move(bytes)});
        return true;
    }, (picture ? "!" : "") + std::string("[") + label + "](mdp:" + AsAddress(name) + ")");
}

bool MainWindow::HoldsFiles(const Tab& tab) const { return PackedIn(tab) || (IsMarkdown(tab) && !InComments(tab) && (tab.path.empty() || IsMdp(tab.path))); }

// Into the document, or beside a file that cannot hold any. False if this is no place for pictures.
bool MainWindow::PutPictures(std::vector<platform::Picture> pictures) {
    const Tab& tab = Current();
    if (pictures.empty() || tab.viewing || tab.large || tab.loading || editor_->ReadOnly() || !IsMarkdown(tab) || InComments(tab)) return false;
    for (platform::Picture& each : pictures) {
        if (each.bytes.size() > kLargeAttachment) {
            Ask(each.name + L" has more than 10 MB, which is too large for a document.", MB_OK | MB_ICONINFORMATION);
        } else if (HoldsFiles(tab)) {
            if (!Pack(each.name, std::move(each.bytes))) return true;
        } else {
            const std::filesystem::path document(tab.path);
            const std::wstring extension = std::filesystem::path(each.name).extension().wstring();
            std::filesystem::path file;
            std::error_code error;
            for (int i = 1; file.empty() || std::filesystem::exists(file, error); ++i) file = document.parent_path() / (document.stem().wstring() + L"-picture" + (i > 1 ? std::to_wstring(i) : L"") + extension);
            if (const std::wstring problem = editor::WriteFileAtomically(file.wstring(), each.bytes); !problem.empty()) return Ask(L"Could not write " + file.wstring() + L"\n\n" + problem, MB_OK | MB_ICONERROR), true;
            editor_->InsertText("![picture](" + AsAddress(platform::ToUtf8(file.filename().wstring())) + ")", {});
        }
    }
    return true;
}

void MainWindow::OpenAttachments() {
    if (Current().viewing) ToggleView();
    AttachmentActions actions;
    actions.list = [this] { return mdp::SplitDataBlock(editor_->Text()).attachments; };
    actions.add = [this] { AttachFile(); };
    actions.save = [this](const mdp::Attachment& file) {
        const auto path = PickSaveName(window_, platform::ToWide(file.path.substr(file.path.rfind('/') + 1)));
        if (!path) return;
        const std::wstring error = editor::WriteFileAtomically(*path, file.bytes);
        if (!error.empty()) Ask(L"Could not write " + *path + L"\n\n" + error, MB_OK | MB_ICONERROR);
    };
    actions.remove = [this](const std::string& path) {
        ChangePackedFiles([&](auto& files) { return std::erase_if(files, [&](const auto& each) { return each.path == path; }) > 0; }, {});
    };
    ShowAttachments(window_, instance_, actions);
}

void MainWindow::RunLayerAction(std::size_t layer, std::size_t index) {
    const LayerAction* const action = &Layers()[layer].actions[index];
    if (!CanRun(*action)) return;
    if (action->kind == LayerAction::Kind::Command) {
        OnCommand(action->command, 0);
        return;
    }
    if (!MayEdit()) return;
    // In another markup language the same command writes that language.
    const auto language = LanguageOf(Current());
    if (!language) editor_->SelectAfter(mdp::WriteDocumentType(editor_->Head(kHeadSize), {}, {}).end); // The type line is not text.
    const auto marks = [&](const std::string& open, const std::string& close) {
        if (!language) editor_->ToggleMarks(open, close);
        else if (const auto native = convert::MarksIn(*language, open, close)) editor_->ToggleMarks(native->open, native->close);
        else MessageBeep(MB_OK);
    };
    const auto style = [&](const std::string& setting) { marks("<!--mdp " + setting + "-->", "<!--/mdp-->"); };
    switch (action->kind) {
    case LayerAction::Kind::Marks: marks(action->text, action->second); break;
    case LayerAction::Kind::Lines:
        if (!language) editor_->Restyle(action->style);
        else if (!editor_->RestyleWith([&](std::string_view lines) {
            auto text = convert::RestyleLinesIn(*language, lines, action->style);
            if (text) text = editor_->WithLineEndings(*text);
            return text;
        },
                                      [&](std::string_view line) { return convert::UnderlinesHeading(*language, line); })) {
            Ask(L"These lines have something that this command would lose, so they were left as they are.", MB_OK | MB_ICONINFORMATION);
        }
        break;
    case LayerAction::Kind::Block: editor_->InsertBlock(language ? *convert::BlockIn(*language, action->text) : action->text, action->second); break;
    case LayerAction::Kind::Attach: AttachFile(); break;
    case LayerAction::Kind::Link: {
        const std::string words = editor_->SelectedText();
        const bool address = words.starts_with("http://") || words.starts_with("https://");
        if (language) {
            std::string link = *convert::WordsIn(*language, "[LINKTEXT](https://LINKADDRESS)");
            const auto fill = [&](std::string_view what, const std::string& with) { link.replace(link.find(what), what.size(), with); };
            fill("LINKTEXT", address || words.empty() ? "text" : words);
            fill("https://LINKADDRESS", address ? words : "address");
            editor_->InsertText(link, address || words.empty() ? "text" : "address");
        } else if (address) editor_->InsertText("[text](" + words + ")", "text");
        else editor_->InsertText("[" + (words.empty() ? "text" : words) + "](address)", words.empty() ? "text" : "address");
        break;
    }
    case LayerAction::Kind::Command: break;
    case LayerAction::Kind::Color:
    case LayerAction::Kind::Background: {
        const bool text = action->kind == LayerAction::Kind::Color;
        // Strong enough to read as text on a light or dark page; pale ones go behind it.
        const std::vector<Choice> colors = text
            ? std::vector<Choice>{{L"Red", RGB(0xD1, 0x24, 0x2F)}, {L"Orange", RGB(0xBC, 0x4C, 0x00)}, {L"Gold", RGB(0x9A, 0x67, 0x00)}, {L"Green", RGB(0x1A, 0x7F, 0x37)},
                                  {L"Teal", RGB(0x0F, 0x86, 0x7C)}, {L"Blue", RGB(0x09, 0x69, 0xDA)}, {L"Purple", RGB(0x82, 0x50, 0xDF)}, {L"Pink", RGB(0xBF, 0x39, 0x89)},
                                  {L"Grey", RGB(0x6E, 0x77, 0x81)}, {L"More...", lastColor_}}
            : std::vector<Choice>{{L"Yellow", RGB(0xFF, 0xF1, 0x8A)}, {L"Peach", RGB(0xFF, 0xD8, 0xB5)}, {L"Rose", RGB(0xFF, 0xD0, 0xD3)}, {L"Lilac", RGB(0xE6, 0xD6, 0xFF)},
                                  {L"Sky", RGB(0xC4, 0xE4, 0xFF)}, {L"Mint", RGB(0xBF, 0xEE, 0xD0)}, {L"Aqua", RGB(0xB8, 0xEE, 0xE8)}, {L"Silver", RGB(0xDD, 0xE1, 0xE6)},
                                  {L"Lime", RGB(0xDD, 0xF3, 0x9C)}, {L"More...", lastColor_}};
        const auto chosen = Pick(window_, instance_, editor_->CaretPoint(), text ? L"Text colour" : L"Highlight", colors, 5);
        if (!chosen) break;
        lastColor_ = *colors[*chosen].color;
        if (*chosen + 1 == colors.size()) {
            static COLORREF custom[16] = {};
            CHOOSECOLORW choose{sizeof choose, window_};
            choose.rgbResult = lastColor_;
            choose.lpCustColors = custom;
            choose.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (!ChooseColorW(&choose)) break;
            lastColor_ = choose.rgbResult;
        }
        char value[8];
        snprintf(value, sizeof value, "#%02x%02x%02x", GetRValue(lastColor_), GetGValue(lastColor_), GetBValue(lastColor_));
        style((text ? "color=" : "background=") + std::string(value));
        break;
    }
    case LayerAction::Kind::Size: {
        std::vector<Choice> sizes;
        for (const int size : {12, 14, 18, 20, 24, 32, 48}) sizes.push_back({std::to_wstring(size), {}, {}, size});
        if (const auto chosen = Pick(window_, instance_, editor_->CaretPoint(), L"Text size", sizes, 1)) style("size=" + std::to_string(sizes[*chosen].size));
        break;
    }
    case LayerAction::Kind::Font: {
        std::vector<Choice> fonts{{L"Isotherm Sans", {}, kUiFont}}; // Comes with the app.
        for (const wchar_t* name : {L"Arial", L"Calibri", L"Cambria", L"Comic Sans MS", L"Consolas", L"Courier New", L"Georgia", L"Segoe UI", L"Times New Roman", L"Verdana"}) {
            fonts.push_back({name, {}, name});
        }
        if (const auto chosen = Pick(window_, instance_, editor_->CaretPoint(), L"Font", fonts, 2)) style("font=\"" + platform::ToUtf8(fonts[*chosen].name) + "\"");
        break;
    }
    }
    SetFocus(editor_->Window());
}

void MainWindow::Reopen(Encoding encoding) {
    Tab& tab = Current();
    if (tab.path.empty() || tab.loading || PackedIn(tab)) return;
    if (tab.Dirty() && Ask(L"Reopening discards your unsaved changes to " + tab.name + L".", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return;
    editor::TextFormat format;
    format.encoding = encoding;
    if (encoding == Encoding::Ansi) format.codePage = GetACP() == CP_UTF8 ? 1252 : GetACP();
    StartLoading(tab, format);
}

void MainWindow::SetEncoding(Encoding encoding) {
    Tab& tab = Current();
    if (tab.loading || PackedIn(tab)) return;
    editor::TextFormat next = tab.format;
    next.encoding = encoding;
    next.bom = encoding == Encoding::Utf16Le || encoding == Encoding::Utf16Be;
    next.codePage = encoding == Encoding::Ansi ? (GetACP() == CP_UTF8 ? 1252 : GetACP()) : 0;
    if (next.SameEncoding(tab.format)) return;
    tab.format = next;
    tab.formatChanged = true;
    UpdateTabLabel(current_);
    UpdateStatus();
}

void MainWindow::SetLineEnding(LineEnding ending) {
    if (editor_->ReadOnly() || PackedIn(Current())) return;
    editor_->ConvertLineEndings(ending);
    Current().format.lineEnding = ending;
    Current().format.mixedLineEndings = false;
    UpdateStatus();
}

void MainWindow::WatchFiles() {
    std::vector<editor::WatchedFile> files;
    for (const auto& tab : tabs_) {
        if (!tab->path.empty() && !tab->loading && tab->stamp.exists) files.push_back({tab->path, tab->stamp, tab->declined});
    }
    watcher_.Watch(std::move(files));
}

void MainWindow::Reload(Tab& tab) {
    RecordChanges();
    if (tab.Dirty()) tab.history.Discard(); // The user chose the other version. This one stays in History.
    SessionTab now;
    const std::size_t caret = editor_->CaretOffset(), size = editor_->Text().size();
    now.caret = size > 0 && caret == size ? static_cast<std::size_t>(-1) : caret; // At the end of a growing log: stay there.
    now.viewing = tab.viewing;
    now.viewPosition = tab.viewPosition;
    now.bookmarks = editor_->Bookmarks();
    tab.restore = now;
    StartLoading(tab, std::nullopt);
}

void MainWindow::CheckForOutsideChanges(bool ask) {
    if (checkingFiles_) return; // Our own question re-activates the window.
    checkingFiles_ = true;
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        Tab& tab = *tabs_[i];
        if (tab.path.empty() || tab.loading || !tab.stamp.exists) continue;
        const editor::FileStamp now = editor::StampOf(tab.path);
        if (now == tab.stamp || now == tab.declined) continue;
        if (!now.exists) {
            if (!ask) continue;
            ShowTab(i);
            tab.stamp = now;
            tab.formatChanged = true; // Unsaved again: the only copy is here.
            UpdateTabLabel(i);
            Ask(tab.name + L" was deleted or moved. It stays open here; save it to keep it.", MB_OK | MB_ICONWARNING);
            continue;
        }
        if (!tab.Dirty() && !tab.large && now.size <= kLargeFile) { // Written again with the same text: no news.
            const editor::ReadResult file = editor::ReadWholeFile(tab.path);
            bool same = false;
            const auto packed = PackedIn(tab);
            Within(tab, [&] { same = file.error.empty() && (packed ? convert::ToMdp(file.bytes, *packed).text == editor_->Text() : editor::Encode(editor_->Text(), tab.format) == file.bytes); });
            if (same) {
                tab.stamp = file.stamp;
                continue;
            }
        }
        if (tab.alwaysReload && !tab.Dirty()) {
            if (i == current_) Reload(tab); // Others when they are next shown.
            continue;
        }
        if (!ask) continue;
        ShowTab(i);
        const unsigned id = tab.id;
        std::vector<Choice> choices{
            {L"Load the new version", {}, {}, 0, tab.Dirty() ? L"Your unsaved changes leave the document but stay in History." : L"The version you had stays in History."},
            {L"Keep the one open here", {}, {}, 0, L"The file is not touched. Saving asks before replacing it."}};
        if (tab.large || !settings_.history) choices[0].detail = tab.Dirty() ? L"Your unsaved changes are lost: this file has no History." : L"";
        if (!tab.Dirty()) choices.push_back({L"Always load new versions of this file", {}, {}, 0, L"Until you close it, and only while you have no unsaved changes."});
        const auto chosen = Choose(tab.name + L" was changed by another program", choices);
        if (IndexOf(id) != i) break;
        if (chosen && *chosen != 1) {
            tab.alwaysReload = *chosen == 2;
            Reload(tab);
        } else {
            tab.declined = now; // Saving still asks before replacing it.
            tab.formatChanged = true;
            UpdateTabLabel(i);
        }
    }
    checkingFiles_ = false;
}

std::optional<std::size_t> MainWindow::Choose(const std::wstring& title, const std::vector<Choice>& choices) {
    RECT area;
    GetClientRect(window_, &area);
    POINT corner{area.right / 2 - MulDiv(223, static_cast<int>(dpi_), 96), area.bottom / 4};
    ClientToScreen(window_, &corner);
    const auto chosen = Pick(window_, instance_, corner, title, choices, 1);
    FocusActiveView();
    return chosen;
}

// --- History ---------------------------------------------------------------

void MainWindow::RecordChanges() {
    const auto change = editor_->TakeChange();
    if (!change || current_ >= tabs_.size() || !tabs_[current_]) return;
    const std::string_view text = editor_->Text();
    if (Current().large) return; // Too much to store; the status of large files is unchanged.
    Current().history.Edit(change->offset, change->removed, text.substr(change->offset, change->inserted), text);
}

void MainWindow::StartHistory(Tab& tab, const SessionTab* before) {
    if (!settings_.history || tab.large || tab.inexact) return;
    const auto unsaved = tab.history.Start(tab.path, editor_->Text());
    if (!unsaved) return;
    const bool expected = before && before->stamp == tab.stamp; // Closed with changes, and nobody touched the file since.
    if (!expected && Ask(before ? tab.name + L" was changed by another program since you last had it open here, and you have unsaved changes to it.\n\nKeep your version? No loads the new one; yours stays in History."
                                : L"MD++ closed before your changes to " + tab.name + L" were saved.\n\nRestore them? They stay unsaved until you save the file.",
                         MB_YESNO | MB_ICONQUESTION) != IDYES) {
        tab.history.DropLeftBehind(); // Still listed in History.
        return;
    }
    if (!expected) tab.viewing = false;
    editor_->ReplaceAllText(*unsaved);
    RecordChanges();
    ShowActiveView();
}

void MainWindow::RecoverUnsaved() {
    for (const history::LeftBehind& left : history::Recorder::FindLeftBehind()) {
        if (std::ranges::any_of(tabs_, [&](const auto& tab) { return !tab->path.empty() && SamePath(tab->path, left.documentPath); })) continue; // Being loaded.
        if (!left.documentPath.empty() && editor::StampOf(left.documentPath).exists) OpenFiles({left.documentPath}); // Asks once the file is loaded.
        else ResumeTab(left.logFile, left.documentPath, {}); // Never saved, or its file is gone: the history is the only copy.
    }
}

void MainWindow::ResumeTab(const std::wstring& log, const std::wstring& path, const std::wstring& name) {
    history::Recorder recorder;
    const auto text = recorder.Resume(log);
    if (!text) return;
    const bool reuse = tabs_.size() == 1 && Current().path.empty() && !Current().Dirty() && editor_->Text().empty();
    NewTab();
    if (reuse) CloseTab(0);
    Tab& tab = Current();
    if (!name.empty()) tab.name = name;
    if (!path.empty()) {
        tab.path = path;
        tab.name = FileName(path);
    }
    editor_->Load(*text, tab.format.lineEnding, HighlightFor(tab.path, false), false);
    tab.code = editor::LanguageOfFirstLine(editor_->Head(kHeadSize));
    editor_->SetHighlight(ColoringOf(tab));
    tab.history = std::move(recorder);
    tab.formatChanged = true; // Unsaved.
    UpdateTabLabel(current_);
    ShowTab(current_);
}

void MainWindow::OpenHistory() {
    RecordChanges();
    const history::Log* log = Current().history.History();
    if (!log || log->Entries().empty()) {
        Ask(L"There is no history for this file yet.", MB_OK | MB_ICONINFORMATION);
        return;
    }
    HistoryActions actions;
    actions.currentText = [this] { return std::string(editor_->Text()); };
    actions.replaceLines = [this](std::size_t begin, std::size_t end, const std::string& text) {
        if (Current().viewing) ToggleView();
        editor_->ReplaceLines(begin, end, text);
    };
    // Works on what is stored now; restoring adds to it once this closes.
    ShowHistory(window_, instance_, *log, Current().name, actions);
}

void MainWindow::ClearHistory() {
    if (Ask(L"Delete all older versions of " + Current().name + L"? This cannot be undone.\n\nThe file itself is not changed.",
            MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) {
        return;
    }
    RecordChanges();
    Current().history.Clear(editor_->Text());
}

// --- View mode -------------------------------------------------------------

bool MainWindow::CanView(const Tab& tab) const {
    const auto format = FormatOfTab(tab);
    return !webFailed_ && !tab.loading && !tab.large && (IsMarkdown(tab) || InComments(tab) || (format && *format != convert::Format::PlainText));
}

bool MainWindow::MayEdit() {
    Tab& tab = Current();
    if (tab.formatChosen || tab.path.empty() || tab.loading || tab.large || tab.inexact || tab.Dirty()) return true;
    const auto language = LanguageOf(tab);
    if (language == convert::Format::Xml) return true; // Data for programs, not a document to move.
    if (!language && (!IsMarkdown(tab) || PathMatchSpecW(tab.path.c_str(), L"*.mdp"))) return true;
    const std::wstring format = PackedIn(tab) ? FormatName(*PackedIn(tab)) : language ? FormatName(*language) : L"Markdown";
    bool move = false;
    if (const auto always = settings_.toMdp.find(format); always != settings_.toMdp.end()) {
        move = always->second;
    } else {
        const std::vector<Choice> choices{
            {L"Keep " + format, {}, {}, 0, L"Edit " + tab.name + L" itself. It stays a " + format + L" file."},
            {L"Expand into MDP", {}, {}, 0, L"Start an MDP document from it. " + tab.name + L" stays untouched as your base."},
            {L"Always keep " + format, {}, {}, 0, L"Do not ask again for this format."},
            {L"Always expand " + format + L" into MDP", {}, {}, 0, L"Do not ask again for this format."}};
        const unsigned id = tab.id;
        const auto chosen = Choose(L"Before you edit: which format?", choices);
        if (!chosen || Current().id != id) return false;
        move = *chosen % 2 == 1;
        if (*chosen >= 2) {
            settings_.toMdp[format] = move;
            settings_.Save();
        }
    }
    if (move) {
        ExpandIntoMdp(false);
        return false; // What started this was meant for the other document.
    }
    tab.formatChosen = true;
    return true;
}

void MainWindow::ExpandIntoMdp(bool view) {
    const Tab& tab = Current();
    if (tab.loading || tab.large) return;
    const std::wstring folder = tab.path.empty() ? tab.folder : std::filesystem::path(tab.path).parent_path().wstring();
    const double position = tab.viewing ? tab.viewPosition : editor_->ScrollPosition();
    const unsigned id = tab.id;
    const auto made = Meanwhile(window_, instance_, L"Converting " + tab.name + L"...", AsMdp(tab));
    if (!made || Current().id != id) return;
    OpenAsMdp(std::wstring(tab.name), *made, view); // A copy of the name: the new tab may move this one.
    Current().folder = folder;
    if (!view) editor_->SetScrollPosition(position);
    else if (Current().viewing) ShowActiveView(); // Now it can find the pictures.
    FocusActiveView();
}

std::optional<convert::Format> MainWindow::PackedIn(const Tab& tab) const {
    const auto format = tab.path.empty() ? std::nullopt : FormatOf(tab.path);
    return format && convert::IsPacked(*format) ? format : std::nullopt;
}

bool MainWindow::CanExpand(const Tab& tab) const { return HasVariant(tab) || PackedIn(tab) || (!IsMarkdown(tab) && FormatOfTab(tab)); }

bool MainWindow::IsMarkdown(const Tab& tab) const {
    return !InComments(tab) && (tab.path.empty() ? !FormatOf(tab.name) && PathMatchSpecExW(tab.name.c_str(), kDataFiles, PMSF_MULTIPLE) != S_OK && !editor::LanguageOfFile(platform::ToUtf8(tab.name)) : HighlightFor(tab.path, false).kind == editor::Highlight::Markdown || tab.language.markdown);
}

std::optional<convert::Format> MainWindow::FormatOfTab(const Tab& tab) const { return tab.language.format ? tab.language.format : FormatOf(NameOf(tab)); }

bool MainWindow::Mixes(const Tab& tab) const { return IsMarkdown(tab) && !HasVariant(tab) && !PackedIn(tab) && !tab.large && !InComments(tab); }

bool MainWindow::HasVariant(const Tab& tab) const { return IsMarkdown(tab) && !tab.path.empty() && !tab.large && !PackedIn(tab) && !PathMatchSpecW(tab.path.c_str(), L"*.mdp"); }

std::function<convert::Converted()> MainWindow::AsMdp(const Tab& tab) const {
    if (PackedIn(tab)) return [text = std::string(editor_->Text()), unseen = tab.unseen] { return convert::Converted{text, unseen}; };
    if (InComments(tab) || (IsMarkdown(tab) && !HasVariant(tab))) {
        auto stated = WithVersion(tab);
        return [text = stated ? std::move(*stated) : std::string(editor_->Text())] { return convert::Converted{text, {}}; };
    }
    std::string text(editor_->Text());
    if (HasVariant(tab)) return [text = std::move(text), variant = tab.variant] { return convert::VariantToMdp(text, variant); };
    return [text = std::move(text), format = FormatOfTab(tab).value_or(convert::Format::PlainText)] { return convert::ToMdp(text, format); };
}

// When a file is loaded and each time it is shown rendered, so not while typing.
void MainWindow::UpdateVariant() {
    Tab& tab = Current();
    if (!tab.variantChosen) tab.variant = HasVariant(tab) ? convert::GuessVariant(editor_->Text()) : convert::VariantGuess{};
}

void MainWindow::ChooseVariant() {
    if (!HasVariant(Current()) || Current().loading) return;
    static constexpr const wchar_t* kAbout[convert::kVariants] = {
        L"As github.com shows it.", L"[[Notes]], ==highlights==, %%comments%% and callouts.", L"Footnotes, H~2~O, x^2^, {#names}, [@sources] and ::: boxes.",
        L"Title: and Author: at the top, definitions, raised text.", L"Definitions, abbreviations and {#names}.", L"{: .classes} below a paragraph, definitions. Used by Jekyll.",
        L"Pandoc's, with ```{r} code and ::: {.callout-note}.", L"Markdown with components and import lines.", L"!!! notes, === tabs and ==highlights==.",
        L"[[_TOC_]], >>> quotes, {+added+} and {-removed-}.", L"||Spoilers||, __underline__ and -# small text. Every line break shows.", L">!Spoilers!< and raised^text.",
        L"*Bold* with one star, ~struck~ and <links|with names>. Every line break shows."};
    const convert::VariantGuess found = convert::GuessVariant(editor_->Text());
    std::vector<Choice> choices{{L"Work it out from the text", {}, {}, 0, platform::ToWide(convert::VariantName(found.Best())) + L", " + std::to_wstring(found.Percent(found.Best())) + L"% sure."}};
    for (std::size_t i = 0; i < convert::kVariants; ++i) choices.push_back({platform::ToWide(convert::VariantName(static_cast<convert::Variant>(i))), {}, {}, 0, kAbout[i]});
    const unsigned id = Current().id;
    const auto chosen = Choose(L"Which Markdown is this?", choices);
    if (!chosen || current_ >= tabs_.size() || Current().id != id) return;
    Tab& tab = Current();
    tab.variantChosen = *chosen > 0;
    tab.variant = tab.variantChosen ? convert::Certainly(static_cast<convert::Variant>(*chosen - 1)) : found;
    if (tab.viewing) ShowActiveView();
    UpdateStatus();
}

void MainWindow::UpdateType() {
    Tab& tab = Current();
    if (tab.loading) return;
    mdp::DocumentType type;
    if (const auto named = FormatOf(NameOf(tab)); !tab.large && (!named || *named == convert::Format::PlainText || *named == convert::Format::Xml)) type = mdp::ReadDocumentType(editor_->Head(kHeadSize));
    if (type.type == tab.type.type && type.language == tab.type.language && type.version == tab.type.version) return;
    const bool other = type.language != tab.type.language;
    tab.type = std::move(type);
    if (other) { // Different commands and colours fit now.
        editor_->SetHighlight(ColoringOf(tab));
        UpdateDeck();
    }
    UpdateStatus();
}

void MainWindow::ChooseType() {
    struct Kind {
        const wchar_t* name;
        const wchar_t* about;
        const char *type, *language;
    };
    static constexpr Kind kKinds[] = {
        {L"Text", L"An MDP document for reading: notes, an article, a manual.", "text", ""},
        {L"Mixed", L"An MDP document with several languages or kinds of content.", "mixed", ""},
        {L"Webpage", L"An MDP document that is a page or a site.", "webpage", ""},
        {L"Config (INI)", L"Programs read it as an INI file. MDP goes in its ; comments.", "config", "ini"},
        {L"Config (TOML)", L"A TOML file with MDP in its # comments.", "config", "toml"},
        {L"Config (YAML)", L"A YAML file with MDP in its # comments.", "config", "yaml"},
        {L"Data (XML)", L"An XML file with MDP in its <!-- --> comments.", "data", "xml"},
        {L"Script (Python)", L"Runs in Python, with MDP in its # comments.", "script", "python"},
        {L"Script (PowerShell)", L"Runs in PowerShell, with MDP in its # comments.", "script", "powershell"},
        {L"Script (Shell)", L"Runs in a Unix shell, with MDP in its # comments.", "script", "sh"},
        {L"Code (JavaScript)", L"JavaScript with MDP in its // comments.", "code", "js"},
        {L"Code (C++)", L"C++ with MDP in its // comments.", "code", "cpp"},
        {L"Code (SQL)", L"SQL with MDP in its -- comments.", "code", "sql"}};
    std::vector<Choice> choices;
    for (const Kind& kind : kKinds) choices.push_back({kind.name, {}, {}, 0, kind.about});
    choices.push_back({L"No type", {}, {}, 0, L"Take the type out of the document. An .mdp file still says which version of Markdown Plus it uses."});
    const unsigned id = Current().id;
    const auto chosen = Choose(L"What is this document?", choices);
    if (!chosen || current_ >= tabs_.size() || Current().id != id) return;
    if (Current().viewing) ToggleView();
    mdp::DocumentType type;
    if (*chosen < std::size(kKinds)) type = {kKinds[*chosen].type, kKinds[*chosen].language};
    if (*chosen < std::size(kKinds) || IsMdp(NameOf(Current()))) type.version = Current().type.version ? Current().type.version : mdp::kFormatVersion;
    const std::string text(editor_->Text());
    const std::size_t line = text.find('\n');
    const bool windows = line == std::string::npos ? editor::DescribeLineEnding(Current().format).find(L"CRLF") != std::wstring::npos : line > 0 && text[line - 1] == '\r';
    const mdp::TypeEdit edit = mdp::WriteDocumentType(text, type, windows ? "\r\n" : "\n");
    if (edit.begin != edit.end || !edit.text.empty()) editor_->Replace(edit.begin, edit.end, edit.text);
    UpdateType();
}


std::optional<convert::Format> MainWindow::LanguageOf(const Tab& tab) const {
    const auto format = IsMarkdown(tab) ? std::nullopt : FormatOfTab(tab);
    return format == convert::Format::PlainText ? std::nullopt : format;
}

void MainWindow::ToggleView() {
    Tab& tab = Current();
    if (LessonHere()) return; // Both are there already.
    if (!tab.viewing && !CanView(tab)) return;
    if (!tab.viewing) tab.viewPosition = editor_->ScrollPosition();
    tab.viewing = !tab.viewing;
    if (tab.viewing && findVisible_) ShowFindBar(false);
    ShowActiveView();
    if (!tab.viewing) editor_->SetScrollPosition(tab.viewPosition);
    FocusActiveView();
    UpdateStatus();
    if (aiVisible_) UpdateAiBar(); // Some of its buttons are only for one of the two.
}

void MainWindow::ShowActiveView() {
    Tab& tab = Current();
    Pane& pane = panes_[active_];
    pane.viewJob = ++viewJobs_;
    pane.viewPending = false;
    // View mode is a safety gate: nothing may change the text behind it.
    editor_->SetReadOnly(tab.viewing || tab.loading || tab.inexact);
    UpdateDeck();
    if (const bool lesson = LessonHere(); lesson != lessonShown_) {
        lessonShown_ = lesson;
        ShowWindow(lesson_.Window(), lesson ? SW_SHOWNA : SW_HIDE);
        Layout();
    }
    UpdateOutline();
    UpdateWords();
    if (!tab.viewing) {
        ShowWindow(editor_->Window(), SW_SHOW);
        if (LessonHere()) ShowLessonPage();
        else web_->Hide();
        ShowMixed();
        CheckSpelling();
        return;
    }
    if (findVisible_) ShowFindBar(false);
    const bool html = LanguageOf(tab) == convert::Format::Html; // Shown as it is.
    UpdateVariant();
    if (html || InComments(tab) || (IsMarkdown(tab) && !HasVariant(tab))) {
        const std::optional<std::string> stated = WithVersion(tab);
        ShowPage(stated ? std::string_view(*stated) : editor_->Text(), html);
    } else if (editor_->Text().size() <= kQuickPage) {
        ShowPage(AsMdp(tab)().text, false);
    } else {
        pane.viewPending = true;
        if (GetFocus() == editor_->Window()) SetFocus(window_);
        web_->Hide();
        HideEditor();
        InBackground([work = AsMdp(tab), window = window_, job = pane.viewJob] {
            std::unique_ptr<std::string> page;
            try {
                page = std::make_unique<std::string>(work().text);
            } catch (const std::bad_alloc&) { // Said by sending nothing.
            }
            if (PostMessageW(window, kPageMadeMessage, job, reinterpret_cast<LPARAM>(page.get()))) (void)page.release();
        });
    }
}

void MainWindow::Print() {
    constexpr std::size_t kColored = 2 * 1024 * 1024; // Above this the text is printed without colours.
    const Tab& tab = Current();
    if (tab.loading) return;
    if (tab.large) return (void)Ask(tab.name + L" is too large to print.", MB_OK | MB_ICONINFORMATION);
    const auto format = FormatOfTab(tab);
    const bool html = LanguageOf(tab) == convert::Format::Html;
    const bool own = html || InComments(tab) || (IsMarkdown(tab) && !HasVariant(tab));
    const bool page = own || IsMarkdown(tab) || (format && *format != convert::Format::PlainText);
    const std::wstring folder = tab.path.empty() ? tab.folder : std::filesystem::path(tab.path).parent_path().wstring();
    std::function<convert::Converted()> text;
    if (page && !own) text = AsMdp(tab);
    else if (page) text = [now = std::string(editor_->Text())] { return convert::Converted{now, {}}; };

    const std::string written = editor_->WrittenText();
    std::vector<convert::PrintRun> runs;
    if (written.size() <= kColored) {
        const editor::Palette paper = PaperTheme().editor;
        for (const auto& run : editor_->ColorsOn(paper, CurrentTheme().editor, dpi_)) {
            char color[24];
            snprintf(color, sizeof color, "color:#%02x%02x%02x;", GetRValue(run.color), GetGValue(run.color), GetBValue(run.color));
            runs.push_back({run.size, std::string(run.color == paper.text ? "" : color) + (run.bold ? "font-weight:bold;" : "") + (run.italic ? "font-style:italic;" : "")});
        }
    }
    auto made = Meanwhile(window_, instance_, L"Preparing " + tab.name + L"...", [=, name = platform::ToUtf8(tab.name), based = !folder.empty(), css = std::string(PrintStyle())] {
        PrintChoice choice;
        if (text) choice.view = convert::PageForPrinting(text().text, html ? convert::PrintKind::Html : convert::PrintKind::Mdp, name, based ? "https://doc.mdpp.invalid/" : "", css);
        choice.edit = convert::PageForPrinting(written, convert::PrintKind::PlainText, name, "", css, runs);
        return choice;
    });
    if (!made) return;
    if (made->view && std::ranges::any_of(std::initializer_list<std::string_view>{"data-math=\"", "language-math", "language-mermaid"}, [&](std::string_view each) { return made->view->html.find(each) != std::string::npos; })) {
        struct Drawing {
            platform::UniqueHandle done{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
            std::string html;
        };
        const auto drawing = std::make_shared<Drawing>();
        web_->Draw(window_, made->view->html, [drawing](std::string html) {
            drawing->html = std::move(html);
            SetEvent(drawing->done.get());
        });
        if (!WaitWithWords(window_, instance_, L"Drawing the formulas and diagrams...", drawing->done.get())) return;
        if (!drawing->html.empty()) made->view->html = std::move(drawing->html); // Otherwise they are printed as text.
    }
    if (!PrintDocument(window_, instance_, *made, folder, settings_.pictures)) Ask(L"Printing needs Microsoft's WebView2 Runtime, which Windows 11 has. It may be missing or too old here.", MB_OK | MB_ICONERROR);
    FocusActiveView();
}

// Away and painted over: the page is see-through, and once it is there Windows no longer
// paints below it.
void MainWindow::HideEditor() {
    if (!IsWindowVisible(editor_->Window())) return;
    RECT area;
    GetWindowRect(editor_->Window(), &area);
    MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&area), 2);
    ShowWindow(editor_->Window(), SW_HIDE);
    RedrawWindow(window_, &area, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
}

void MainWindow::ShowPage(std::string_view text, bool html) {
    const Tab& tab = Current();
    WebView::Events events;
    events.failed = [this] {
        webFailed_ = true;
        for (auto& each : tabs_) each->viewing = false;
        for (int i = 0; i < (split_ ? 2 : 1); ++i) {
            ShowActiveView();
            if (split_) SwitchPane();
        }
        if (LessonHere()) Layout();
        UpdateStatus();
        Ask(L"Rendered view is not available: the Microsoft Edge WebView2 Runtime did not start.\n\nFiles open as text instead.",
            MB_OK | MB_ICONINFORMATION);
    };
    events.scrolled = [this, id = tab.id](double position) {
        if (const std::size_t index = IndexOf(id); index < tabs_.size()) tabs_[index]->viewPosition = position;
    };
    events.focused = [this, pane = active_] { ActivatePane(pane); };
    events.openFile = [this](const std::wstring& path) { OpenFiles({path}); };
    events.askLink = [this](const std::wstring& address) {
        if (askedLink_.empty()) PostMessageW(window_, kAskLinkMessage, 0, 0); // One question at a time, and not inside the page's own event.
        askedLink_ = address.substr(0, 1000);
    };
    events.shortcut = [this](UINT key) { return HandleShortcut(key); };
    events.alt = [this](bool down) { HoldAlt(down); };
    const std::wstring folder = tab.path.empty() ? tab.folder : std::filesystem::path(tab.path).parent_path().wstring();
    if (tab.viewing) HideEditor();
    web_->Show(window_, std::move(events), text, folder, tab.viewPosition, html, settings_.pictures);
}

void MainWindow::FocusActiveView() {
    if (panes_[active_].viewPending) SetFocus(window_); // The page takes it when it is there.
    else if (Current().viewing) web_->Focus();
    else SetFocus(editor_->Window());
}

bool MainWindow::HandleShortcut(UINT key) {
    const auto held = [](int modifier) { return GetKeyState(modifier) < 0; };
    const BYTE modifiers = static_cast<BYTE>(FVIRTKEY | (held(VK_CONTROL) ? FCONTROL : 0) | (held(VK_SHIFT) ? FSHIFT : 0) | (held(VK_MENU) ? FALT : 0));
    const auto match = std::ranges::find_if(keys_, [&](const ACCEL& each) { return each.key == key && each.fVirt == modifiers; });
    const auto own = [&](const ACCEL& each) { return each.cmd == match->cmd; };
    if (match == keys_.end() || std::ranges::any_of(kEditKeys, own)) {
        if (key != VK_MENU && key != VK_SHIFT) bubble_.Dismiss();
        if (modifiers == (FVIRTKEY | FALT) && (key == VK_SPACE || (key >= 'A' && key <= 'Z' && titleBar_.HasMenu(static_cast<wchar_t>(key))))) {
            PostMessageW(window_, WM_SYSCOMMAND, SC_KEYMENU, static_cast<LPARAM>(key == VK_SPACE ? key : key - 'A' + 'a'));
            return true;
        }
        return false;
    }
    // Posted: the page must not be closed from inside its own event.
    PostMessageW(window_, WM_COMMAND, match->cmd, 0);
    return true;
}

// --- Find -----------------------------------------------------------------

void MainWindow::ShowFindBar(bool visible) {
    findVisible_ = visible;
    for (HWND control : findControls_) ShowWindow(control, visible ? SW_SHOW : SW_HIDE);
    ShowFound();
    Layout();
    InvalidateRect(window_, nullptr, FALSE);
    if (!visible) FocusActiveView();
}

void MainWindow::RunFind(int command) {
    const HWND status = GetDlgItem(window_, kFindStatus);
    const std::string text = platform::ToUtf8(WindowText(GetDlgItem(window_, kFindText)));
    if (text.empty()) {
        ShowFindBar(true);
        SetFocus(GetDlgItem(window_, kFindText));
        return;
    }
    const editor::SearchOptions options = FindOptions();
    const std::string with = platform::ToUtf8(WindowText(GetDlgItem(window_, kReplaceText)));
    if (command == kReplaceAllButton) {
        const long long count = editor_->ReplaceAll(text, with, options);
        KillTimer(window_, kFoundTimer);
        SetWindowTextW(status, (foundNote_ = count < 0 ? L"That regex is not valid." : std::to_wstring(count) + L" replaced").c_str());
        return;
    }
    const SearchResult result = command == kReplaceButton ? editor_->ReplaceNext(text, with, options)
                                                          : editor_->Find(text, options, command != kFindPrevious);
    ShowFoundCount(result == SearchResult::Wrapped ? L"Went on from the other end" : nullptr);
}

void MainWindow::GoToLine() {
    struct State {
        long long line;
        long long last;
    } state{editor_->Caret().line, editor_->LineCount()};
    const auto procedure = [](HWND dialog, UINT message, WPARAM w, LPARAM l) -> INT_PTR {
        constexpr int kLine = 10;
        if (message == WM_INITDIALOG) {
            SetWindowLongPtrW(dialog, DWLP_USER, l);
            const auto& s = *reinterpret_cast<const State*>(l);
            AddControl(dialog, WC_STATICW, L"Line (1 to " + std::to_wstring(s.last) + L"):", 0, {7, 9, 90, 10}, -1);
            const HWND edit = AddControl(dialog, WC_EDITW, std::to_wstring(s.line), WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, {100, 7, 63, 14}, kLine,
                                         WS_EX_CLIENTEDGE);
            AddControl(dialog, WC_BUTTONW, L"Go", WS_TABSTOP | BS_DEFPUSHBUTTON, {59, 31, 50, 14}, IDOK);
            AddControl(dialog, WC_BUTTONW, L"Cancel", WS_TABSTOP, {113, 31, 50, 14}, IDCANCEL);
            SendMessageW(edit, EM_SETSEL, 0, -1);
            SetFocus(edit);
            return FALSE;
        }
        if (message == WM_COMMAND && (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL)) {
            reinterpret_cast<State*>(GetWindowLongPtrW(dialog, DWLP_USER))->line = GetDlgItemInt(dialog, kLine, nullptr, FALSE);
            EndDialog(dialog, LOWORD(w));
            return TRUE;
        }
        return FALSE;
    };
    if (Dialog(L"Go to Line", 170, 52).Run(instance_, window_, procedure, &state) == IDOK && state.line > 0) editor_->GoToLine(state.line);
}

// --- Commands -------------------------------------------------------------

void MainWindow::UpdateMenu(HMENU menu) {
    const auto enable = [&](int id, bool on) { EnableMenuItem(menu, static_cast<UINT>(id), MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED)); };
    const auto check = [&](int id, bool on) { CheckMenuItem(menu, static_cast<UINT>(id), MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED)); };
    if (menu == recentMenu_) {
        while (DeleteMenu(menu, 0, MF_BYPOSITION)) {
        }
        int id = kRecentFirst;
        for (std::wstring label : settings_.RecentFiles()) {
            for (std::size_t at = 0; (at = label.find(L'&', at)) != std::wstring::npos; at += 2) label.insert(at, 1, L'&');
            AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(id++), label.c_str());
        }
        if (id == kRecentFirst) AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"No recent files");
        return;
    }
    const Tab& tab = Current();
    const bool writable = !editor_->ReadOnly() && !tab.viewing;
    enable(kUndo, writable && editor_->CanUndo());
    enable(kRedo, writable && editor_->CanRedo());
    for (int id : {kReplace, kFindNext, kFindPrevious, kGoToLine, kWrap, kWhitespace, kBookmark}) enable(id, !tab.viewing);
    for (const int id : {kNextBookmark, kPreviousBookmark, kClearBookmarks}) enable(id, !tab.viewing && !editor_->Bookmarks().empty());
    for (const int id : {kFold, kUnfold, kFoldAll, kUnfoldAll}) enable(id, !tab.viewing && editor_->Folds());
    enable(kToggleView, tab.viewing || CanView(tab));
    check(kToggleView, tab.viewing);
    enable(kPaste, writable);
    enable(kComment, writable && editor_->CanComment());
    const bool inTable = writable && editor_->InTable();
    for (int id = kTableRow; id <= kTableTidy; ++id) enable(id, inTable);
    enable(kLanguage, !tab.loading && !tab.large);
    enable(kRunScripts, tab.viewing);
    enable(kConvert, !tab.loading && !tab.large && CanExpand(tab));
    for (int id = kEncodeUtf8; id <= kEncodeAnsi; ++id) enable(id, !PackedIn(tab));
    enable(kDocumentType, !PackedIn(tab));
    enable(kPrint, !tab.loading && !tab.large);
    enable(kAttachments, !tab.loading && !tab.large && IsMarkdown(tab));
    enable(kVariant, !tab.loading && HasVariant(tab));
    enable(kExport, !tab.loading && !tab.large);
    check(kGuide, settings_.guide);
    check(kSideBar, settings_.side);
    check(kOutline, settings_.side && side_.Shown() == SideBar::Page::Outline);
    check(kBeside, split_);
    check(kCompare, comparing_.has_value());
    check(kScrollTogether, together_);
    enable(kScrollTogether, split_ && !comparing_);
    enable(kOtherPane, split_);
    for (const int id : {kNextDifference, kPreviousDifference, kTakeDifference}) enable(id, comparing_ && !comparing_->result.differences.empty());
    check(kSpelling, settings_.spelling);
    enable(kNextMisspelled, Spells(tab));
    check(kSession, settings_.session);
    check(kQuickSlash, settings_.slash);
    enable(kQuick, writable && !PlaceForQuick().plain);
    check(kWebPictures, settings_.pictures);
    check(kAutoUpdate, settings_.updates);
    enable(kCheckUpdates, !updating_);
    enable(kResetKeys, !settings_.keys.empty());
    for (int i = 0; i < 3; ++i) check(kThemeSystem + i, settings_.theme == i);
    for (std::size_t i = 0; i < Layers().size(); ++i) {
        for (std::size_t j = 0; j < Layers()[i].actions.size(); ++j) {
            const int id = kLayerItem + static_cast<int>(i * kLayerSize + j);
            if (GetMenuState(menu, static_cast<UINT>(id), MF_BYCOMMAND) == static_cast<UINT>(-1)) break; // Not in this menu.
            const LayerAction& action = Layers()[i].actions[j];
            const std::wstring label = std::wstring(action.name) + L"\tAlt+" + std::to_wstring(Layers()[i].number) + L", Alt+" + static_cast<wchar_t>(keyMap_.Key(i, j));
            ModifyMenuW(menu, static_cast<UINT>(id), MF_BYCOMMAND | MF_STRING, static_cast<UINT_PTR>(id), label.c_str());
            enable(id, CanRun(action));
            check(id, CanRun(action) && Applies(action));
        }
    }
    enable(kCut, writable);
    const bool aiChanges = !tab.aiChanges.All().empty();
    check(kAiConnect, settings_.ai);
    enable(kAiAllow, !tab.loading && !tab.large && !tab.inexact && tab.aiAccess != AiAccess::Allowed);
    enable(kAiPause, tab.aiAccess == AiAccess::Allowed);
    check(kAiPause, tab.aiPaused);
    enable(kAiStop, tab.aiAccess == AiAccess::Allowed || tab.aiAccess == AiAccess::Asked);
    for (const int id : {kAiKeepAll, kAiUndoAll}) enable(id, aiChanges);
    for (const int id : {kAiNext, kAiKeepOne, kAiUndoOne}) enable(id, aiChanges && !tab.viewing);
    enable(kReload, !tab.path.empty());
    for (int id = kReopenUtf8; id <= kReopenAnsi; ++id) enable(id, !tab.path.empty() && !PackedIn(tab));
    enable(kHistory, tab.history.History() != nullptr);
    enable(kClearHistory, tab.history.History() != nullptr);
    check(kKeepHistory, settings_.history);
    check(kWrap, settings_.wrap);
    check(kWhitespace, settings_.whitespace);
    const Encoding encodings[] = {Encoding::Utf8, Encoding::Utf8Bom, Encoding::Utf16Le, Encoding::Utf16Be, Encoding::Ansi};
    for (int i = 0; i < 5; ++i) check(kEncodeUtf8 + i, tab.format.encoding == encodings[i]);
    const LineEnding endings[] = {LineEnding::CrLf, LineEnding::Lf, LineEnding::Cr};
    for (int i = 0; i < 3; ++i) {
        check(kEolCrLf + i, !tab.format.mixedLineEndings && tab.format.lineEnding == endings[i]);
        enable(kEolCrLf + i, writable && !PackedIn(tab));
    }
}

void MainWindow::OnCommand(int id, int code) {
    // Cut, copy, paste and undo belong to whichever text box has the focus.
    const HWND focus = GetFocus();
    wchar_t type[8] = {};
    GetClassNameW(focus, type, ARRAYSIZE(type));
    const bool inEdit = _wcsicmp(type, WC_EDITW) == 0;
    if (id >= kRecentFirst && id <= kRecentLast) {
        const std::size_t index = static_cast<std::size_t>(id - kRecentFirst);
        if (index < settings_.RecentFiles().size()) OpenFiles({std::wstring(settings_.RecentFiles()[index])});
        return;
    }
    if (id >= kNewFormat && id <= kNewFormat + static_cast<int>(convert::Format::Rtf)) {
        NewTabIn(static_cast<convert::Format>(id - kNewFormat));
        return;
    }
    if (id > kLayerKey && id <= kLayerKey + 'Z') {
        const std::size_t layer = layers_[ContextIndex(CurrentContext())];
        const RECT box = deckVisible_ ? deck_.KeyBox(static_cast<char>(id - kLayerKey)) : RECT{};
        if (!IsRectEmpty(&box)) bubble_.Press(box, deck_.Color());
        if (const auto action = keyMap_.Find(layer, static_cast<char>(id - kLayerKey))) RunLayerAction(layer, *action);
        return;
    }
    if (id > kTextKey && id <= kTextKey + 'Z') {
        const auto& actions = Layers()[0].actions; // By the letter it started with, whatever the deck uses now.
        const auto found = std::ranges::find(actions, static_cast<char>(id - kTextKey), &LayerAction::key);
        if (found != actions.end()) RunLayerAction(0, static_cast<std::size_t>(found - actions.begin()));
        return;
    }
    if (id >= kLayerItem && id < kLayerItem + static_cast<int>(Layers().size()) * kLayerSize) {
        const std::size_t layer = static_cast<std::size_t>(id - kLayerItem) / kLayerSize, action = static_cast<std::size_t>(id - kLayerItem) % kLayerSize;
        if (action < Layers()[layer].actions.size()) RunLayerAction(layer, action);
        return;
    }
    if (id >= kLayerFirst && id < kLayerFirst + 9) {
        if (const auto layer = LayerNumbered(id - kLayerFirst + 1, CurrentContext())) layers_[ContextIndex(CurrentContext())] = *layer;
        UpdateDeck();
        if (const RECT box = deck_.LayerBox(id - kLayerFirst + 1); deckVisible_ && bubble_.Up() && !IsRectEmpty(&box)) bubble_.Press(box, deck_.Color());
        return;
    }
    if (id >= kLessonLeave && id <= kLessonNext) {
        LessonCommand(id);
        return;
    }
    if (id >= kLineDuplicate && id <= kLineOutdent) {
        using editor::LineEdit;
        constexpr LineEdit kEdits[] = {LineEdit::Duplicate, LineEdit::Delete, LineEdit::MoveUp, LineEdit::MoveDown, LineEdit::Join, LineEdit::Sort,
                                       LineEdit::Trim, LineEdit::Upper, LineEdit::Lower, LineEdit::Indent, LineEdit::Outdent};
        if (!Current().viewing && !editor_->ReadOnly() && MayEdit()) editor_->EditLines(kEdits[id - kLineDuplicate]);
        return;
    }
    if (id >= kAiConnect && id <= kAiUndoOne) {
        AiCommand(id);
        return;
    }
    if ((id >= kBeside && id <= kTakeDifference) || id == kOtherPane || id == kScrollTogether) {
        PaneCommand(id);
        return;
    }
    if (id == kPaneFirst || id == kPaneFirst + 1) {
        if (code == BN_CLICKED) ClickPaneBar(static_cast<std::size_t>(id - kPaneFirst));
        return;
    }
    if ((id >= kSpelling && id <= kSpellLanguage) || (id >= kSuggestion && id <= kSpellIgnore)) {
        SpellingCommand(id);
        return;
    }
    if ((id >= kOpenFolder && id <= kPreviousPlace) || id == kOutline) {
        SideCommand(id);
        return;
    }
    if (Current().viewing) {
        // View mode never changes the document.
        switch (id) {
        case kCopy: web_->Copy(); return;
        case kSelectAll: web_->SelectAll(); return;
        case kFind: web_->Find(); return;
        case kRunScripts: web_->ToggleScripts(); return;
        case kZoomIn: web_->Zoom(1); return;
        case kZoomOut: web_->Zoom(-1); return;
        case kZoomReset: web_->Zoom(0); return;
        case kUndo: case kRedo: case kCut: case kPaste: case kReplace: case kFindNext: case kFindPrevious: case kGoToLine:
        case kTableRow: case kTableRowDelete: case kTableColumn: case kTableColumnDelete: case kTableLeft: case kTableCenter: case kTableRight: case kTableTidy:
        case kWrap: case kWhitespace: case kComment: case kFold: case kUnfold: case kFoldAll: case kUnfoldAll:
        case kBookmark: case kNextBookmark: case kPreviousBookmark: case kClearBookmarks: case kEolCrLf: case kEolLf: case kEolCr: return;
        default: break;
        }
    }
    const bool changes = (!inEdit && (id == kCut || id == kPaste)) || id == kComment || id == kReplaceButton || id == kReplaceAllButton;
    if (changes && !MayEdit()) return;
    switch (id) {
    case kToggleView:
        if (!Current().viewing || MayEdit()) ToggleView();
        break;
    case kImport: Import(); break;
    case kExport: Export(); break;
    case kAttachments:
        if (IsMarkdown(Current()) && !Current().large && !Current().loading) OpenAttachments();
        break;
    case kConvert:
        if (CanExpand(Current())) ExpandIntoMdp(true);
        break;
    case kGuide:
        settings_.guide = !settings_.guide;
        UpdateDeck();
        break;
    case kFindAnything: FindAnything(); break;
    case kPrint: Print(); break;
    case kQuick: QuickInsert(false); break;
    case kQuickSlash:
        settings_.slash = !settings_.slash;
        settings_.Save();
        break;
    case kGlass: ChooseTint(); break;
    case kDocumentType:
        if (!Current().loading && !Current().large && !Current().inexact && !PackedIn(Current())) ChooseType();
        break;
    case kVariant: ChooseVariant(); break;
    case kReadAs: case kReadAs + 1: case kReadAs + 2: case kReadAs + 3: case kReadAs + 4: ReadAs(static_cast<convert::Markup>(id - kReadAs)); break;
    case kTour: StartTour(TourSteps()); break;
    case kLearn: OpenLearn(); break;
    case kAbout: ShowAbout(); break;
    case kFileTypes: ShowFileTypes(window_, instance_); break;
    case kCheckUpdates: CheckForUpdates(true); break;
    case kAutoUpdate:
        settings_.updates = !settings_.updates;
        settings_.Save();
        break;
    case kSession:
        settings_.session = !settings_.session;
        settings_.Save();
        savedSession_.clear();
        if (!settings_.session && sessionReady_) DeleteFileW(SessionFile().c_str());
        break;
    case kWebPictures:
        settings_.pictures = !settings_.pictures;
        settings_.Save();
        if (Current().viewing) ShowActiveView();
        break;
    case kAskFormats:
        settings_.toMdp.clear();
        settings_.Save();
        for (auto& tab : tabs_) tab->formatChosen = false;
        break;
    case kDeckFocus:
        if (deckVisible_) deck_.TakeFocus();
        break;
    case kResetKeys:
        keyMap_.Reset();
        KeysChanged();
        break;
    case kThemeSystem:
    case kThemeLight:
    case kThemeDark:
        settings_.theme = id - kThemeSystem;
        ChooseTheme(static_cast<ThemeChoice>(settings_.theme));
        UpdateLook();
        break;
    case kNew: NewTab(); break;
    case kOpen: OpenDialog(); break;
    case kSave: Save(current_, false); break;
    case kSaveAs: Save(current_, true); break;
    case kSaveAll: {
        const unsigned shown = Current().id;
        for (std::size_t i = 0; i < tabs_.size(); ++i) {
            if (tabs_[i]->Dirty() && !Save(i, false)) break;
        }
        ShowTab(IndexOf(shown));
        break;
    }
    case kReload:
        if (!Current().path.empty() && !Current().loading &&
            (!Current().Dirty() || Ask(L"Reloading discards your unsaved changes to " + Current().name + L".", MB_OKCANCEL | MB_ICONWARNING) == IDOK)) {
            StartLoading(Current(), std::nullopt);
        }
        break;
    case kClose: CloseTab(current_); break;
    case kExit: SendMessageW(window_, WM_CLOSE, 0, 0); break;
    case kUndo: inEdit ? static_cast<void>(SendMessageW(focus, EM_UNDO, 0, 0)) : editor_->Undo();
        if (!inEdit && editor_->HidesText()) HidePackedFiles();
        break;
    case kRedo:
        editor_->Redo();
        HidePackedFiles();
        break;
    case kCut: inEdit ? static_cast<void>(SendMessageW(focus, WM_CUT, 0, 0)) : editor_->Cut(); break;
    case kCopy: inEdit ? static_cast<void>(SendMessageW(focus, WM_COPY, 0, 0)) : editor_->Copy(); break;
    case kPaste:
        if (inEdit) SendMessageW(focus, WM_PASTE, 0, 0);
        else if (!PutPictures(platform::ClipboardPictures(window_))) editor_->Paste();
        break;
    case kSelectAll: inEdit ? static_cast<void>(SendMessageW(focus, EM_SETSEL, 0, -1)) : editor_->SelectAll(); break;
    case kFind:
    case kReplace: {
        const std::string selected = editor_->SelectedText();
        if (!selected.empty() && selected.size() < 200 && selected.find_first_of("\r\n") == std::string::npos) {
            SetDlgItemTextW(window_, kFindText, platform::ToWide(selected).c_str());
        }
        ShowFindBar(true);
        const HWND box = GetDlgItem(window_, id == kFind ? kFindText : kReplaceText);
        SetFocus(box);
        SendMessageW(box, EM_SETSEL, 0, -1);
        break;
    }
    case kFindNext:
    case kFindPrevious: RunFind(id); break;
    case kFindNextButton:
    case IDOK: RunFind(kFindNext); break;
    case kFindPreviousButton: RunFind(kFindPrevious); break;
    case kReplaceButton:
    case kReplaceAllButton: RunFind(id); break;
    case kFindClose:
    case IDCANCEL: ShowFindBar(false); break;
    case kReplaceText:
        break;
    case kFindText:
        if (code == EN_CHANGE) ShowFound();
        break;
    case kMatchCase: case kWholeWord: case kRegex: ShowFound(); break;
    case kComment: editor_->ToggleComment(); break;
    case kFold:
    case kUnfold:
        if (!editor_->FoldAt(id == kFold)) MessageBeep(MB_OK);
        break;
    case kFoldAll:
    case kUnfoldAll: editor_->FoldAll(id == kFoldAll); break;
    case kBookmark: editor_->ToggleBookmark(); break;
    case kNextBookmark:
    case kPreviousBookmark:
        if (!editor_->GoToBookmark(id == kNextBookmark)) MessageBeep(MB_OK);
        break;
    case kClearBookmarks: editor_->ClearBookmarks(); break;
    case kCounts: ShowCounts(); break;
    case kTableRow: case kTableRowDelete: case kTableColumn: case kTableColumnDelete: case kTableLeft: case kTableCenter: case kTableRight: case kTableTidy:
        if (!editor_->InTable()) MessageBeep(MB_OK);
        else if (MayEdit()) editor_->ChangeTable(TableEditOf(id));
        break;
    case kSettings: OpenSettings(); break;
    case kLanguage: ChooseLanguage(); break;
    case kGoToLine: GoToLine(); break;
    case kHistory: OpenHistory(); break;
    case kClearHistory: ClearHistory(); break;
    case kKeepHistory:
        RecordChanges();
        settings_.history = !settings_.history;
        // Turning it off stops recording at once; what exists stays until cleared.
        if (!settings_.history) {
            for (auto& tab : tabs_) {
                tab->history.DropLeftBehind();
                tab->history.Stop();
            }
        } else {
            Ask(L"History starts for files you open or save from now on.", MB_OK | MB_ICONINFORMATION);
        }
        break;
    case kWrap:
        settings_.wrap = !settings_.wrap;
        for (int i = 0; i < (split_ ? 2 : 1); ++i) {
            editor_->SetWrap(Wraps(Current()));
            if (split_) SwitchPane();
        }
        break;
    case kWhitespace:
        settings_.whitespace = !settings_.whitespace;
        EachEditor([&](editor::EditorView& view) { view.SetShowWhitespace(settings_.whitespace); });
        break;
    case kZoomIn: editor_->Zoom(1); break;
    case kZoomOut: editor_->Zoom(-1); break;
    case kZoomReset: editor_->Zoom(0); break;
    case kNextTab: ShowTab((current_ + 1) % tabs_.size()); break;
    case kPreviousTab: ShowTab((current_ + tabs_.size() - 1) % tabs_.size()); break;
    case kReopenUtf8: Reopen(Encoding::Utf8); break;
    case kReopenUtf16Le: Reopen(Encoding::Utf16Le); break;
    case kReopenUtf16Be: Reopen(Encoding::Utf16Be); break;
    case kReopenAnsi: Reopen(Encoding::Ansi); break;
    case kEncodeUtf8: SetEncoding(Encoding::Utf8); break;
    case kEncodeUtf8Bom: SetEncoding(Encoding::Utf8Bom); break;
    case kEncodeUtf16Le: SetEncoding(Encoding::Utf16Le); break;
    case kEncodeUtf16Be: SetEncoding(Encoding::Utf16Be); break;
    case kEncodeAnsi: SetEncoding(Encoding::Ansi); break;
    case kEolCrLf: SetLineEnding(LineEnding::CrLf); break;
    case kEolLf: SetLineEnding(LineEnding::Lf); break;
    case kEolCr: SetLineEnding(LineEnding::Cr); break;
    default: break;
    }
}

LRESULT MainWindow::OnNotify(const NMHDR& header) {
    if (const auto drawn = DrawButton(header)) return *drawn;
    if (header.hwndFrom == status_) {
        if (header.code == NM_CLICK) OpenStatusMenu(static_cast<int>(reinterpret_cast<const NMMOUSE&>(header).dwItemSpec));
        return 0;
    }
    if (header.hwndFrom == tabControl_) {
        if (header.code == TCN_SELCHANGE) {
            ShowTab(static_cast<std::size_t>(TabCtrl_GetCurSel(tabControl_)));
            FocusActiveView();
        }
        return 0;
    }
    if (tabs_.empty()) return 0;
    if (split_ && header.hwndFrom == Other().editor.Window()) return OnOtherEditor(1 - active_, reinterpret_cast<const SCNotification&>(header));
    if (header.hwndFrom != editor_->Window()) return 0;
    switch (header.code) {
    case SCN_SAVEPOINTLEFT:
    case SCN_SAVEPOINTREACHED:
        // Loading passes through both; FinishLoading settles the state after it.
        Current().modified = header.code == SCN_SAVEPOINTLEFT;
        UpdateTabLabel(current_);
        break;
    case SCN_UPDATEUI:
        editor_->KeepCaretVisible();
        editor_->ShowTints();
        editor_->MatchBrackets();
        editor_->ShowMisspelledAgain();
        ScrollAlong(active_);
        MarkHeading();
        if (findVisible_) ShowFoundCount();
        if (Current().aiMarksStale) {
            const bool any = !Current().aiChanges.All().empty();
            ShowAiMarks();
            if (any || aiVisible_) UpdateAiBar();
        }
        UpdateStatus();
        UpdateDeck();
        break;
    case SCN_CHARADDED:
        editor_->Typed(reinterpret_cast<const SCNotification&>(header).ch);
        // Not from in here: the finder has a message loop of its own.
        if (reinterpret_cast<const SCNotification&>(header).ch == '/' && settings_.slash && CurrentContext() == Context::Writing && !Current().large) PostMessageW(window_, kSlashMessage, 0, 0);
        break;
    case SCN_MARGINCLICK: editor_->ClickMargin(reinterpret_cast<const SCNotification&>(header)); break;
    case SCN_NEEDSHOWN: editor_->ShowLinesFor(reinterpret_cast<const SCNotification&>(header)); break;
    case SCN_STYLENEEDED: editor_->StyleTo(static_cast<std::size_t>(reinterpret_cast<const SCNotification&>(header).position)); break;
    case SCN_MODIFIED:
        editor_->NoteChange(reinterpret_cast<const SCNotification&>(header));
        NoteForAi(reinterpret_cast<const SCNotification&>(header));
        if (reinterpret_cast<const SCNotification&>(header).modificationType & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT)) {
            MixedOutdated();
            FoundOutdated();
            ++spellJob_;
            SetTimer(window_, kMixedTimer, kMixedDelayMs, nullptr);
            LessonChanged();
        }
        if (reinterpret_cast<const SCNotification&>(header).linesAdded != 0) editor_->UpdateLineNumberWidth();
        break;
    default: break;
    }
    return 0;
}

} // namespace mdpp::ui
