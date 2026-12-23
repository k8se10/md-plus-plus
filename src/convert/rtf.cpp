// Rich Text Format: the text, formatting, links, lists and tables that word
// processors write. Pictures and page layout are skipped.
#include <algorithm>
#include <cstdlib>
#include <map>
#include <utility>

#include "../platform/win32.h"
#include "formats.h"

namespace mdpp::convert {
namespace {

constexpr std::size_t kMaxGroups = 1000;

struct State {
    bool bold = false, italic = false, underline = false, strike = false, sub = false, sup = false, skip = false;
    int size = 0;  // Half points; 0 is the default.
    int color = 0; // Index in the colour table; 0 is automatic.
    int unicodeSkip = 1;
    std::string destination; // Special groups: colortbl, fldinst.
};

class Reader {
public:
    // usualSize is the size of body text, which needs no size of its own.
    Reader(std::string_view source, int usualSize) : text_(source), usualSize_(usualSize) {}

    std::string Read() {
        std::vector<State> stack{State{}};
        while (at_ < text_.size()) {
            const char c = text_[at_++];
            if (c == '{') {
                if (stack.size() < kMaxGroups) stack.push_back(stack.back());
                else ++ignored_;
            } else if (c == '}') {
                Flush(stack.back());
                if (ignored_) --ignored_;
                else if (stack.size() > 1) {
                    const std::string ended = stack.back().destination;
                    stack.pop_back();
                    if (ended == "fldinst" && stack.back().destination != "fldinst") OpenLink();
                    if (ended == "fldrslt" && stack.back().destination != "fldrslt" && std::exchange(inLink_, false)) paragraph_ += "</a>";
                }
            } else if (c == '\\') {
                Control(stack.back());
            } else if (c != '\r' && c != '\n') {
                Add(stack.back(), c);
            }
        }
        Flush(stack.back());
        EndParagraph();
        EndTable();
        return html_;
    }

    int UsualSize() const {
        const auto most = std::ranges::max_element(sizes_, {}, [](const auto& size) { return size.second; });
        return most == sizes_.end() ? 0 : most->first;
    }

private:
    void Add(State& state, char c) {
        if (skipCharacters_ > 0) {
            --skipCharacters_;
            return;
        }
        if (state.skip) return;
        if (state.destination == "colortbl") {
            if (c == ';') colors_.push_back(std::exchange(color_, {}));
        } else if (state.destination == "fldinst") {
            instruction_ += c;
        } else {
            bytes_ += c;
        }
    }

    void FlushBytes() {
        if (bytes_.empty()) return;
        std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(codePage_, 0, bytes_.data(), static_cast<int>(bytes_.size()), nullptr, 0)), L'\0');
        MultiByteToWideChar(codePage_, 0, bytes_.data(), static_cast<int>(bytes_.size()), wide.data(), static_cast<int>(wide.size()));
        run_ += wide;
        bytes_.clear();
    }

    // Ends a run of equally formatted text.
    void Flush(const State& state) {
        FlushBytes();
        if (run_.empty()) return;
        sizes_[state.size] += run_.size();
        std::string text = EscapeHtml(platform::ToUtf8(run_));
        run_.clear();
        const auto wrap = [&](bool on, const char* tag) {
            if (on) text = std::string("<") + tag + ">" + text + "</" + tag + ">";
        };
        wrap(state.bold, "b");
        wrap(state.italic, "i");
        wrap(state.underline && !inLink_, "u");
        wrap(state.strike, "s");
        wrap(state.sub, "sub");
        wrap(state.sup, "sup");
        std::string style;
        if (state.size && state.size != usualSize_) style += "font-size:" + std::to_string(state.size * 2 / 3) + "px;";
        const auto color = static_cast<std::size_t>(std::max(state.color, 0));
        if (!inLink_ && color < colors_.size() && !colors_[color].empty() && colors_[color] != "#000000") style += "color:" + colors_[color] + ";";
        if (!style.empty()) text = "<span style=\"" + style + "\">" + text + "</span>";
        paragraph_ += text;
    }

