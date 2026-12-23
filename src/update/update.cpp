#include "update.h"

#include <windows.h>

#include <bcrypt.h>
#include <winhttp.h>

#include <algorithm>
#include <charconv>
#include <fstream>
#include <memory>
#include <vector>

#include "../mcp/json.h"
#include "../platform/win32.h"
#include "../setup/payload.h"
#include "signing_key.h"

namespace mdpp::update {
namespace {

namespace fs = std::filesystem;
using mcp::Json;

// HEAD: the default branch, whatever it is called.
constexpr wchar_t kVersionsUrl[] = L"https://raw.githubusercontent.com/k8se10/md-plus-plus/HEAD/versions.json";
constexpr wchar_t kReleaseUrl[] = L"https://api.github.com/repos/k8se10/md-plus-plus/releases/tags/v";
constexpr std::string_view kDownloads = "https://github.com/k8se10/md-plus-plus/releases/download/";
constexpr wchar_t kFolder[] = L"mdpp_update", kAside[] = L".mdpp-old", kApp[] = L"mdpp.exe";
constexpr std::size_t kMostText = 4 * 1024 * 1024, kSignatureSize = 64, kHashSize = 32;
constexpr std::uint64_t kMostBytes = 512ull * 1024 * 1024;
constexpr DWORD kUnpackMs = 5 * 60 * 1000;

std::optional<int> VersionIn(std::string_view text) { // "v12"
    if (text.starts_with('v')) text.remove_prefix(1);
    int version = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), version);
    return error == std::errc() && end == text.data() + text.size() && version > 0 ? std::optional(version) : std::nullopt;
}

// "v1..v3", "v2..", "..v3" or "v2".
bool InRange(std::string_view range, int version) {
    const std::size_t dots = range.find("..");
    if (dots == std::string_view::npos) return VersionIn(range) == version;
    const std::string_view from = range.substr(0, dots), to = range.substr(dots + 2);
    if (from.empty() && to.empty()) return false;
    const auto first = VersionIn(from), last = VersionIn(to);
    return (from.empty() || (first && version >= *first)) && (to.empty() || (last && version <= *last));
}

struct InternetCloser {
    using pointer = HINTERNET;
    void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
};
using Internet = std::unique_ptr<void, InternetCloser>;

// Gives the bytes to sink as they come. False: it failed, or sink said stop.
bool Fetch(const std::wstring& url, const std::function<bool(std::string_view)>& sink) {
    URL_COMPONENTS parts{sizeof parts};
    wchar_t host[256] = {}, path[2048] = {}, extra[1024] = {};
    parts.lpszHostName = host, parts.dwHostNameLength = ARRAYSIZE(host);
    parts.lpszUrlPath = path, parts.dwUrlPathLength = ARRAYSIZE(path);
    parts.lpszExtraInfo = extra, parts.dwExtraInfoLength = ARRAYSIZE(extra);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) return false;
    const std::wstring agent = L"MDPlusPlus-Updater/" + std::to_wstring(MDPP_VERSION); // Nothing about the user.
    const Internet session(WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) return false;
    WinHttpSetTimeouts(session.get(), 15000, 15000, 30000, 60000);
    const Internet connection(WinHttpConnect(session.get(), host, parts.nPort, 0));
    if (!connection) return false;
    const Internet request(WinHttpOpenRequest(connection.get(), L"GET", (std::wstring(path) + extra).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request) return false;
    constexpr wchar_t kHeaders[] = L"Accept: application/vnd.github+json, application/octet-stream\r\n";
    if (!WinHttpSendRequest(request.get(), kHeaders, static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.get(), nullptr)) return false;
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
    if (status != HTTP_STATUS_OK) return false;
    std::vector<char> buffer(64 * 1024);
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &got)) return false;
        if (got == 0) return true;
        if (!sink({buffer.data(), got})) return false;
    }
}

std::optional<std::string> FetchText(const std::wstring& url) {
    std::string text;
    if (!Fetch(url, [&](std::string_view bytes) { return text.append(bytes).size() <= kMostText; })) return {};
    return text;
}

struct AlgorithmCloser {
    using pointer = BCRYPT_ALG_HANDLE;
    void operator()(BCRYPT_ALG_HANDLE handle) const { BCryptCloseAlgorithmProvider(handle, 0); }
};
struct HashCloser {
    using pointer = BCRYPT_HASH_HANDLE;
    void operator()(BCRYPT_HASH_HANDLE handle) const { BCryptDestroyHash(handle); }
};
struct KeyCloser {
    using pointer = BCRYPT_KEY_HANDLE;
    void operator()(BCRYPT_KEY_HANDLE handle) const { BCryptDestroyKey(handle); }
};
PUCHAR Bytes(std::string_view text) { return reinterpret_cast<PUCHAR>(const_cast<char*>(text.data())); }

