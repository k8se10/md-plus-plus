// Finding words in the files of a folder.
#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>

#include "../src/editor/file_search.h"
#include "../src/platform/win32.h"

using namespace mdpp::editor;
namespace fs = std::filesystem;

namespace {
int failures = 0;

void Equal(const char* name, const std::string& got, const std::string& expected) {
    if (got == expected) return;
    ++failures;
    std::printf("FAIL %s\n  got      %s\n  expected %s\n", name, got.c_str(), expected.c_str());
}

FileQuery Query(const char* text, const char* how = "") {
    const std::string_view given = how;
    FileQuery query;
    query.text = text;
    query.matchCase = given.find('c') != given.npos, query.wholeWord = given.find('w') != given.npos, query.regex = given.find('r') != given.npos;
    return query;
}

std::string In(std::string_view text, const FileQuery& query) { // "line:column+size" of each.
    std::string all;
    for (const FileHit& hit : HitsIn(text, query, 100)) all += (all.empty() ? "" : " ") + std::to_string(hit.line) + ":" + std::to_string(hit.column) + "+" + std::to_string(hit.size);
    return all;
}

void Put(const fs::path& path, std::string_view bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0); // So that a crash loses nothing.
    Equal("any case", In("Foo foo\nx FOO", Query("foo")), "0:0+3 0:4+3 1:2+3");
    Equal("this case", In("Foo foo\nx FOO", Query("foo", "c")), "0:4+3");
    Equal("whole words", In("foo food _foo a.foo", Query("foo", "w")), "0:0+3 0:16+3");
    Equal("whole words and letters beyond English", In("foo\xC3\xA9 foo", Query("foo", "w")), "0:6+3");
    Equal("line ends", In("a\r\na\ra\n\na", Query("a")), "0:0+1 1:0+1 2:0+1 4:0+1");
    Equal("other capitals", In("\xC3\x89t\xC3\xA9 x", Query("\xC3\xA9T\xC3\x89")), "0:0+5");
    Equal("not with this case", In("\xC3\x89t\xC3\xA9", Query("\xC3\xA9t\xC3\xA9", "c")), "");
    Equal("regex", In("a1 b22\xC3\xA9 c333", Query("[a-z]\\d{2,}", "r")), "0:3+3 0:9+4");
    Equal("regex at a line's start", In("aa\naa", Query("^a", "r")), "0:0+1 1:0+1");
    Equal("regex, any case", In("ABC", Query("b", "r")) + In("ABC", Query("b", "rc")), "0:1+1");
    Equal("regex of nothing", In("abc", Query("x*", "r")), "");
    Equal("a wrong regex", In("abc", Query("(", "r")) + (GoodPattern(Query("(", "r")) ? "good" : "wrong") + (GoodPattern(Query("(")) ? "good" : "wrong"), "wronggood");
    Equal("nothing to look for", In("abc", Query("")), "");
    Equal("overlapping", In("aaaa", Query("aa")), "0:0+2 0:2+2");

    const std::string longLine = std::string(300, 'x') + " needle " + std::string(500, 'y');
    const auto cut = HitsIn(longLine, Query("needle"), 5);
    Equal("a long line is cut", cut.size() == 1 && cut[0].shown.size() < 400 && cut[0].shown.substr(cut[0].begin, cut[0].length) == L"needle" ? "ok" : "no", "ok");
    const auto shown = HitsIn("\t  \xF0\x9F\x98\x80\tb needle", Query("needle"), 5);
    Equal("the start is left out", shown.empty() ? "" : mdpp::platform::ToUtf8(shown[0].shown), "\xF0\x9F\x98\x80 b needle");

    const fs::path root = fs::temp_directory_path() / ("mdpp search " + std::to_string(GetCurrentProcessId()));
    fs::remove_all(root);
    Put(root / "b.md", "needle\n");
    Put(root / "a10.txt", "no\nneedle needle");
    Put(root / "a9.txt", "Needle");
    Put(root / "wide.txt", std::string_view("\xFF\xFEn\0e\0e\0d\0l\0e\0", 14));
    Put(root / "picture.png", std::string_view("\x89PNG\0needle", 11));
    Put(root / ".git" / "x", "needle");
    Put(root / "node_modules" / "x.js", "needle");
    Put(root / "sub" / L"\xFC.md", "needle");
    Put(root / "sub" / "open.md", "old");
    Put(root / "sub" / "empty.md", "");
    const auto search = [&](FileQuery query, const std::map<std::wstring, std::string>& open = {}, int stopAfter = 1 << 30) {
        query.folder = root.wstring() + L"\\";
        std::string all;
        int asked = 0;
        const SearchTotals totals = SearchFolder(query, open, [&](FileHits hits) { all += mdpp::platform::ToUtf8(fs::path(hits.path).filename().wstring()) + ":" + std::to_string(hits.hits.size()) + " "; }, [&] { return ++asked > stopAfter; });
        return all + std::to_string(totals.hits) + "/" + std::to_string(totals.files);
    };
    Equal("a folder, in Explorer's order", search(Query("needle")), "\xC3\xBC.md:1 a9.txt:1 a10.txt:2 b.md:1 wide.txt:1 6/7");
    FileQuery only = Query("needle");
    only.only = L"*.md, *.markdown";
    Equal("only some files", search(only), "\xC3\xBC.md:1 b.md:1 2/4");
    const std::string open = search(Query("old"), {{LowerPath((root / "sub" / "open.md").wstring()), "new"}});
    Equal("open documents count as they are now", open, "0/7");
    Equal("stopped", search(Query("needle"), {}, 0), "0/0");
    Equal("no such folder", [&] { FileQuery query = Query("a"); query.folder = L"Z:\\no such folder"; return std::to_string(SearchFolder(query, {}, [](FileHits) {}, [] { return false; }).files); }(), "0");
    fs::remove_all(root);

    std::mt19937 random(7);
    for (int i = 0; i < 100000; ++i) { // Anything at all, and what is found must be there.
        std::string text, wanted;
        for (int n = random() % 30; n > 0; --n) text += "ab \n\r\t\xC3\xA9_."[random() % 11];
        for (int n = 1 + random() % 3; n > 0; --n) wanted += "aAb\xC3\xA9."[random() % 6];
        for (const char* how : {"", "c", "w", "r"}) {
            const FileQuery query = Query(wanted.c_str(), how);
            if (wanted.empty()) continue;
            for (const FileHit& hit : HitsIn(text, query, 50)) {
                if (hit.size == 0 || hit.begin + hit.length > hit.shown.size()) Equal("random", text, wanted);
            }
        }
    }
    std::puts(failures ? "FAILED" : "All passed");
    return failures != 0;
}