    void OpenLink() {
        const std::size_t at = instruction_.find("HYPERLINK");
        const std::size_t open = at == std::string::npos ? at : instruction_.find('"', at), close = open == std::string::npos ? open : instruction_.find('"', open + 1);
        if (close != std::string::npos && !inLink_) {
            paragraph_ += "<a href=\"" + EscapeHtml(instruction_.substr(open + 1, close - open - 1)) + "\">";
            inLink_ = true;
        }
        instruction_.clear();
    }

    void EndTable() {
        if (inTable_) html_ += "</table>";
        inTable_ = false;
    }

    void EndParagraph() {
        const std::string text = std::exchange(paragraph_, {}) + (std::exchange(inLink_, false) ? "</a>" : "");
        if (Trim(text).empty()) return;
        EndTable();
        html_ += (align_.empty() ? "<p>" : "<p align=" + align_ + ">") + text + "</p>";
    }

    void Control(State& state) {
        if (at_ >= text_.size()) return;
        const char first = text_[at_];
        if (!isalpha(static_cast<unsigned char>(first))) {
            ++at_;
            if (first == '\'') {
                const char hex[3] = {at_ < text_.size() ? text_[at_] : '0', at_ + 1 < text_.size() ? text_[at_ + 1] : '0', 0};
                at_ = std::min(at_ + 2, text_.size());
                Add(state, static_cast<char>(std::strtol(hex, nullptr, 16)));
            } else if (first == '*') {
                optional_ = true;
            } else if (first == '~') {
                Unicode(state, 0xA0);
            } else if (first == '_') {
                Unicode(state, 0x2011);
            } else if (first == '\\' || first == '{' || first == '}') {
                Add(state, first);
            } else if (first == '\n' || first == '\r') {
                Flush(state);
                EndParagraph();
            }
            return;
        }
        const std::size_t begin = at_;
        while (at_ < text_.size() && at_ - begin < 32 && isalpha(static_cast<unsigned char>(text_[at_]))) ++at_;
        const std::string_view word = text_.substr(begin, at_ - begin);
        const std::size_t number = at_;
        if (at_ < text_.size() && text_[at_] == '-') ++at_;
        while (at_ < text_.size() && at_ - number < 11 && isdigit(static_cast<unsigned char>(text_[at_]))) ++at_;
        const bool has = at_ > number;
        const int value = has ? static_cast<int>(std::strtol(std::string(text_.substr(number, at_ - number)).c_str(), nullptr, 10)) : 0;
        if (at_ < text_.size() && text_[at_] == ' ') ++at_;
        Word(state, word, has, value);
    }

    void Unicode(State& state, wchar_t c) {
        if (state.skip || (!state.destination.empty() && state.destination != "fldrslt")) return;
        FlushBytes();
        run_ += c;
    }

