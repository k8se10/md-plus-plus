// SPDX-License-Identifier: MIT
#include "data_block.h"

#include "sha256.h"

#include <algorithm>
#include <set>
#include <utility>

namespace mdpp::mdp {
namespace {

constexpr std::string_view kHeader = "<!--mdp-data ";
constexpr std::string_view kBase64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/= \t";
constexpr std::string_view kSupportedVersion = "1"; // Of the block's own layout, not of the format or the app.

bool IsSpace(char c) { return c == ' ' || c == '\t'; }

std::string_view Trim(std::string_view s) {
    while (!s.empty() && (IsSpace(s.front()) || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
    while (!s.empty() && (IsSpace(s.back()) || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
    return s;
}

std::string_view NextLine(std::string_view& rest) {
    const std::size_t end = rest.find('\n');
    std::string_view line = rest.substr(0, end);
    rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
    if (line.ends_with('\r')) line.remove_suffix(1);
    return line;
}

class Base64Decoder {
public:
    bool Feed(std::string_view line) {
        for (char c : line) {
            if (IsSpace(c)) continue;
            if (c == '=') {
                ++padding_;
                continue;
            }
            const int value = Value(c);
            if (value < 0 || padding_ > 0) return false;
            bits_ = (bits_ << 6) | static_cast<unsigned>(value);
            ++digits_;
            count_ += 6;
            if (count_ >= 8) {
                count_ -= 8;
                out_ += static_cast<char>((bits_ >> count_) & 0xFF);
                bits_ &= (1u << count_) - 1;
            }
        }
        return true;
    }
    bool Finish() const { return padding_ <= 2 && (digits_ + padding_) % 4 == 0 && bits_ == 0; }
    std::string Take() { return std::move(out_); }

private:
    static int Value(char c) {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    }
    std::string out_;
    unsigned bits_ = 0;
    int count_ = 0;
    std::size_t digits_ = 0;
    std::size_t padding_ = 0;
};

enum class Marker { None, Ours, Base, Theirs, End };

// The lines Git leaves where two versions of a file disagree.
Marker MarkerOf(std::string_view line) {
    const auto is = [&](std::string_view mark) { return line.starts_with(mark) && (line.size() == mark.size() || line[mark.size()] == ' '); };
    return is("<<<<<<<") ? Marker::Ours : is("|||||||") ? Marker::Base : line == "=======" ? Marker::Theirs : is(">>>>>>>") ? Marker::End : Marker::None;
}

bool StartsFile(std::string_view line) { return line.starts_with("file ") && line.find("path=") != std::string_view::npos; }

class RecordReader {
public:
    explicit RecordReader(SplitDocument& result) : result_(result) {}

    // The lines between the block's header and its end.
    void Read(std::string_view rest) {
        while (!rest.empty()) {
            const std::string_view header = Trim(NextLine(rest));
            if (header.empty() || MarkerOf(header) != Marker::None) continue;

            const std::size_t kindEnd = header.find(' ');
            const std::string_view kind = header.substr(0, kindEnd);
            const auto attributes = ParseAttributes(kindEnd == std::string_view::npos ? std::string_view{} : header.substr(kindEnd));
            const auto attribute = [&](const char* key) {
                const auto it = attributes.find(key);
                return it == attributes.end() ? std::string{} : it->second;
            };

            Base64Decoder decoder;
            bool valid = true, ended = false;
            while (!rest.empty()) {
                std::string_view after = rest;
                const std::string_view line = NextLine(after);
                if (StartsFile(line)) break; // The end of this one is missing; the next is still whole.
                rest = after;
                if (Trim(line) == "end") {
                    ended = true;
                    break;
                }
                valid = valid && decoder.Feed(line);
            }
            if (kind != "file") {
                result_.warnings.push_back("Skipped an unknown '" + std::string(kind.substr(0, 40)) + "' record in the data block.");
                continue;
            }
            Add(attribute("path"), attribute("encoding"), attribute("size"), attribute("sha256"), ended && valid && decoder.Finish(), decoder);
        }
    }

private:
    void Add(const std::string& path, const std::string& encoding, const std::string& size, const std::string& sum, bool whole, Base64Decoder& decoder) {
        const auto skip = [&](const char* why) { result_.warnings.push_back("Skipped attachment '" + path + "': " + why); };
        if (!IsSafePath(path)) return skip("its path is not allowed.");
        if (encoding != "base64") return skip("its encoding is not supported.");
        if (!whole) return skip("its data is damaged or cut short.");
        std::string bytes = decoder.Take();
        if (size != std::to_string(bytes.size())) return skip("its size does not match.");
        if (FoldCase(sum) != Sha256Hex(bytes)) return skip("its checksum does not match.");
        const auto [place, isNew] = seen_.emplace(FoldCase(path), result_.attachments.size());
        if (isNew) result_.attachments.push_back({path, std::move(bytes)});
        else if (result_.attachments[place->second].bytes != bytes) skip("a different attachment already uses that path, and the first was kept.");
    }

    SplitDocument& result_;
    std::map<std::string, std::size_t> seen_;
};

// Where the lines after a block's header stop belonging to it.
struct Extent {
    std::size_t records = 0; // The end of its records,
    std::size_t end = 0;     // and of the block, closing line included.
    bool closed = false;
    bool conflict = false;
};

Extent Measure(std::string_view source, std::size_t begin, std::size_t lastClose) {
    Extent out;
    bool inConflict = false, closedInside = false, inRecord = false;
    std::string_view rest = source.substr(begin);
    std::size_t at = begin;
    while (!rest.empty()) {
        const std::string_view raw = NextLine(rest), line = Trim(raw);
        const std::size_t next = source.size() - rest.size();
        if (raw.starts_with(kHeader) && !inConflict) break; // Another block; this one was cut short.
        const Marker marker = MarkerOf(raw);
        if (marker == Marker::Ours) out.conflict = inConflict = true;
        if (marker == Marker::Theirs && !inConflict) { // The conflict began above the block.
            out.conflict = true;
            break;
        }
        if (marker == Marker::End) {
            out.conflict = true;
            inConflict = false;
            if (closedInside) return {next, next, true, true};
        }
        if (raw.starts_with("-->") && line == "-->") {
            if (!inConflict) return {at, next, true, out.conflict};
            closedInside = true;
        }
        if (marker == Marker::None) {
            // Without an end, what does not look like a record is the document again.
            const bool belongs = line.empty() || StartsFile(line) || line == "end" || line == "-->" || line.find_first_not_of(kBase64) == std::string_view::npos;
            if (!belongs && at > lastClose) break;
            // One word in a paragraph of its own is no data either.
            if (at > lastClose && !line.empty() && !inRecord && !StartsFile(line) && line != "end") break;
            inRecord = StartsFile(line) || (inRecord && line != "end");
        }
        at = next;
    }
    out.records = out.end = at;
    return out;
}

// One side of every conflict: 0 the first, 1 the second. The common ancestor that
// some tools add is in neither.
std::string Side(std::string_view records, int side) {
    std::string out;
    Marker in = Marker::None;
    while (!records.empty()) {
        const std::string_view line = NextLine(records);
        const Marker marker = MarkerOf(line);
        if (marker != Marker::None) in = marker == Marker::End ? Marker::None : marker;
        else if (line != "-->" && (in == Marker::None || (in == Marker::Ours && side == 0) || (in == Marker::Theirs && side == 1))) (out += line) += '\n';
    }
    return out;
}

// Which lines are inside ``` or ~~~, where a data block is only an example.
class Fences {
public:
    explicit Fences(std::string_view text) : text_(text) {}
    bool Around(std::size_t offset) { // Offsets must rise from call to call.
        while (at_ < offset) {
            std::string_view rest = text_.substr(at_);
            const std::string_view line = NextLine(rest);
            at_ = text_.size() - rest.size();
            const std::size_t indent = std::min(line.find_first_not_of(' '), line.size());
            if (indent > 3 || indent == line.size() || (line[indent] != '`' && line[indent] != '~')) continue;
            const char mark = line[indent];
            const std::size_t length = std::min(line.find_first_not_of(mark, indent), line.size()) - indent;
            const std::string_view after = line.substr(indent + length);
            if (open_ == 0) {
                if (length >= 3 && (mark == '~' || after.find('`') == std::string_view::npos)) open_ = length, mark_ = mark;
            } else if (mark == mark_ && length >= open_ && Trim(after).empty()) {
                open_ = 0;
            }
        }
        return open_ != 0;
    }

private:
    std::string_view text_;
    std::size_t at_ = 0, open_ = 0;
    char mark_ = 0;
};

} // namespace

std::string FoldCase(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::map<std::string, std::string> ParseAttributes(std::string_view text) {
    std::map<std::string, std::string> out;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && IsSpace(text[i])) ++i;
        const std::size_t keyBegin = i;
        while (i < text.size() && !IsSpace(text[i]) && text[i] != '=') ++i;
        const std::string key = FoldCase(text.substr(keyBegin, i - keyBegin));
        std::string value;
        if (i < text.size() && text[i] == '=') {
            ++i;
            if (i < text.size() && text[i] == '"') {
                const std::size_t close = text.find('"', i + 1);
                const std::size_t end = close == std::string_view::npos ? text.size() : close;
                value = text.substr(i + 1, end - i - 1);
                i = close == std::string_view::npos ? end : end + 1;
            } else {
                const std::size_t begin = i;
                while (i < text.size() && !IsSpace(text[i])) ++i;
                value = text.substr(begin, i - begin);
            }
        }
        if (!key.empty()) out.emplace(key, value);
    }
    return out;
}

bool IsSafePath(std::string_view path) {
    constexpr std::size_t kMaxLength = 200;
    if (path.empty() || path.size() > kMaxLength) return false;
    std::size_t begin = 0;
    while (begin <= path.size()) {
        const std::size_t slash = std::min(path.find('/', begin), path.size());
        const std::string_view part = path.substr(begin, slash - begin);
        // Rejecting a trailing dot also rejects "." and "..".
        if (part.empty() || part.back() == '.' || part.back() == ' ' || part.front() == ' ') return false;
        for (char c : part) {
            if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F ||
                std::string_view("<>:\"\\|?*").find(c) != std::string_view::npos) {
                return false;
            }
        }
        std::string stem = FoldCase(part.substr(0, part.find('.')));
        while (stem.ends_with(' ')) stem.pop_back();
        static const std::set<std::string> kDevices = {"con", "prn", "aux", "nul", "conin$", "conout$"};
        if (kDevices.contains(stem)) return false;
        if (stem.starts_with("com") || stem.starts_with("lpt")) {
            const std::string_view number = std::string_view(stem).substr(3);
            // Windows also reserves the superscript digits one to three.
            if ((number.size() == 1 && number[0] >= '0' && number[0] <= '9') || number == "\xC2\xB9" ||
                number == "\xC2\xB2" || number == "\xC2\xB3") {
                return false;
            }
        }
        begin = slash + 1;
    }
    return true;
}

std::string Base64(std::string_view bytes) {
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::size_t have = std::min<std::size_t>(3, bytes.size() - i);
        unsigned bits = 0;
        for (std::size_t j = 0; j < 3; ++j) bits = bits << 8 | (j < have ? static_cast<unsigned char>(bytes[i + j]) : 0u);
        for (std::size_t j = 0; j < 4; ++j) out += j <= have ? kBase64[bits >> (18 - 6 * j) & 63] : '=';
    }
    return out;
}

std::string FromBase64(std::string_view text) {
    Base64Decoder decoder;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '=' && kBase64.find(text[i]) != std::string_view::npos) decoder.Feed(text.substr(i, 1));
    }
    return decoder.Take();
}