std::string Hex(std::string_view bytes) {
    std::string text;
    for (const unsigned char byte : bytes) (text += "0123456789abcdef"[byte >> 4]) += "0123456789abcdef"[byte & 15];
    return text;
}

// Saves the package and gives its hash; empty if it is not the promised size.
std::string Download(const Package& package, const fs::path& to, const std::function<void(int)>& progress) {
    BCRYPT_ALG_HANDLE opened = nullptr;
    if (BCryptOpenAlgorithmProvider(&opened, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};
    const std::unique_ptr<void, AlgorithmCloser> algorithm(opened);
    BCRYPT_HASH_HANDLE made = nullptr;
    if (BCryptCreateHash(algorithm.get(), &made, nullptr, 0, nullptr, 0, 0) != 0) return {};
    const std::unique_ptr<void, HashCloser> hash(made);
    std::ofstream file(to, std::ios::binary | std::ios::trunc);
    std::uint64_t total = 0;
    int shown = -1;
    const bool whole = file && Fetch(platform::ToWide(package.url), [&](std::string_view bytes) {
        total += bytes.size();
        if (total > package.size) return false;
        BCryptHashData(hash.get(), Bytes(bytes), static_cast<ULONG>(bytes.size()), 0);
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (const int percent = static_cast<int>(total * 100 / package.size); percent != shown) progress(shown = percent);
        return file.good();
    });
    file.close();
    std::string digest(kHashSize, '\0');
    if (!whole || !file || total != package.size || BCryptFinishHash(hash.get(), Bytes(digest), kHashSize, 0) != 0) return {};
    return digest;
}

bool RunHidden(std::wstring command) {
    STARTUPINFOW start{sizeof start};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process)) return false;
    const platform::UniqueHandle thread(process.hThread), running(process.hProcess);
    DWORD code = 1;
    if (WaitForSingleObject(running.get(), kUnpackMs) == WAIT_OBJECT_0) GetExitCodeProcess(running.get(), &code);
    else TerminateProcess(running.get(), 1);
    return code == 0;
}

fs::path ReadyMark(const fs::path& folder) { return folder / kFolder / L"ready"; }

// Relative paths; empty if there is anything but plain files and folders.
std::vector<fs::path> FilesIn(const fs::path& folder) {
    std::vector<fs::path> files;
    std::error_code error;
    for (fs::recursive_directory_iterator at(folder, error), end; !error && at != end; at.increment(error)) {
        const DWORD attributes = GetFileAttributesW(at->path().c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || attributes & FILE_ATTRIBUTE_REPARSE_POINT) return {};
        if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(at->path().lexically_relative(folder));
    }
    if (error) return {};
    // The app last: until then an interrupted installation still has one that starts.
    std::ranges::stable_partition(files, [](const fs::path& file) { return file != kApp; });
    return files;
}

} // namespace

bool Unpack(const fs::path& zip, const fs::path& to) {
    wchar_t system[MAX_PATH] = {};
    if (!GetSystemDirectoryW(system, ARRAYSIZE(system))) return false;
    // Windows' own, by its full path. It refuses entries that would leave the folder.
    return RunHidden(L"\"" + std::wstring(system) + L"\\tar.exe\" -xf \"" + zip.wstring() + L"\" -C \"" + to.wstring() + L"\"");
}

// Whether this is mdpp.exe for this processor type and in the promised version,
// so an older signed release cannot be passed off as a new one.
bool IsApp(const fs::path& file, int version) {
    DWORD type = 0, ignored = 0;
    if (!GetBinaryTypeW(file.c_str(), &type) || type != SCS_64BIT_BINARY) return false;
    std::vector<char> data(GetFileVersionInfoSizeW(file.c_str(), &ignored));
    VS_FIXEDFILEINFO* info = nullptr;
    UINT size = 0;
    return !data.empty() && GetFileVersionInfoW(file.c_str(), 0, static_cast<DWORD>(data.size()), data.data()) &&
           VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &size) && info && HIWORD(info->dwFileVersionMS) == version;
}

bool UnpackSetup(const fs::path& setup, const fs::path& to) {
    // Read as data: nothing in it runs.
    struct Closer {
        using pointer = HMODULE;
        void operator()(HMODULE module) const { FreeLibrary(module); }
    };
    const std::unique_ptr<void, Closer> file(LoadLibraryExW(setup.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE));
    const HRSRC found = file ? FindResourceW(file.get(), MAKEINTRESOURCEW(IDR_PAYLOAD), RT_RCDATA) : nullptr;
    const HGLOBAL loaded = found ? LoadResource(file.get(), found) : nullptr;
    if (!loaded) return false;
    const fs::path zip = to.wstring() + L".zip";
    std::ofstream out(zip, std::ios::binary | std::ios::trunc);
    out.write(static_cast<const char*>(LockResource(loaded)), static_cast<std::streamsize>(SizeofResource(file.get(), found)));
    out.close();
    const bool good = out && Unpack(zip, to);
    std::error_code error;
    fs::remove(zip, error);
    return good;
}

