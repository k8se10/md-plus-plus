// Wraps one Scintilla window. Everything else in the app reads and changes text
// through this class, never through Scintilla messages of its own.
#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../platform/win32.h"
#include "glass_look.h"
#include "languages.h"
#include "compare.h"
#include "folding.h"
#include "markdown_edits.h"
#include "markup_colors.h"
#include "tables.h"
#include "text_file.h"
#include "typing.h"

struct SCNotification;

struct ID2D1DeviceContext;
struct ID3D11Device;

namespace mdpp::editor {

class GpuSurface;

struct Palette {
    COLORREF page, text, muted, caret, selection, currentLine, code; // code: behind it.
    COLORREF heading, link, marker, guide, question; // question: "is this right?" below words.
    COLORREF looks[static_cast<int>(Look::Count)]; // Of code.
};

struct SearchOptions {
    bool matchCase = false;
    bool wholeWord = false;
    bool regex = false;
};

enum class SearchResult { NotFound, Found, Wrapped, BadPattern };

struct CaretInfo {
    long long line = 0;   // Both count from 1.
    long long column = 0;
    long long selected = 0; // Characters selected.
    bool inBytes = false;   // Too many to count on every key: selected is in bytes.
};

// The range that changed since the last look: "removed" bytes at "offset" became
// "inserted" bytes.
struct Change {
    std::size_t offset = 0;
    std::size_t removed = 0;
    std::size_t inserted = 0;
};

// How a text is coloured: as a markup language, or as a programming language.
struct Coloring {
    Highlight kind = Highlight::None;
    const Language* language = nullptr;
    Coloring(Highlight highlight = Highlight::None) : kind(highlight) {}
    Coloring(const Language* code) : kind(code ? Highlight::Code : Highlight::None), language(code) {}
    bool operator==(const Coloring&) const = default;
};

// What the user chose for writing.
struct WritingOptions {
    std::wstring font; // Empty: the usual one.
    int points = 11;
    Indent indent;
    bool guessIndent = true;   // A file keeps the indentation it has.
    bool closeBrackets = true; // In code.
    bool lists = true;         // Enter goes on with a list.
    bool operator==(const WritingOptions&) const = default;
};

// One open text with its undo history. Belongs to the EditorView that made it.
class TextBuffer {
public:
    std::size_t Caret() const { return static_cast<std::size_t>(caret_); } // When it was last on screen.
    const std::vector<long long>& Bookmarks() const { return bookmarks_; } // The same.
    TextBuffer() = default;
    TextBuffer(TextBuffer&& other) noexcept;
    TextBuffer& operator=(TextBuffer&& other) noexcept;
    ~TextBuffer();

private:
    friend class EditorView;
    const class EditorView* view_ = nullptr;
    LRESULT document_ = 0;
    // Where the reader was, restored when the tab is shown again.
    LRESULT caret_ = 0;
    LRESULT anchor_ = 0;
    LRESULT firstLine_ = 0;
    std::vector<LRESULT> folded_;
    std::vector<long long> bookmarks_;
    Highlight highlight_ = Highlight::None;
    const Language* language_ = nullptr; // For Highlight::Code.
    Indent indent_;
    bool indented_ = false; // indent_ is known, from the text or by choice.
    std::vector<Tint> tints_; // Painted already, for the text between these two.
    std::size_t tintBegin_ = 0, tintEnd_ = 0;
};

class EditorView {
public:
    EditorView();
    ~EditorView();
    static bool RegisterWindowClass(HINSTANCE instance);
    static void UnregisterWindowClass();

    bool Create(HWND parent, HINSTANCE instance);
    HWND Window() const { return window_; }

    TextBuffer CreateBuffer(std::size_t expectedBytes);
    // Shows a buffer, remembering the position in the one shown before.
    void Show(TextBuffer& buffer);
    void Forget(const TextBuffer& buffer); // Call before destroying a shown buffer.
    void Release();                        // Shows none from now on, so that another view can.
    // Beside another text: colours for what differs, and room so that equal lines are level.
    void ShowCompared(const ComparedSide& side);
    void EndCompared();
    long long FirstLine() const; // On screen, counting rows of the screen.
    void ScrollToLine(long long row);

