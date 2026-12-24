#include "native_format.h"

#include <algorithm>
#include <vector>

namespace mdpp::convert {
namespace {

constexpr std::string_view kWords = "WORDS";

struct Parts {
    std::string head; // What a whole file starts with.
    std::string body;
};

// HTML and RTF writers produce whole files; a command needs only the content.
Parts Split(Format format, std::string_view file) {
    std::size_t begin = 0, end = file.size();
    if (format == Format::Html) {
        constexpr std::string_view kBody = "<body>";
        begin = file.find(kBody) + kBody.size();
        end = file.rfind("</body>");
    } else if (format == Format::Rtf) {
        begin = file.find('\n') + 1;
        end = file.rfind('}');
    }
    std::string_view body = file.substr(begin, end - begin);
    while (body.ends_with('\n')) body.remove_suffix(1);
    return {std::string(file.substr(0, begin)), std::string(body)};
}

// What the format puts around a plain paragraph.
struct Paragraph {
    std::string head, before, after;
};

Paragraph PlainIn(Format format) {
    const Parts parts = Split(format, FromMdp(kWords, format).text);
    const std::size_t at = parts.body.find(kWords);
    return {parts.head, parts.body.substr(0, at), parts.body.substr(at + kWords.size())};
}

std::optional<std::string> WithoutParagraph(const Paragraph& plain, const std::string& body) {
    if (body.size() < plain.before.size() + plain.after.size() || !body.starts_with(plain.before) || !body.ends_with(plain.after)) return std::nullopt;
    return body.substr(plain.before.size(), body.size() - plain.before.size() - plain.after.size());
}

} // namespace

Converted NearestIn(Format format, std::string_view mdp, bool block) {
    Converted made = FromMdp(mdp, format);
    const Paragraph plain = PlainIn(format);
    const Parts parts = Split(format, made.text);
    if (parts.head != plain.head) made.text.clear(); // Needs more than these words, such as RTF's list of colours.
    else made.text = block ? parts.body : WithoutParagraph(plain, parts.body).value_or(std::string());
    return made;
}

std::optional<std::string> WordsIn(Format format, std::string_view mdp) {
    Converted made = NearestIn(format, mdp, false);
    if (!made.simplified.empty() || made.text.empty()) return std::nullopt;
    return std::move(made.text);
}

std::optional<NativeMarks> MarksIn(Format format, std::string_view open, std::string_view close) {
    const auto words = WordsIn(format, std::string(open).append(kWords).append(close));
    const std::size_t at = words ? words->find(kWords) : std::string::npos;
    if (at == std::string::npos) return std::nullopt;
    NativeMarks marks{words->substr(0, at), words->substr(at + kWords.size())};
    if (marks.open.empty() || marks.close.empty() || marks.open.find('\n') != std::string::npos) return std::nullopt;
    return marks;
}

std::optional<std::string> BlockIn(Format format, std::string_view mdp) {
    Converted made = NearestIn(format, mdp, true);
    if (!made.simplified.empty() || made.text.empty()) return std::nullopt;
    return std::move(made.text);
}

bool UnderlinesHeading(Format format, std::string_view line) {
    constexpr std::size_t kShortest = 3;
    line = Trim(line);
    return format == Format::ReStructuredText && line.size() >= kShortest && std::string_view("=-~^\"'#*+.`:_").find(line[0]) != std::string_view::npos &&
           line.find_first_not_of(line[0]) == std::string_view::npos;
}

std::optional<std::string> RestyleLinesIn(Format format, std::string_view text, editor::LineStyle style) {
    using editor::LineStyle;
    if (format == Format::PlainText) return std::nullopt;
    std::vector<std::string> units; // A line, or a heading with its underline.
    for (const std::string& line : Lines(text)) {
        if (!units.empty() && UnderlinesHeading(format, line)) units.back().append("\n").append(line);
        else if (!Trim(line).empty()) units.emplace_back(Trim(line));
    }
    const Paragraph plain = PlainIn(format);
    std::string mdp;
    for (const std::string& unit : units) {
        const Converted read = ToMdp(unit, format);
        const std::string_view line = Trim(read.text);
        if (line.find('\n') != std::string_view::npos) return std::nullopt;
        const std::string back = Split(format, FromMdp(line, format).text).body;
        if (Trim(back) != unit && WithoutParagraph(plain, back) != unit) return std::nullopt;
        mdp.append(mdp.empty() ? "" : "\n").append(line);
    }
    mdp = editor::RestyleLines(mdp, style);
    if (style <= LineStyle::Heading3) { // On neighbouring lines these would run together.
        for (std::size_t at = 0; (at = mdp.find('\n', at)) != std::string::npos; at += 2) mdp.insert(at, 1, '\n');
    }
    // Headings and checkboxes that only look like it are still what was asked for.
    const Parts parts = Split(format, FromMdp(mdp, format).text);
    if (parts.head != plain.head) return std::nullopt;
    return parts.body;
}

editor::LineStyle StyleOfLineIn(Format format, std::string_view line) {
    const std::string mdp = ToMdp(Trim(line), format).text;
    return editor::StyleOfLine(std::string_view(mdp).substr(0, mdp.find('\n')));
}

} // namespace mdpp::convert
