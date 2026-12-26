// Small RAII and string helpers shared by the Windows-only modules.
#pragma once

#include <windows.h>

#include <memory>
#include <string>
#include <string_view>

namespace mdpp::platform {

struct HandleCloser {
    using pointer = HANDLE;
    void operator()(HANDLE h) const {
        if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
    }
};
using UniqueHandle = std::unique_ptr<void, HandleCloser>;

struct MemoryDcDeleter {
    void operator()(HDC dc) const { DeleteDC(dc); }
};
using UniqueMemoryDc = std::unique_ptr<std::remove_pointer_t<HDC>, MemoryDcDeleter>;

struct GdiDeleter {
    void operator()(HGDIOBJ object) const { DeleteObject(object); }
};
template <typename T>
using UniqueGdi = std::unique_ptr<std::remove_pointer_t<T>, GdiDeleter>;

std::string ToUtf8(std::wstring_view text);
std::wstring ToWide(std::string_view utf8);

// Text for the last (or given) Windows error, without a trailing newline.
std::wstring ErrorText(DWORD error = GetLastError());

void CopyText(HWND owner, const std::wstring& text); // To the clipboard.
void ShowInExplorer(const std::wstring& path);       // Selected in its folder. Needs COM.

// %APPDATA%\MD++ and %LOCALAPPDATA%\MD++, created on first use. A portable copy has
// this folder beside the app and keeps everything there instead. Tests redirect
// both with the MDPP_DATA_DIR variable.
inline constexpr wchar_t kPortableData[] = L"data";
std::wstring RoamingFolder();
std::wstring LocalFolder();

} // namespace mdpp::platform
