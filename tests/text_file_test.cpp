// Encoding round trips and file safety, with real files.
#include <windows.h>

#include <aclapi.h>

#include <cstdio>
#include <filesystem>
#include <random>
#include <string>

#include "../src/editor/text_file.h"
#include "../src/platform/win32.h"

using namespace mdpp::editor;
namespace fs = std::filesystem;

namespace {
int failures = 0;
void True(const std::string& name, bool value) {
    if (value) return;
    ++failures;
    std::printf("FAIL %s\n", name.c_str());
}

void RoundTrip(const std::string& name, const std::string& bytes, Encoding expected, const std::string& utf8 = "\1") {
    const auto text = Decode(bytes);
    True(name + ": encoding", text.format.encoding == expected);
    True(name + ": exact", text.exact);
    if (utf8 != "\1") True(name + ": text", text.utf8 == utf8);
    const auto back = Encode(text.utf8, text.format);
    True(name + ": identical bytes", back && *back == bytes);
}

std::string Utf16(std::wstring text, bool big, bool bom) {
    if (bom) text.insert(text.begin(), 0xFEFF);
    std::string out;
    for (wchar_t c : text) {
        const char low = static_cast<char>(c & 0xFF), high = static_cast<char>(c >> 8);
        out += big ? high : low;
        out += big ? low : high;
    }
    return out;
}
} // namespace

int main() {
    const std::wstring sample = L"h\x00E9llo \x65E5\x672C \xD83D\xDE00\r\nline\n";
    const std::string utf8 = mdpp::platform::ToUtf8(sample);
    RoundTrip("empty", "", Encoding::Utf8, "");
    RoundTrip("ascii", "abc\n", Encoding::Utf8, "abc\n");
    RoundTrip("utf8", utf8, Encoding::Utf8, utf8);
    RoundTrip("utf8 bom", "\xEF\xBB\xBF" + utf8, Encoding::Utf8Bom, utf8);
    RoundTrip("utf8 with nul", std::string("a\0b\0\0c", 6), Encoding::Utf8);
    RoundTrip("utf16le bom", Utf16(sample, false, true), Encoding::Utf16Le, utf8);
    RoundTrip("utf16be bom", Utf16(sample, true, true), Encoding::Utf16Be, utf8);
    RoundTrip("utf16le", Utf16(L"plain text here\r\n", false, false), Encoding::Utf16Le, "plain text here\r\n");
    RoundTrip("utf16be", Utf16(L"plain text here\r\n", true, false), Encoding::Utf16Be, "plain text here\r\n");
    RoundTrip("only a bom", "\xEF\xBB\xBF", Encoding::Utf8Bom, "");
    if (GetACP() == 1252 || GetACP() == CP_UTF8) RoundTrip("ansi", "caf\xE9 \x80\n", Encoding::Ansi, "caf\xC3\xA9 \xE2\x82\xAC\n");
    std::string every;
    for (int i = 1; i < 256; ++i) every += static_cast<char>(i);
    TextFormat latin{Encoding::Ansi, false, 1252};
    const auto all = Decode(every, latin);
    True("every ansi byte", all.exact && Encode(all.utf8, all.format) == every);

    True("overlong is not utf8", Decode("\xC0\x80").format.encoding == Encoding::Ansi);
    True("surrogate is not utf8", Decode("\xED\xA0\x80").format.encoding == Encoding::Ansi);
    True("cut short is not utf8", Decode("abc\xE2\x82").format.encoding == Encoding::Ansi);
    True("lone surrogate is reported", !Decode(std::string("\xFF\xFE\x00\xD8", 4)).exact);
    True("unencodable is refused", !Encode("\xE6\x97\xA5", latin));
    True("no silent best fit", !Encode("\xC4\x80", latin));

    True("crlf", Decode("a\r\nb\r\n").format.lineEnding == LineEnding::CrLf && !Decode("a\r\nb\r\n").format.mixedLineEndings);
    True("lf", Decode("a\nb\n").format.lineEnding == LineEnding::Lf);
    True("cr", Decode("a\rb\r").format.lineEnding == LineEnding::Cr);
    True("mixed", Decode("a\r\nb\n").format.mixedLineEndings);

    std::mt19937 random(7);
    for (int i = 0; i < 20000; ++i) {
        std::string bytes(random() % 40, '\0');
        for (char& c : bytes) c = static_cast<char>(random() % 3 ? random() % 128 : random());
        const auto text = Decode(bytes);
        const auto back = Encode(text.utf8, text.format);
        True("random bytes are kept or reported", !text.exact || (back && *back == bytes));
    }

    const fs::path root = fs::temp_directory_path() / (L"mdpp-t\x00E9st-" + std::to_wstring(GetCurrentProcessId()));
    fs::create_directories(root);
    const std::wstring path = (root / L"\x65E5.md").wstring();
    True("write new", WriteFileAtomically(path, "one").empty());
    const auto before = StampOf(path);
    True("read back", ReadWholeFile(path).bytes == "one");
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_HIDDEN);
    True("replace", WriteFileAtomically(path, "three").empty() && ReadWholeFile(path).bytes == "three");
    True("attributes kept", (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_HIDDEN) != 0);
    True("stamp changes", !(StampOf(path) == before));
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_READONLY);
    True("read-only is refused", !WriteFileAtomically(path, "x").empty() && ReadWholeFile(path).bytes == "three");
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    {
        const mdpp::platform::UniqueHandle lock(CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr));
        True("locked file is reported", !WriteFileAtomically(path, "x").empty());
    }
    True("locked file is untouched", ReadWholeFile(path).bytes == "three");
    True("missing folder is reported", !WriteFileAtomically((root / L"no" / L"x").wstring(), "x").empty());
    True("missing file is reported", !ReadWholeFile((root / L"none").wstring()).error.empty() && !StampOf((root / L"none").wstring()).exists);
    std::size_t files = 0;
    for (const auto& entry : fs::directory_iterator(root)) files += entry.is_regular_file();
    True("no temporary files left", files == 1);
    fs::remove_all(root);

    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
