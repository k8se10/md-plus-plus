// What the readers and writers of word processor files share: how words look, how
// paragraphs become blocks, and which part of the file each block came from. Free of
// Windows.
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../markup/markup.h"
#include "../markup/xml.h"

namespace mdpp::convert {

struct Look {
    bool bold = false, italic = false, underline = false, strike = false, sub = false, sup = false;
    bool code = false;
    int size = 0;                        // Half points; 0 is the default.
    std::string color, background, font; // Colours as "rrggbb"; empty is the default.
    bool operator==(const Look&) const = default;
};

bool IsTypewriter(std::string_view font);
std::string HexColor(std::string_view css); // "rrggbb", or empty if it is not known.
inline constexpr std::string_view kPageFont = "Segoe UI"; // What View mode shows text in, so it needs no mark.

// Most of a document has one size and font. Those are stated once or not at all. So has most
// text a colour, which counts only if it is a black or near it: any other says something.
struct Usual {
    int size = 0, cellSize = 0; // Tables are often in a size of their own.
    std::string font, color;
};
class Tally {
public:
    void Add(const Look& look, std::size_t letters, bool inCell = false);
    Usual Most() const;

private:
    std::map<int, std::size_t> sizes_, cellSizes_;
    std::map<std::string, std::size_t> fonts_, colors_;
};

struct Run {
    Look look;
    Node content;     // Text, a picture, a break or a footnote mark.
    std::string link; // Where it leads; empty for nowhere.
};
std::vector<Node> Words(std::vector<Run> runs, const Usual& usual);

// A stretch of the source that became these blocks. Blocks no longer than needed, so that
// changing one paragraph leaves the rest of a file alone.
struct Unit {
    std::size_t begin = 0, end = 0, blocks = 0;
};
struct Loss {
    std::size_t at = 0;
    std::string what;
    bool shape = false; // It belongs to a paragraph or a table, whatever its words, and may outlive a change of them.
};

// Puts paragraphs together into lists, quotes and code.
class Flow {
public:
    void At(std::size_t begin, std::size_t end) { begin_ = begin, end_ = end; } // What the next calls come from.
    void Add(Node block);
    void Item(int level, bool ordered, int number, int list, std::vector<Node> words); // list: items of different numbered lists stay apart.
    void Blank() { if (code_ || !quote_.empty()) Close(); } // An empty paragraph.
    bool Continue(Node paragraph); // Belongs to the last item. False if there is none.
    void Quote(Node paragraph);
    void Code(const std::string& lines);
    void JoinNext() { join_ = true; } // The next block cannot be changed without this one.
    std::vector<Node> Finish();
    std::vector<Unit> units;

private:
    struct Entry {
        int level;
        bool ordered;
        int number, list;
        std::vector<Node> blocks;
    };
    void Close();
    void Cover(std::size_t blocks, std::size_t begin, std::size_t end);
    void Extend();
    static std::vector<Node> Build(std::vector<Entry>& items);

    std::vector<Node> blocks_, quote_;
    std::vector<Entry> items_;
    std::optional<std::string> code_;
    std::size_t begin_ = 0, end_ = 0, openBegin_ = 0, openEnd_ = 0;
    bool open_ = false, join_ = false, joined_ = false;
};

struct RichDocument {
    Node body = Node::Element("body");
    std::vector<Unit> units;
    std::vector<Loss> losses;       // Parts that MDP cannot hold, and where they stand.
    std::vector<std::string> aside; // Parts outside the text, such as headers.
    Usual usual;
    std::string bodyStyle; // The file's own name for the style of most ordinary paragraphs.
    Look standard;         // How that style looks.
};

// What the readers of both kinds of file do the same way.
class RichReader {
public:
    Usual Most() const { return tally_.Most(); }

protected:
    struct Shape {
        std::string kind; // "heading", "quote", "code", "item" or empty.
        int level = 0;    // Of a heading.
        std::string align;
        bool inList = false, ordered = false, ruled = false; // ruled: a line stands below or above it.
        int depth = 0, number = 1, list = 0;
    };

    void Begin(const Usual& usual, Flow& flow);
    RichDocument End(Flow& flow);
    void Lose(std::string_view what, bool shape = false) { losses_.push_back({at_, std::string(what), shape}); }

    // Between these two calls the words are put. Beginning says how the paragraph's style looks.
    void BeginParagraph(const Look& look, const std::string& kind, std::string style);
    void EndParagraph(const Shape& shape);
    void Put(const Look& look, Node content, const std::string& link);
    void PutPlain(Node content, const std::string& link); // A picture or a footnote mark, which looks the same in any text.

