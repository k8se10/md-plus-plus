// SPDX-License-Identifier: MIT
#include "document_type.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <map>

#include "data_block.h"
#include "version.h"

namespace mdpp::mdp {
namespace {

constexpr std::string_view kTag = "<!--mdp-type ", kEnd = "-->", kBom = "\xEF\xBB\xBF";
constexpr std::size_t kLongestName = 24;
constexpr int kHeadLines = 4; // Others may have to come first, such as #!.

struct Comments {
    std::string_view languages; // Separated by spaces.
    std::string_view open;      // Also what the type line is written with.
    std::string_view also;      // Another way to start a comment.
    std::string_view close;
};
constexpr Comments kComments[] = {
    {" ini cfg inf reg lisp clojure scheme asm autohotkey ", ";", "#", ""},
    {" toml yaml yml python py sh bash zsh fish shell powershell ps1 ruby rb perl r conf env properties dockerfile make makefile cmake elixir julia nix gitignore ", "#", "", ""},
    {" js javascript ts typescript jsx tsx jsonc json5 c h cpp c++ cc hpp cs csharp java go rust rs swift kotlin php dart scala groovy zig glsl hlsl d ", "//", "", ""},
    {" sql lua haskell ada vhdl ", "--", "", ""},
    {" bat cmd batch ", "REM", "::", ""},
    {" tex latex matlab erlang ", "%", "", ""},
    {" vb vbs vba ", "'", "", ""},
    {" css scss less ", "/*", "", "*/"},
    {" html xml svg xhtml ", "", "", ""},
};

bool IsBlank(char c) { return c == ' ' || c == '\t'; }

std::string_view Trim(std::string_view text) {
    while (!text.empty() && (IsBlank(text.front()) || text.front() == '\r')) text.remove_prefix(1);
    while (!text.empty() && (IsBlank(text.back()) || text.back() == '\r')) text.remove_suffix(1);
    return text;
}

const Comments* CommentsOf(std::string_view language) {
    const std::string wanted = " " + std::string(language) + " ";
    const auto found = std::find_if(std::begin(kComments), std::end(kComments), [&](const Comments& each) { return each.languages.find(wanted) != std::string_view::npos; });
    return found == std::end(kComments) ? nullptr : &*found;
}

// Lower-cased; empty if it is not a name.
std::string Name(std::string_view text) {
    if (text.empty() || text.size() > kLongestName) return {};
    const std::string name = FoldCase(text);
    const bool good = std::all_of(name.begin(), name.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '+' || c == '#'; });
    return good ? name : std::string();
}

struct Line {
    std::size_t begin, end, next; // next: after the line ending.
};
Line LineAt(std::string_view text, std::size_t begin) {
    const std::size_t end = std::min(text.find_first_of("\r\n", begin), text.size());
    std::size_t next = end;
    if (next < text.size()) next += text.substr(next, 2) == "\r\n" ? 2 : 1;
    return {begin, end, next};
}

// Lines that only work at the very top of a file.
bool MustComeFirst(std::string_view line) {
    const std::string start = FoldCase(line.substr(0, 9));
    return start.starts_with("#!") || start.starts_with("<?") || start.starts_with("<!doctype") || start.starts_with("@echo") || start.starts_with("@charset") ||
           (start.starts_with("#") && line.find("coding") != std::string_view::npos);
}

bool OnlyCommentMarks(std::string_view before, std::string_view after) {
    constexpr std::string_view kOpen[] = {"", ";", "#", "//", "--", "%", "'", "REM", "rem", "::", "/*", "(*"}, kClose[] = {"", "*/", "*)"};
    return std::find(std::begin(kOpen), std::end(kOpen), before) != std::end(kOpen) && std::find(std::begin(kClose), std::end(kClose), after) != std::end(kClose);
}

struct Found {
    Line line;
    DocumentType type;
    std::size_t inside, close; // What stands between the tag and its end.
    std::map<std::string, std::string> attributes;
};

int VersionIn(const std::map<std::string, std::string>& attributes) {
    const auto it = attributes.find("mdp");
    int version = 0;
    if (it == attributes.end()) return 0;
    const auto [end, error] = std::from_chars(it->second.data(), it->second.data() + it->second.size(), version);
    return error == std::errc() && end == it->second.data() + it->second.size() && version > 0 ? version : 0;
}

std::optional<Found> Find(std::string_view text) {
    std::size_t at = text.starts_with(kBom) ? kBom.size() : 0;
    for (int i = 0; i < kHeadLines && at < text.size(); ++i) {
        const Line line = LineAt(text, at);
        const std::string_view content = text.substr(line.begin, line.end - line.begin);
        const std::size_t tag = content.find(kTag), close = tag == std::string_view::npos ? tag : content.find(kEnd, tag);
        if (close != std::string_view::npos && OnlyCommentMarks(Trim(content.substr(0, tag)), Trim(content.substr(close + kEnd.size())))) {
            const std::string_view inside = Trim(content.substr(tag + kTag.size(), close - tag - kTag.size()));
            std::size_t word = std::min(inside.find_first_of(" \t"), inside.size());
            if (inside.substr(0, word).find('=') != std::string_view::npos) word = 0; // Only attributes, no type.
            Found found{line, {Name(inside.substr(0, word)), {}}, line.begin + tag + kTag.size(), line.begin + close, ParseAttributes(inside.substr(word))};
            found.type.version = VersionIn(found.attributes);
            if (const auto it = found.attributes.find("lang"); it != found.attributes.end()) found.type.language = Name(it->second);
            const std::string& language = found.type.language;
            if (language == "mdp" || language == "md" || language == "markdown") found.type.language.clear();
            if (found.type.type.empty() && !(word == 0 && found.type.version)) return {};
            return found;
        }
        if (!Trim(content).empty() && !MustComeFirst(content)) return {};
        at = line.next;
    }
    return {};
}

} // namespace