    // Replaces everything in the shown buffer and clears its undo history.
    void Load(std::string_view utf8, LineEnding ending, const Coloring& coloring, bool readOnly);
    void SetHighlight(const Coloring& coloring);
    void SetWriting(const WritingOptions& options); // Shows with the next ApplyTheme.
    void Typed(int character);    // For every SCN_CHARADDED: indentation, lists and brackets.
    // Markdown tables, with the caret in one. Each edit is one undo step, and lines the columns up.
    bool InTable() const;
    bool ChangeTable(TableEdit edit);
    bool TableKey(WPARAM key, bool shift); // Tab and Enter there: the next cell, the next row. False: it is an ordinary key.
    bool DeletePair();            // Before Backspace, between a bracket and the one that came with it.
    void MatchBrackets();         // For every SCN_UPDATEUI.
    bool CanComment() const;
    void ToggleComment();         // The selected lines.
    // Folding: parts with a heading, a bracket or the like above them can be hidden.
    bool Folds() const { return shown_ && CanFold(shown_->highlight_); }
    void UpdateFolds();           // A moment after a change. Programs are done by their lexer.
    bool FoldAt(bool fold);       // The innermost part around the caret; false if there is none.
    void FoldAll(bool fold);
    void ShowLinesFor(const SCNotification& needed); // For every SCN_NEEDSHOWN.
    // Bookmarks: lines, from 0. They move with the text.
    void ToggleBookmark(std::optional<long long> line = {}); // The caret's own if none is given.
    void ClickMargin(const SCNotification& click);           // For every SCN_MARGINCLICK.
    bool GoToBookmark(bool forward); // Goes round; false if there is none.
    void ClearBookmarks();
    std::vector<long long> Bookmarks() const;
    void SetBookmarks(const std::vector<long long>& lines);
    // Marks every place a search finds, in what is on screen. An empty text ends it.
    struct FoundCount {
        long long count = 0, current = 0; // current: which one is selected, from 1; 0 for none.
        bool more = false, badPattern = false; // more: it stopped counting there.
    };
    void ShowFound(std::string_view text, const SearchOptions& options);
    FoundCount CountFound();
    void FoundOutdated() { foundAt_.reset(); }
    void StyleTo(std::size_t end); // For every SCN_STYLENEEDED.
    void ShowTints();              // For every SCN_UPDATEUI: paints the words on screen in their own colours.
    // Valid until the next change.
    std::string_view Text() const;
    std::string Head(std::size_t bytes) const; // Cheap while typing, unlike Text().