    void Word(State& state, std::string_view word, bool has, int value) {
        const bool optional = std::exchange(optional_, false);
        const bool on = !has || value != 0;
        if (word == "fonttbl" || word == "stylesheet" || word == "info" || word == "pict" || word == "header" || word == "footer" || word == "headerl" ||
            word == "headerr" || word == "footerl" || word == "footerr" || word == "object" || word == "listtable" || word == "listoverridetable" || word == "footnote") {
            Flush(state);
            state.skip = true;
        } else if (word == "colortbl" || word == "fldinst" || word == "fldrslt") {
            Flush(state);
            state.destination = word;
        } else if (optional) {
            Flush(state);
            state.skip = true;
        } else if (word == "red") rgb_[0] = value & 255, SetColor();
        else if (word == "green") rgb_[1] = value & 255, SetColor();
        else if (word == "blue") rgb_[2] = value & 255, SetColor();
        else if (word == "bin") at_ += static_cast<std::size_t>(std::clamp<long long>(value, 0, static_cast<long long>(text_.size() - at_)));
        else if (state.skip) return;
        else if (word == "ansicpg") codePage_ = value > 0 && IsValidCodePage(static_cast<UINT>(value)) ? static_cast<UINT>(value) : 1252;
        else if (word == "uc") state.unicodeSkip = std::clamp(value, 0, 16);
        else if (word == "u") {
            Unicode(state, static_cast<wchar_t>(value));
            skipCharacters_ = state.unicodeSkip;
        } else if (word == "par" || word == "sect" || word == "page") {
            Flush(state);
            if (!inCell_) EndParagraph();
            else paragraph_ += "<br>";
        } else if (word == "line") {
            Flush(state);
            paragraph_ += "<br>";
        } else if (word == "tab") Add(state, ' ');
        else if (word == "bullet") Unicode(state, 0x2022);
        else if (word == "emdash") Unicode(state, 0x2014);
        else if (word == "endash") Unicode(state, 0x2013);
        else if (word == "lquote") Unicode(state, 0x2018);
        else if (word == "rquote") Unicode(state, 0x2019);
        else if (word == "ldblquote") Unicode(state, 0x201C);
        else if (word == "rdblquote") Unicode(state, 0x201D);
        else if (word == "pard") align_.clear(), inCell_ = false;
        else if (word == "intbl") inCell_ = true;
        else if (word == "qc") align_ = "center";
        else if (word == "qr") align_ = "right";
        else if (word == "ql") align_.clear();
        else if (word == "cell") {
            Flush(state);
            row_ += "<td>" + std::exchange(paragraph_, {}) + (std::exchange(inLink_, false) ? "</a>" : "") + "</td>";
        } else if (word == "row") {
            if (!inTable_) html_ += "<table>", inTable_ = true;
            html_ += "<tr>" + std::exchange(row_, {}) + "</tr>";
        } else {
            State next = state;
            if (word == "plain") {
                next.bold = next.italic = next.underline = next.strike = next.sub = next.sup = false;
                next.size = next.color = 0;
            } else if (word == "b") next.bold = on;
            else if (word == "i") next.italic = on;
            else if (word == "ul") next.underline = on;
            else if (word == "ulnone") next.underline = false;
            else if (word == "strike") next.strike = on;
            else if (word == "sub") next.sub = on, next.sup = false;
            else if (word == "super") next.sup = on, next.sub = false;
            else if (word == "nosupersub") next.sub = next.sup = false;
            else if (word == "fs") next.size = std::clamp(value, 2, 400);
            else if (word == "cf") next.color = value;
            else return;
            Flush(state);
            state = next;
        }
    }

    void SetColor() {
        char text[8];
        snprintf(text, sizeof text, "#%02x%02x%02x", rgb_[0], rgb_[1], rgb_[2]);
        color_ = text;
    }

    std::string_view text_;
    int usualSize_;
    std::size_t at_ = 0;
    std::size_t ignored_ = 0;
    int skipCharacters_ = 0;
    bool optional_ = false, inLink_ = false, inTable_ = false, inCell_ = false;
    UINT codePage_ = 1252;
    int rgb_[3] = {};
    std::string color_, bytes_, instruction_, paragraph_, row_, align_, html_;
    std::wstring run_;
    std::vector<std::string> colors_;
    std::map<int, std::size_t> sizes_; // Characters written in each size.
};

class Writer {
public:
    explicit Writer(Report& report) : report_(report) {}

    std::string Write(const Node& document) {
        Blocks(document.children, 0);
        EndParagraph();
        std::string head = "{\\rtf1\\ansi\\ansicpg1252\\uc1\\deff0{\\fonttbl{\\f0 Segoe UI;}{\\f1 Consolas;}}{\\colortbl;";
        for (const auto& [red, green, blue] : colors_) {
            head += "\\red" + std::to_string(red) + "\\green" + std::to_string(green) + "\\blue" + std::to_string(blue) + ";";
        }
        return head + "}\\fs22\n" + body_ + "}\n";
    }

private:
    struct Rgb {
        int red, green, blue;
        bool operator==(const Rgb&) const = default;
    };

    static std::string Character(int code) { return "\\u" + std::to_string(code) + "?"; }

    static std::string Escape(std::string_view text, bool verbatim) {
        std::string out;
        bool space = false;
        for (const wchar_t c : platform::ToWide(text)) {
            const bool blank = c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
            if (blank && !verbatim) {
                if (!space) out += ' ';
                space = true;
                continue;
            }
            space = false;
            if (c == L'\r') continue;
            if (c == L'\n') out += "\\line\n";
            else if (c == L'\t') out += "\\tab ";
            else if (c == L'\\' || c == L'{' || c == L'}') out += std::string("\\") + static_cast<char>(c);
            else if (c < 0x80) out += static_cast<char>(c);
            else out += Character(static_cast<short>(c));
        }
        return out;
    }

