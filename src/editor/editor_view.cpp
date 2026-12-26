#include "editor_view.h"

#include <ILexer.h>
#include <Lexilla.h>
#include <SciLexer.h>
#include <Scintilla.h>
#include <commctrl.h>

#include <algorithm>
#include <utility>

#include "../platform/win32.h"
#include "gpu_surface.h"

namespace mdpp::editor {
namespace {

constexpr int kLineNumberMargin = 0, kBookmarkMargin = 1, kFoldMargin = 2;
constexpr int kRoom = 254; // No lexer goes that far. // The style of the room beside lines that only the other text has.
constexpr int kSmallMargin = 15; // Wide, at 96 DPI.
constexpr int kBookmark = 2, kOnlyHere = 3, kChangedLine = 4; // Markers, like the next one.
constexpr std::size_t kMostFolded = 4 * 1024 * 1024; // Of text, to look for headings in.
constexpr int kTextGap = 14;
constexpr int kHiddenMarker = 1; // On the first hidden line, so it moves with the text.
constexpr LRESULT kBadPattern = -2;
constexpr int kTextTint = INDICATOR_CONTAINER, kBackTint = INDICATOR_CONTAINER + 1, kAiText = INDICATOR_CONTAINER + 2, kQuestion = INDICATOR_CONTAINER + 3, kFound = INDICATOR_CONTAINER + 4, kOwnBracket = INDICATOR_CONTAINER + 5, kMisspelled = INDICATOR_CONTAINER + 6, kDifferent = INDICATOR_CONTAINER + 7;
constexpr wchar_t kFont[] = L"Cascadia Mono"; // Comes with Windows 11.
constexpr wchar_t kFallbackFont[] = L"Consolas";
constexpr LRESULT kMostSelected = 1024 * 1024; // Of selected text, to count the characters of on every key.
constexpr LRESULT kMostMatched = 2 * 1024 * 1024; // Of text, to look for a bracket's partner in on every key.
constexpr LRESULT kLongLine = 20'000; // Longer lines are not searched for marks on every key.

std::string EditorFont(const std::wstring& chosen) {
    const wchar_t* const kUsual = chosen.empty() || chosen.size() >= LF_FACESIZE ? kFont : chosen.c_str();
    LOGFONTW wanted{};
    wanted.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(wanted.lfFaceName, kUsual);
    bool found = false;
    const HDC dc = GetDC(nullptr);
    EnumFontFamiliesExW(dc, &wanted, [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM result) {
        *reinterpret_cast<bool*>(result) = true;
        return 0;
    }, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return platform::ToUtf8(found ? kUsual : kFallbackFont);
}

// The first three come from our change to Scintilla; see vendor/README.md.
constexpr UINT kBegin = WM_APP + 0x100, kEnd = WM_APP + 0x101, kOffer = WM_APP + 0x102, kGpuLost = WM_APP + 0x103;
constexpr int kMostLosses = 5; // Of the graphics card. Then the processor draws until the next start.

int EolMode(LineEnding ending) {
    return ending == LineEnding::CrLf ? SC_EOL_CRLF : ending == LineEnding::Lf ? SC_EOL_LF : SC_EOL_CR;
}

} // namespace

TextBuffer::TextBuffer(TextBuffer&& other) noexcept { *this = std::move(other); }

TextBuffer& TextBuffer::operator=(TextBuffer&& other) noexcept {
    std::swap(view_, other.view_);
    std::swap(document_, other.document_);
    std::swap(caret_, other.caret_);
    std::swap(anchor_, other.anchor_);
    std::swap(firstLine_, other.firstLine_);
    std::swap(folded_, other.folded_);
    std::swap(bookmarks_, other.bookmarks_);
    std::swap(highlight_, other.highlight_);
    std::swap(language_, other.language_);
    std::swap(indent_, other.indent_);
    std::swap(indented_, other.indented_);
    std::swap(tints_, other.tints_);
    std::swap(tintBegin_, other.tintBegin_);
    std::swap(tintEnd_, other.tintEnd_);
    return *this;
}

TextBuffer::~TextBuffer() {
    if (document_ && IsWindow(view_->window_)) view_->Send(SCI_RELEASEDOCUMENT, 0, document_);
}

EditorView::EditorView() = default;
EditorView::~EditorView() = default;

bool EditorView::RegisterWindowClass(HINSTANCE instance) { return Scintilla_RegisterClasses(instance) != 0; }
void EditorView::UnregisterWindowClass() { Scintilla_ReleaseResources(); }

bool EditorView::Create(HWND parent, HINSTANCE instance) {
    window_ = CreateWindowExW(0, L"Scintilla", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN, 0, 0, 0, 0, parent, nullptr,
                              instance, nullptr);
    if (!window_) return false;
    direct_ = reinterpret_cast<decltype(direct_)>(SendMessageW(window_, SCI_GETDIRECTFUNCTION, 0, 0));
    directPointer_ = SendMessageW(window_, SCI_GETDIRECTPOINTER, 0, 0);
    Send(SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITE);
    Send(SCI_SETBUFFEREDDRAW, 0);
    Send(SCI_SETMARGINTYPEN, kLineNumberMargin, SC_MARGIN_NUMBER);
    Send(SCI_SETMARGINTYPEN, kBookmarkMargin, SC_MARGIN_SYMBOL);
    Send(SCI_SETMARGINMASKN, kBookmarkMargin, 1 << kBookmark | 1 << kOnlyHere | 1 << kChangedLine); // Scintilla only colours lines for markers that a margin has.
    for (const int id : {kOnlyHere, kChangedLine}) Send(SCI_MARKERDEFINE, id, SC_MARK_BACKGROUND);
    Send(SCI_SETMARGINSENSITIVEN, kBookmarkMargin, TRUE);
    Send(SCI_SETMARGINTYPEN, kFoldMargin, SC_MARGIN_SYMBOL);
    Send(SCI_SETMARGINMASKN, kFoldMargin, SC_MASK_FOLDERS);
    Send(SCI_SETMARGINSENSITIVEN, kFoldMargin, TRUE);
    Send(SCI_SETAUTOMATICFOLD, SC_AUTOMATICFOLD_CLICK | SC_AUTOMATICFOLD_CHANGE); // Not SHOW: it would bring out packed files.
    Send(SCI_SETDEFAULTFOLDDISPLAYTEXT, 0, reinterpret_cast<LPARAM>(" \xE2\x8B\xAF ")); // Three dots.
    Send(SCI_FOLDDISPLAYTEXTSETSTYLE, SC_FOLDDISPLAYTEXT_BOXED);
    Send(SCI_MARKERDEFINE, kBookmark, SC_MARK_BOOKMARK);
    for (int id = SC_MARKNUM_FOLDEREND; id <= SC_MARKNUM_FOLDEROPEN; ++id) Send(SCI_MARKERDEFINE, id, SC_MARK_EMPTY);
    for (const int id : {SC_MARKNUM_FOLDER, SC_MARKNUM_FOLDEREND}) Send(SCI_MARKERDEFINE, id, SC_MARK_ARROW);
    for (const int id : {SC_MARKNUM_FOLDEROPEN, SC_MARKNUM_FOLDEROPENMID}) Send(SCI_MARKERDEFINE, id, SC_MARK_ARROWDOWN);
    Send(SCI_SETMARGINLEFT, 0, kTextGap);
    Send(SCI_SETSCROLLWIDTHTRACKING, 1);
    Send(SCI_SETSCROLLWIDTH, 1);
    Send(SCI_SETMULTIPLESELECTION, 1);
    Send(SCI_SETADDITIONALSELECTIONTYPING, 1);
    Send(SCI_SETMULTIPASTE, SC_MULTIPASTE_EACH);
    Send(SCI_SETIDLESTYLING, SC_IDLESTYLING_TOVISIBLE);
    Send(SCI_SETLAYOUTCACHE, SC_CACHE_PAGE);
    // Undo and the rest come from the app's menu; drop Scintilla's own popup.
    Send(SCI_USEPOPUP, SC_POPUP_NEVER);
    // Ctrl+letter combinations without a command would insert control characters.
    for (int key = 'A'; key <= 'Z'; ++key) Send(SCI_CLEARCMDKEY, key + (SCMOD_CTRL << 16));
    for (int key = 'A'; key <= 'Z'; ++key) Send(SCI_CLEARCMDKEY, key + ((SCMOD_CTRL | SCMOD_SHIFT) << 16));
    return true;
}

LRESULT EditorView::Send(unsigned message, WPARAM w, LPARAM l) const { return direct_(directPointer_, message, w, l); }

TextBuffer EditorView::CreateBuffer(std::size_t expectedBytes) {
    Leave(); // Making a document makes Scintilla forget what is folded in the shown one.
    TextBuffer buffer;
    buffer.view_ = this;
    buffer.document_ = Send(SCI_CREATEDOCUMENT, expectedBytes, SC_DOCUMENTOPTION_DEFAULT);
    if (shown_) Enter();
    return buffer;
}

void EditorView::Show(TextBuffer& buffer) {
    if (shown_ == &buffer) return;
    Leave();
    shown_ = &buffer;
    Enter();
}

void EditorView::Leave() {
    if (!shown_) return;
    shown_->caret_ = Send(SCI_GETCURRENTPOS);
    shown_->anchor_ = Send(SCI_GETANCHOR);
    shown_->firstLine_ = Send(SCI_DOCLINEFROMVISIBLE, Send(SCI_GETFIRSTVISIBLELINE));
    shown_->folded_ = Folded();
    shown_->bookmarks_ = Bookmarks();
}

void EditorView::Enter() {
    const TextBuffer& buffer = *shown_;
    Send(SCI_SETDOCPOINTER, 0, buffer.document_);
    Send(SCI_SETCODEPAGE, SC_CP_UTF8);
    ApplyIndent();
    ApplyLooks();
    foundAt_.reset();
    unwritten_.reset();
    Send(SCI_SETSCROLLWIDTH, 1);
    ShowFoldMargin();
    for (const LRESULT line : buffer.folded_) Send(SCI_FOLDLINE, line, SC_FOLDACTION_CONTRACT);
    Send(SCI_SETSEL, buffer.anchor_, buffer.caret_);
    Send(SCI_SETFIRSTVISIBLELINE, Send(SCI_VISIBLEFROMDOCLINE, buffer.firstLine_));
    HideMarked(); // Which lines are hidden is not kept with the document.
    UpdateLineNumberWidth();
}

void EditorView::Forget(const TextBuffer& buffer) {
    if (shown_ != &buffer) return;
    changed_ = false;
    shown_ = nullptr;
    Send(SCI_SETDOCPOINTER, 0, 0);
}

void EditorView::Release() {
    if (!shown_) return;
    Leave();
    Forget(*shown_);
}

void EditorView::ShowCaretLine() {
    if (compared_) Send(SCI_RESETELEMENTCOLOUR, SC_ELEMENT_CARET_LINE_BACK);
    else Send(SCI_SETELEMENTCOLOUR, SC_ELEMENT_CARET_LINE_BACK, 0xFF000000 | palette_.currentLine);
}

void EditorView::ShowCompared(const ComparedSide& side) {
    compared_ = true;
    ShowCaretLine();
    for (const int id : {kOnlyHere, kChangedLine}) Send(SCI_MARKERDELETEALL, id);
    Send(SCI_ANNOTATIONCLEARALL);
    for (const ComparedSide::Line& each : side.lines) Send(SCI_MARKERADD, each.line, each.only ? kOnlyHere : kChangedLine);
    for (const auto& [below, lines] : side.gaps) {
        const std::string room(lines - 1, '\n'); // One row more than line breaks. A lone empty row needs something in it.
        Send(SCI_ANNOTATIONSETTEXT, below, reinterpret_cast<LPARAM>((room.empty() ? " " : room).c_str()));
        Send(SCI_ANNOTATIONSETSTYLE, below, kRoom);
    }
    Send(SCI_ANNOTATIONSETVISIBLE, ANNOTATION_STANDARD);
    Send(SCI_SETENDATLASTLINE, FALSE); // Both must be able to scroll equally far.
    std::vector<std::pair<LRESULT, LRESULT>> parts;
    for (const auto& [from, to] : side.parts) parts.emplace_back(static_cast<LRESULT>(from), static_cast<LRESULT>(to));
    SetMarks(kDifferent, std::move(parts), 0, Send(SCI_GETLENGTH));
}

void EditorView::EndCompared() {
    compared_ = false;
    ShowCaretLine();
    for (const int id : {kOnlyHere, kChangedLine}) Send(SCI_MARKERDELETEALL, id);
    Send(SCI_ANNOTATIONCLEARALL);
    Send(SCI_ANNOTATIONSETVISIBLE, ANNOTATION_HIDDEN);
    Send(SCI_SETENDATLASTLINE, TRUE);
    SetMarks(kDifferent, {}, 0, Send(SCI_GETLENGTH));
}

long long EditorView::FirstLine() const { return Send(SCI_GETFIRSTVISIBLELINE); }
void EditorView::ScrollToLine(long long row) { Send(SCI_SETFIRSTVISIBLELINE, static_cast<WPARAM>(std::max(0LL, row))); }

void EditorView::Load(std::string_view utf8, LineEnding ending, const Coloring& coloring, bool readOnly) {
    const std::vector<long long> bookmarks = Bookmarks();
    Send(SCI_SETREADONLY, 0);
    Send(SCI_SETUNDOCOLLECTION, 0);
    Send(SCI_CLEARALL);
    if (shown_) {
        const auto own = writing_.guessIndent ? GuessIndent(utf8, writing_.indent) : std::nullopt;
        shown_->indent_ = own.value_or(writing_.indent);
        shown_->indented_ = own.has_value();
    }
    SetHighlight(coloring);
    // Not SCI_SETTEXT: that stops at the first zero byte.
    Send(SCI_APPENDTEXT, utf8.size(), reinterpret_cast<LPARAM>(utf8.data()));
    Send(SCI_SETUNDOCOLLECTION, 1);
    Send(SCI_EMPTYUNDOBUFFER);
    Send(SCI_SETEOLMODE, EolMode(ending));
    Send(SCI_SETSAVEPOINT);
    Send(SCI_GOTOPOS, 0);
    SetBookmarks(bookmarks);
    UpdateFolds();
    Send(SCI_SETREADONLY, readOnly);
    changed_ = false;
    UpdateLineNumberWidth();
}

void EditorView::SetHighlight(const Coloring& coloring) {
    const Highlight highlight = coloring.kind;
    if (shown_) {
        shown_->highlight_ = highlight;
        shown_->language_ = coloring.language;
        shown_->tintEnd_ = 0;
        ApplyIndent();
        ApplyLooks();
        ShowFoldMargin();
    }
    if (highlight == Highlight::Code) {
        const Language& language = *coloring.language;
        Send(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(CreateLexer(language.lexer.c_str())));
        for (const auto& [key, value] : {std::pair("fold", "1"), {"fold.compact", "0"}, {"fold.comment", "1"}}) Send(SCI_SETPROPERTY, reinterpret_cast<WPARAM>(key), reinterpret_cast<LPARAM>(value));
        for (const auto& [key, value] : language.settings) Send(SCI_SETPROPERTY, reinterpret_cast<WPARAM>(key.c_str()), reinterpret_cast<LPARAM>(value.c_str()));
        for (std::size_t i = 0; i < language.words.size(); ++i) Send(SCI_SETKEYWORDS, i, reinterpret_cast<LPARAM>(language.words[i].c_str()));
        return;
    }
    if (highlight != Highlight::Markdown) { // Without a lexer, Scintilla asks StyleTo.
        Send(SCI_SETILEXER, 0, 0);
        Send(SCI_CLEARDOCUMENTSTYLE);
        return;
    }
    Send(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(CreateLexer("markdown")));
    // Colour whole headings, not only their # marks.
    Send(SCI_SETPROPERTY, reinterpret_cast<WPARAM>("lexer.markdown.header.eolfill"), reinterpret_cast<LPARAM>("1"));
}

void EditorView::StyleTo(std::size_t end) {
    if (!shown_ || shown_->highlight_ == Highlight::Markdown || shown_->highlight_ == Highlight::Code) return;
    if (shown_->highlight_ == Highlight::None) {
        // Nothing to colour. Say it is all done, or Scintilla goes on asking for ever.
        Send(SCI_STARTSTYLING, Send(SCI_GETLENGTH));
        return;
    }
    constexpr std::size_t kMostStyled = 100'000; // Of one line; the rest of a longer one stays plain.
    // One line early: a new underline makes a heading of the line above.
    LRESULT line = std::max<LRESULT>(0, Send(SCI_LINEFROMPOSITION, Send(SCI_GETENDSTYLED)) - 1);
    const LRESULT last = Send(SCI_LINEFROMPOSITION, end);
    const std::string_view text = Text();
    std::size_t at = static_cast<std::size_t>(Send(SCI_POSITIONFROMLINE, line));
    const std::size_t stop = last + 1 < LineCount() ? static_cast<std::size_t>(Send(SCI_POSITIONFROMLINE, last + 1)) : text.size();
    const auto endOf = [&](std::size_t from) { return std::min(text.find_first_of("\r\n", from), text.size()); };
    int state = line > 0 ? static_cast<int>(Send(SCI_GETLINESTATE, line - 1)) : 0;
    // All at once: after a jump far down there can be a great many lines above.
    std::vector<unsigned char> styles(stop - at, 0);
    const std::size_t begin = at;
    for (std::size_t lineEnd = endOf(at); line <= last; ++line) {
        const std::size_t next = std::min(lineEnd + (text.substr(lineEnd, 2) == "\r\n" ? 2 : 1), text.size()), nextEnd = endOf(next);
        const auto words = [&](std::size_t from, std::size_t to) { return text.substr(from, std::min(to - from, kMostStyled)); };
        if (lineEnd > at) state = StyleMarkupLine(shown_->highlight_, words(at, lineEnd), words(next, nextEnd), state, styles.data() + (at - begin));
        Send(SCI_SETLINESTATE, line, state);
        at = next;
        lineEnd = nextEnd;
    }
    Send(SCI_STARTSTYLING, begin);
    if (!styles.empty()) Send(SCI_SETSTYLINGEX, styles.size(), reinterpret_cast<LPARAM>(styles.data()));
}

void EditorView::ShowTints() {
    MarkFound();
    if (!shown_ || shown_->highlight_ == Highlight::None || shown_->highlight_ == Highlight::Code) return;
    constexpr LRESULT kLinesAbove = 200; // Where a colour that reaches the screen may start.
    constexpr std::size_t kMostText = 256 * 1024;
    const LRESULT top = Send(SCI_DOCLINEFROMVISIBLE, Send(SCI_GETFIRSTVISIBLELINE));
    const LRESULT bottom = Send(SCI_DOCLINEFROMVISIBLE, Send(SCI_GETFIRSTVISIBLELINE) + Send(SCI_LINESONSCREEN) + 1);
    const auto begin = static_cast<std::size_t>(Send(SCI_POSITIONFROMLINE, std::max<LRESULT>(0, top - kLinesAbove)));
    const std::size_t end = std::min({static_cast<std::size_t>(Send(SCI_GETLINEENDPOSITION, bottom)), static_cast<std::size_t>(EditableEnd()), begin + kMostText});
    std::vector<Tint> tints = FindTints(shown_->highlight_, Text().substr(begin, end - begin));
    std::erase_if(tints, [&](Tint& tint) {
        tint.begin += begin;
        tint.end += begin;
        const LRESULT style = Send(SCI_GETSTYLEAT, tint.begin); // Code shows its marks as they are.
        return shown_->highlight_ == Highlight::Markdown && (style == SCE_MARKDOWN_CODE || style == SCE_MARKDOWN_CODE2 || style == SCE_MARKDOWN_CODEBK);
    });
    tints = PaintedOn(paper_, tints);
    if (tints == shown_->tints_ && begin == shown_->tintBegin_ && end == shown_->tintEnd_) return;
    for (const int indicator : {kTextTint, kBackTint}) {
        Send(SCI_SETINDICATORCURRENT, indicator);
        Send(SCI_INDICATORCLEARRANGE, begin, static_cast<LPARAM>(end - begin));
    }
    for (const Tint& tint : tints) {
        Send(SCI_SETINDICATORCURRENT, tint.kind == Tint::Kind::Background ? kBackTint : kTextTint);
        Send(SCI_SETINDICATORVALUE, tint.color | SC_INDICVALUEBIT);
        Send(SCI_INDICATORFILLRANGE, tint.begin, static_cast<LPARAM>(tint.end - tint.begin));
    }
    shown_->tints_ = std::move(tints);
    shown_->tintBegin_ = begin;
    shown_->tintEnd_ = end;
}

void EditorView::ReplaceAllText(std::string_view utf8) {
    Send(SCI_SETTARGETRANGE, 0, Send(SCI_GETLENGTH));
    Send(SCI_REPLACETARGET, utf8.size(), reinterpret_cast<LPARAM>(utf8.data()));
    UpdateLineNumberWidth();
}

void EditorView::ReplaceAllText(std::string_view utf8, LineEnding ending) {
    const std::string_view mark = ending == LineEnding::CrLf ? "\r\n" : ending == LineEnding::Lf ? "\n" : "\r";
    std::string text;
    text.reserve(utf8.size() + utf8.size() / 16);
    for (std::size_t at = 0; at < utf8.size();) {
        const std::size_t end = std::min(utf8.find_first_of("\r\n", at), utf8.size());
        text.append(utf8, at, end - at);
        if (end < utf8.size()) text += mark;
        at = end + (utf8.substr(end, 2) == "\r\n" ? 2 : 1);
    }
    ReplaceAllText(text);
    Send(SCI_SETEOLMODE, EolMode(ending));
}

std::string EditorView::WithLineEndings(std::string_view markdown) const {
    const LRESULT mode = Send(SCI_GETEOLMODE);
    std::string out;
    for (const char c : markdown) {
        if (c != '\n') out += c;
        else out += mode == SC_EOL_CRLF ? "\r\n" : mode == SC_EOL_LF ? "\n" : "\r";
    }
    return out;
}

void EditorView::ShowQuestions(const std::vector<Question>& questions) {
    Send(SCI_SETINDICATORCURRENT, kQuestion);
    Send(SCI_INDICATORCLEARRANGE, 0, Send(SCI_GETLENGTH));
    for (const Question& each : questions) {
        Send(SCI_SETINDICATORVALUE, each.value);
        Send(SCI_INDICATORFILLRANGE, each.begin, static_cast<LPARAM>(each.end - each.begin));
    }
}

int EditorView::QuestionAt(std::size_t offset) const { return static_cast<int>(Send(SCI_INDICATORVALUEAT, kQuestion, static_cast<LPARAM>(offset))); }

void EditorView::ShowMisspelled(std::vector<std::pair<std::size_t, std::size_t>> words) {
    const LRESULT caret = HasSelection() ? -1 : Send(SCI_GETCURRENTPOS), end = Send(SCI_GETLENGTH);
    std::vector<std::pair<LRESULT, LRESULT>> marks;
    unwritten_.reset();
    for (const auto& [from, to] : words) {
        const auto begin = static_cast<LRESULT>(from), stop = static_cast<LRESULT>(to);
        if (stop > end) break;
        if (caret > begin && caret <= stop) unwritten_.emplace(from, to);
        else marks.emplace_back(begin, stop);
    }
    SetMarks(kMisspelled, std::move(marks), 0, end);
}

void EditorView::ShowMisspelledAgain() {
    if (!unwritten_) return;
    const auto [begin, end] = *unwritten_;
    if (const std::size_t caret = CaretOffset(); caret > begin && caret <= end) return;
    unwritten_.reset();
    Send(SCI_SETINDICATORCURRENT, kMisspelled);
    Send(SCI_SETINDICATORVALUE, 1);
    Send(SCI_INDICATORFILLRANGE, begin, static_cast<LPARAM>(end - begin));
}

std::optional<std::pair<std::size_t, std::size_t>> EditorView::MisspelledAt(std::size_t offset) const {
    if (!Send(SCI_INDICATORVALUEAT, kMisspelled, static_cast<LPARAM>(offset))) return std::nullopt;
    return std::pair(static_cast<std::size_t>(Send(SCI_INDICATORSTART, kMisspelled, static_cast<LPARAM>(offset))), static_cast<std::size_t>(Send(SCI_INDICATOREND, kMisspelled, static_cast<LPARAM>(offset))));
}

std::optional<std::pair<std::size_t, std::size_t>> EditorView::NextMisspelled() const {
    const auto length = static_cast<std::size_t>(Send(SCI_GETLENGTH)), from = static_cast<std::size_t>(Send(SCI_GETSELECTIONEND));
    const auto first = [&](std::size_t at, std::size_t stop) -> std::optional<std::pair<std::size_t, std::size_t>> {
        while (at < stop) {
            if (const auto word = MisspelledAt(at)) return word;
            const auto next = static_cast<std::size_t>(Send(SCI_INDICATOREND, kMisspelled, static_cast<LPARAM>(at)));
            if (next <= at) break;
            at = next;
        }
        return std::nullopt;
    };
    const auto after = first(from, length);
    return after ? after : first(0, from);
}

std::pair<std::size_t, std::size_t> EditorView::OnScreen() const {
    const LRESULT top = Send(SCI_GETFIRSTVISIBLELINE), bottom = top + Send(SCI_LINESONSCREEN) + 1;
    return {static_cast<std::size_t>(Send(SCI_POSITIONFROMLINE, Send(SCI_DOCLINEFROMVISIBLE, top))), static_cast<std::size_t>(Send(SCI_GETLINEENDPOSITION, Send(SCI_DOCLINEFROMVISIBLE, bottom)))};
}

std::optional<std::size_t> EditorView::OffsetAt(POINT screen) const {
    ScreenToClient(window_, &screen);
    const LRESULT at = Send(SCI_CHARPOSITIONFROMPOINTCLOSE, screen.x, screen.y);
    return at < 0 ? std::nullopt : std::optional(static_cast<std::size_t>(at));
}

std::string_view EditorView::OpenText() const { return Text().substr(0, static_cast<std::size_t>(EditableEnd())); }

std::pair<std::size_t, std::size_t> EditorView::Selection() const {
    const LRESULT limit = EditableEnd();
    return {static_cast<std::size_t>(std::min(Send(SCI_GETSELECTIONSTART), limit)), static_cast<std::size_t>(std::min(Send(SCI_GETSELECTIONEND), limit))};
}

void EditorView::ShowAiText(const std::vector<std::pair<std::size_t, std::size_t>>& ranges, COLORREF color) {
    constexpr int kFill = 45, kOutline = 90;
    Send(SCI_INDICSETSTYLE, kAiText, INDIC_FULLBOX);
    Send(SCI_INDICSETUNDER, kAiText, TRUE);
    Send(SCI_INDICSETFORE, kAiText, static_cast<LPARAM>(color));
    Send(SCI_INDICSETALPHA, kAiText, kFill);
    Send(SCI_INDICSETOUTLINEALPHA, kAiText, kOutline);
    Send(SCI_SETINDICATORCURRENT, kAiText);
    Send(SCI_INDICATORCLEARRANGE, 0, Send(SCI_GETLENGTH));
    for (const auto& [begin, end] : ranges) {
        if (end > begin) Send(SCI_INDICATORFILLRANGE, begin, static_cast<LPARAM>(end - begin));
    }
}

void EditorView::ScrollTo(std::size_t begin, std::size_t end) { Send(SCI_SCROLLRANGE, begin, static_cast<LPARAM>(end)); }

void EditorView::MoveCaret(std::size_t to) { Send(SCI_GOTOPOS, to); }
void EditorView::Select(std::size_t begin, std::size_t end) {
    Send(SCI_ENSUREVISIBLEENFORCEPOLICY, Send(SCI_LINEFROMPOSITION, begin));
    Send(SCI_SETSEL, begin, static_cast<LPARAM>(end));
}

std::size_t EditorView::CaretOffset() const { return static_cast<std::size_t>(Send(SCI_GETCURRENTPOS)); }

void EditorView::ToggleMarks(std::string_view open, std::string_view close) {
    if (ReadOnly()) return;
    const std::string_view all = Text();
    const LRESULT limit = EditableEnd();
    auto begin = static_cast<std::size_t>(std::min(Send(SCI_GETSELECTIONSTART), limit)), end = static_cast<std::size_t>(std::min(Send(SCI_GETSELECTIONEND), limit));
    if (begin == end) {
        const LRESULT line = Send(SCI_LINEFROMPOSITION, begin), start = Send(SCI_POSITIONFROMLINE, line);
        const std::string_view words = all.substr(static_cast<std::size_t>(start), static_cast<std::size_t>(Send(SCI_GETLINEENDPOSITION, line) - start));
        if (const auto pair = MarksAround(words, begin - static_cast<std::size_t>(start), open, close)) { // Typing inside them: take them off.
            const std::string inside(words.substr(pair->open + open.size(), pair->close - pair->open - open.size()));
            const LRESULT from = start + static_cast<LRESULT>(pair->open);
            Send(SCI_SETTARGETRANGE, from, start + static_cast<LRESULT>(pair->close + close.size()));
            Send(SCI_REPLACETARGET, inside.size(), reinterpret_cast<LPARAM>(inside.data()));
            const LRESULT caret = static_cast<LRESULT>(begin - open.size());
            Send(SCI_SETSEL, caret, caret);
            return;
        }
        InsertText(std::string(open) + std::string(close), {});
        const LRESULT inside = static_cast<LRESULT>(begin + open.size());
        Send(SCI_SETSEL, inside, inside);
        return;
    }
    // Words selected inside their marks: work on the marks as well.
    const bool stars = open == "*" || open == "**";
    std::size_t before = begin, after = end;
    if (stars) {
        while (before > 0 && begin - before < 3 && all[before - 1] == '*') --before;
        while (after < all.size() && after - end < 3 && all[after] == '*') ++after;
    } else if (all.substr(0, begin).ends_with(open) && all.substr(end).starts_with(close)) {
        before = begin - open.size();
        after = end + close.size();
    }
    if (before < begin && after > end && HasMarks(all.substr(before, after - before), open, close)) begin = before, end = after;
    const std::string text = editor::ToggleMarks(all.substr(begin, end - begin), open, close);
    Send(SCI_SETTARGETRANGE, begin, static_cast<LPARAM>(end));
    Send(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
    Send(SCI_SETSEL, begin, static_cast<LPARAM>(begin + text.size()));
}

void EditorView::SelectAfter(std::size_t offset) {
    const auto from = static_cast<LRESULT>(offset), end = Send(SCI_GETSELECTIONEND);
    if (HasSelection() && Send(SCI_GETSELECTIONSTART) < from && end > from) Send(SCI_SETSEL, from, end);
}

void EditorView::Restyle(LineStyle style) {
    RestyleWith([&](std::string_view lines) { return RestyleLines(lines, style); }, nullptr);
}

bool EditorView::RestyleWith(const std::function<std::optional<std::string>(std::string_view)>& rule, const std::function<bool(std::string_view)>& joinsAbove) {
    if (ReadOnly()) return true;
    const LRESULT limit = EditableEnd();
    const LRESULT selectionBegin = std::min(Send(SCI_GETSELECTIONSTART), limit), selectionEnd = std::min(Send(SCI_GETSELECTIONEND), limit);
    const LRESULT first = Send(SCI_LINEFROMPOSITION, selectionBegin);
    LRESULT last = Send(SCI_LINEFROMPOSITION, selectionEnd);
    // A selection that ends at the start of a line does not include that line.
    if (last > first && Send(SCI_POSITIONFROMLINE, last) == selectionEnd) --last;
    const auto line = [&](LRESULT number) {
        const LRESULT start = Send(SCI_POSITIONFROMLINE, number);
        return Text().substr(static_cast<std::size_t>(start), static_cast<std::size_t>(Send(SCI_GETLINEENDPOSITION, number) - start));
    };
    if (joinsAbove && last + 1 < LineCount() && joinsAbove(line(last + 1))) ++last;
    const LRESULT begin = Send(SCI_POSITIONFROMLINE, first), end = Send(SCI_GETLINEENDPOSITION, last);
    const auto made = rule(Text().substr(static_cast<std::size_t>(begin), static_cast<std::size_t>(end - begin)));
    if (!made) return false;
    const std::string& text = *made;
    Send(SCI_SETTARGETRANGE, begin, end);
    Send(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
    const LRESULT newEnd = begin + static_cast<LRESULT>(text.size());
    if (selectionBegin == selectionEnd) {
        const LRESULT caret = std::max(begin, newEnd - (end - selectionEnd)); // Stays at the same letter.
        Send(SCI_SETSEL, caret, caret);
    } else {
        Send(SCI_SETSEL, begin, newEnd);
    }
    return true;
}

bool EditorView::InsideMarks(std::string_view open, std::string_view close) const {
    const LRESULT begin = Send(SCI_GETSELECTIONSTART), end = Send(SCI_GETSELECTIONEND), line = Send(SCI_LINEFROMPOSITION, begin);
    const LRESULT start = Send(SCI_POSITIONFROMLINE, line), stop = Send(SCI_GETLINEENDPOSITION, line);
    if (end > stop || stop - start > kLongLine) return false;
    const std::string_view words = Text().substr(static_cast<std::size_t>(start), static_cast<std::size_t>(stop - start));
    const auto from = static_cast<std::size_t>(begin - start), to = static_cast<std::size_t>(end - start);
    if (from != to && HasMarks(words.substr(from, to - from), open, close)) return true;
    const auto pair = MarksAround(words, from, open, close);
    return pair && (from == to || (from == pair->open + open.size() && to == pair->close));
}

LineStyle EditorView::StyleAtCaret() const { return StyleOfLine(LineAtCaret()); }

std::string_view EditorView::LineAtCaret() const {
    const LRESULT line = Send(SCI_LINEFROMPOSITION, Send(SCI_GETSELECTIONSTART)), start = Send(SCI_POSITIONFROMLINE, line);
    const LRESULT length = std::min(Send(SCI_GETLINEENDPOSITION, line) - start, kLongLine);
    return Text().substr(static_cast<std::size_t>(start), static_cast<std::size_t>(length));
}

void EditorView::EditLines(LineEdit edit) {
    if (ReadOnly()) return;
    const LRESULT limit = EditableEnd();
    const LRESULT from = std::min(Send(SCI_GETSELECTIONSTART), limit), to = std::min(Send(SCI_GETSELECTIONEND), limit);
    const std::string_view all = Text();
    const auto replace = [&](LRESULT begin, LRESULT end, const std::string& text) {
        Send(SCI_SETTARGETRANGE, begin, end);
        Send(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
    };
    const auto part = [&](LRESULT begin, LRESULT end) { return all.substr(static_cast<std::size_t>(begin), static_cast<std::size_t>(end - begin)); };
    const std::string ending = WithLineEndings("\n");
    if (from != to && (edit == LineEdit::Upper || edit == LineEdit::Lower)) {
        const std::string text = editor::EditLines(part(from, to), edit, ending);
        replace(from, to, text);
        Send(SCI_SETSEL, from, from + static_cast<LRESULT>(text.size()));
        return;
    }
    LRESULT first = Send(SCI_LINEFROMPOSITION, from), last = Send(SCI_LINEFROMPOSITION, to);
    if (last > first && Send(SCI_POSITIONFROMLINE, last) == to) --last;
    const LRESULT bottom = Send(SCI_LINEFROMPOSITION, limit);
    if (edit == LineEdit::Join && first == last) last = std::min(last + 1, bottom);
    if (edit == LineEdit::MoveUp && first == 0) return;
    if (edit == LineEdit::MoveDown && last >= bottom) return;
    const auto startOf = [&](LRESULT line) { return line > bottom ? limit : Send(SCI_POSITIONFROMLINE, line); };
    const LRESULT oldStart = startOf(first), oldEnd = startOf(last + 1), column = from - oldStart;
    LRESULT begin = startOf(edit == LineEdit::MoveUp ? first - 1 : first);
    const LRESULT end = startOf(edit == LineEdit::MoveDown ? last + 2 : last + 1);
    if (edit == LineEdit::Delete && last >= bottom && first > 0) begin = Send(SCI_GETLINEENDPOSITION, first - 1); // No empty line stays behind.
    const std::string text = editor::EditLines(part(begin, end), edit, ending, {Send(SCI_GETUSETABS) == 0, static_cast<int>(Send(SCI_GETINDENT))});
    if (text == part(begin, end)) return;
    const LRESULT count = last - first + 1;
    replace(begin, end, text);
    const LRESULT target = edit == LineEdit::MoveUp ? first - 1 : edit == LineEdit::MoveDown ? first + 1 : edit == LineEdit::Duplicate ? first + count : first;
    const LRESULT newStart = Send(SCI_POSITIONFROMLINE, std::min(target, LineCount() - 1));
    if (from == to || edit == LineEdit::Delete) {
        const LRESULT caret = std::min(newStart + column, Send(SCI_GETLINEENDPOSITION, std::min(target, LineCount() - 1)));
        Send(SCI_SETSEL, caret, caret);
    } else {
        const LRESULT size = edit == LineEdit::MoveUp || edit == LineEdit::MoveDown || edit == LineEdit::Duplicate ? oldEnd - oldStart : static_cast<LRESULT>(text.size());
        Send(SCI_SETSEL, newStart, std::min(newStart + size, EditableEnd()));
    }
    HideMarked();
    Send(SCI_SCROLLCARET);
}

void EditorView::InsertText(std::string_view utf8, std::string_view select) {
    if (ReadOnly()) return;
    const std::string text = WithLineEndings(utf8);
    const LRESULT begin = Send(SCI_GETSELECTIONSTART);
    Send(SCI_SETTARGETRANGE, begin, Send(SCI_GETSELECTIONEND));
    Send(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
    const std::size_t at = select.empty() ? std::string::npos : text.find(select);
    const LRESULT from = begin + static_cast<LRESULT>(at == std::string::npos ? text.size() : at);
    Send(SCI_SETSEL, from, from + (at == std::string::npos ? 0 : static_cast<LRESULT>(select.size())));
    Send(SCI_SCROLLCARET);
}

void EditorView::InsertBlock(std::string_view markdown, std::string_view select) {
    if (ReadOnly()) return;
    // After the caret's line, with a blank line on both sides.
    const LRESULT line = Send(SCI_LINEFROMPOSITION, Send(SCI_GETSELECTIONEND));
    const bool empty = Send(SCI_LINELENGTH, line) == 0 || Send(SCI_GETLINEENDPOSITION, line) == Send(SCI_POSITIONFROMLINE, line);
    const bool blankAbove = line == 0 || Send(SCI_GETLINEENDPOSITION, line - 1) == Send(SCI_POSITIONFROMLINE, line - 1);
    const bool blankBelow = line + 1 >= LineCount() || Send(SCI_GETLINEENDPOSITION, line + 1) == Send(SCI_POSITIONFROMLINE, line + 1);
    const LRESULT at = Send(SCI_GETLINEENDPOSITION, line);
    Send(SCI_SETSEL, at, at);
    InsertText((empty ? blankAbove ? "" : "\n" : "\n\n") + std::string(markdown) + (blankBelow ? "" : "\n"), select);
}

LRESULT EditorView::HiddenLine() const { return Send(SCI_MARKERNEXT, 0, 1 << kHiddenMarker); }
bool EditorView::HidesText() const { return HiddenLine() >= 0; }

LRESULT EditorView::EditableEnd() const {
    const LRESULT line = HiddenLine();
    return line > 0 ? Send(SCI_GETLINEENDPOSITION, line - 1) : Send(SCI_GETLENGTH);
}

void EditorView::HideMarked() {
    const LRESULT line = HiddenLine();
    if (line > 0) Send(SCI_HIDELINES, line, LineCount() - 1);
}

void EditorView::HideFrom(std::optional<std::size_t> offset) {
    if (const LRESULT hidden = HiddenLine(); hidden >= 0) {
        Send(SCI_MARKERDELETEALL, kHiddenMarker);
        Send(SCI_SHOWLINES, hidden, LineCount() - 1);
    }
    // The first line always stays visible: the caret needs a place to be.
    if (!offset || *offset == 0) return;
    Send(SCI_MARKERDEFINE, kHiddenMarker, SC_MARK_EMPTY);
    Send(SCI_MARKERADD, Send(SCI_LINEFROMPOSITION, *offset), kHiddenMarker);
    HideMarked();
}

void EditorView::KeepCaretVisible() {
    const LRESULT line = HiddenLine();
    if (line <= 0 || HasSelection() || Send(SCI_GETCURRENTPOS) < Send(SCI_POSITIONFROMLINE, line)) return;
    const LRESULT end = Send(SCI_GETLINEENDPOSITION, line - 1);
    Send(SCI_SETSEL, end, end);
    HideMarked();
}

bool EditorView::CaretBeforeHidden() const {
    const LRESULT line = HiddenLine();
    return line > 0 && !HasSelection() && Send(SCI_GETCURRENTPOS) == Send(SCI_GETLINEENDPOSITION, line - 1);
}

void EditorView::Replace(std::size_t begin, std::size_t end, std::string_view markdown) {
    const std::string text = WithLineEndings(markdown);
    Send(SCI_SETTARGETRANGE, begin, static_cast<LPARAM>(end));
    Send(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
}

void EditorView::Group(const std::function<void()>& edits) {
    Send(SCI_BEGINUNDOACTION);
    edits();
    Send(SCI_ENDUNDOACTION);
}

POINT EditorView::CaretPoint() const {
    const LRESULT at = Send(SCI_GETCURRENTPOS);
    POINT point{static_cast<LONG>(Send(SCI_POINTXFROMPOSITION, 0, at)), static_cast<LONG>(Send(SCI_POINTYFROMPOSITION, 0, at) + Send(SCI_TEXTHEIGHT))};
    ClientToScreen(window_, &point);
    return point;
}

void EditorView::ReplaceLines(std::size_t begin, std::size_t end, std::string_view utf8) {
    const auto position = [&](std::size_t line) {
        return line >= static_cast<std::size_t>(LineCount()) ? Send(SCI_GETLENGTH) : Send(SCI_POSITIONFROMLINE, line);
    };
    const LRESULT from = position(begin);
    Send(SCI_SETTARGETRANGE, from, position(end));
    const LRESULT length = Send(SCI_REPLACETARGET, utf8.size(), reinterpret_cast<LPARAM>(utf8.data()));
    Send(SCI_SETSEL, from, from + length);
    Send(SCI_SCROLLCARET);
}

void EditorView::PutLines(std::size_t begin, std::size_t end, std::string_view lines) {
    const LRESULT limit = EditableEnd();
    const auto position = [&](std::size_t line) { return line >= static_cast<std::size_t>(LineCount()) ? limit : std::min(Send(SCI_POSITIONFROMLINE, line), limit); };
    const auto endsLine = [&](LRESULT at) { return at == 0 || Text()[static_cast<std::size_t>(at) - 1] == '\n' || Text()[static_cast<std::size_t>(at) - 1] == '\r'; };
    const LRESULT from = position(begin), to = position(end);
    const bool below = from == limit && !endsLine(from) && !lines.empty(); // The last line has no end of its own yet.
    if (lines.ends_with('\n') && to == limit && (below || (to > from && !endsLine(to)))) lines.remove_suffix(1);
    const std::string text = WithLineEndings((below ? "\n" : "") + std::string(lines));
    Send(SCI_SETTARGETRANGE, from, to);
    Send(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
    Send(SCI_GOTOPOS, from + (below ? static_cast<LRESULT>(WithLineEndings("\n").size()) : 0));
}

void EditorView::NoteChange(const SCNotification& change) {
    const bool inserted = (change.modificationType & SC_MOD_INSERTTEXT) != 0;
    if (!inserted && !(change.modificationType & SC_MOD_DELETETEXT)) return;
    const auto size = static_cast<std::size_t>(Send(SCI_GETLENGTH)), at = static_cast<std::size_t>(change.position),
               length = static_cast<std::size_t>(change.length);
    const std::size_t tail = size - at - (inserted ? length : 0);
    if (!changed_) {
        sizeBefore_ = inserted ? size - length : size + length;
        sameHead_ = at;
        sameTail_ = tail;
        changed_ = true;
    } else {
        sameHead_ = std::min(sameHead_, at);
        sameTail_ = std::min(sameTail_, tail);
    }
}

std::optional<Change> EditorView::TakeChange() {
    if (!std::exchange(changed_, false)) return std::nullopt;
    const std::size_t same = sameHead_ + sameTail_;
    return Change{sameHead_, sizeBefore_ - same, static_cast<std::size_t>(Send(SCI_GETLENGTH)) - same};
}

std::string_view EditorView::Text() const {
    const auto* text = reinterpret_cast<const char*>(Send(SCI_GETCHARACTERPOINTER));
    return {text, static_cast<std::size_t>(Send(SCI_GETLENGTH))};
}

std::string EditorView::Head(std::size_t bytes) const {
    std::string text(std::min(bytes, static_cast<std::size_t>(Send(SCI_GETLENGTH))) + 1, '\0');
    Sci_TextRangeFull range{{0, static_cast<Sci_Position>(text.size() - 1)}, text.data()};
    Send(SCI_GETTEXTRANGEFULL, 0, reinterpret_cast<LPARAM>(&range));
    text.pop_back(); // The terminator.
    return text;
}

bool EditorView::Modified() const { return Send(SCI_GETMODIFY) != 0; }
void EditorView::MarkSaved() { Send(SCI_SETSAVEPOINT); }
void EditorView::SetReadOnly(bool readOnly) { Send(SCI_SETREADONLY, readOnly); }
bool EditorView::ReadOnly() const { return Send(SCI_GETREADONLY) != 0; }

void EditorView::ConvertLineEndings(LineEnding ending) {
    Send(SCI_CONVERTEOLS, EolMode(ending));
    Send(SCI_SETEOLMODE, EolMode(ending));
}

void EditorView::Undo() { Send(SCI_UNDO); }
void EditorView::Redo() { Send(SCI_REDO); }
void EditorView::Cut() { Send(SCI_CUTALLOWLINE); }
void EditorView::Copy() { Send(SCI_COPYALLOWLINE); }
void EditorView::Paste() { Send(SCI_PASTE); }
void EditorView::SelectAll() { Send(SCI_SELECTALL); }
bool EditorView::CanUndo() const { return Send(SCI_CANUNDO) != 0; }
bool EditorView::CanRedo() const { return Send(SCI_CANREDO) != 0; }
bool EditorView::HasSelection() const { return Send(SCI_GETSELECTIONEMPTY) == 0; }

LRESULT EditorView::SearchIn(LRESULT begin, LRESULT end, std::string_view text, const SearchOptions& options) {
    int flags = 0;
    if (options.matchCase) flags |= SCFIND_MATCHCASE;
    if (options.wholeWord && !options.regex) flags |= SCFIND_WHOLEWORD;
    if (options.regex) flags |= SCFIND_REGEXP | SCFIND_CXX11REGEX;
    Send(SCI_SETSEARCHFLAGS, flags);
    Send(SCI_SETTARGETRANGE, begin, end);
    Send(SCI_SETSTATUS, SC_STATUS_OK);
    const LRESULT at = Send(SCI_SEARCHINTARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
    const bool badPattern = Send(SCI_GETSTATUS) == SC_STATUS_WARN_REGEX;
    Send(SCI_SETSTATUS, SC_STATUS_OK);
    return badPattern ? kBadPattern : at;
}

SearchResult EditorView::Find(std::string_view text, const SearchOptions& options, bool forward) {
    if (text.empty()) return SearchResult::NotFound;
    const LRESULT length = EditableEnd();
    LRESULT from = std::min(Send(forward ? SCI_GETSELECTIONEND : SCI_GETSELECTIONSTART), length);
    // An empty regex match (such as ^) must not find itself again.
    const LRESULT targetStart = Send(SCI_GETSELECTIONSTART);
    if (options.regex && forward && targetStart == from && SearchIn(from, length, text, options) == from &&
        Send(SCI_GETTARGETEND) == from) {
        from = Send(SCI_POSITIONAFTER, from);
    }
    LRESULT at = SearchIn(from, forward ? length : 0, text, options);
    SearchResult result = SearchResult::Found;
    if (at == -1) {
        at = SearchIn(forward ? 0 : length, forward ? length : 0, text, options);
        result = SearchResult::Wrapped;
    }
    if (at == -1) return SearchResult::NotFound;
    if (at == kBadPattern) return SearchResult::BadPattern;
    const LRESULT end = Send(SCI_GETTARGETEND);
    Send(SCI_ENSUREVISIBLEENFORCEPOLICY, Send(SCI_LINEFROMPOSITION, at));
    Send(SCI_SETSEL, at, end);
    return result;
}

SearchResult EditorView::ReplaceNext(std::string_view text, std::string_view with, const SearchOptions& options) {
    if (text.empty()) return SearchResult::NotFound;
    const LRESULT begin = Send(SCI_GETSELECTIONSTART), end = Send(SCI_GETSELECTIONEND);
    if (!ReadOnly() && begin != end && SearchIn(begin, end, text, options) == begin && Send(SCI_GETTARGETEND) == end) {
        const LRESULT length =
            Send(options.regex ? SCI_REPLACETARGETRE : SCI_REPLACETARGET, with.size(), reinterpret_cast<LPARAM>(with.data()));
        Send(SCI_SETSEL, begin + length, begin + length);
    }
    return Find(text, options, true);
}

long long EditorView::ReplaceAll(std::string_view text, std::string_view with, const SearchOptions& options) {
    if (text.empty() || ReadOnly()) return 0;
    long long count = 0;
    Send(SCI_BEGINUNDOACTION);
    for (LRESULT from = 0; from <= EditableEnd();) {
        const LRESULT at = SearchIn(from, EditableEnd(), text, options);
        if (at == kBadPattern) {
            Send(SCI_ENDUNDOACTION);
            return -1;
        }
        if (at < 0) break;
        const bool empty = Send(SCI_GETTARGETEND) == at;
        const LRESULT length =
            Send(options.regex ? SCI_REPLACETARGETRE : SCI_REPLACETARGET, with.size(), reinterpret_cast<LPARAM>(with.data()));
        ++count;
        from = at + length;
        if (empty) {
            const LRESULT next = Send(SCI_POSITIONAFTER, from);
            if (next == from) break;
            from = next;
        }
    }
    Send(SCI_ENDUNDOACTION);
    return count;
}

std::string EditorView::SelectedText() const {
    std::string text(static_cast<std::size_t>(Send(SCI_GETSELTEXT)), '\0');
    Send(SCI_GETSELTEXT, 0, reinterpret_cast<LPARAM>(text.data()));
    return text;
}

CaretInfo EditorView::Caret() const {
    const LRESULT at = Send(SCI_GETCURRENTPOS);
    const LRESULT from = Send(SCI_GETSELECTIONSTART), to = Send(SCI_GETSELECTIONEND);
    const bool inBytes = to - from > kMostSelected;
    return {Send(SCI_LINEFROMPOSITION, at) + 1, Send(SCI_GETCOLUMN, at) + 1, inBytes ? to - from : Send(SCI_COUNTCHARACTERS, from, to), inBytes};
}

long long EditorView::LineCount() const { return Send(SCI_GETLINECOUNT); }

void EditorView::GoToLine(long long line) {
    const LRESULT target = std::clamp<LRESULT>(line - 1, 0, LineCount() - 1);
    Send(SCI_ENSUREVISIBLEENFORCEPOLICY, target);
    Send(SCI_GOTOLINE, target);
    Send(SCI_VERTICALCENTRECARET);
}

void EditorView::SelectPlace(std::size_t line, std::size_t column, std::size_t size) {
    GoToLine(static_cast<long long>(line) + 1);
    const LRESULT at = Send(SCI_LINEFROMPOSITION, Send(SCI_GETCURRENTPOS)), end = Send(SCI_GETLINEENDPOSITION, at);
    const LRESULT begin = std::min(Send(SCI_POSITIONFROMLINE, at) + static_cast<LRESULT>(column), end);
    Send(SCI_SETSEL, begin, std::min(begin + static_cast<LRESULT>(size), end));
}

double EditorView::ScrollPosition() const {
    const LRESULT last = Send(SCI_VISIBLEFROMDOCLINE, LineCount()) - Send(SCI_LINESONSCREEN);
    return last <= 0 ? 0 : std::min(1.0, static_cast<double>(Send(SCI_GETFIRSTVISIBLELINE)) / static_cast<double>(last));
}

void EditorView::SetScrollPosition(double position) {
    const LRESULT last = std::max<LRESULT>(0, Send(SCI_VISIBLEFROMDOCLINE, LineCount()) - Send(SCI_LINESONSCREEN));
    Send(SCI_SETFIRSTVISIBLELINE, static_cast<WPARAM>(position * static_cast<double>(last)));
}

void EditorView::SetWrap(bool wrap) { Send(SCI_SETWRAPMODE, wrap ? SC_WRAP_WORD : SC_WRAP_NONE); }
void EditorView::SetShowWhitespace(bool show) { Send(SCI_SETVIEWWS, show ? SCWS_VISIBLEALWAYS : SCWS_INVISIBLE); }

void EditorView::Zoom(int steps) {
    Send(SCI_SETZOOM, steps == 0 ? 0 : Send(SCI_GETZOOM) + steps);
    UpdateLineNumberWidth();
}

void EditorView::SetGlass(const Glass& glass, bool gpu, std::function<void(std::uint32_t*, std::size_t)> pixels) {
    const bool had = static_cast<bool>(filter_), other = gpu != gpuWanted_;
    filter_ = std::move(pixels);
    glass_ = glass;
    gpuWanted_ = gpu;
    if (!had) {
        SetWindowSubclass(window_, Surface, 0, reinterpret_cast<DWORD_PTR>(this));
        // Only this kind draws on a surface of ours. Coloured edges need a solid background.
        Send(SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITEDC);
        Send(SCI_SETFONTQUALITY, SC_EFF_QUALITY_ANTIALIASED);
    } else if (other) {
        DropGpu(!gpu);
    }
    InvalidateRect(window_, nullptr, FALSE);
}

void EditorView::SetSolid() {
    if (!filter_) return;
    filter_ = {};
    gpu_.reset();
    Send(SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITE);
    Send(SCI_SETFONTQUALITY, SC_EFF_QUALITY_DEFAULT);
    RemoveWindowSubclass(window_, Surface, 0);
    InvalidateRect(window_, nullptr, FALSE);
}

// Scintilla starts again with a new surface. Not while it is painting.
void EditorView::DropGpu(bool forGood) {
    if (forGood) gpuWanted_ = false;
    gpu_.reset();
    Send(SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITE);
    Send(SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITEDC);
}

bool EditorView::BeginSurface() {
    RECT client;
    GetClientRect(window_, &client);
    if (client.right <= 0 || client.bottom <= 0) return false;
    if (!surfaceDc_) surfaceDc_.reset(CreateCompatibleDC(nullptr));
    if (gpu_) {
        if (gpu_->Size().cx == client.right && gpu_->Size().cy == client.bottom) return true;
        redraw_ = true;
        if (gpu_->Resize({client.right, client.bottom})) return true;
        PostMessageW(window_, kGpuLost, 0, 0);
        return true;
    }
    if (surface_ && surfaceSize_.cx == client.right && surfaceSize_.cy == client.bottom) return true;
    BITMAPINFO info{{sizeof(BITMAPINFOHEADER), client.right, -client.bottom, 1, 32, BI_RGB}, {}};
    void* bits = nullptr;
    platform::UniqueGdi<HBITMAP> next(CreateDIBSection(surfaceDc_.get(), &info, DIB_RGB_COLORS, &bits, nullptr, 0));
    if (!next) return false;
    SelectObject(surfaceDc_.get(), next.get());
    surface_ = std::move(next); // The old one is no longer selected.
    pixels_ = static_cast<std::uint32_t*>(bits);
    surfaceSize_ = {client.right, client.bottom};
    redraw_ = true;
    return true;
}

bool EditorView::OfferGpu(ID2D1DeviceContext* drawing, ID3D11Device* device) {
    if (!gpuWanted_ || !drawing) return gpuWanted_;
    RECT client;
    GetClientRect(window_, &client);
    gpu_ = std::make_unique<GpuSurface>();
    if (!gpu_->Create(window_, device, drawing, {client.right, client.bottom})) {
        gpu_.reset();
        gpuWanted_ = false;
        return false;
    }
    redraw_ = true;
    surfaceDc_.reset(); // Not needed any more; the bitmap can go once nothing holds it.
    surface_.reset();
    return true;
}

void EditorView::EndSurface(HDC dc, const RECT& drawn) {
    // Only a part was drawn on a surface that is new: once more, all of it.
    RECT client;
    GetClientRect(window_, &client);
    if (std::exchange(redraw_, false) && !EqualRect(&drawn, &client)) InvalidateRect(window_, nullptr, FALSE);
    if (gpu_) {
        PatBlt(dc, drawn.left, drawn.top, drawn.right - drawn.left, drawn.bottom - drawn.top, BLACKNESS); // Clear glass below it.
        if (!gpu_->Show(glass_)) PostMessageW(window_, kGpuLost, 0, 0);
        return;
    }
    RECT box = drawn;
    const RECT all{0, 0, surfaceSize_.cx, surfaceSize_.cy};
    if (!IntersectRect(&box, &box, &all)) return;
    GdiFlush();
    const auto width = static_cast<std::size_t>(box.right - box.left);
    for (LONG y = box.top; y < box.bottom; ++y) filter_(pixels_ + static_cast<std::size_t>(y) * static_cast<std::size_t>(all.right) + box.left, width);
    BitBlt(dc, box.left, box.top, box.right - box.left, box.bottom - box.top, surfaceDc_.get(), box.left, box.top, SRCCOPY);
}

LRESULT CALLBACK EditorView::Surface(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR self) {
    auto& view = *reinterpret_cast<EditorView*>(self);
    switch (message) {
    case kBegin: return view.BeginSurface() ? reinterpret_cast<LRESULT>(view.surfaceDc_.get()) : 0;
    case kOffer: return view.OfferGpu(reinterpret_cast<ID2D1DeviceContext*>(w), reinterpret_cast<ID3D11Device*>(l));
    case kEnd: view.EndSurface(reinterpret_cast<HDC>(w), *reinterpret_cast<const RECT*>(l)); return 0;
    case kGpuLost:
        if (view.gpu_) view.DropGpu(++view.gpuLosses_ > kMostLosses);
        return 0;
    case WM_NCDESTROY:
        view.gpu_.reset();
        RemoveWindowSubclass(window, Surface, 0);
        break;
    default: break;
    }
    return DefSubclassProc(window, message, w, l);
}

void EditorView::ApplyTheme(const Palette& palette, UINT dpi) {
    palette_ = palette;
    dpi_ = dpi;
    looksOf_ = shown_ && shown_->highlight_ == Highlight::Code ? shown_->language_ : nullptr;
    const auto style = [&](int id, COLORREF fore, bool bold = false, bool italic = false) {
        Send(SCI_STYLESETFORE, id, fore);
        Send(SCI_STYLESETBOLD, id, bold);
        Send(SCI_STYLESETITALIC, id, italic);
    };
    const auto element = [&](int id, COLORREF color) { Send(SCI_SETELEMENTCOLOUR, id, 0xFF000000 | color); };
    const std::string font = EditorFont(writing_.font);
    Send(SCI_STYLESETFONT, STYLE_DEFAULT, reinterpret_cast<LPARAM>(font.c_str()));
    Send(SCI_STYLESETSIZE, STYLE_DEFAULT, writing_.points);
    Send(SCI_STYLESETFORE, STYLE_DEFAULT, palette.text);
    Send(SCI_STYLESETBACK, STYLE_DEFAULT, palette.page);
    Send(SCI_STYLECLEARALL);
    style(STYLE_LINENUMBER, palette.muted);
    Send(SCI_STYLESETBACK, STYLE_LINENUMBER, palette.page);
    style(STYLE_BRACELIGHT, palette.caret, true);
    Send(SCI_STYLESETBACK, STYLE_BRACELIGHT, palette.selection);
    style(STYLE_BRACEBAD, palette.looks[static_cast<int>(Look::Error)], true);
    if (looksOf_) {
        for (const auto& [id, look] : LooksOf(looksOf_->lexer)) style(id, palette.looks[static_cast<int>(look)], look == Look::Name, look == Look::Comment);
    } else {
    for (int id = SCE_MARKDOWN_HEADER1; id <= SCE_MARKDOWN_HEADER6; ++id) style(id, palette.heading, true);
    for (const int id : {SCE_MARKDOWN_STRONG1, SCE_MARKDOWN_STRONG2}) style(id, palette.text, true);
    for (const int id : {SCE_MARKDOWN_EM1, SCE_MARKDOWN_EM2}) style(id, palette.text, false, true);
    for (const int id : {SCE_MARKDOWN_ULIST_ITEM, SCE_MARKDOWN_OLIST_ITEM}) style(id, palette.marker, true);
    for (const int id : {SCE_MARKDOWN_BLOCKQUOTE, SCE_MARKDOWN_STRIKEOUT, SCE_MARKDOWN_HRULE}) style(id, palette.muted);
    style(SCE_MARKDOWN_LINK, palette.link);
    for (const int id : {SCE_MARKDOWN_CODE, SCE_MARKDOWN_CODE2, SCE_MARKDOWN_CODEBK}) {
        style(id, palette.text);
        Send(SCI_STYLESETBACK, id, palette.code);
    }
    style(kMark, palette.muted);
    style(kHeading, palette.heading, true);
    style(kBold, palette.text, true);
    style(kItalic, palette.text, false, true);
    style(kBoldItalic, palette.text, true, true);
    style(kLink, palette.link);
    style(kCode, palette.text);
    Send(SCI_STYLESETBACK, kCode, palette.code);
    style(kComment, palette.muted, false, true);
    }
    // The indicators' own values carry the colours.
    constexpr int kSolid = 255, kSoft = 95;
    Send(SCI_INDICSETSTYLE, kTextTint, INDIC_TEXTFORE);
    Send(SCI_INDICSETSTYLE, kBackTint, INDIC_FULLBOX);
    Send(SCI_INDICSETUNDER, kBackTint, TRUE);
    // Pale highlights would dazzle on a dark page, so there they are drawn thinly.
    const bool dark = GetRValue(palette.page) + GetGValue(palette.page) + GetBValue(palette.page) < 3 * 128;
    paper_ = {palette.page, palette.text, palette.muted, dark ? kSoft : kSolid};
    Send(SCI_INDICSETALPHA, kBackTint, paper_.alpha);
    Send(SCI_INDICSETOUTLINEALPHA, kBackTint, paper_.alpha);
    for (const int indicator : {kTextTint, kBackTint}) Send(SCI_INDICSETFLAGS, indicator, SC_INDICFLAG_VALUEFORE);
    Send(SCI_INDICSETSTYLE, kFound, INDIC_ROUNDBOX);
    Send(SCI_INDICSETUNDER, kFound, TRUE);
    Send(SCI_INDICSETFORE, kFound, static_cast<LPARAM>(palette.question));
    Send(SCI_INDICSETALPHA, kFound, dark ? 70 : 90);
    Send(SCI_INDICSETOUTLINEALPHA, kFound, 160);
    Send(SCI_INDICSETSTYLE, kOwnBracket, INDIC_HIDDEN);
    constexpr int kLineWidth = 125; // In hundredths of a pixel.
    Send(SCI_INDICSETSTYLE, kQuestion, INDIC_SQUIGGLE);
    Send(SCI_INDICSETFORE, kQuestion, static_cast<LPARAM>(palette.question));
    Send(SCI_INDICSETSTYLE, kMisspelled, INDIC_SQUIGGLE);
    Send(SCI_INDICSETFORE, kMisspelled, static_cast<LPARAM>(palette.looks[static_cast<int>(Look::Error)]));
    for (const int indicator : {kQuestion, kMisspelled}) Send(SCI_INDICSETSTROKEWIDTH, indicator, MulDiv(kLineWidth, static_cast<int>(dpi), 96));
    Send(SCI_SETFOLDMARGINCOLOUR, TRUE, palette.page);
    Send(SCI_SETFOLDMARGINHICOLOUR, TRUE, palette.page);
    for (const int id : {SC_MARKNUM_FOLDER, SC_MARKNUM_FOLDEREND, SC_MARKNUM_FOLDEROPEN, SC_MARKNUM_FOLDEROPENMID}) {
        Send(SCI_MARKERSETFORE, id, palette.muted);
        Send(SCI_MARKERSETBACK, id, palette.muted);
    }
    const auto pale = [&](Look look, int percent) {
        const COLORREF color = palette.looks[static_cast<int>(look)];
        const auto part = [&](int over, int under) { return static_cast<BYTE>((over * percent + under * (100 - percent)) / 100); };
        return RGB(part(GetRValue(color), GetRValue(palette.page)), part(GetGValue(color), GetGValue(palette.page)), part(GetBValue(color), GetBValue(palette.page)));
    };
    Send(SCI_MARKERSETBACK, kOnlyHere, pale(Look::Added, 22));
    Send(SCI_MARKERSETBACK, kChangedLine, pale(Look::Number, 20));
    Send(SCI_INDICSETSTYLE, kDifferent, INDIC_FULLBOX);
    Send(SCI_INDICSETUNDER, kDifferent, TRUE);
    Send(SCI_INDICSETFORE, kDifferent, static_cast<LPARAM>(palette.looks[static_cast<int>(Look::Number)]));
    Send(SCI_INDICSETALPHA, kDifferent, 70);
    Send(SCI_INDICSETOUTLINEALPHA, kDifferent, 0);
    Send(SCI_STYLESETBACK, kRoom, pale(Look::Comment, 12));
    Send(SCI_MARKERSETFORE, kBookmark, palette.link);
    Send(SCI_MARKERSETBACK, kBookmark, palette.link);
    style(STYLE_FOLDDISPLAYTEXT, palette.muted);
    element(SC_ELEMENT_CARET, palette.caret);
    element(SC_ELEMENT_CARET_ADDITIONAL, palette.caret);
    ShowCaretLine();
    Send(SCI_SETCARETLINELAYER, SC_LAYER_BASE); // Any higher, it would cover what is selected in it.
    for (const int id : {SC_ELEMENT_SELECTION_BACK, SC_ELEMENT_SELECTION_ADDITIONAL_BACK, SC_ELEMENT_SELECTION_INACTIVE_BACK}) element(id, palette.selection);
    element(SC_ELEMENT_WHITE_SPACE, palette.guide);
    Send(SCI_SETCARETWIDTH, 2);
    const auto gap = [&](int value) { return MulDiv(value, static_cast<int>(dpi), 96); };
    Send(SCI_SETMARGINLEFT, 0, gap(kTextGap));
    Send(SCI_SETMARGINRIGHT, 0, gap(kTextGap));
    Send(SCI_SETEXTRAASCENT, gap(3));
    Send(SCI_SETEXTRADESCENT, gap(3));
    Send(SCI_SETMARGINWIDTHN, kBookmarkMargin, gap(kSmallMargin));
    ShowFoldMargin();
    UpdateLineNumberWidth();
}

std::string EditorView::WrittenText() const { return std::string(Text().substr(0, static_cast<std::size_t>(EditableEnd()))); }

std::vector<EditorView::Run> EditorView::ColorsOn(const Palette& paper, const Palette& shown, UINT dpi) {
    const LRESULT end = EditableEnd();
    Send(SCI_COLOURISE, 0, end);
    SendMessageW(window_, WM_SETREDRAW, FALSE, 0);
    ApplyTheme(paper, dpi);
    Run looks[256];
    for (int i = 0; i < 256; ++i) looks[i] = {0, static_cast<COLORREF>(Send(SCI_STYLEGETFORE, i)), Send(SCI_STYLEGETBOLD, i) != 0, Send(SCI_STYLEGETITALIC, i) != 0};
    ApplyTheme(shown, dpi);
    SendMessageW(window_, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME);
    std::vector<Run> runs;
    int before = -1;
    for (LRESULT at = 0; at < end; ++at) {
        const int style = static_cast<int>(Send(SCI_GETSTYLEAT, at)) & 0xFF;
        if (style != before) runs.push_back(looks[style]);
        before = style;
        ++runs.back().size;
    }
    return runs;
}

void EditorView::UpdateLineNumberWidth() {
    std::string widest = "_";
    widest.append(std::max<std::size_t>(3, std::to_string(LineCount()).size()), '9');
    Send(SCI_SETMARGINWIDTHN, kLineNumberMargin, Send(SCI_TEXTWIDTH, STYLE_LINENUMBER, reinterpret_cast<LPARAM>(widest.c_str())));
}

// --- Writing --------------------------------------------------------------

void EditorView::SetWriting(const WritingOptions& options) {
    writing_ = options;
    if (shown_ && !shown_->indented_) shown_->indent_ = options.indent;
    ApplyIndent();
}

void EditorView::ApplyIndent() {
    if (!shown_) return;
    if (!shown_->indented_) shown_->indent_ = writing_.indent;
    Indent indent = shown_->indent_;
    if (shown_->language_ && shown_->language_->lexer == "makefile") indent.spaces = false; // Its rules only work with tabs.
    Send(SCI_SETUSETABS, !indent.spaces);
    Send(SCI_SETTABWIDTH, indent.spaces ? 4 : indent.width);
    Send(SCI_SETINDENT, indent.width);
    Send(SCI_SETTABINDENTS, 1);
    Send(SCI_SETBACKSPACEUNINDENTS, 1);
}

void EditorView::ApplyLooks() {
    const Language* wanted = shown_ && shown_->highlight_ == Highlight::Code ? shown_->language_ : nullptr;
    if (wanted != looksOf_) ApplyTheme(palette_, dpi_);
}

Writing EditorView::WritingAt(LRESULT position) const {
    switch (shown_->highlight_) {
    case Highlight::Code: return Writing::Code;
    case Highlight::BBCode: return Writing::BBCode;
    case Highlight::Textile: case Highlight::MediaWiki: return Writing::Repeated;
    case Highlight::ReStructuredText: return Writing::Markdown;
    case Highlight::Markdown: {
        const auto style = Send(SCI_GETSTYLEAT, position);
        return style == SCE_MARKDOWN_CODEBK ? Writing::Code : Writing::Markdown;
    }
    default: return Writing::Plain;
    }
}

void EditorView::Typed(int character) {
    if (!shown_ || ReadOnly() || Send(SCI_GETSELECTIONS) != 1 || HasSelection()) return;
    const LRESULT caret = Send(SCI_GETCURRENTPOS), line = Send(SCI_LINEFROMPOSITION, caret), begin = Send(SCI_POSITIONFROMLINE, line);
    const auto part = [&](LRESULT from, LRESULT to) { return std::string(Text().substr(static_cast<std::size_t>(from), static_cast<std::size_t>(std::max<LRESULT>(0, to - from)))); };
    const auto put = [&](LRESULT from, LRESULT to, const std::string& text) {
        Send(SCI_SETTARGETRANGE, from, to);
        Send(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
    };
    if (character == '\n' || (character == '\r' && Send(SCI_GETEOLMODE) == SC_EOL_CR)) {
        if (line == 0 || GetKeyState(VK_SHIFT) < 0) return; // With Shift, just a new line.
        const LRESULT above = Send(SCI_POSITIONFROMLINE, line - 1), aboveEnd = Send(SCI_GETLINEENDPOSITION, line - 1), end = Send(SCI_GETLINEENDPOSITION, line);
        if (aboveEnd - above > kLongLine || end - caret > kLongLine) return;
        const bool colon = shown_->language_ && shown_->language_->colon;
        const NextLine next = AfterEnter(part(above, aboveEnd), part(caret, end), WritingAt(above), colon, {Send(SCI_GETUSETABS) == 0, static_cast<int>(Send(SCI_GETINDENT))}, writing_.lists);
        if (next.endsList) {
            put(above, caret, "");
            return;
        }
        if (next.begin.empty() && !next.splits) return;
        put(caret, caret, next.begin + (next.splits ? WithLineEndings("\n") + next.below : ""));
        const LRESULT to = caret + static_cast<LRESULT>(next.begin.size());
        Send(SCI_SETSEL, to, to);
        return;
    }
    // Someone who types the mark that Enter has put there already means the same one.
    if (character == ' ' && writing_.lists && caret - begin >= 4 && caret - begin < 200 && WritingAt(begin) == Writing::Markdown) {
        const std::string before = part(begin, caret);
        const std::size_t mark = before.find_first_not_of(" \t>");
        if (mark != std::string::npos && before.size() == mark + 4 && std::string_view("-*+").find(before[mark]) != std::string_view::npos && before.substr(mark, 2) == before.substr(mark + 2, 2) && before[mark + 1] == ' ') {
            put(caret - 2, caret, "");
            return;
        }
    }
    if (shown_->highlight_ != Highlight::Code) return;
    const std::string rest = part(caret, std::min(caret + 1, Send(SCI_GETLINEENDPOSITION, line)));
    const char next = rest.empty() ? '\n' : rest[0];
    if (character == '}' && caret - begin < kLongLine) { // Alone on its line, it goes where its block began.
        const std::string before = part(begin, caret - 1);
        if (before.find_first_not_of(" \t") == std::string::npos && Send(SCI_GETLENGTH) <= kMostMatched) {
            const LRESULT open = Send(SCI_BRACEMATCH, caret - 1);
            if (open >= 0) Send(SCI_SETLINEINDENTATION, line, Send(SCI_GETLINEINDENTATION, Send(SCI_LINEFROMPOSITION, open)));
            return;
        }
    }
    if (!writing_.closeBrackets) return;
    if (character == next && Send(SCI_INDICATORVALUEAT, kOwnBracket, caret)) { // Typed over the one that came by itself.
        put(caret, caret + 1, "");
        return;
    }
    const std::size_t pair = std::string_view("([{\"").find(static_cast<char>(character));
    if (character > 0x7F || pair == std::string_view::npos || std::string_view(" \t\r\n)]};,").find(next) == std::string_view::npos) return;
    if (character == '"') {
        const std::string before = caret - begin >= 2 ? part(caret - 2, caret - 1) : std::string();
        const bool word = !before.empty() && (std::isalnum(static_cast<unsigned char>(before[0])) || before[0] == '"' || before[0] == '\\');
        const std::string sofar = caret - begin < kLongLine ? part(begin, caret - 1) : std::string();
        if (word || std::ranges::count(sofar, '"') % 2 == 1) return; // This one ends a text.
    }
    put(caret, caret, std::string(1, ")]}\""[pair]));
    Send(SCI_SETINDICATORCURRENT, kOwnBracket);
    Send(SCI_SETINDICATORVALUE, 1);
    Send(SCI_INDICATORFILLRANGE, caret, 1);
}

std::optional<EditorView::TableLines> EditorView::TableHere() const {
    constexpr LRESULT kMostRows = 2000;
    if (!shown_ || shown_->highlight_ != Highlight::Markdown || ReadOnly() || Send(SCI_GETSELECTIONS) != 1) return std::nullopt;
    const LRESULT here = Send(SCI_LINEFROMPOSITION, Send(SCI_GETCURRENTPOS)), end = Send(SCI_LINEFROMPOSITION, EditableEnd());
    if (Send(SCI_LINEFROMPOSITION, Send(SCI_GETANCHOR)) != here || Send(SCI_GETSTYLEAT, Send(SCI_POSITIONFROMLINE, here)) == SCE_MARKDOWN_CODEBK) return std::nullopt;
    const auto line = [&](LRESULT at) {
        const LRESULT begin = Send(SCI_POSITIONFROMLINE, at);
        return Text().substr(static_cast<std::size_t>(begin), static_cast<std::size_t>(Send(SCI_GETLINEENDPOSITION, at) - begin));
    };
    const auto row = [&](LRESULT at) { return line(at).find('|') != std::string_view::npos; };
    if (here > end || !row(here)) return std::nullopt;
    LRESULT first = here, last = here;
    while (first > 0 && here - first < kMostRows && row(first - 1)) --first;
    while (last < end && last - here < kMostRows && row(last + 1)) ++last;
    for (; first <= here && first < last; ++first) { // Words with a | can stand right above.
        TableLines table{static_cast<std::size_t>(first), {line(first), line(first + 1)}};
        if (!IsTable(table.lines)) continue;
        for (LRESULT at = first + 2; at <= last; ++at) table.lines.push_back(line(at));
        return table;
    }
    return std::nullopt;
}

bool EditorView::InTable() const { return TableHere().has_value(); }

bool EditorView::ChangeTable(TableEdit edit) {
    const auto table = TableHere();
    if (!table) return false;
    const LRESULT caret = Send(SCI_GETCURRENTPOS), line = Send(SCI_LINEFROMPOSITION, caret), begin = Send(SCI_POSITIONFROMLINE, table->first), end = Send(SCI_GETLINEENDPOSITION, table->first + table->lines.size() - 1);
    const auto edited = EditTable(table->lines, static_cast<std::size_t>(line) - table->first, static_cast<std::size_t>(caret - Send(SCI_POSITIONFROMLINE, line)), edit);
    if (!edited) return false;
    const std::string text = WithLineEndings(edited->text);
    if (text != Text().substr(static_cast<std::size_t>(begin), static_cast<std::size_t>(end - begin))) { // Going to another cell alone is no change.
        Send(SCI_SETTARGETRANGE, begin, end);
        Send(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
    }
    const auto place = [&](std::size_t at) { return begin + static_cast<LRESULT>(WithLineEndings(std::string_view(edited->text).substr(0, at)).size()); };
    Send(SCI_SETSEL, place(edited->begin), place(edited->end));
    Send(SCI_SCROLLCARET);
    return true;
}

bool EditorView::TableKey(WPARAM key, bool shift) {
    const auto table = TableHere();
    if (!table) return false;
    if (key == VK_TAB) return ChangeTable(shift ? TableEdit::PreviousCell : TableEdit::NextCell);
    if (shift) return false;
    const LRESULT line = Send(SCI_LINEFROMPOSITION, Send(SCI_GETCURRENTPOS)), begin = Send(SCI_POSITIONFROMLINE, line);
    // Behind the table's own lines, Enter only makes a new line, and in an empty last row it ends the table.
    const std::string_view words = table->lines[static_cast<std::size_t>(line) - table->first];
    const bool last = static_cast<std::size_t>(line) + 1 == table->first + table->lines.size();
    if (last && static_cast<std::size_t>(line) > table->first + 1 && words.find_first_not_of("| \t") == std::string_view::npos) {
        Send(SCI_SETTARGETRANGE, begin, Send(SCI_GETLINEENDPOSITION, line));
        Send(SCI_REPLACETARGET, 0, reinterpret_cast<LPARAM>(""));
        Send(SCI_SETSEL, begin, begin);
        return true;
    }
    return ChangeTable(TableEdit::NextRow);
}

bool EditorView::DeletePair() {
    if (!shown_ || shown_->highlight_ != Highlight::Code || ReadOnly() || HasSelection() || Send(SCI_GETSELECTIONS) != 1) return false;
    const LRESULT caret = Send(SCI_GETCURRENTPOS);
    if (caret == 0 || !Send(SCI_INDICATORVALUEAT, kOwnBracket, caret)) return false;
    const std::size_t pair = std::string_view("([{\"").find(static_cast<char>(Send(SCI_GETCHARAT, caret - 1)));
    if (pair == std::string_view::npos || Send(SCI_GETCHARAT, caret) != ")]}\""[pair]) return false;
    Send(SCI_DELETERANGE, caret - 1, 2);
    return true;
}

void EditorView::MatchBrackets() {
    const auto none = [&] { Send(SCI_BRACEHIGHLIGHT, static_cast<WPARAM>(-1), -1); };
    if (!shown_ || shown_->highlight_ == Highlight::None || HasSelection() || Send(SCI_GETLENGTH) > kMostMatched) return none();
    const LRESULT caret = Send(SCI_GETCURRENTPOS);
    for (const LRESULT at : {caret - 1, caret}) {
        const char character = at < 0 ? '\0' : static_cast<char>(Send(SCI_GETCHARAT, at));
        if (character == 0 || std::string_view("()[]{}").find(character) == std::string_view::npos) continue;
        const LRESULT other = Send(SCI_BRACEMATCH, at);
        if (other >= 0) Send(SCI_BRACEHIGHLIGHT, at, other);
        else if (shown_->highlight_ == Highlight::Code) Send(SCI_BRACEBADLIGHT, at);
        else none();
        return;
    }
    none();
}

namespace {
struct CommentMarks { std::string_view line, open, close; };
CommentMarks MarksOf(Highlight highlight, const Language* language) {
    switch (highlight) {
    case Highlight::Code: return {language->line, language->open, language->close};
    case Highlight::Markdown: case Highlight::Html: case Highlight::MediaWiki: return {"", "<!--", "-->"};
    case Highlight::ReStructuredText: return {"..", "", ""};
    default: return {};
    }
}
} // namespace

bool EditorView::CanComment() const {
    if (!shown_) return false;
    const CommentMarks marks = MarksOf(shown_->highlight_, shown_->language_);
    return !marks.line.empty() || !marks.open.empty();
}

void EditorView::ToggleComment() {
    if (!CanComment()) return;
    const CommentMarks marks = MarksOf(shown_->highlight_, shown_->language_);
    RestyleWith([&](std::string_view lines) { return std::optional(editor::ToggleComment(lines, marks.line, marks.open, marks.close)); }, nullptr);
}

// --- Folding and bookmarks ------------------------------------------------

void EditorView::ShowFoldMargin() {
    Send(SCI_SETMARGINWIDTHN, kFoldMargin, shown_ && CanFold(shown_->highlight_) ? MulDiv(kSmallMargin, static_cast<int>(dpi_), 96) : 0);
}

std::vector<LRESULT> EditorView::Folded() const {
    std::vector<LRESULT> lines;
    for (LRESULT line = Send(SCI_CONTRACTEDFOLDNEXT, 0); line >= 0; line = Send(SCI_CONTRACTEDFOLDNEXT, line + 1)) lines.push_back(line);
    return lines;
}

void EditorView::UpdateFolds() {
    if (!shown_ || shown_->highlight_ == Highlight::Code || Text().size() > kMostFolded) return;
    std::vector<FoldLine> folds = FoldLines(OpenText(), shown_->highlight_);
    folds.resize(static_cast<std::size_t>(LineCount())); // Packed files lie outside, so that no fold touches them.
    for (std::size_t i = 0; i < folds.size(); ++i) {
        const LRESULT level = SC_FOLDLEVELBASE + folds[i].level + (folds[i].folds ? SC_FOLDLEVELHEADERFLAG : 0);
        if (Send(SCI_GETFOLDLEVEL, i) != level) Send(SCI_SETFOLDLEVEL, i, level);
    }
    HideMarked();
}

bool EditorView::FoldAt(bool fold) {
    LRESULT line = Send(SCI_LINEFROMPOSITION, Send(SCI_GETCURRENTPOS));
    if (shown_ && shown_->highlight_ == Highlight::Code) Send(SCI_COLOURISE, Send(SCI_GETENDSTYLED), Send(SCI_GETLENGTH)); // Only then its folds are known.
    const auto fits = [&](LRESULT at) { return (Send(SCI_GETFOLDLEVEL, at) & SC_FOLDLEVELHEADERFLAG) && (Send(SCI_GETFOLDEXPANDED, at) != 0) == fold; };
    while (line >= 0 && !fits(line)) line = Send(SCI_GETFOLDPARENT, line);
    if (line < 0) return false;
    Send(SCI_FOLDLINE, line, fold ? SC_FOLDACTION_CONTRACT : SC_FOLDACTION_EXPAND);
    if (fold) Send(SCI_GOTOPOS, Send(SCI_GETLINEENDPOSITION, line));
    HideMarked();
    return true;
}

void EditorView::FoldAll(bool fold) {
    Send(SCI_FOLDALL, fold ? SC_FOLDACTION_CONTRACT_EVERY_LEVEL : SC_FOLDACTION_EXPAND);
    HideMarked();
    LRESULT line = Send(SCI_LINEFROMPOSITION, Send(SCI_GETCURRENTPOS));
    if (!fold || Send(SCI_GETLINEVISIBLE, line)) return (void)Send(SCI_SCROLLCARET);
    while (line > 0 && !Send(SCI_GETLINEVISIBLE, line)) --line;
    Send(SCI_GOTOPOS, Send(SCI_POSITIONFROMLINE, line));
}

void EditorView::ShowLinesFor(const SCNotification& needed) {
    const LRESULT hidden = HiddenLine(), last = Send(SCI_LINEFROMPOSITION, needed.position + needed.length);
    for (LRESULT line = Send(SCI_LINEFROMPOSITION, needed.position); line <= last && (hidden < 0 || line < hidden); ++line) {
        if (!Send(SCI_GETLINEVISIBLE, line)) Send(SCI_ENSUREVISIBLE, line);
    }
}

void EditorView::ToggleBookmark(std::optional<long long> line) {
    const LRESULT at = line ? static_cast<LRESULT>(*line) : Send(SCI_LINEFROMPOSITION, Send(SCI_GETCURRENTPOS));
    if (Send(SCI_MARKERGET, at) & 1 << kBookmark) Send(SCI_MARKERDELETE, at, kBookmark);
    else Send(SCI_MARKERADD, at, kBookmark);
}

void EditorView::ClickMargin(const SCNotification& click) {
    if (click.margin == kBookmarkMargin) ToggleBookmark(Send(SCI_LINEFROMPOSITION, click.position));
}

bool EditorView::GoToBookmark(bool forward) {
    const LRESULT line = Send(SCI_LINEFROMPOSITION, Send(SCI_GETCURRENTPOS));
    LRESULT to = forward ? Send(SCI_MARKERNEXT, line + 1, 1 << kBookmark) : line > 0 ? Send(SCI_MARKERPREVIOUS, line - 1, 1 << kBookmark) : -1;
    if (to < 0) to = forward ? Send(SCI_MARKERNEXT, 0, 1 << kBookmark) : Send(SCI_MARKERPREVIOUS, LineCount() - 1, 1 << kBookmark);
    if (to < 0) return false;
    GoToLine(to + 1);
    return true;
}

void EditorView::ClearBookmarks() { Send(SCI_MARKERDELETEALL, kBookmark); }

std::vector<long long> EditorView::Bookmarks() const {
    std::vector<long long> lines;
    for (LRESULT line = Send(SCI_MARKERNEXT, 0, 1 << kBookmark); line >= 0; line = Send(SCI_MARKERNEXT, line + 1, 1 << kBookmark)) lines.push_back(line);
    return lines;
}

void EditorView::SetBookmarks(const std::vector<long long>& lines) {
    ClearBookmarks();
    for (const long long line : lines) {
        if (line >= 0 && line < LineCount()) Send(SCI_MARKERADD, static_cast<WPARAM>(line), kBookmark);
    }
}

// --- Everything a search finds --------------------------------------------

void EditorView::ShowFound(std::string_view text, const SearchOptions& options) {
    foundText_ = text;
    foundOptions_ = options;
    foundAt_.reset();
    MarkFound();
}

void EditorView::MarkFound() {
    if (!shown_) return;
    constexpr std::size_t kMostMarked = 2000;
    const LRESULT top = Send(SCI_POSITIONFROMLINE, Send(SCI_DOCLINEFROMVISIBLE, Send(SCI_GETFIRSTVISIBLELINE)));
    const LRESULT lastLine = Send(SCI_DOCLINEFROMVISIBLE, Send(SCI_GETFIRSTVISIBLELINE) + Send(SCI_LINESONSCREEN) + 1);
    const LRESULT bottom = std::min({Send(SCI_GETLINEENDPOSITION, lastLine), EditableEnd(), top + 256 * 1024});
    std::vector<std::pair<LRESULT, LRESULT>> found;
    if (!foundText_.empty()) {
        for (LRESULT from = top; from < bottom && found.size() < kMostMarked;) {
            const LRESULT at = SearchIn(from, bottom, foundText_, foundOptions_);
            if (at < 0) break;
            const LRESULT end = Send(SCI_GETTARGETEND);
            if (end > at) found.emplace_back(at, end);
            from = end > at ? end : Send(SCI_POSITIONAFTER, at);
        }
    }
    SetMarks(kFound, std::move(found), top, bottom);
}

void EditorView::SetMarks(int indicator, std::vector<std::pair<LRESULT, LRESULT>> wanted, LRESULT from, LRESULT to) {
    std::vector<std::pair<LRESULT, LRESULT>> marked, joined;
    for (LRESULT at = from; at < to;) {
        const LRESULT end = std::min(Send(SCI_INDICATOREND, indicator, at), to);
        if (end <= at) break; // Nothing marked from here on.
        if (Send(SCI_INDICATORVALUEAT, indicator, at)) marked.emplace_back(at, end);
        at = end;
    }
    for (const auto& each : wanted) { // Neighbours are one mark for Scintilla.
        if (!joined.empty() && joined.back().second == each.first) joined.back().second = each.second;
        else joined.push_back(each);
    }
    if (joined == marked) return; // Only what differs is painted, or painting would cause the next painting.
    Send(SCI_SETINDICATORCURRENT, indicator);
    Send(SCI_SETINDICATORVALUE, 1);
    if (to > from) Send(SCI_INDICATORCLEARRANGE, from, to - from);
    for (const auto& [begin, end] : joined) Send(SCI_INDICATORFILLRANGE, begin, end - begin);
}

EditorView::FoundCount EditorView::CountFound() {
    if (foundText_.empty() || !shown_) return {};
    if (!foundAt_) {
        constexpr std::size_t kMostCounted = 100'000;
        constexpr ULONGLONG kLongest = 80; // Milliseconds. Typing must stay quick in any file.
        const ULONGLONG start = GetTickCount64();
        foundAt_.emplace();
        for (LRESULT from = 0, end = EditableEnd(); from <= end;) {
            const LRESULT at = SearchIn(from, end, foundText_, foundOptions_);
            if (at == kBadPattern) foundAt_->badPattern = true;
            if (at < 0) break;
            const LRESULT stop = Send(SCI_GETTARGETEND);
            foundAt_->begins.push_back(at);
            if (foundAt_->begins.size() >= kMostCounted || (foundAt_->begins.size() % 64 == 0 && GetTickCount64() - start > kLongest)) {
                foundAt_->more = true;
                break;
            }
            const LRESULT next = stop > at ? stop : Send(SCI_POSITIONAFTER, at);
            if (next <= at) break;
            from = next;
        }
    }
    FoundCount count{static_cast<long long>(foundAt_->begins.size()), 0, foundAt_->more, foundAt_->badPattern};
    const LRESULT begin = Send(SCI_GETSELECTIONSTART);
    if (const auto here = std::ranges::lower_bound(foundAt_->begins, begin); HasSelection() && here != foundAt_->begins.end() && *here == begin) count.current = here - foundAt_->begins.begin() + 1;
    return count;
}

} // namespace mdpp::editor