    void ReplaceAllText(std::string_view utf8);
    void ReplaceAllText(std::string_view utf8, LineEnding ending); // With any line endings. Quick for a long text too, unlike ConvertLineEndings.
    // Formatting commands. Each is one undo step.
    void ToggleMarks(std::string_view open, std::string_view close);
    void Restyle(LineStyle style); // The selected lines.
    void SelectAfter(std::size_t offset); // Leaves out the part of the selection before it.
    // The same with any rule; false if it returns nothing. joinsAbove says that a
    // line belongs to the one above it.
    bool RestyleWith(const std::function<std::optional<std::string>(std::string_view)>& rule, const std::function<bool(std::string_view)>& joinsAbove);
    bool InsideMarks(std::string_view open, std::string_view close) const; // Whether ToggleMarks would remove them.
    LineStyle StyleAtCaret() const;
    std::string WithLineEndings(std::string_view markdown) const; // Written with \n.
    // Marks what an AI wrote in the shown buffer, and nothing else.
    void ShowAiText(const std::vector<std::pair<std::size_t, std::size_t>>& ranges, COLORREF color);
    // A jagged line below words, as spell checkers draw. The value, from 1, comes back from QuestionAt.
    struct Question {
        std::size_t begin = 0, end = 0;
        int value = 0;
        bool operator==(const Question&) const = default;
    };
    void ShowQuestions(const std::vector<Question>& questions);
    int QuestionAt(std::size_t offset) const; // 0 if there is none.
    // Red jagged lines below misspelled words, except the one that is being written.
    void ShowMisspelled(std::vector<std::pair<std::size_t, std::size_t>> words);
    void ShowMisspelledAgain(); // For every SCN_UPDATEUI: the caret may have left that word.
    std::optional<std::pair<std::size_t, std::size_t>> MisspelledAt(std::size_t offset) const;
    std::optional<std::pair<std::size_t, std::size_t>> NextMisspelled() const; // After the selection, going round.
    std::pair<std::size_t, std::size_t> OnScreen() const; // From and to.
    std::optional<std::size_t> OffsetAt(POINT screen) const; // The character there.
    std::string_view OpenText() const; // Without the hidden part. Valid until the next change.
    std::pair<std::size_t, std::size_t> Selection() const;
    void ScrollTo(std::size_t begin, std::size_t end); // Leaves the caret alone.
    void MoveCaret(std::size_t to);
    void Select(std::size_t begin, std::size_t end);
    std::size_t CaretOffset() const;
    std::string_view LineAtCaret() const; // Only the start of a very long one.
    void EditLines(LineEdit edit); // Upper and Lower change only the selection, if there is one.
    // Puts a block on lines of its own and selects "select" inside it.
    void InsertBlock(std::string_view markdown, std::string_view select);
    void InsertText(std::string_view utf8, std::string_view select); // Replaces the selection.
    POINT CaretPoint() const; // Screen position just below the caret.
    // Keeps a trailing part, such as packed files, out of sight and away from the
    // caret. The text itself is unchanged.
    void HideFrom(std::optional<std::size_t> offset);
    bool HidesText() const;
    void KeepCaretVisible();        // For every SCN_UPDATEUI.
    bool CaretBeforeHidden() const; // Delete here would damage the hidden part.
    void Replace(std::size_t begin, std::size_t end, std::string_view markdown);
    void Group(const std::function<void()>& edits); // Makes them one undo step.
    // Lines [begin, end), counted from 0. Both replacements are one undo step.
    void ReplaceLines(std::size_t begin, std::size_t end, std::string_view utf8);
    void PutLines(std::size_t begin, std::size_t end, std::string_view lines); // The same with whole lines that end in \n, also at the very end.
    void NoteChange(const SCNotification& change); // For every SCN_MODIFIED.
    // What changed in the shown buffer since the last call, joined into one range.
    std::optional<Change> TakeChange();

    bool Modified() const;
    void MarkSaved();
    void SetReadOnly(bool readOnly);
    bool ReadOnly() const;
    void ConvertLineEndings(LineEnding ending); // One undoable step.

    void Undo();
    void Redo();
    void Cut();
    void Copy();
    void Paste();
    void SelectAll();
    bool CanUndo() const;
    bool CanRedo() const;
    bool HasSelection() const;

    SearchResult Find(std::string_view text, const SearchOptions& options, bool forward);
    // Replaces the selection if it is a match, then finds the next one.
    SearchResult ReplaceNext(std::string_view text, std::string_view with, const SearchOptions& options);
    long long ReplaceAll(std::string_view text, std::string_view with, const SearchOptions& options); // -1: bad pattern.
    std::string SelectedText() const;

