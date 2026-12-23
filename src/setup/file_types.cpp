#include "file_types.h"

#include <shlobj.h>
#include <shlwapi.h>

#include <algorithm>
#include <array>

#include "registry.h"

namespace mdpp::setup {
namespace {

constexpr wchar_t kType[] = L"MDPlusPlus.Document"; // Registered as something Windows can open.
constexpr wchar_t kAbilities[] = L"MDPlusPlus\\Capabilities", kAssociations[] = L"MDPlusPlus\\Capabilities\\FileAssociations";
constexpr wchar_t kBefore[] = L"MDPlusPlus\\Types"; // Each type that MD++ took, with what it was before.
constexpr wchar_t kProgram[] = L"Classes\\Applications\\mdpp.exe";
const std::wstring kClasses = L"Classes\\";

bool IsUsual(const Places& places) { return places.root == HKEY_CURRENT_USER && places.software == L"Software"; }

void Offer(const std::wstring& extension, const Registry& registry) {
    registry.Set(kClasses + extension + L"\\OpenWithProgids", kType, L"");
    registry.Set(kAssociations, extension.c_str(), kType);
}

} // namespace

std::span<const FileKind> FileKinds() {
    static const std::vector<FileKind> kinds = {
        {L"Markdown Plus", {L".mdp"}},
        {L"Markdown", {L".md", L".markdown"}},
        {L"Plain text", {L".txt"}},
        {L"Logs", {L".log"}},
        {L"BBCode", {L".bbcode"}},
        {L"Textile", {L".textile"}},
        {L"MediaWiki", {L".wiki", L".mediawiki"}},
        {L"reStructuredText", {L".rst"}},
        {L"Rich Text", {L".rtf"}},
        {L"Word, OpenOffice", {L".docx", L".odt"}},
        {L"Web pages", {L".html", L".htm"}},
        {L"Settings", {L".ini", L".cfg", L".conf", L".toml", L".yaml", L".yml"}},
        {L"Data", {L".json", L".xml", L".csv"}},
        {L"Code", {L".c", L".h", L".cpp", L".hpp", L".cs", L".java", L".rs", L".go", L".lua", L".css", L".sql"}}, // None that a double-click runs.
    };
    return kinds;
}

void Register(const std::filesystem::path& app, const Places& places) {
    const Registry registry(places);
    const std::wstring open = L"\"" + app.wstring() + L"\" \"%1\"";
    registry.Set(kClasses + kType, nullptr, L"MD++ document");
    registry.Set(kClasses + kType + L"\\DefaultIcon", nullptr, L"\"" + app.wstring() + L"\",-2") /* IDI_DOCUMENT */;
    registry.Set(kClasses + kType + L"\\shell\\open\\command", nullptr, open);
    registry.Set(std::wstring(kProgram) + L"\\shell\\open\\command", nullptr, open);
    registry.Set(kProgram, L"FriendlyAppName", L"MD++");
    registry.Set(kAbilities, L"ApplicationName", L"MD++");
    registry.Set(kAbilities, L"ApplicationDescription", L"Write and read MDP, Markdown and other text");
    registry.Set(L"RegisteredApplications", L"MD++", registry.Path(kAbilities));
}

void OfferAll(const Places& places) {
    for (const FileKind& kind : FileKinds()) {
        for (const wchar_t* extension : kind.extensions) Offer(extension, Registry(places));
    }
}

void Unregister(const Places& places) {
    const Registry registry(places);
    std::vector<std::wstring> all = Taken(places);
    for (const FileKind& kind : FileKinds()) all.insert(all.end(), kind.extensions.begin(), kind.extensions.end());
    for (const std::wstring& extension : all) GiveBack(extension, places);
    registry.Drop(kClasses + kType);
    registry.Drop(kProgram);
    registry.Drop(L"RegisteredApplications", L"MD++");
    registry.Drop(L"MDPlusPlus");
}

void Take(const std::wstring& extension, const Places& places) {
    const Registry registry(places);
    Offer(extension, registry);
    if (extension == L".mdp") registry.Set(kClasses + extension, L"PerceivedType", L"text");
    if (const std::wstring now = registry.Get(kClasses + extension, nullptr); now != kType) registry.Set(kBefore, extension.c_str(), now);
    registry.Set(kClasses + extension, nullptr, kType);
}

void GiveBack(const std::wstring& extension, const Places& places) {
    const Registry registry(places);
    const std::wstring before = registry.Get(kBefore, extension.c_str());
    registry.Drop(kBefore, extension.c_str());
    registry.Drop(kAssociations, extension.c_str());
    registry.Drop(kClasses + extension + L"\\OpenWithProgids", kType);
    if (registry.Get(kClasses + extension, nullptr) == kType) { // Or another app has it by now.
        if (before.empty()) registry.Drop(kClasses + extension, nullptr);
        else registry.Set(kClasses + extension, nullptr, before);
    }
    if (extension == L".mdp") registry.Drop(kClasses + extension, L"PerceivedType");
    registry.Tidy(kClasses + extension + L"\\OpenWithProgids");
    registry.Tidy(kClasses + extension);
}

std::vector<std::wstring> Taken(const Places& places) {
    std::vector<std::wstring> taken;
    HKEY key = nullptr;
    if (RegOpenKeyExW(places.root, Registry(places).Path(kBefore).c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) return taken;
    for (DWORD i = 0;; ++i) {
        wchar_t name[256];
        DWORD size = ARRAYSIZE(name);
        const LSTATUS status = RegEnumValueW(key, i, name, &size, nullptr, nullptr, nullptr, nullptr);
        if (status == ERROR_MORE_DATA) continue; // Not one of ours.
        if (status != ERROR_SUCCESS) break;
        if (name[0] == L'.') taken.push_back(name);
    }
    RegCloseKey(key);
    return taken;
}

bool OpensHere(const std::wstring& extension, const Places& places) {
    if (IsUsual(places)) { // Windows itself knows best, the user's own choices included.
        wchar_t type[256] = {};
        DWORD size = ARRAYSIZE(type);
        if (FAILED(AssocQueryStringW(ASSOCF_NOTRUNCATE, ASSOCSTR_PROGID, extension.c_str(), nullptr, type, &size))) return false;
        return _wcsicmp(type, kType) == 0 || _wcsicmp(type, L"Applications\\mdpp.exe") == 0;
    }
    const Registry registry(places);
    const std::wstring chosen = registry.Get(L"Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\" + extension + L"\\UserChoice", L"ProgId");
    return (chosen.empty() ? registry.Get(kClasses + extension, nullptr) : chosen) == kType;
}

std::vector<std::wstring> ReadExtensions(std::wstring_view text) {
    static constexpr std::array<std::wstring_view, 22> kRun = {L".exe", L".com", L".bat", L".cmd", L".lnk", L".url", L".dll", L".sys", L".msi", L".msp", L".scr", L".pif",
                                                             L".cpl", L".msc", L".reg", L".vbs", L".wsf", L".hta", L".appx", L".msix", L".drv", L".ocx"};
    constexpr std::size_t kLongest = 32, kMost = 100;
    std::vector<std::wstring> found;
    for (std::size_t at = 0; at < text.size() && found.size() < kMost;) {
        const std::size_t begin = text.find_first_not_of(L" ,;\t\r\n", at);
        if (begin == std::wstring_view::npos) break;
        at = std::min(text.find_first_of(L" ,;\t\r\n", begin), text.size());
        std::wstring_view word = text.substr(begin, at - begin);
        while (!word.empty() && (word[0] == L'*' || word[0] == L'.')) word.remove_prefix(1);
        std::wstring extension = L"." + std::wstring(word);
        for (wchar_t& c : extension) c = c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c;
        const bool plain = std::ranges::all_of(word, [](wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'-' || c == L'+'; });
        if (word.empty() || word.size() > kLongest || !plain || std::ranges::find(kRun, extension) != kRun.end() || std::ranges::find(found, extension) != found.end()) continue;
        found.push_back(std::move(extension));
    }
    return found;
}

} // namespace mdpp::setup