bool Save(const std::wstring& url, const fs::path& to, std::uint64_t most, const std::function<void(std::uint64_t)>& progress) {
    std::ofstream out(to, std::ios::binary | std::ios::trunc);
    std::uint64_t total = 0;
    const bool whole = out && Fetch(url, [&](std::string_view bytes) {
        total += bytes.size();
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (progress) progress(total);
        return total <= most && out.good();
    });
    out.close();
    return whole && out;
}

std::optional<Versions> ReadVersions(std::string_view text, int current) {
    const auto json = Json::Parse(text);
    if (!json || !json->IsObject() || (*json)["schema"].AsInteger() != 1) return {};
    Versions found;
    const auto latest = VersionIn((*json)["latest"].AsText());
    for (const Json& entry : (*json)["versions"].Items()) {
        const auto version = VersionIn(entry["version"].AsText());
        if (!version) continue;
        if (*version == current) found.yours = entry["label"].AsText().substr(0, 80);
        if (version != latest || *version <= current) continue;
        found.offer = Offer{*version, false};
        // Required only for the versions it names, so nobody else is forced.
        if (entry["update"].AsText() == "required") {
            found.offer->required = std::ranges::any_of(entry["requiredFor"].Items(), [&](const Json& range) { return InRange(range.AsText(), current); });
        }
    }
    return found;
}

std::optional<Package> ReadRelease(std::string_view text, int version) {
    const auto json = Json::Parse(text);
    if (!json || !json->IsObject() || (*json)["draft"].AsBool()) return {};
    const std::string tag = "v" + std::to_string(version), name = "mdpp-" + tag + "-setup.exe";
    if ((*json)["tag_name"].AsText() != tag) return {};
    Package package;
    for (const Json& asset : (*json)["assets"].Items()) {
        const std::string& url = asset["browser_download_url"].AsText();
        if (url != std::string(kDownloads) + tag + "/" + asset["name"].AsText()) continue;
        if (asset["name"].AsText() == name + ".sig") package.signatureUrl = url;
        if (asset["name"].AsText() != name) continue;
        constexpr std::string_view kKind = "sha256:";
        const std::string& digest = asset["digest"].AsText();
        const long long size = asset["size"].AsInteger().value_or(0);
        if (!digest.starts_with(kKind) || digest.size() != kKind.size() + 2 * kHashSize || size <= 0 || static_cast<std::uint64_t>(size) > kMostBytes) return {};
        package.url = url;
        package.sha256 = digest.substr(kKind.size());
        package.size = static_cast<std::uint64_t>(size);
    }
    return package.url.empty() || package.signatureUrl.empty() ? std::nullopt : std::optional(package);
}