    CaretInfo Caret() const;
    long long LineCount() const;
    void GoToLine(long long line);
    void SelectPlace(std::size_t line, std::size_t column, std::size_t size); // The line from 0, the rest in bytes.
    double ScrollPosition() const; // 0 to 1, to line up with View mode.
    void SetScrollPosition(double position);
    void SetWrap(bool wrap);
    void SetShowWhitespace(bool show);
    void Zoom(int steps); // 0 resets.
    // Draws into memory and lets show change the pixels before they reach the
    // window; empty draws directly. The pixels are drawn on the palette's page.
    // pixels does glass' work where the graphics card cannot, or is not to (gpu).
    void SetGlass(const Glass& glass, bool gpu, std::function<void(std::uint32_t* pixels, std::size_t count)> pixels);
    void SetSolid();
    void ApplyTheme(const Palette& palette, UINT dpi);
    void UpdateLineNumberWidth();
    // The text as Edit mode has it, without what is hidden, in the colours of another
    // palette (paper is white). shown and dpi: what ApplyTheme was last called with.
    struct Run {
        std::size_t size = 0;
        COLORREF color = 0;
        bool bold = false, italic = false;
    };
    std::string WrittenText() const;
    std::vector<Run> ColorsOn(const Palette& paper, const Palette& shown, UINT dpi);

private:
    friend class TextBuffer;
    LRESULT HiddenLine() const; // -1 if nothing is hidden.
    void HideMarked();
    LRESULT EditableEnd() const; // Searching and formatting stop before hidden text.
    LRESULT Send(unsigned message, WPARAM w = 0, LPARAM l = 0) const;
    LRESULT SearchIn(LRESULT begin, LRESULT end, std::string_view text, const SearchOptions& options);

    HWND window_ = nullptr;
    static LRESULT CALLBACK Surface(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR self);
    bool BeginSurface(); // A bitmap to draw on, unless the graphics card has its own.
    bool OfferGpu(ID2D1DeviceContext* drawing, ID3D11Device* device);
    void EndSurface(HDC dc, const RECT& drawn);
    void DropGpu(bool forGood);
    Glass glass_;
    bool gpuWanted_ = false;
    bool redraw_ = false; // The surface is new and empty.
    std::unique_ptr<GpuSurface> gpu_;
    int gpuLosses_ = 0;
    std::function<void(std::uint32_t*, std::size_t)> filter_;
    std::uint32_t* pixels_ = nullptr;
    SIZE surfaceSize_{};
    platform::UniqueGdi<HBITMAP> surface_;
    platform::UniqueMemoryDc surfaceDc_; // Goes first: it holds the bitmap.
    LRESULT(__cdecl* direct_)(LRESULT, unsigned, WPARAM, LPARAM) = nullptr;
    LRESULT directPointer_ = 0;
    void ApplyIndent();
    void ApplyLooks(); // The styles of the shown text's language.
    void MarkFound();
    void SetMarks(int indicator, std::vector<std::pair<LRESULT, LRESULT>> wanted, LRESULT from, LRESULT to); // Between the last two.
    struct TableLines { std::size_t first = 0; std::vector<std::string_view> lines; };
    std::optional<TableLines> TableHere() const;
    void Leave(); // Notes where the reader is in the shown text.
    void Enter(); // Goes back there.
    void ShowCaretLine(); // Not in a compared text, where it would cover the colours of the differences.
    std::vector<LRESULT> Folded() const;
    void ShowFoldMargin();
    Writing WritingAt(LRESULT position) const;
    WritingOptions writing_;
    Palette palette_{};
    UINT dpi_ = 96;
    const Language* looksOf_ = nullptr; // Whose styles are set now.
    std::optional<std::pair<std::size_t, std::size_t>> unwritten_; // Misspelled so far, but the caret is still in it.
    std::string foundText_;
    SearchOptions foundOptions_;
    struct Places { std::vector<LRESULT> begins; bool more = false, badPattern = false; };
    std::optional<Places> foundAt_;
    bool compared_ = false; // Beside another text now.
    TextBuffer* shown_ = nullptr;
    Paper paper_{RGB(255, 255, 255), 0, 0, 255};
    bool changed_ = false;
    std::size_t sameHead_ = 0; // Bytes untouched at each end since the last TakeChange.
    std::size_t sameTail_ = 0;
    std::size_t sizeBefore_ = 0;
};

} // namespace mdpp::editor
