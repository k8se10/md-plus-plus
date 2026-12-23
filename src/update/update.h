// Finds, checks and installs new versions, the way MW32011NCP does it. See README.md.
// No UI: everything here may run on any thread.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace mdpp::update {

struct Offer {
    int version = 0;
    bool required = false; // Fixes something critical in the version asking.
};
struct Versions {
    std::string yours; // "Latest", "LTS" and so on; empty if the list does not say.
    std::optional<Offer> offer;
};
std::optional<Versions> ReadVersions(std::string_view json, int current); // versions.json. Empty: unreadable.

struct Package {
    std::string url, signatureUrl, sha256;
    std::uint64_t size = 0;
};
std::optional<Package> ReadRelease(std::string_view json, int version); // From GitHub. Empty: nothing usable and signed.

bool SignatureFits(std::string_view sha256, std::string_view signature, std::string_view publicKey); // Raw bytes, all three.

// What a check found out, or why it could not. Uses the network.
struct Result {
    std::optional<Versions> versions;
    std::wstring problem;
};
Result Check(int current);

// Downloads a version, checks it and puts it in place of the files in folder.
// Returns what went wrong, or nothing. The new version runs at the next start.
std::wstring Install(int version, const std::filesystem::path& folder, const std::function<void(int percent)>& progress);

// The last step of Install, on files already unpacked and marked ready.
bool PutInPlace(const std::filesystem::path& folder);
std::filesystem::path StagedFolder(const std::filesystem::path& folder);
void MarkReady(const std::filesystem::path& folder);

// The installer carries the app's files. to must exist.
bool UnpackSetup(const std::filesystem::path& setup, const std::filesystem::path& to);
bool Unpack(const std::filesystem::path& zip, const std::filesystem::path& to);
bool IsApp(const std::filesystem::path& file, int version); // mdpp.exe for this processor type, in that version.
// Over HTTPS only. progress may be empty.
bool Save(const std::wstring& url, const std::filesystem::path& to, std::uint64_t most, const std::function<void(std::uint64_t bytes)>& progress);

// Call first thing at every start: ends an installation that was cut off, and
// deletes what the last one replaced.
void FinishEarlier(const std::filesystem::path& folder);

} // namespace mdpp::update