std::string WriteDataBlock(const std::vector<Attachment>& attachments) {
    if (attachments.empty()) return {};
    constexpr std::size_t kBytesPerLine = 57;
    std::string out = std::string(kHeader) + std::string(kSupportedVersion) + "\n";
    for (const Attachment& file : attachments) {
        out += "file path=\"" + file.path + "\" size=" + std::to_string(file.bytes.size()) +
               " sha256=" + Sha256Hex(file.bytes) + " encoding=base64\n";
        for (std::size_t i = 0; i < file.bytes.size(); i += kBytesPerLine) out += Base64(std::string_view(file.bytes).substr(i, kBytesPerLine)) + "\n";
        out += "end\n";
    }
    return out + "-->\n";
}

SplitDocument SplitDataBlock(std::string_view source) {
    SplitDocument result;
    result.body = source;
    const auto atLineStart = [&](std::size_t at) { return at == 0 || source[at - 1] == '\n' || source[at - 1] == '\r'; };
    std::size_t at = source.find(kHeader);
    if (at == std::string_view::npos) return result;

    std::size_t lastClose = source.rfind("-->");
    while (lastClose != std::string_view::npos && (!atLineStart(lastClose) || !Trim(source.substr(lastClose + 3, source.find('\n', lastClose) - lastClose - 3)).empty())) {
        lastClose = lastClose == 0 ? std::string_view::npos : source.rfind("-->", lastClose - 1);
    }
    const std::size_t close = lastClose == std::string_view::npos ? 0 : lastClose;

    RecordReader reader(result);
    Fences fences(source);
    std::size_t kept = std::string_view::npos; // Where the text after the last block begins.
    bool conflict = false;
    const auto keep = [&](std::size_t end) {
        if (kept == std::string_view::npos || Trim(source.substr(kept, end - kept)).empty()) return;
        std::string_view text = source.substr(kept, end - kept);
        while (!text.empty() && (text.front() == '\n' || text.front() == '\r')) text.remove_prefix(1);
        if (!result.after.empty()) result.after += '\n';
        result.after += text;
    };
    for (; at != std::string_view::npos; at = source.find(kHeader, at)) {
        std::string_view rest = source.substr(at);
        const std::string_view header = NextLine(rest);
        const std::size_t begin = source.size() - rest.size();
        if (!atLineStart(at) || header.find("-->") != std::string_view::npos) {
            at += kHeader.size();
            continue;
        }
        const std::string_view version = Trim(header.substr(kHeader.size()));
        const Extent extent = Measure(source, begin, close);
        const bool last = Trim(source.substr(extent.end)).empty();
        std::string_view look = rest;
        const std::string_view first = NextLine(look);
        const bool records = StartsFile(first) || MarkerOf(first) != Marker::None || (extent.closed && version != kSupportedVersion);
        // A mention of the header, or an example of a block, is text.
        if (!(extent.closed && last) && (!records || (!last && fences.Around(at)))) {
            at = begin;
            continue;
        }
        if (kept == std::string_view::npos) result.body = source.substr(0, at);
        else keep(at);
        kept = extent.end;
        at = std::max(extent.end, begin);
        conflict = conflict || extent.conflict;
        if (!extent.closed && !extent.conflict) result.warnings.push_back("The data block is cut short; recovered what was readable.");
        if (version != kSupportedVersion) {
            result.warnings.push_back("The data block uses version '" + std::string(version.substr(0, 40)) +
                                      "', which this version cannot read. Attachments were not extracted.");
            continue;
        }
        const std::string_view lines = source.substr(begin, extent.records - begin);
        if (!extent.conflict) reader.Read(lines);
        else for (const int side : {0, 1}) reader.Read(Side(lines, side));
    }
    if (conflict) result.warnings.push_back("The packed files hold an unresolved Git conflict; the files of both sides were read.");
    keep(source.size());
    return result;
}

} // namespace mdpp::mdp