    int Color(const std::string& value) {
        static const std::map<std::string, Rgb> kNames = {{"black", {0, 0, 0}}, {"white", {255, 255, 255}}, {"red", {255, 0, 0}}, {"green", {0, 128, 0}},
            {"blue", {0, 0, 255}}, {"yellow", {255, 255, 0}}, {"orange", {255, 165, 0}}, {"purple", {128, 0, 128}}, {"gray", {128, 128, 128}},
            {"grey", {128, 128, 128}}, {"teal", {0, 128, 128}}, {"navy", {0, 0, 128}}, {"maroon", {128, 0, 0}}, {"pink", {255, 192, 203}}, {"brown", {165, 42, 42}},
            {"cyan", {0, 255, 255}}, {"magenta", {255, 0, 255}}, {"lime", {0, 255, 0}}, {"silver", {192, 192, 192}}, {"olive", {128, 128, 0}}};
        Rgb rgb{};
        const std::string name = Lower(value);
        const bool hex = name.size() > 1 && name[0] == '#' && name.find_first_not_of("0123456789abcdef", 1) == std::string::npos;
        const long number = hex ? std::strtol(name.c_str() + 1, nullptr, 16) : 0;
        if (const auto known = kNames.find(name); known != kNames.end()) {
            rgb = known->second;
        } else if (hex && name.size() == 7) {
            rgb = {static_cast<int>(number >> 16 & 255), static_cast<int>(number >> 8 & 255), static_cast<int>(number & 255)};
        } else if (hex && name.size() == 4) {
            rgb = {static_cast<int>(number >> 8 & 15) * 17, static_cast<int>(number >> 4 & 15) * 17, static_cast<int>(number & 15) * 17};
        } else {
            report_.Add("some colours were dropped");
            return 0;
        }
        auto found = std::ranges::find(colors_, rgb);
        if (found == colors_.end()) found = colors_.insert(colors_.end(), rgb);
        return static_cast<int>(found - colors_.begin()) + 1;
    }

    void StartParagraph(int indent, const std::string& extra = {}) {
        if (open_) return;
        body_ += "\\pard\\sa160" + (indent ? "\\li" + std::to_string(indent * 360) : std::string{}) + align_ + extra + " ";
        open_ = true;
    }

    void EndParagraph() {
        if (open_) body_ += "\\par\n";
        open_ = false;
    }

    void Inline(const Node& node) {
        const std::string& tag = node.tag;
        if (tag.empty()) {
            body_ += Escape(node.text, false);
        } else if (tag == "br") {
            body_ += "\\line ";
        } else if (tag == "img") {
            report_.Add("pictures were replaced by their descriptions");
            body_ += Escape(node.Attribute("alt"), false);
        } else if (tag == "input") {
            const bool checked = std::ranges::any_of(node.attributes, [](const auto& a) { return a.first == "checked"; });
            body_ += Character(checked ? 0x2612 : 0x2610) + " ";
        } else {
            Formatted(node);
        }
    }

    void Formatted(const Node& node) {
        const std::string& tag = node.tag;
        std::string format;
        if (tag == "b" || tag == "strong") format = "\\b";
        else if (tag == "i" || tag == "em") format = "\\i";
        else if (tag == "u" || tag == "ins") format = "\\ul";
        else if (tag == "s" || tag == "del") format = "\\strike";
        else if (tag == "sub") format = "\\sub";
        else if (tag == "sup") format = "\\super";
        else if (tag == "code" || tag == "kbd") format = "\\f1";
        for (const auto& [property, word] : {std::pair{"color", "\\cf"}, std::pair{"background-color", "\\highlight"}}) {
            const std::string color = StyleValue(node, property);
            const int index = color.empty() ? 0 : Color(color);
            if (index) format += word + std::to_string(index);
        }
        if (const int size = std::atoi(StyleValue(node, "font-size").c_str()); size > 0) format += "\\fs" + std::to_string((std::min(size, 200) * 3 + 1) / 2);
        const std::string href(node.Attribute("href"));
        const bool link = tag == "a" && !href.empty();
        if (link) body_ += "{\\field{\\*\\fldinst HYPERLINK \"" + Escape(href, true) + "\"}{\\fldrslt ";
        else if (!format.empty()) body_ += "{" + format + " ";
        for (const Node& child : node.children) Inline(child);
        if (link) body_ += "}}";
        else if (!format.empty()) body_ += "}";
    }

