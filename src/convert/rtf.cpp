// Rich Text Format: the text, formatting, links, lists, tables, footnotes and
// pictures that word processors write. Page layout is skipped.
#include <algorithm>
#include <cstdlib>
#include <map>
#include <utility>

#include "../mdp/data_block.h"
#include "../platform/win32.h"
#include "formats.h"
#include "rich_text.h"

namespace mdpp::convert {
namespace {

constexpr std::size_t kMaxGroups = 1000;

struct State {
    bool bold = false, italic = false, underline = false, strike = false, sub = false, sup = false, skip = false;
    int size = 0;  // Half points; 0 is the default.
    int color = 0, background = 0; // Indexes in the colour table; 0 is automatic.
    int unicodeSkip = 1;
    int font = -1; // Its number in the font table; -1 is the default.
    bool note = false; // In a footnote.
    std::string destination; // Special groups: colortbl, fonttbl, fldinst, pict, listtext.
};

// The code page of a font's letters, by RTF's number for its character set.
UINT CodePageOf(int charset) {
    static const std::map<int, UINT> kPages = {{77, 10000}, {128, 932}, {129, 949}, {130, 1361}, {134, 936}, {136, 950}, {161, 1253}, {162, 1254}, {163, 1258}, {177, 1255}, {178, 1256}, {186, 1257}, {204, 1251}, {222, 874}, {238, 1250}};
    const auto found = kPages.find(charset);
    return found == kPages.end() || !IsValidCodePage(found->second) ? 0 : found->second;
}

class Reader {
public:
    // usual is the size and font of body text, which needs no marks of its own.
    Reader(std::string_view source, Usual usual) : text_(source), usual_(std::move(usual)) {}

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
                    const bool noted = stack.back().note;
                    stack.pop_back();
                    if (noted && !stack.back().note) EndNote();
                    if (ended == "pict" && stack.back().destination != "pict") EndPicture();
                    if (ended == "listtext" && stack.back().destination != "listtext") listed_ = true;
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
        if (stack.back().note) EndNote();
        EndParagraph();
        CloseLists(0);
        EndTable();
        return html_ + notes_;
    }

    Usual Most() const { return tally_.Most(); }

private:
    void Add(State& state, char c) {
        if (skipCharacters_ > 0) {
            --skipCharacters_;
            return;
        }
        if (state.skip) return;
        if (state.destination == "pict") {
            if (isxdigit(static_cast<unsigned char>(c))) picture_ += c;
        } else if (state.destination == "fonttbl") {
            if (c != ';') fontName_ += c;
            else EndFont();
        } else if (state.destination == "colortbl") {
            if (c == ';') colors_.push_back(std::exchange(color_, {}));
        } else if (state.destination == "fldinst") {
            instruction_ += c;
        } else {
            bytes_ += c;
        }
    }