    // Blocks of their own, such as those in a cell. What was going on around them goes on after.
    template <typename Read>
    std::vector<Node> Apart(const Read& read) {
        Flow flow;
        Flow* const outer = std::exchange(flow_, &flow);
        std::vector<Run> runs = std::exchange(runs_, {});
        std::vector<Node> beside = std::exchange(beside_, {});
        const Look paragraph = paragraph_;
        const bool named = named_, code = code_;
        const std::string style = style_;
        read();
        flow_ = outer;
        runs_ = std::move(runs);
        beside_ = std::move(beside);
        paragraph_ = paragraph;
        named_ = named;
        code_ = code;
        style_ = style;
        return flow.Finish();
    }
    template <typename Read>
    void PutNote(const Read& read) {
        if (inNote_) return;
        const std::string name = std::to_string(++noteCount_);
        const bool head = std::exchange(inHead_, false);
        inNote_ = true;
        Node note = Node::Element("fnote", Apart(read)), mark = Node::Element("fnref");
        inNote_ = false;
        inHead_ = head;
        note.Set("name", name);
        mark.Set("name", name);
        notes_.push_back(std::move(note));
        PutPlain(std::move(mark), {});
    }
    template <typename Read>
    void PutTextBox(const Read& read) {
        Lose("text boxes, whose text now stands below");
        std::vector<Node> text = Apart(read);
        for (Node& each : text) beside_.push_back(std::move(each));
    }
    void PutPicture(const std::string& path, const std::string* bytes, int width, const std::string& description, const std::string& link); // bytes: null for an address.
    Node Cell(bool head, std::vector<Node> blocks, int columns, const std::string& fill); // fill: "rrggbb" or empty.
    void AddTable(std::vector<Node> rows);

    Usual usual_;
    Flow* flow_ = nullptr;
    std::size_t at_ = 0;
    Look paragraph_;
    std::map<std::string, Look> looks_; // Of the paragraph styles that were used.
    bool code_ = false, inNote_ = false, inHead_ = false, inCell_ = false;

private:
    Usual Here() const { // What is usual where the reader is.
        Usual here = usual_;
        if (inCell_) here.size = usual_.cellSize;
        return here;
    }
    void TakeCheckbox(std::vector<Node>& into);

    Tally tally_;
    std::vector<Run> runs_;
    std::vector<Node> notes_, beside_; // beside_: text boxes of this paragraph.
    std::vector<Loss> losses_;
    std::map<std::string, std::size_t> bodies_;
    std::string style_;
    int noteCount_ = 0;
    bool named_ = false;
};

// What is to be written: units of the old file, or new blocks.
struct Step {
    std::optional<std::size_t> gap;  // First what stands before this unit in the old file, such as empty lines.
    std::optional<std::size_t> kept; // This unit as it is,
    const Node* block = nullptr;     // or this,
    std::optional<std::size_t> like; // which takes over what it can from this unit,
    const Node* was = nullptr;       // whose block this was.
    bool copy = false;               // The unit stays too: only its looks are taken.
};

// Pairs new things with old ones, in order: the same ones first, then those most alike.
std::vector<std::optional<std::size_t>> Match(const std::vector<std::string>& before, const std::vector<std::string>& after, const std::function<bool(std::size_t, std::size_t)>& fits);
bool IsEmptyHead(const Node& row); // The head that Markdown gives a table without one.

// Stretches of the old file that changed blocks have taken over: as they were, or their shape.
struct Carried {
    std::vector<std::pair<std::size_t, std::size_t>> kept, shaped;
};
inline constexpr std::string_view kParagraphShape = "spacing, indents and frames of paragraphs", kTableShape = "borders and widths of tables";
class RichWriter;

struct Picture {
    std::string bytes, extension; // "png"
    int width = 0, height = 0;    // Pixels; 0 if not known.
};
std::optional<Picture> PictureOf(const Node& image); // From a data: address.
struct Size {
    int width, height;
};
Size ShownSize(const Picture& picture, const Node& image, int widest);

// The part of the file with the text, put together again.
std::string Assemble(std::string_view old, const RichDocument& document, const std::vector<Step>& steps, RichWriter& writer);

// Walks a document tree. The formats differ in how each piece is written.
class RichWriter {
public:
    explicit RichWriter(Report& report) : report_(report) {}
    virtual ~RichWriter() = default;
    std::string Blocks(const std::vector<Node>& nodes);
    // Most of a file's text, where it differs from the file's own default.
    void Follow(const RichDocument& document);
    Look base;

