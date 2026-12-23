// SPDX-License-Identifier: MIT
#include "data_block.h"

#include "sha256.h"

#include <algorithm>
#include <set>
#include <utility>

namespace mdpp::mdp {
namespace {

constexpr std::string_view kHeader = "<!--mdp-data ";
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

void ReadRecords(std::string_view rest, SplitDocument& result) {
    std::set<std::string> seen;
    while (!rest.empty()) {
        const std::string_view header = Trim(NextLine(rest));
        if (header.empty()) continue;

        const std::size_t kindEnd = header.find(' ');
        const std::string_view kind = header.substr(0, kindEnd);
        const auto attributes =
            ParseAttributes(kindEnd == std::string_view::npos ? std::string_view{} : header.substr(kindEnd));
        const auto attribute = [&](const char* key) {
            const auto it = attributes.find(key);
            return it == attributes.end() ? std::string{} : it->second;
        };

        Base64Decoder decoder;
        bool valid = true, ended = false;
        while (!rest.empty()) {
            const std::string_view line = NextLine(rest);
            if (Trim(line) == "end") {
                ended = true;
                break;
            }
            valid = valid && decoder.Feed(line);
        }

        if (kind != "file") {
            result.warnings.push_back("Skipped an unknown '" + std::string(kind.substr(0, 40)) +
                                      "' record in the data block.");
            continue;
        }
        const std::string path = attribute("path");
        const auto skip = [&](const char* why) {
            result.warnings.push_back("Skipped attachment '" + path + "': " + why);
        };
        if (!IsSafePath(path)) {
            skip("its path is not allowed.");
            continue;
        }
        if (attribute("encoding") != "base64") {
            skip("its encoding is not supported.");
            continue;
        }
        if (!ended || !valid || !decoder.Finish()) {
            skip("its data is damaged or cut short.");
            continue;
        }
        std::string bytes = decoder.Take();
        if (attribute("size") != std::to_string(bytes.size())) {
            skip("its size does not match.");
            continue;
        }
        if (FoldCase(attribute("sha256")) != Sha256Hex(bytes)) {
            skip("its checksum does not match.");
            continue;
        }
        if (!seen.insert(FoldCase(path)).second) {
            skip("another attachment already uses that path.");
            continue;
        }
        result.attachments.push_back({path, std::move(bytes)});
    }
}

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

std::string WriteDataBlock(const std::vector<Attachment>& attachments) {
    if (attachments.empty()) return {};
    constexpr char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    constexpr std::size_t kBytesPerLine = 57;
    std::string out = std::string(kHeader) + std::string(kSupportedVersion) + "\n";
    for (const Attachment& file : attachments) {
        out += "file path=\"" + file.path + "\" size=" + std::to_string(file.bytes.size()) +
               " sha256=" + Sha256Hex(file.bytes) + " encoding=base64\n";
        for (std::size_t i = 0; i < file.bytes.size(); i += 3) {
            const std::size_t have = std::min<std::size_t>(3, file.bytes.size() - i);
            unsigned bits = 0;
            for (std::size_t j = 0; j < 3; ++j) {
                bits = bits << 8 | (j < have ? static_cast<unsigned char>(file.bytes[i + j]) : 0u);
            }
            for (std::size_t j = 0; j < 4; ++j) out += j <= have ? kDigits[bits >> (18 - 6 * j) & 63] : '=';
            if ((i + 3) % kBytesPerLine == 0 || i + 3 >= file.bytes.size()) out += '\n';
        }
        out += "end\n";
    }
    return out + "-->\n";
}

SplitDocument SplitDataBlock(std::string_view source) {
    SplitDocument result;
    result.body = source;

    // The block is last, so look for the last header at the start of a line.
    std::size_t start = source.rfind(kHeader);
    while (start != std::string_view::npos && start != 0 && source[start - 1] != '\n' && source[start - 1] != '\r') {
        start = source.rfind(kHeader, start - 1);
    }
    if (start == std::string_view::npos) return result;

    std::string_view rest = source.substr(start);
    const std::string_view version = Trim(NextLine(rest).substr(kHeader.size()));

    const std::string_view trimmed = Trim(rest);
    const bool closed = trimmed == "-->" || trimmed.ends_with("\n-->");
    if (closed) {
        rest = rest.substr(0, rest.rfind("-->"));
        if (rest.find("-->") != std::string_view::npos) return result; // Ordinary text follows a comment.
    } else if (!rest.starts_with("file ") || rest.find("-->") != std::string_view::npos) {
        return result; // Text that merely mentions the header.
    }

    result.body = source.substr(0, start);
    if (!closed) result.warnings.push_back("The data block is cut short; recovered what was readable.");
    if (version != kSupportedVersion) {
        result.warnings.push_back("The data block uses version '" + std::string(version.substr(0, 40)) +
                                  "', which this version cannot read. Attachments were not extracted.");
        return result;
    }
    ReadRecords(rest, result);
    return result;
}

} // namespace mdpp::mdp