bool SignatureFits(std::string_view sha256, std::string_view signature, std::string_view publicKey) {
    if (sha256.size() != kHashSize || signature.size() != kSignatureSize || publicKey.empty()) return false;
    BCRYPT_ALG_HANDLE opened = nullptr;
    if (BCryptOpenAlgorithmProvider(&opened, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) return false;
    const std::unique_ptr<void, AlgorithmCloser> algorithm(opened);
    BCRYPT_KEY_HANDLE imported = nullptr;
    if (BCryptImportKeyPair(algorithm.get(), nullptr, BCRYPT_ECCPUBLIC_BLOB, &imported, Bytes(publicKey), static_cast<ULONG>(publicKey.size()), 0) != 0) return false;
    const std::unique_ptr<void, KeyCloser> key(imported);
    return BCryptVerifySignature(key.get(), nullptr, Bytes(sha256), kHashSize, Bytes(signature), kSignatureSize, 0) == 0;
}

Result Check(int current) {
    if (kSigningKey.empty()) return {{}, L"This build cannot update itself: its releases have no signing key yet."};
    const auto text = FetchText(kVersionsUrl);
    if (!text) return {{}, L"The list of versions could not be loaded. Check your connection and try again."};
    auto versions = ReadVersions(*text, current);
    if (!versions) return {{}, L"The list of versions could not be read."};
    return {std::move(versions), {}};
}

std::wstring Install(int version, const fs::path& folder, const std::function<void(int)>& progress) {
    const platform::UniqueHandle one(CreateMutexW(nullptr, FALSE, L"Local\\MDPlusPlusUpdate"));
    if (!one || WaitForSingleObject(one.get(), 0) == WAIT_TIMEOUT) return L"Another MD++ is already installing an update.";
    const struct Release {
        HANDLE mutex;
        ~Release() { ReleaseMutex(mutex); }
    } release{one.get()};

    const auto text = FetchText(kReleaseUrl + std::to_wstring(version));
    const auto package = text ? ReadRelease(*text, version) : std::nullopt;
    if (!package) return L"No signed download was found for it.";
    const auto signature = FetchText(platform::ToWide(package->signatureUrl));
    if (!signature) return L"Its signature could not be downloaded.";

    const fs::path work = folder / kFolder, staged = StagedFolder(folder), setup = work / L"setup.exe";
    std::error_code error;
    fs::remove_all(staged, error);
    fs::create_directories(staged, error);
    if (error) return L"MD++ may not write to its own folder. Download the new version from github.com/k8se10/md-plus-plus/releases instead.";
    const std::string digest = Download(*package, setup, progress);
    std::wstring problem;
    if (digest.empty()) problem = L"The download did not finish.";
    else if (Hex(digest) != package->sha256) problem = L"The download is damaged.";
    else if (!SignatureFits(digest, *signature, kSigningKey)) problem = L"The download is not signed by MD++, so it was thrown away.";
    else if (!UnpackSetup(setup, staged)) problem = L"The download could not be unpacked.";
    else if (!IsApp(staged / kApp, version)) problem = L"The download is not the promised version, so it was thrown away.";
    fs::remove(setup, error);
    if (problem.empty()) {
        MarkReady(folder);
        if (!PutInPlace(folder)) problem = L"Its files could not be put in place. Nothing was changed.";
    }
    if (!problem.empty()) fs::remove_all(work, error);
    return problem;
}

fs::path StagedFolder(const fs::path& folder) { return folder / kFolder / L"staged"; }

void MarkReady(const fs::path& folder) { std::ofstream(ReadyMark(folder)) << "ready"; }

bool PutInPlace(const fs::path& folder) {
    const fs::path staged = StagedFolder(folder);
    const std::vector<fs::path> files = FilesIn(staged);
    std::vector<fs::path> done;
    bool all = !files.empty();
    for (const fs::path& file : files) {
        if (_wcsicmp(file.extension().c_str(), L".ini") == 0) continue; // Never anyone's settings.
        const fs::path target = folder / file, aside = target.wstring() + kAside;
        std::error_code error;
        fs::create_directories(target.parent_path(), error);
        // A running program can be renamed, but not replaced.
        const bool there = fs::exists(target, error);
        if (there && !MoveFileExW(target.c_str(), aside.c_str(), MOVEFILE_REPLACE_EXISTING)) all = false;
        else if (!MoveFileExW((staged / file).c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
            if (there) MoveFileExW(aside.c_str(), target.c_str(), 0);
            all = false;
        }
        if (!all) break;
        done.push_back(target);
    }
    std::error_code error;
    if (!all) { // Everything or nothing.
        for (const fs::path& target : done) {
            const fs::path aside = target.wstring() + kAside;
            if (!fs::exists(aside, error)) fs::remove(target, error); // Not there before.
            else if (MoveFileExW(target.c_str(), (target.wstring() + L".mdpp-new").c_str(), MOVEFILE_REPLACE_EXISTING)) {
                MoveFileExW(aside.c_str(), target.c_str(), 0);
                fs::remove(target.wstring() + L".mdpp-new", error);
            }
        }
    }
    fs::remove(ReadyMark(folder), error);
    fs::remove_all(staged, error);
    return all;
}

void FinishEarlier(const fs::path& folder) {
    std::error_code error;
    if (!fs::exists(folder / kFolder, error)) return; // The usual case.
    const platform::UniqueHandle one(CreateMutexW(nullptr, FALSE, L"Local\\MDPlusPlusUpdate"));
    if (!one || WaitForSingleObject(one.get(), 0) == WAIT_TIMEOUT) return; // Another MD++ is at it.
    if (fs::exists(ReadyMark(folder), error)) PutInPlace(folder);
    bool left = false;
    for (fs::recursive_directory_iterator at(folder, error), end; !error && at != end; at.increment(error)) {
        std::error_code busy;
        if (at.depth() == 0 && at->path().filename() == platform::kPortableData) at.disable_recursion_pending(); // The user's.
        if (at->path().extension() == kAside && !fs::remove(at->path(), busy)) left = true; // Still running. Next time.
    }
    if (!left) fs::remove_all(folder / kFolder, error);
    ReleaseMutex(one.get());
}

} // namespace mdpp::update
