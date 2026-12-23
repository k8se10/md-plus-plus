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
#include "../src/history/recorder.h"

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
void WriteFile(const fs::path& path, const std::string& bytes) { std::ofstream(path, std::ios::binary | std::ios::trunc).write(bytes.data(), static_cast<std::streamsize>(bytes.size())); }

// One bad bit, anywhere, in a log of a thousand small edits.
void Damage(const fs::path& root) {
    const std::wstring file = (root / L"bits.log").wstring(), copy = file + kDamaged;
    std::vector<std::string> states;
    {
        auto log = Log::Open(file, L"C:\\Docs\\bits.md");
        std::string text = "start";
        log->AppendText(text);
        states.push_back(text);
        for (int i = 0; i < 1000; ++i) {
            const std::string added = std::to_string(i) + " ";
            text += added;
            log->AppendEdit(text.size() - added.size(), 0, added, text);
            states.push_back(text);
        }
    }
    const std::string whole = ReadAll(file);
    std::mt19937 random(3);
    std::size_t worst = 0;
    const std::size_t all = Log::Open(file, L"")->Entries().size();
    for (int i = 0; i < 400; ++i) {
        std::string bytes = whole;
        const std::size_t at = i < 40 ? static_cast<std::size_t>(i) : random() % bytes.size();
        bytes[at] ^= static_cast<char>(1 << random() % 8);
        WriteFile(file, bytes);
        fs::remove(copy);
        auto log = Log::Open(file, L"C:\\Docs\\bits.md");
        const std::string where = " with byte " + std::to_string(at) + " damaged";
        if (!log) { // The version number itself: a "newer" log is not touched.
            True("only a newer log is refused" + where, Log::IsNewer(file) && ReadAll(file) == bytes);
            continue;
        }
        True("a copy is kept" + where, fs::exists(copy) && ReadAll(copy) == bytes);
        True("the name is known" + where, log->DocumentPath() == L"C:\\Docs\\bits.md");
        std::size_t known = 0;
        bool right = true;
        for (std::size_t entry = 0; entry < log->Entries().size(); entry += 13) {
            const auto text = log->TextAt(entry);
            right &= text && states.back().starts_with(*text);
        }
        True("nothing wrong is shown" + where, right);
        known = log->Entries().size();
        worst = std::max(worst, all - std::min(all, known));
        True("still unsaved" + where, log->HasUnsaved());
        const std::string next = "after";
        True("goes on" + where, log->AppendText(next) && log->AppendEdit(5, 0, "!", next + "!"));
        log.reset();
        const std::string repaired = ReadAll(file);
        log = Log::Open(file, L"");
        True("and is there later" + where, log && log->TextAt(log->Entries().size() - 1) == "after!" && log->Entries().size() >= known + 2);
        log.reset();
        True("reading again changes nothing" + where, ReadAll(file) == repaired);
    }
    True("one bad bit costs little: " + std::to_string(worst) + " of " + std::to_string(all), worst < 130);

    // A newer MD++'s log, whole.
    std::string newer = whole;
    newer[newer.find('1')] = '2';
    WriteFile(file, newer);
    True("a newer log is refused", !Log::Open(file, L"x") && Log::IsNewer(file));
    True("and left alone", ReadAll(file) == newer);
    WriteFile(file, "");
    True("an empty file is a new log", Log::Open(file, L"x").has_value());
    WriteFile(file, "not a log at all");
    fs::remove(copy);
    {
        auto log = Log::Open(file, L"x");
        True("something else becomes a log, with a copy", log && log->Entries().empty() && ReadAll(copy) == "not a log at all");
        True("which works", log && log->AppendText("a") && log->TextAt(0) == "a");
    }
    // Kinds from a later version of this same format are skipped.
    WriteFile(file, whole);
    { auto log = Log::Open(file, L"x"); log->SetFileMark("abc"); log->SetPath(L"C:\\new.md"); log->Compact(1000); }
    auto log = Log::Open(file, L"x");
    True("mark and new name survive", log && log->FileMark() == "abc" && log->DocumentPath() == L"C:\\new.md");
}

// Documents that are renamed, moved, copied and replaced outside MD++.
void Names(const fs::path& root) {
    SetEnvironmentVariableW(L"MDPP_DATA_DIR", (root / L"data").c_str());
    fs::create_directories(root / L"data");
    const fs::path docs = root / L"docs", first = docs / L"a.md", second = docs / L"b \xE9.md", folder = docs / L"sub" / L"c.md";
    fs::create_directories(folder.parent_path());
    WriteFile(first, "one");
    const auto versions = [](const Recorder& recorder) { return recorder.History() ? recorder.History()->Entries().size() : 0; };
    Recorder recorder;
    recorder.Start(first.wstring(), "one");
    recorder.Edit(3, 0, "!", "one!");
    fs::remove(first);
    WriteFile(first, "one!"); // Saving replaces the file.
    recorder.Saved(first.wstring(), "one!");
    const std::size_t had = versions(recorder);
    True("versions are kept", had == 3);
    recorder.Stop();

    fs::rename(first, second);
    True("a renamed file is no surprise", !recorder.Start(second.wstring(), "one!"));
    True("and keeps its history", versions(recorder) == had && recorder.History()->DocumentPath() == second.wstring());
    recorder.Edit(4, 0, "?", "one!?"); // Never saved.
    recorder.Stop();
    fs::rename(second, folder);
    const auto unsaved = recorder.Start(folder.wstring(), "one!");
    True("a moved file offers its unsaved work", unsaved == "one!?");
    recorder.DropLeftBehind();
    recorder.Stop();

    fs::copy_file(folder, first);
    recorder.Start(first.wstring(), "one!");
    True("a copy starts its own", versions(recorder) == 1);
    recorder.Stop();
    recorder.Start(folder.wstring(), "one!");
    True("the original keeps its", versions(recorder) > had);
    recorder.Clear("one!");
    recorder.Stop();
    fs::rename(folder, second);
    recorder.Start(second.wstring(), "one!");
    True("cleared history stays cleared after a rename", versions(recorder) == 1);
    recorder.Stop();
    std::size_t marks = 0, damaged = 0;
    for (const auto& each : fs::directory_iterator(Recorder::Folder())) marks += each.path().extension() == L".file", damaged += each.path().extension() == kDamaged;
    True("old marks are cleaned up: " + std::to_string(marks), marks == 2 && damaged == 0);

    // The log of a newer MD++ stays as it is, and this one still keeps a history.
    const std::wstring log = LogFileFor(Recorder::Folder(), second.wstring());
    WriteFile(log, "MDPP history 2\nnobody knows");
    recorder.Start(second.wstring(), "one!");
    recorder.Edit(4, 0, "x", "one!x");
    True("history beside a newer log", versions(recorder) == 2 && ReadAll(log) == "MDPP history 2\nnobody knows");
    recorder.Stop();
    True("with unsaved work", recorder.Start(second.wstring(), "one!") == "one!x");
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
    Damage(root);
    Names(root);
    std::error_code ignored;
    fs::remove_all(root, ignored);
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