DocumentType ReadDocumentType(std::string_view source) {
    const auto found = Find(source);
    return found ? found->type : DocumentType{};
}

TypeEdit WriteDocumentType(std::string_view source, const DocumentType& type, std::string_view lineEnding) {
    TypeEdit edit;
    const auto found = Find(source);
    const bool remove = type.type.empty() && !type.version;
    if (found) {
        edit.begin = found->line.begin;
        edit.end = found->line.next;
        const Line after = LineAt(source, edit.end);
        // The blank line written after it goes with it.
        if (remove && after.next > after.begin && Trim(source.substr(after.begin, after.end - after.begin)).empty()) edit.end = after.next;
    } else {
        edit.begin = source.starts_with(kBom) ? kBom.size() : 0;
        // No further down than Find looks.
        for (int i = 1; i < kHeadLines; ++i) {
            const Line line = LineAt(source, edit.begin);
            if (line.next == line.begin || !MustComeFirst(source.substr(line.begin, line.end - line.begin))) break;
            edit.begin = line.next;
            if (line.next == line.end && !remove) edit.text = lineEnding; // The last line of the file, without an ending of its own.
        }
        edit.end = edit.begin;
    }
    if (remove) return edit;
    const Comments* comments = type.language.empty() ? nullptr : CommentsOf(type.language);
    if (comments && !comments->open.empty()) (edit.text += comments->open) += ' ';
    edit.text += kTag;
    std::string inside = type.type;
    const auto add = [&](std::string_view key, std::string_view value) { ((((inside += inside.empty() ? "" : " ") += key) += "=\"") += value) += '"'; };
    const auto plain = [&](std::string_view key, std::string_view value) { (((inside += inside.empty() ? "" : " ") += key) += "=") += value; };
    if (!type.language.empty()) plain("lang", type.language);
    if (type.version) plain("mdp", std::to_string(type.version));
    if (found) {
        for (const auto& [key, value] : found->attributes) {
            if (key != "lang" && key != "mdp" && value.find('"') == std::string::npos) add(key, value);
        }
    }
    (edit.text += inside) += kEnd;
    if (comments && !comments->close.empty()) (edit.text += ' ') += comments->close;
    edit.text += lineEnding;
    if (edit.begin == edit.end && type.language.empty() && edit.end < source.size()) edit.text += lineEnding; // Or the next line would belong to the comment.
    return edit;
}

