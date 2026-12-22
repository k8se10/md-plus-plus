// The history log and line differences, including damaged log files.
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "../src/history/diff.h"
#include "../src/history/log.h"

using namespace mdpp::history;
namespace fs = std::filesystem;

namespace {
int failures = 0;
void True(const std::string& name, bool value) {
    if (value) return;
    ++failures;
    std::printf("FAIL %s\n", name.c_str());
}

std::string ReadAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

std::string Apply(const std::string& before, const std::string& after) {
    const auto a = SplitLines(before), b = SplitLines(after);
    std::string out;
    std::size_t line = 0;
    for (const Difference& d : Compare(a, b)) {
        for (; line < d.oldBegin; ++line) out += a[line];
        for (std::size_t i = d.newBegin; i < d.newEnd; ++i) out += b[i];
        line = d.oldEnd;
    }
    for (; line < a.size(); ++line) out += a[line];
    return out;
}
} // namespace

int main() {
    std::mt19937 random(11);
    for (int i = 0; i < 20000; ++i) {
        const auto make = [&] {
            std::string text;
            for (unsigned n = random() % 12; n > 0; --n) text += std::string(1, static_cast<char>('a' + random() % 4)) + (random() % 5 ? "\n" : "\r\n");
            if (random() % 3 == 0) text += "end";
            return text;
        };
        const std::string before = make(), after = make();
        True("applying the differences gives the new text", Apply(before, after) == after);
    }
    const auto pieces = Compare(SplitLines("1\n2\n3\n4\n5\n6\n7\n8\n"), SplitLines("1\nX\n3\n4\n5\n6\n8\n"));
    True("separate changes stay separate", pieces.size() == 2 && pieces[0].oldBegin == 1 && pieces[0].oldEnd == 2 && pieces[1].oldBegin == 6);
    True("same text has no differences", Compare(SplitLines("a\nb"), SplitLines("a\nb")).empty());
    std::string many, other;
    for (int i = 0; i < 20000; ++i) many += std::to_string(i) + "\n", other += std::to_string(i * 7 + 1) + "\n";
    True("very different large texts", Apply(many, other) == other);

    const fs::path root = fs::temp_directory_path() / ("mdpp-history-" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(root);
    const std::wstring file = LogFileFor(root.wstring(), L"C:\\Docs\\A.md");
    True("log names ignore case", file == LogFileFor(root.wstring(), L"c:\\docs\\a.MD"));
    std::vector<std::string> states;
    {
        auto log = Log::Open(file, L"C:\\Docs\\A.md");
        True("open", log.has_value());
        if (!log) return 1;
        True("a second window cannot use it", !Log::Open(file, L"C:\\Docs\\A.md"));
        std::string text = "start\n";
        log->AppendText(text);
        True("opened text is not unsaved", !log->HasUnsaved());
        states.push_back(text);
        for (int i = 0; i < 3000; ++i) {
            const std::size_t offset = random() % (text.size() + 1);
            const std::size_t removed = std::min<std::size_t>(random() % 6, text.size() - offset);
            const std::string inserted(random() % 60, static_cast<char>('a' + random() % 26));
            text.replace(offset, removed, inserted);
            log->AppendEdit(offset, removed, inserted, text);
            states.push_back(text);
            if (i % 500 == 499) log->AppendMark(Kind::Saved);
        }
        True("ends saved", !log->HasUnsaved());
        log->AppendEdit(0, 0, "x", "x" + text);
        states.push_back("x" + text);
        True("ends unsaved", log->HasUnsaved());
    }
    const auto check = [&](const std::string& name, const Log& log, std::size_t skip) {
        // Checkpoints and marks repeat the state before them.
        std::size_t state = skip;
        bool same = true;
        for (std::size_t i = 0; i < log.Entries().size(); i += 97) {
            const auto text = log.TextAt(i);
            while (state < states.size() && text && states[state] != *text) ++state;
            same = same && text && state < states.size();
        }
        True(name, same);
    };
    {
        auto log = Log::Open(file, L"");
        True("path is kept", log && log->DocumentPath() == L"C:\\Docs\\A.md");
        True("still unsaved after reopening", log && log->HasUnsaved());
        True("last state", log && log->TextAt(log->Entries().size() - 1) == states.back());
        check("every state can be rebuilt", *log, 0);
        True("invalid edit is refused", !log->AppendEdit(log->TextSize() + 1, 0, "x", ""));
        const std::uint64_t before = fs::file_size(file);
        True("compact", log->Compact(before / 2) && fs::file_size(file) < before);
        True("compact keeps the end", log->HasUnsaved() && log->TextAt(log->Entries().size() - 1) == states.back());
        check("compacted states can be rebuilt", *log, 0);
    }
    // Cut or damage the file anywhere: it opens, and what remains is right.
    const std::string whole = ReadAll(file);
    const std::wstring damaged = (root / L"damaged.log").wstring();
    for (int i = 0; i < 300; ++i) {
        std::string bytes = whole;
        if (i % 2) bytes.resize(random() % bytes.size());
        else bytes[random() % bytes.size()] ^= static_cast<char>(1 + random() % 255);
        std::ofstream(fs::path(damaged), std::ios::binary | std::ios::trunc).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        auto log = Log::Open(damaged, L"d");
        True("damaged log opens", log.has_value());
        if (!log) continue;
        if (!log->Entries().empty()) {
            const auto last = log->TextAt(log->Entries().size() - 1);
            True("undamaged part is right", last && std::ranges::find(states, *last) != states.end());
        }
        log->AppendText("after");
        log.reset();
        log = Log::Open(damaged, L"d");
        True("usable after damage", log && !log->Entries().empty() && log->TextAt(log->Entries().size() - 1) == "after");
    }
    std::error_code ignored;
    fs::remove_all(root, ignored);
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
