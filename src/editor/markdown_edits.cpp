#include "markdown_edits.h"

#include <algorithm>
#include <vector>

#include "../platform/win32.h"

namespace mdpp::editor {
namespace {

struct Line {
    std::string_view indent, prefix, text, end; // prefix: a list, heading or quote mark.
    LineStyle style = LineStyle::Paragraph;
};

std::vector<Line> Split(std::string_view text) {
    std::vector<Line> lines;
    while (!text.empty()) {
        const std::size_t stop = std::min(text.find_first_of("\r\n"), text.size());
        const std::size_t next = std::min(stop + (text.substr(stop).starts_with("\r\n") ? 2 : 1), text.size());
        std::string_view line = text.substr(0, stop);
        Line result;
        result.end = text.substr(stop, next - stop);
        text.remove_prefix(next);
        const std::size_t indent = std::min(line.find_first_not_of(" \t"), line.size());
        result.indent = line.substr(0, indent);
        line.remove_prefix(indent);
        std::size_t prefix = 0;
        const std::size_t hashes = std::min(line.find_first_not_of('#'), line.size()), digits = std::min(line.find_first_not_of("0123456789"), line.size());
        if (hashes > 0 && hashes <= 6 && line.substr(hashes, 1) == " ") {
            prefix = hashes + 1;
            result.style = hashes == 1 ? LineStyle::Heading1 : hashes == 2 ? LineStyle::Heading2 : LineStyle::Heading3;
        } else if (line.starts_with("- [ ] ") || line.starts_with("- [x] ")) {
            prefix = 6;
            result.style = LineStyle::Tasks;
        } else if (line.starts_with("- ") || line.starts_with("* ") || line.starts_with("+ ")) {
            prefix = 2;
            result.style = LineStyle::Bullets;
        } else if (digits > 0 && digits < 10 && (line.substr(digits, 2) == ". " || line.substr(digits, 2) == ") ")) {
            prefix = digits + 2;
            result.style = LineStyle::Numbers;
        } else if (line.starts_with("> ")) {
            prefix = 2;
            result.style = LineStyle::Quote;
        }
        result.prefix = line.substr(0, prefix);
        result.text = line.substr(prefix);
        lines.push_back(result);
    }
    return lines;
}

std::string_view TrimEnd(std::string_view text) { return text.substr(0, text.find_last_not_of(" \t") + 1); }

} // namespace

bool HasMarks(std::string_view text, std::string_view open, std::string_view close) {
    if (text.size() <= open.size() + close.size()) return false;
    if (open == "*" || open == "**") { // *** is both.
        const std::size_t before = std::min(text.find_first_not_of('*'), text.size()), after = text.size() - 1 - std::min(text.find_last_not_of('*'), text.size() - 1);
        const std::size_t stars = std::min(before, after);
        return stars == 3 || stars == open.size();
    }
    return text.starts_with(open) && text.ends_with(close);
}

std::string ToggleMarks(std::string_view text, std::string_view open, std::string_view close) {
    const std::vector<Line> lines = Split(text);
    const auto words = [](const Line& line) { return TrimEnd(line.text); };
    const bool remove = std::ranges::any_of(lines, [&](const Line& line) { return !words(line).empty(); }) &&
                        std::ranges::all_of(lines, [&](const Line& line) { return words(line).empty() || HasMarks(words(line), open, close); });
    std::string out;
    for (const Line& line : lines) {
        const std::string_view core = words(line);
        out.append(line.indent).append(line.prefix);
        if (core.empty()) out += line.text;
        else if (remove) out.append(core.substr(open.size(), core.size() - open.size() - close.size())).append(line.text.substr(core.size()));
        else out.append(open).append(core).append(close).append(line.text.substr(core.size()));
        out += line.end;
    }
    return out;
}

std::optional<MarkPair> MarksAround(std::string_view line, std::size_t column, std::string_view open, std::string_view close) {
    const std::vector<Line> split = Split(line);
    const std::size_t start = split.empty() ? 0 : split[0].indent.size() + split[0].prefix.size();
    std::optional<std::size_t> opened;
    const auto paired = [&](std::size_t end) { return column >= *opened + open.size() && column <= end; };
    for (std::size_t i = start; i < line.size();) {
        if (line[i] == '\\') {
            i += 2;
            continue;
        }
        if (open == "*" || open == "**") { // *** is both.
            const std::size_t stop = std::min(line.find_first_not_of('*', i), line.size()), stars = stop - i;
            if (stars == 0) {
                ++i;
                continue;
            }
            if (stars == open.size() || stars == 3) {
                if (opened && paired(i)) return MarkPair{*opened, i};
                opened = opened ? std::nullopt : std::optional(stop - open.size());
            }
            i = stop;
        } else if (opened && line.substr(i).starts_with(close)) {
            if (paired(i)) return MarkPair{*opened, i};
            opened.reset();
            i += close.size();
        } else if (!opened && line.substr(i).starts_with(open)) {
            opened = i;
            i += open.size();
        } else {
            ++i;
        }
    }
    return {};
}

LineStyle StyleOfLine(std::string_view line) {
    const std::vector<Line> lines = Split(line);
    return lines.empty() ? LineStyle::Paragraph : lines[0].style;
}

std::string EditLines(std::string_view text, LineEdit edit, std::string_view ending, const Indent& indent) {
    // Line breaks keep their places, so moving the last line of a file, which has
    // none, joins nothing.
    std::vector<std::string> lines;
    std::vector<std::string_view> ends;
    for (const Line& line : Split(text)) {
        lines.push_back(std::string(line.indent).append(line.prefix).append(line.text));
        ends.push_back(line.end);
    }
    if (lines.empty()) {
        lines.emplace_back();
        ends.emplace_back();
    }
    const auto changeCase = [](std::string& line, DWORD how) {
        const std::wstring wide = platform::ToWide(line);
        if (wide.empty() || platform::ToUtf8(wide) != line) return; // Not text that survives the trip.
        std::wstring changed(wide.size() * 2, L'\0');
        const int size = LCMapStringEx(LOCALE_NAME_USER_DEFAULT, how | LCMAP_LINGUISTIC_CASING, wide.c_str(), static_cast<int>(wide.size()), changed.data(),
                                       static_cast<int>(changed.size()), nullptr, nullptr, 0);
        if (size > 0) line = platform::ToUtf8(std::wstring_view(changed).substr(0, static_cast<std::size_t>(size)));
    };
    switch (edit) {
    case LineEdit::Duplicate: {
        std::string twice(text);
        if (ends.back().empty()) twice += ending;
        return twice.append(text);
    }
    case LineEdit::Delete: return {};
    case LineEdit::MoveUp: std::rotate(lines.begin(), lines.begin() + 1, lines.end()); break;
    case LineEdit::MoveDown: std::rotate(lines.begin(), lines.end() - 1, lines.end()); break;
    case LineEdit::Sort: std::ranges::stable_sort(lines, [](const std::string& a, const std::string& b) {
            return CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE | SORT_DIGITSASNUMBERS, platform::ToWide(a).c_str(), -1,
                                   platform::ToWide(b).c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
        });
        break;
    case LineEdit::Join: {
        std::string joined = std::string(TrimEnd(lines[0]));
        for (std::size_t i = 1; i < lines.size(); ++i) {
            const std::size_t begin = std::min(lines[i].find_first_not_of(" \t"), lines[i].size());
            const std::string_view words = TrimEnd(std::string_view(lines[i]).substr(begin));
            if (!words.empty()) joined.append(joined.empty() ? "" : " ").append(words);
        }
        return joined.append(ends.back());
    }
    case LineEdit::Trim: for (std::string& line : lines) line.resize(TrimEnd(line).size()); break;
    case LineEdit::Upper: for (std::string& line : lines) changeCase(line, LCMAP_UPPERCASE); break;
    case LineEdit::Lower: for (std::string& line : lines) changeCase(line, LCMAP_LOWERCASE); break;
    case LineEdit::Indent: for (std::string& line : lines) if (!line.empty()) line.insert(0, indent.One()); break;
    case LineEdit::Outdent: for (std::string& line : lines) {
            line.erase(0, line.starts_with('\t') ? 1 : std::min<std::size_t>({static_cast<std::size_t>(indent.width), line.find_first_not_of(' '), line.size()}));
        }
        break;
    }
    std::string out;
    for (std::size_t i = 0; i < lines.size(); ++i) out.append(lines[i]).append(ends[i]);
    return out;
}

std::string RestyleLines(std::string_view text, LineStyle style) {
    std::vector<Line> lines = Split(text);
    if (lines.empty()) lines.emplace_back(); // An empty line can be given a style too.
    const auto blank = [&](const Line& line) { return lines.size() > 1 && line.prefix.empty() && line.text.empty(); };
    if (std::ranges::all_of(lines, [&](const Line& line) { return blank(line) || line.style == style; })) style = LineStyle::Paragraph;
    std::string out;
    int number = 1;
    for (const Line& line : lines) {
        out += line.indent;
        if (!blank(line)) {
            switch (style) {
            case LineStyle::Paragraph: break;
            case LineStyle::Heading1: out += "# "; break;
            case LineStyle::Heading2: out += "## "; break;
            case LineStyle::Heading3: out += "### "; break;
            case LineStyle::Bullets: out += "- "; break;
            case LineStyle::Numbers: out += std::to_string(number++) + ". "; break;
            case LineStyle::Tasks: out += "- [ ] "; break;
            case LineStyle::Quote: out += "> "; break;
            }
        }
        out.append(line.text).append(line.end);
    }
    return out;
}

} // namespace mdpp::editor