    void Blocks(const std::vector<Node>& nodes, int indent) {
        for (const Node& node : nodes) {
            const std::string& tag = node.tag;
            if (!IsBlock(tag)) {
                if (!open_ && tag.empty() && Trim(node.text).empty()) continue;
                StartParagraph(indent);
                Inline(node);
                marker_ = false;
                continue;
            }
            if (!marker_) EndParagraph();
            marker_ = false;
            if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') {
                constexpr int kSizes[] = {44, 34, 28, 24, 23, 21};
                StartParagraph(indent, "\\keepn");
                body_ += "{\\b\\fs" + std::to_string(kSizes[tag[1] - '1']) + " ";
                for (const Node& child : node.children) Inline(child);
                body_ += "}";
                EndParagraph();
            } else if (tag == "pre") {
                ReportCode(node, report_);
                StartParagraph(indent);
                std::string code = PlainText(node);
                while (code.ends_with('\n')) code.pop_back();
                body_ += "{\\f1 " + Escape(code, true) + "}";
                EndParagraph();
            } else if (tag == "hr") {
                body_ += "\\pard\\brdrb\\brdrs\\brdrw10\\par\n";
            } else if (tag == "ul" || tag == "ol") {
                int number = 1;
                for (const Node& item : node.children) {
                    if (item.tag.empty()) continue;
                    EndParagraph();
                    StartParagraph(indent + 1, "\\fi-360");
                    body_ += tag == "ol" ? std::to_string(number++) + ".\\tab " : "\\bullet\\tab ";
                    marker_ = true;
                    Blocks(item.children, indent + 1);
                    marker_ = false;
                }
                EndParagraph();
            } else if (tag == "table") {
                Table(node);
            } else {
                const std::string align = Lower(node.Attribute("align")), before = align_;
                if (align == "center") align_ = "\\qc";
                if (align == "right") align_ = "\\qr";
                if (align == "justify") align_ = "\\qj";
                Blocks(node.children, tag == "blockquote" ? indent + 1 : indent);
                EndParagraph();
                align_ = before;
            }
        }
    }

    void Table(const Node& node) {
        for (const Node& child : node.children) {
            if (!child.Is("tr")) {
                if (!child.tag.empty()) Table(child);
                continue;
            }
            std::vector<const Node*> cells;
            for (const Node& cell : child.children) {
                if (cell.Is("td") || cell.Is("th")) cells.push_back(&cell);
            }
            if (cells.empty()) continue;
            constexpr int kTableWidth = 9000; // Twips.
            body_ += "\\trowd\\trgaph100";
            for (std::size_t i = 1; i <= cells.size(); ++i) {
                for (const char* edge : {"t", "l", "b", "r"}) body_ += std::string("\\clbrdr") + edge + "\\brdrs\\brdrw10";
                body_ += "\\cellx" + std::to_string(kTableWidth * static_cast<int>(i) / static_cast<int>(cells.size()));
            }
            for (const Node* cell : cells) {
                body_ += "\\pard\\intbl " + std::string(cell->Is("th") ? "{\\b " : "{");
                for (const Node& inner : cell->children) Inline(inner);
                body_ += "}\\cell";
            }
            body_ += "\\row\n";
        }
    }

    Report& report_;
    std::string body_, align_;
    std::vector<Rgb> colors_;
    bool open_ = false;
    bool marker_ = false; // Just wrote a list marker: the first block continues its line.
};

} // namespace

Node ReadRtf(std::string_view source) {
    Reader first(source, 0);
    first.Read();
    return ParseHtml(Reader(source, first.UsualSize()).Read());
}
std::string WriteRtf(const Node& document, Report& report) { return Writer(report).Write(document); }

} // namespace mdpp::convert
