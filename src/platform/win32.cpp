#include "win32.h"

#include <shlobj.h>

#include <filesystem>

namespace mdpp::platform {
namespace {

std::filesystem::path PortableFolder() {
    std::wstring own(MAX_PATH, L'\0');
    DWORD length = 0;
    while ((length = GetModuleFileNameW(nullptr, own.data(), static_cast<DWORD>(own.size()))) == own.size()) own.resize(own.size() * 2);
    own.resize(length);
    const auto folder = std::filesystem::path(own).parent_path() / kPortableData;
    std::error_code error;
    return std::filesystem::is_directory(folder, error) ? folder : std::filesystem::path();
}

std::wstring DataFolder(const KNOWNFOLDERID& id) {
    std::filesystem::path folder;
    wchar_t redirected[MAX_PATH] = {};
    const DWORD length = GetEnvironmentVariableW(L"MDPP_DATA_DIR", redirected, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        folder = redirected;
    } else if (const auto portable = PortableFolder(); !portable.empty()) {
        folder = portable;
    } else {
        PWSTR known = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &known))) folder = known;
        CoTaskMemFree(known);
        folder /= L"MD++";
    }
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    return folder.wstring();
}

} // namespace

std::string ToUtf8(std::wstring_view text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring ToWide(std::string_view utf8) {
    if (utf8.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring out(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), size);
    return out;
}

std::wstring ErrorText(DWORD error) {
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0,
        reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring text(buffer ? buffer : L"", length);
    LocalFree(buffer);
    while (!text.empty() && iswspace(text.back())) text.pop_back();
    return text;
}

std::wstring RoamingFolder() { return DataFolder(FOLDERID_RoamingAppData); }
std::wstring LocalFolder() { return DataFolder(FOLDERID_LocalAppData); }

void ShowInExplorer(const std::wstring& path) {
    if (const PIDLIST_ABSOLUTE item = ILCreateFromPathW(path.c_str())) {
        SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
        ILFree(item);
    }
}

void CopyText(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* to = GlobalLock(memory)) {
            memcpy(to, text.c_str(), bytes);
            GlobalUnlock(memory);
        }
        if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
    }
    CloseClipboard();
}

} // namespace mdpp::platform
