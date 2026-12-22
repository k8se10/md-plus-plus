// mdp2md: converts an .mdp file to ordinary Markdown, writing drawings and
// attachments to a folder beside it.

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include "../convert/mdp_to_markdown.h"

namespace fs = std::filesystem;

namespace {

constexpr char kUsage[] =
    "Usage: mdp2md <file.mdp> [-o <file.md>] [--force]\n"
    "Writes <file>.md, and puts images and attachments in <file>.assets.\n"
    "Existing files are only replaced with --force.\n";

std::string ToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

fs::path FromUtf8(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())); }

bool IsUtf8(const std::string& text) {
    if (text.empty()) return true;
    if (text.find('\0') != std::string::npos) return false; // UTF-16 or binary.
    return text.size() <= INT_MAX &&
           MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0) > 0;
}

int Fail(const std::string& message) {
    std::fprintf(stderr, "mdp2md: %s\n", message.c_str());
    return 1;
}

// Writes beside the target, then swaps, so a failure never leaves half a file.
bool WriteAtomically(const fs::path& target, const std::string& bytes, bool replace) {
    fs::path temp = target;
    temp += L".mdp2md-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();
        if (!out) {
            DeleteFileW(temp.c_str());
            return false;
        }
    }
    if (MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0))) return true;
    DeleteFileW(temp.c_str());
    return false;
}

int Run(int argc, wchar_t** argv) {
    std::optional<fs::path> input, output;
    bool force = false;
    for (int i = 1; i < argc; ++i) {
        const std::wstring argument = argv[i];
        if (argument == L"--force") force = true;
        else if (argument == L"--help" || argument == L"-h") return std::fputs(kUsage, stdout), 0;
        else if (argument == L"-o" && i + 1 < argc && !output) output = argv[++i];
        else if (!argument.starts_with(L"-") && !input) input = argument;
        else return std::fputs(kUsage, stderr), 1;
    }
    if (!input) return std::fputs(kUsage, stderr), 1;

    if (!output) {
        output = input->parent_path() / input->stem();
        if (_wcsicmp(output->extension().c_str(), L".mdp") == 0) output->replace_extension(); // name.mdp.md
        *output += L".md";
    }
    std::error_code error;
    if (fs::weakly_canonical(*input, error) == fs::weakly_canonical(*output, error) || fs::equivalent(*input, *output, error)) {
        return Fail("the output would overwrite the input; choose another name with -o.");
    }

    std::ifstream in(*input, std::ios::binary);
    if (!in) return Fail("cannot open " + ToUtf8(input->wstring()));
    const std::string source{std::istreambuf_iterator<char>(in), {}};
    if (in.bad()) return Fail("cannot read " + ToUtf8(input->wstring()));
    if (!IsUtf8(source)) return Fail("the file is not UTF-8. Save it as UTF-8 first.");

    const fs::path assetFolder = output->stem().wstring() + L".assets";
    const auto result = mdpp::convert::ConvertMdp(source, {ToUtf8(assetFolder.wstring())});

    const fs::path assetRoot = output->parent_path() / assetFolder;
    if (!force) {
        if (fs::exists(*output, error)) return Fail(ToUtf8(output->wstring()) + " already exists; use --force to replace it.");
        for (const auto& asset : result.assets) {
            const fs::path target = assetRoot / FromUtf8(asset.path);
            if (fs::exists(target, error)) return Fail(ToUtf8(target.wstring()) + " already exists; use --force to replace it.");
        }
    }
    // Assets first, so the Markdown never links to files that are not there yet.
    for (const auto& asset : result.assets) {
        const fs::path target = assetRoot / FromUtf8(asset.path);
        fs::create_directories(target.parent_path(), error);
        if (error || !WriteAtomically(target, asset.bytes, force)) return Fail("cannot write " + ToUtf8(target.wstring()));
    }
    if (!WriteAtomically(*output, result.markdown, force)) return Fail("cannot write " + ToUtf8(output->wstring()));

    std::printf("Wrote %s", ToUtf8(output->wstring()).c_str());
    if (!result.assets.empty()) std::printf(" and %zu file(s) in %s", result.assets.size(), ToUtf8(assetRoot.wstring()).c_str());
    std::printf("\n");
    for (const auto& note : result.simplified) std::printf("Simplified: %s\n", note.c_str());
    for (const auto& warning : result.warnings) std::fprintf(stderr, "Warning: %s\n", warning.c_str());
    return 0;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    const UINT previous = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    int code = 1;
    try {
        code = Run(argc, argv);
    } catch (const std::exception& e) {
        code = Fail(e.what());
    }
    SetConsoleOutputCP(previous);
    return code;
}