    struct Font {
        UINT codePage = 0; // 0: the document's.
        bool typewriter = false;
        std::string name;
    };
    static std::wstring Decode(const std::string& bytes, UINT page) {
        std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(page, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0)), L'\0');
        MultiByteToWideChar(page, 0, bytes.data(), static_cast<int>(bytes.size()), wide.data(), static_cast<int>(wide.size()));
        return wide;
    }
    void DecodeFontName() { // It is written in the letters of the font itself.
        fontWide_ += Decode(std::exchange(fontName_, {}), fontPage_ ? fontPage_ : codePage_);
    }
    void EndFont() {
        DecodeFontName();
        const std::string name(Trim(platform::ToUtf8(std::exchange(fontWide_, {}))));
        fonts_[fontNumber_] = {fontPage_, IsTypewriter(name), name};
    }
    Font FontOf(const State& state) const {
        const auto found = fonts_.find(state.font < 0 ? defaultFont_ : state.font);
        return found == fonts_.end() ? Font{} : found->second;
    }

    void FlushBytes(const State& state) {
        if (bytes_.empty()) return;
        const UINT own = FontOf(state).codePage;
        run_ += Decode(bytes_, own ? own : codePage_);
        bytes_.clear();
    }

    // Ends a run of equally formatted text.
    void Flush(const State& state) {
        FlushBytes(state);
        if (run_.empty()) return;
        if (state.destination == "listtext") {
            marker_ += platform::ToUtf8(std::exchange(run_, {}));
            return;
        }
        const Font font = FontOf(state);
        Look look;
        look.size = state.size;
        look.font = font.name;
        tally_.Add(look, run_.size());
        const std::string plain = platform::ToUtf8(run_);
        std::string text = EscapeHtml(plain);
        run_.clear();
        const bool typewriter = font.typewriter;
        code_ += plain;
        if (!Trim(plain).empty()) (typewriter && !inLink_ ? hasCode_ : hasWords_) = true;
        if (typewriter && !Trim(plain).empty()) text = "<code>" + text + "</code>";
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
        if (state.size && state.size != usual_.size) style += "font-size:" + std::to_string(state.size * 2 / 3) + "px;";
        const auto color = static_cast<std::size_t>(std::max(state.color, 0));
        if (!inLink_ && color < colors_.size() && !colors_[color].empty() && colors_[color] != "#000000") style += "color:" + colors_[color] + ";";
        const auto background = static_cast<std::size_t>(std::max(state.background, 0));
        if (background < colors_.size() && !colors_[background].empty() && colors_[background] != "#ffffff") style += "background-color:" + colors_[background] + ";";
        if (!typewriter && !font.name.empty() && font.name != usual_.font) style += "font-family:" + EscapeHtml(font.name) + ";";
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
        const std::string code = std::exchange(code_, {});
        const bool allCode = std::exchange(hasCode_, false) && !std::exchange(hasWords_, false);
        hasWords_ = false;
        std::string marker = std::exchange(marker_, {});
        const bool listed = std::exchange(listed_, false);
        if (Trim(text).empty()) {
            ++blankLines_;
            return;
        }
        const int blank = std::exchange(blankLines_, 0);
        EndTable();
        if (listed || TakeMarker(marker, code)) {
            // The marker, unless a list wrote it apart, still stands before the words.
            ListItem(Trim(marker), listed ? level_ : std::clamp(left_ / 360 - 1, 0, 8), listed ? std::string(Trim(text)) : WithoutMarker(text, marker.size()));
            return;
        }
        if (allCode && align_.empty()) { // Lines in a typewriter font are one block of code.
            CloseLists(0);
            if (html_.ends_with("</pre>")) {
                html_.resize(html_.size() - 6);
                html_ += "\n" + std::string(static_cast<std::size_t>(std::min(blank, 5)), '\n') + EscapeHtml(code) + "</pre>";
            } else {
                html_ += "<pre>" + EscapeHtml(code) + "</pre>";
            }
            return;
        }
        CloseLists(0);
        html_ += (align_.empty() ? "<p>" : "<p align=" + align_ + ">") + text + "</p>";
    }

    // "1. " or a bullet at the start of a hanging paragraph, as many programs write lists.
    bool TakeMarker(std::string& marker, const std::string& words) const {
        if (hanging_ >= 0 || inCell_) return false;
        const std::size_t digits = std::min(words.find_first_not_of("0123456789"), words.size());
        std::size_t length = 0;
        for (const char* bullet : {"\xE2\x80\xA2", "\xC2\xB7", "\xEF\x82\xB7", "\xE2\x97\xA6", "\xE2\x96\xAA"}) {
            if (words.starts_with(bullet)) length = std::string_view(bullet).size();
        }
        if (digits > 0 && digits < 6 && digits < words.size() && (words[digits] == '.' || words[digits] == ')')) length = digits + 1;
        if (length == 0 || length >= words.size() || (words[length] != ' ' && words[length] != '\t')) return false;
        marker = words.substr(0, length);
        return true;
    }

    // Drops the first characters that are not part of a tag.
    static std::string WithoutMarker(const std::string& html, std::size_t characters) {
        std::string out;
        bool tag = false;
        for (std::size_t i = 0; i < html.size(); ++i) {
            if (html[i] == '<') tag = true;
            if (tag || characters == 0) out += html[i];
            else --characters;
            if (html[i] == '>') tag = false;
        }
        return std::string(Trim(out));
    }

    void ListItem(std::string_view marker, int level, const std::string& words) {
        const bool ordered = !marker.empty() && isalnum(static_cast<unsigned char>(marker[0])) && marker.find_last_of(".)") != std::string_view::npos;
        const std::size_t depth = std::min(static_cast<std::size_t>(level), lists_.size()) + 1;
        CloseLists(depth);
        if (lists_.size() == depth && lists_.back() != ordered) CloseLists(depth - 1);
        if (lists_.size() == depth) {
            html_ += "</li>";
        } else {
            const int start = ordered ? std::atoi(std::string(marker.substr(0, 9)).c_str()) : 0;
            html_ += ordered ? start > 1 ? "<ol start=" + std::to_string(start) + ">" : "<ol>" : "<ul>";
            lists_.push_back(ordered);
        }
        html_ += "<li>" + words;
    }

    void CloseLists(std::size_t depth) {
        for (; lists_.size() > depth; lists_.pop_back()) html_ += lists_.back() ? "</li></ol>" : "</li></ul>";
    }

    void BeginNote(State& state) {
        Flush(state);
        state.note = true;
        outside_ = std::exchange(paragraph_, {});
    }

    void EndNote() {
        const std::string number = std::to_string(++noteCount_), words = std::exchange(paragraph_, std::exchange(outside_, {}));
        notes_ += "<fnote name=" + number + "><p>" + words + "</p></fnote>";
        paragraph_ += "<fnref name=" + number + "></fnref>";
    }

    void EndPicture() {
        const std::string hex = std::exchange(picture_, {});
        const char* type = std::exchange(pictureType_, nullptr);
        const int width = std::exchange(pictureWidth_, 0);
        if (hex.empty()) return;
        hasWords_ = true;
        if (!type) { // Windows drawings, which no browser reads.
            paragraph_ += "(a picture that could not be brought over)";
            unreadable_ = true;
            return;
        }
        std::string bytes;
        bytes.reserve(hex.size() / 2);
        const auto value = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
        for (std::size_t i = 0; i + 1 < hex.size(); i += 2) bytes += static_cast<char>(value(hex[i]) * 16 + value(hex[i + 1]));
        paragraph_ += "<img alt=\"\" src=\"data:" + std::string(type) + ";base64," + mdp::Base64(bytes) + "\"" + (width ? " width=" + std::to_string(width) : "") + ">";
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
        if (state.destination == "fonttbl" && !state.skip) {
            DecodeFontName();
            fontWide_ += c;
            return;
        }
        if (state.skip || (!state.destination.empty() && state.destination != "fldrslt" && state.destination != "listtext")) return;
        FlushBytes(state);
        run_ += c;
    }

    void Word(State& state, std::string_view word, bool has, int value) {
        const bool optional = std::exchange(optional_, false);
        const bool on = !has || value != 0;
        if (word == "stylesheet" || word == "info" || word == "header" || word == "footer" || word == "headerl" ||
            word == "headerr" || word == "footerl" || word == "footerr" || word == "object" || word == "listtable" || word == "listoverridetable" || word == "nonshppict") {
            Flush(state);
            state.skip = true;
        } else if (word == "footnote" && !state.skip) {
            if (!state.note && !inCell_) BeginNote(state);
        } else if (!state.skip && (word == "colortbl" || word == "fonttbl" || word == "fldinst" || word == "fldrslt" || word == "pict" || word == "listtext" || word == "pntext")) {
            Flush(state);
            state.destination = word == "pntext" ? "listtext" : word;
        } else if (optional && word == "shppict") {
            return; // The good copy of a picture.
        } else if (optional) {
            Flush(state);
            state.skip = true;
        } else if (word == "red") rgb_[0] = value & 255, SetColor();
        else if (word == "green") rgb_[1] = value & 255, SetColor();
        else if (word == "blue") rgb_[2] = value & 255, SetColor();
        else if (word == "bin") {
            const std::size_t length = static_cast<std::size_t>(std::clamp<long long>(value, 0, static_cast<long long>(text_.size() - at_)));
            if (state.destination == "pict" && !state.skip) {
                constexpr char kHex[] = "0123456789abcdef";
                for (const char c : text_.substr(at_, length)) picture_.append(1, kHex[static_cast<unsigned char>(c) >> 4]).append(1, kHex[c & 15]);
            }
            at_ += length;
        } else if (state.skip) return;
        else if (state.destination == "pict") {
            if (word == "pngblip") pictureType_ = "image/png";
            else if (word == "jpegblip") pictureType_ = "image/jpeg";
            else if (word == "picwgoal") pictureWidth_ = std::clamp(value / 15, 0, 5000); // Twips, 1440 to the inch.
        } else if (state.destination == "fonttbl") {
            if (word == "f") fontNumber_ = value, fontPage_ = 0, fontName_.clear(), fontWide_.clear();
            else if (word == "fcharset") fontPage_ = CodePageOf(value);
            else if (word == "u") Unicode(state, static_cast<wchar_t>(value)), skipCharacters_ = state.unicodeSkip;
        } else if (word == "deff") defaultFont_ = value;
        else if (word == "ansicpg") codePage_ = value > 0 && IsValidCodePage(static_cast<UINT>(value)) ? static_cast<UINT>(value) : 1252;
        else if (word == "uc") state.unicodeSkip = std::clamp(value, 0, 16);
        else if (word == "u") {
            Unicode(state, static_cast<wchar_t>(value));
            skipCharacters_ = state.unicodeSkip;
        } else if (state.destination == "listtext" && word != "bullet") {
            if (word == "tab") Add(state, ' ');
            else if (word == "f") Flush(state), state.font = value;
        } else if (word == "par" || word == "sect" || word == "page") {
            Flush(state);
            if (!inCell_ && !state.note) EndParagraph();
            else paragraph_ += "<br>";
        } else if (word == "line") {
            Flush(state);
            paragraph_ += "<br>";
            code_ += "\n";
        } else if (word == "tab") Add(state, FontOf(state).typewriter ? '\t' : ' ');
        else if (word == "bullet") Unicode(state, 0x2022);
        else if (word == "emdash") Unicode(state, 0x2014);
        else if (word == "endash") Unicode(state, 0x2013);
        else if (word == "lquote") Unicode(state, 0x2018);
        else if (word == "rquote") Unicode(state, 0x2019);
        else if (word == "ldblquote") Unicode(state, 0x201C);
        else if (word == "rdblquote") Unicode(state, 0x201D);
        else if (word == "pard" && state.note) return;
        else if (word == "pard") align_.clear(), inCell_ = false, level_ = left_ = hanging_ = 0;
        else if (word == "ilvl") level_ = std::clamp(value, 0, 8);
        else if (word == "li") left_ = value;
        else if (word == "fi") hanging_ = value;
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
                next.font = -1;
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
            else if (word == "highlight" || word == "chcbpat" || word == "cb") next.background = value;
            else if (word == "f") next.font = value;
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
    Usual usual_;
    Tally tally_;
    std::size_t at_ = 0;
    std::size_t ignored_ = 0;
    int skipCharacters_ = 0;
    bool optional_ = false, inLink_ = false, inTable_ = false, inCell_ = false;
    UINT codePage_ = 1252;
    int rgb_[3] = {};
    std::string color_, bytes_, instruction_, paragraph_, row_, align_, html_;
    std::wstring run_, fontWide_;
    std::vector<std::string> colors_;
    std::map<int, Font> fonts_;
    std::string fontName_, code_, marker_, outside_, notes_, picture_; // code_: the paragraph's plain words.
    UINT fontPage_ = 0;
    int fontNumber_ = 0, defaultFont_ = 0, blankLines_ = 0, level_ = 0, left_ = 0, hanging_ = 0, noteCount_ = 0, pictureWidth_ = 0;
    const char* pictureType_ = nullptr;
    bool hasCode_ = false, hasWords_ = false, listed_ = false;
    std::vector<bool> lists_; // The open lists: whether each is numbered.

public:
    bool unreadable_ = false; // A picture could not be brought over.
};