    // The old file, for blocks that take the place of its own. Both must outlive this.
    void Open(std::string_view source, const XmlNode& body) { source_ = source, body_ = &body; }
    std::string Again(const Step& step, const Unit& unit);
    Carried carried;

protected:
    enum class Kind { Body, Heading, Quote, Code, Rule, Item, ItemMore, Note };
    struct Paragraph {
        Kind kind = Kind::Body;
        int level = 0;     // Of a heading, from 1; of a list, from 0.
        std::string align; // "center", "right", "justify" or empty.
        int list = 0;
        const XmlNode* like = nullptr; // The old paragraph whose shape it takes over.
        bool copy = false;             // Which stays where it is, too.
        bool turned = false;           // Its alignment is another now.
    };
    struct OldLine {
        const XmlNode* row;
        std::vector<const XmlNode*> cells; // Without those that a cell above or beside covers.
    };
    using Grid = std::vector<OldLine>;
    struct Cell {
        std::string content;
        int columns = 1, rows = 1;
        bool head = false;
        std::string fill; // Colour behind it, as "rrggbb", or empty.
    };
    virtual std::string WriteParagraph(const Paragraph& paragraph, const std::string& words) = 0;
    virtual std::string WriteWords(const Look& look, std::string_view words) = 0; // Tabs and line breaks are meant.
    virtual std::string WriteLink(const std::string& address, const std::string& words) = 0;
    virtual std::string WritePicture(const Picture& picture, Size size, std::string_view description) = 0; // Empty if the format has no such pictures.
    virtual std::string WriteNote(const Node& note) = 0;
    virtual int BeginList(bool ordered, int start, int level) = 0;
    virtual std::string EndList(int list, int level, bool ordered, int start, const std::vector<std::string>& items) = 0;
    virtual std::string WriteTable(const std::vector<std::vector<Cell>>& rows, std::size_t columns) = 0;

    // Of the old file:
    virtual bool Paragraphs(const XmlNode& in, std::vector<const XmlNode*>& out, const XmlNode*& list) const = 0; // False if it holds more than paragraphs.
    virtual bool Fits(const Paragraph& paragraph, const XmlNode& old) const = 0;
    virtual bool MayCopy(const XmlNode& old) const = 0;
    virtual Grid OldTable(const XmlNode& table) const = 0;
    virtual std::string OldRow(const XmlNode& row, const std::string& cells) = 0; // A new one like it.
    virtual std::string OldCell(const XmlNode& cell, const std::string& content, const std::string& fill, bool refilled) = 0;

    std::string Source(const XmlNode& node) const;
    bool Follows() const { return plan_ != nullptr; } // Every paragraph now has an old one to be like.
    std::string NoteBlocks(const Node& note);
    Report& report_;
    bool inLink_ = false;
    std::string_view source_;
    const XmlNode* listLike_ = nullptr; // The old list whose numbering goes on.
    bool partly_ = false;               // Set when something of an old shape could not be taken over.

private:
    struct Met { // A paragraph on its way to the file.
        Paragraph at;
        std::string words;
    };
    struct Choice {
        const XmlNode* like = nullptr;
        bool copy = false, same = false; // same: as it is in the old file.
        std::string align, before, after; // Of the old one; and the empty paragraphs around it.
    };
    std::optional<std::vector<Choice>> Plan(const std::vector<Met>& was, const std::vector<Met>& now, const std::vector<const XmlNode*>& all, bool copy) const;
    std::string Planned(const std::function<std::string()>& was, const std::function<std::string()>& now, const std::vector<const XmlNode*>& from, bool copy, bool& whole);
    std::optional<std::string> TableAgain(const Node& was, const Node& now, const XmlNode& table);
    std::string CellAgain(const Node& was, const Node& now, const XmlNode& cell, bool copy);
    std::string CellBlocks(const Node& cell, const Look& outer, std::string& fill);
    std::string Emit(const Paragraph& paragraph, const std::string& words);
    static std::string Stamp(const Look& look);
    // Nothing is written now: either this is practice, or the old paragraph stays as it is.
    bool Muted() const { return dry_ || (plan_ && next_ < plan_->size() && (*plan_)[next_].same); }
    std::string Say(const Look& look, std::string_view words) { return Muted() ? Stamp(look) + std::string(words) : WriteWords(look, words); }
    void Tell(const std::string& what) {
        if (!dry_) report_.Add(what);
    }

    const XmlNode* body_ = nullptr;
    bool dry_ = false, complex_ = false; // complex_: practice met a table inside.
    std::vector<Met> met_;
    const std::vector<Choice>* plan_ = nullptr;
    std::size_t next_ = 0; // In the plan.
    std::string Inline(const Node& node, const Look& look);
    std::string List(const Node& node);
    std::string Table(const Node& node);
    static Look With(const Node& node, Look look);

    int cellSize_ = 0; // As base.size, in tables.
    Paragraph now_;
    Look look_;
    int depth_ = -1;    // Of lists.
    bool first_ = false; // The next paragraph carries the list's mark.
};

// Footnotes as fnref elements that hold the note itself.
void LiftFootnotes(Node& document);

} // namespace mdpp::convert
