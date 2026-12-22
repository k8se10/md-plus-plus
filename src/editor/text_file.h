// Loads and saves text without corrupting it: detects the encoding, and only
// accepts one that turns back into exactly the same bytes.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace mdpp::editor {

enum class Encoding { Utf8, Utf8Bom, Utf16Le, Utf16Be, Ansi };
enum class LineEnding { CrLf, Lf, Cr };

struct TextFormat {
    Encoding encoding = Encoding::Utf8;
    bool bom = false;            // For UTF-16 only; Utf8Bom says so itself.
    unsigned codePage = 0;       // For Ansi.
    LineEnding lineEnding = LineEnding::CrLf;
    bool mixedLineEndings = false;

    bool SameEncoding(const TextFormat& other) const {
        return encoding == other.encoding && bom == other.bom && codePage == other.codePage;
    }
};

struct DecodedText {
    std::string utf8;
    TextFormat format;
    bool exact = true; // False if saving could not reproduce the original bytes.
};

// Detects the encoding, or uses `forced` when the user picked one.
DecodedText Decode(std::string_view bytes, const std::optional<TextFormat>& forced = std::nullopt);

// Empty if some character does not exist in the target encoding.
std::optional<std::string> Encode(std::string_view utf8, const TextFormat& format);

std::wstring DescribeEncoding(const TextFormat& format);
std::wstring DescribeLineEnding(const TextFormat& format);

// Identifies the version of a file on disk, to notice changes made elsewhere.
struct FileStamp {
    unsigned long long size = 0;
    unsigned long long modified = 0;
    bool exists = false;
    bool operator==(const FileStamp&) const = default;
};
FileStamp StampOf(const std::wstring& path);

struct ReadResult {
    std::string bytes;
    FileStamp stamp;
    std::wstring error; // Empty on success.
};
ReadResult ReadWholeFile(const std::wstring& path);

// Writes a temporary file beside the target and swaps it in, keeping the
// target's attributes and permissions. Returns an error text, empty on success.
std::wstring WriteFileAtomically(const std::wstring& path, std::string_view bytes);

} // namespace mdpp::editor