class Writer {
public:
    explicit Writer(Report& report) : report_(report) {}

    // font: of ordinary text.
    std::string Write(const Node& document, const std::string& font) {
        fonts_ = {font, "Consolas"};
        Blocks(document.children, 0);
        EndParagraph();
        std::string head = "{\\rtf1\\ansi\\ansicpg1252\\uc1\\deff0{\\fonttbl";
        for (std::size_t i = 0; i < fonts_.size(); ++i) head += "{\\f" + std::to_string(i) + (i == 1 ? "\\fmodern " : "\\fnil ") + Escape(fonts_[i], true) + ";}";
        head += "}{\\colortbl;";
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
        std::string font = StyleValue(node, "font-family");
        std::erase_if(font, [](char c) { return c == '\'' || c == '"' || c == ';'; });
        font = Trim(std::string_view(font).substr(0, font.find(',')));
        if (!font.empty()) {
            auto found = std::ranges::find(fonts_, font);
            if (found == fonts_.end()) found = fonts_.insert(fonts_.end(), font);
            format += "\\f" + std::to_string(found - fonts_.begin());
        }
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
    std::vector<std::string> fonts_;
    bool open_ = false;
    bool marker_ = false; // Just wrote a list marker: the first block continues its line.
};

} // namespace

Node ReadRtf(std::string_view source, Report& report, std::string& font) {
    Reader first(source, {});
    first.Read();
    const Usual usual = first.Most();
    Reader second(source, usual);
    if (!IsTypewriter(usual.font)) font = usual.font; // Text in a typewriter font is code.
    Node document = ParseHtml(second.Read());
    if (second.unreadable_) report.Add("pictures in a format that only Windows programs read were left out");
    SettleFootnotes(document);
    return document;
}
std::string WriteRtf(const Node& document, Report& report, const std::string& font) { return Writer(report).Write(document, font); }

} // namespace mdpp::convert