std::optional<TypeEdit> StateVersion(std::string_view source, std::string_view lineEnding) {
    const auto found = Find(source);
    if (!found) return WriteDocumentType(source, {{}, {}, kFormatVersion}, lineEnding);
    if (found->attributes.contains("mdp")) return std::nullopt;
    const std::string_view inside = source.substr(found->inside, found->close - found->inside);
    std::size_t at = found->inside + inside.find_last_not_of(" \t") + 1;
    if (std::count(inside.begin(), inside.end(), '"') % 2 != 0) { // An open quote would swallow it.
        const std::size_t word = inside.find_first_not_of(" \t");
        at = found->inside + std::min(inside.find_first_of(" \t", word), inside.size());
    }
    return TypeEdit{at, at, " mdp=" + std::to_string(kFormatVersion)};
}

std::string ToReadable(std::string_view source, std::string_view language) {
    if (source.starts_with(kBom)) source.remove_prefix(kBom.size());
    const Comments* comments = CommentsOf(language);
    const auto typeLine = Find(source);
    std::string out, code;

    const auto flush = [&] {
        const std::size_t first = code.find_first_not_of("\r\n");
        if (first == std::string::npos) {
            code.clear();
            return;
        }
        code.erase(0, first);
        code.erase(code.find_last_not_of("\r\n") + 1);
        std::size_t longest = 0, run = 0;
        for (const char c : code) longest = std::max(longest, run = c == '`' ? run + 1 : 0);
        const std::string fence(std::max<std::size_t>(3, longest + 1), '`');
        out += "\n" + fence + std::string(language) + "\n" + code + "\n" + fence + "\n\n";
        code.clear();
    };
    // The text of a comment that is meant for reading: a mark, then a space or
    // nothing. Without the space it is code that was switched off.
    const auto prose = [&](std::string_view line) -> std::optional<std::string_view> {
        if (!comments || !comments->close.empty()) return {};
        for (const std::string_view mark : {comments->open, comments->also}) {
            if (mark.empty() || FoldCase(line.substr(0, mark.size())) != FoldCase(mark)) continue;
            const std::string_view rest = line.substr(mark.size());
            if (Trim(rest).empty()) return std::string_view();
            if (IsBlank(rest.front())) return rest.substr(1);
        }
        return {};
    };

    // XML has one kind of comment, which can be longer than a line.
    const bool xml = language == "xml" || language == "svg" || language == "xhtml";
    for (std::size_t at = 0; at < source.size();) {
        const Line line = LineAt(source, at);
        at = line.next;
        if (typeLine && line.begin == typeLine->line.begin) continue;
        const std::string_view content = source.substr(line.begin, line.end - line.begin);
        if (constexpr std::string_view kOpens = "<!--"; xml && content.starts_with(kOpens) && (content.size() == kOpens.size() || IsBlank(content[kOpens.size()]))) {
            const std::size_t begin = line.begin + kOpens.size(), close = source.find(kEnd, begin);
            const Line last = LineAt(source, close == std::string_view::npos ? source.size() : close + kEnd.size());
            if (close != std::string_view::npos && Trim(source.substr(last.begin, last.end - last.begin)).empty()) {
                flush();
                std::string_view words = source.substr(begin, close - begin);
                if (!words.empty() && IsBlank(words.front())) words.remove_prefix(1);
                ((out += "\n") += words) += "\n\n";
                at = last.next;
                continue;
            }
        }
        const auto text = prose(content);
        if (!text) {
            (code += content) += '\n';
            continue;
        }
        flush();
        (out += *text) += '\n';
    }
    flush();
    return out;
}

} // namespace mdpp::mdp
