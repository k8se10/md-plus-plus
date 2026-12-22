// Tests for the updater. The network itself is not used here.
#include <windows.h>

#include <bcrypt.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "../src/update/update.h"

using namespace mdpp::update;
namespace fs = std::filesystem;

namespace {

int failures = 0;
void True(const char* name, bool value) {
    if (!value) ++failures, std::printf("FAIL %s\n", name);
}

void Write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}
std::string Read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

const std::string kList = R"({"schema":1,"latest":"v5","versions":[
    {"version":"v5","label":"Latest","update":"required","requiredFor":["v2..v3"]},
    {"version":"v4","label":"LTS"},{"version":"v3","label":"Archived - please update"},{"version":"v1","label":"Archived"}]})";

std::string Release(const std::string& tag, const std::string& digest, const std::string& host = "github.com", bool sign = true) {
    const std::string base = "https://" + host + "/k8se10/md-plus-plus/releases/download/" + tag + "/", name = "mdpp-" + tag + "-win64.zip";
    std::string text = R"({"tag_name":")" + tag + R"(","draft":false,"assets":[{"name":")" + name + R"(","size":100,"digest":")" + digest + R"(","browser_download_url":")" + base + name + R"("})";
    if (sign) text += R"(,{"name":")" + name + R"(.sig","size":64,"browser_download_url":")" + base + name + R"(.sig"})";
    return text + "]}";
}

void Lists() {
    const auto two = ReadVersions(kList, 2), three = ReadVersions(kList, 3), four = ReadVersions(kList, 4), five = ReadVersions(kList, 5), six = ReadVersions(kList, 6), one = ReadVersions(kList, 1);
    True("required in range", two && two->offer && two->offer->version == 5 && two->offer->required);
    True("range includes its end", three && three->offer && three->offer->required && three->yours == "Archived - please update");
    True("only suggested outside it", four && four->offer && !four->offer->required && four->yours == "LTS" && one->offer && !one->offer->required);
    True("nothing newer", five && !five->offer && five->yours == "Latest" && six && !six->offer);
    True("broken lists", !ReadVersions("", 1) && !ReadVersions("[]", 1) && !ReadVersions(R"({"schema":2,"latest":"v5"})", 1) && !ReadVersions("{", 1));
    True("odd versions", !ReadVersions(R"({"schema":1,"latest":"v1.2","versions":[{"version":"v1.2"},{"version":"v99999999999"},{"version":7}]})", 1)->offer);
    const std::string nowhere = R"({"schema":1,"latest":"v5","versions":[{"version":"v5","update":"required"}]})";
    True("required for nobody", ReadVersions(nowhere, 1)->offer && !ReadVersions(nowhere, 1)->offer->required);

    const std::string digest = "sha256:" + std::string(64, 'a');
    True("release", ReadRelease(Release("v5", digest), 5) && ReadRelease(Release("v5", digest), 5)->size == 100);
    True("another version", !ReadRelease(Release("v4", digest), 5));
    True("unsigned", !ReadRelease(Release("v5", digest, "github.com", false), 5));
    True("no digest", !ReadRelease(Release("v5", ""), 5) && !ReadRelease(Release("v5", "md5:abc"), 5));
    True("another host", !ReadRelease(Release("v5", digest, "github.com.example.org"), 5));
}

void Signatures() {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0);
    BCryptGenerateKeyPair(algorithm, &key, 256, 0);
    BCryptFinalizeKeyPair(key, 0);
    std::string open(72, '\0'), hash(32, 'h'), signature(64, '\0');
    ULONG size = 0;
    BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, reinterpret_cast<PUCHAR>(open.data()), 72, &size, 0);
    BCryptSignHash(key, nullptr, reinterpret_cast<PUCHAR>(hash.data()), 32, reinterpret_cast<PUCHAR>(signature.data()), 64, &size, 0);
    BCryptDestroyKey(key);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    True("good signature", SignatureFits(hash, signature, open));
    True("no key fits nothing", !SignatureFits(hash, signature, ""));
    True("short signature", !SignatureFits(hash, signature.substr(1), open));
    std::string other = hash;
    other[0] ^= 1;
    True("another file", !SignatureFits(other, signature, open));
    signature[5] ^= 1;
    True("changed signature", !SignatureFits(hash, signature, open));
}

void Placing() {
    const fs::path folder = fs::temp_directory_path() / ("mdpp-update-test-" + std::to_string(GetCurrentProcessId()));
    fs::remove_all(folder);
    const auto fresh = [&] {
        fs::remove_all(folder);
        Write(folder / "mdpp.exe", "old app");
        Write(folder / "tool.exe", "old tool");
        Write(folder / "settings.ini", "mine");
        Write(StagedFolder(folder) / "mdpp.exe", "new app");
        Write(StagedFolder(folder) / "tool.exe", "new tool");
        Write(StagedFolder(folder) / "settings.ini", "theirs");
        Write(StagedFolder(folder) / "licenses" / "a.txt", "new");
        MarkReady(folder);
    };
    fresh();
    True("installs", PutInPlace(folder) && Read(folder / "mdpp.exe") == "new app" && Read(folder / "tool.exe") == "new tool" && Read(folder / "licenses" / "a.txt") == "new");
    True("keeps settings", Read(folder / "settings.ini") == "mine");
    True("old files wait aside", Read(folder / "mdpp.exe.mdpp-old") == "old app");
    FinishEarlier(folder);
    True("and go at the next start", !fs::exists(folder / "mdpp.exe.mdpp-old") && !fs::exists(folder / "mdpp_update") && Read(folder / "mdpp.exe") == "new app");

    fresh();
    FinishEarlier(folder); // As if the PC had lost power right after unpacking.
    True("finishes an interrupted one", Read(folder / "mdpp.exe") == "new app" && !fs::exists(folder / "mdpp_update"));

    fresh();
    fs::remove(folder / "mdpp_update" / "ready"); // Lost power while unpacking.
    FinishEarlier(folder);
    True("leaves an incomplete one out", Read(folder / "mdpp.exe") == "old app" && !fs::exists(folder / "mdpp_update"));

    fresh();
    {
        // Open without sharing: neither renamed nor replaced.
        const HANDLE locked = CreateFileW((folder / "tool.exe").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        True("fails when a file is locked", !PutInPlace(folder));
        True("and changes nothing", Read(folder / "mdpp.exe") == "old app" && Read(folder / "tool.exe") == "old tool" && !fs::exists(folder / "licenses" / "a.txt"));
        CloseHandle(locked);
    }
    fs::remove_all(folder);
}

} // namespace

int main() {
    Lists();
    Signatures();
    Placing();
    std::puts(failures ? "" : "All passed");
    return failures ? 1 : 0;
}
