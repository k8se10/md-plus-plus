#include "text_file.h"

#include <windows.h>

#include <aclapi.h>

#include "../platform/win32.h"

#include <algorithm>
#include <climits>
#include <cstring>

namespace mdpp::editor {
namespace {

using platform::ErrorText;
using platform::UniqueHandle;

constexpr std::string_view kUtf8Bom = "\xEF\xBB\xBF";
constexpr std::string_view kUtf16LeBom = "\xFF\xFE";
constexpr std::string_view kUtf16BeBom = "\xFE\xFF";
constexpr DWORD kIoChunk = 16 * 1024 * 1024;

bool IsValidUtf8(std::string_view s) {
    const auto* p = reinterpret_cast<const unsigned char*>(s.data());
    const auto* end = p + s.size();
    while (p < end) {
        // Eight ASCII bytes at a time: this runs over whole large files.
        while (end - p >= 8) {
            unsigned long long block;
            std::memcpy(&block, p, 8);
            if (block & 0x8080808080808080ull) break;
            p += 8;
        }
        if (p >= end) break;
        const unsigned char c = *p;
        if (c < 0x80) {
            ++p;
            continue;
        }
        int extra;
        unsigned minimum, value;
        if (c >= 0xC2 && c <= 0xDF) extra = 1, minimum = 0x80, value = c & 0x1F;
        else if (c >= 0xE0 && c <= 0xEF) extra = 2, minimum = 0x800, value = c & 0x0F;
        else if (c >= 0xF0 && c <= 0xF4) extra = 3, minimum = 0x10000, value = c & 0x07;
        else return false;
        if (end - p <= extra) return false;
        for (int i = 1; i <= extra; ++i) {
            if ((p[i] & 0xC0) != 0x80) return false;
            value = value << 6 | (p[i] & 0x3F);
        }
        if (value < minimum || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) return false;
        p += extra + 1;
    }
    return true;
}

void SwapBytes(std::wstring& text) {
    for (wchar_t& c : text) c = static_cast<wchar_t>(_byteswap_ushort(c));
}

// Converts piecewise because the Windows functions take int lengths.
std::wstring Widen(std::string_view text, unsigned codePage) {
    if (text.empty()) return {};
    if (text.size() > INT_MAX) return {};
    const int size = MultiByteToWideChar(codePage, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(size, L'\0');
    MultiByteToWideChar(codePage, 0, text.data(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

std::optional<std::string> Narrow(std::wstring_view text, unsigned codePage) {
    if (text.empty()) return std::string{};
    if (text.size() > INT_MAX) return std::nullopt;
    const bool utf = codePage == CP_UTF8 || codePage == 54936;
    BOOL replaced = FALSE;
    const DWORD flags = utf ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS;
    BOOL* const report = utf ? nullptr : &replaced;
    const int size = WideCharToMultiByte(codePage, flags, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, report);
    if (size == 0 || replaced) return std::nullopt;
    std::string out(size, '\0');
    WideCharToMultiByte(codePage, flags, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

// Text without a mark: many zero bytes on one side means UTF-16.
std::optional<Encoding> GuessUtf16(std::string_view bytes) {
    if (bytes.size() < 4 || bytes.size() % 2 != 0) return std::nullopt;
    const std::size_t sample = std::min<std::size_t>(bytes.size(), 4096) & ~std::size_t{1};
    std::size_t zeros[2] = {};
    for (std::size_t i = 0; i < sample; ++i) {
        if (bytes[i] == '\0') ++zeros[i % 2];
    }
    const std::size_t half = sample / 2;
    if (zeros[1] * 10 > half * 7 && zeros[0] * 20 < half) return Encoding::Utf16Le;
    if (zeros[0] * 10 > half * 7 && zeros[1] * 20 < half) return Encoding::Utf16Be;
    return std::nullopt;
}

void DetectLineEnding(std::string_view text, TextFormat& format) {
    std::size_t crlf = 0, lf = 0, cr = 0;
    for (std::size_t i = 0; (i = text.find_first_of("\r\n", i)) != std::string_view::npos; ++i) {
        if (text[i] == '\n') ++lf;
        else if (i + 1 < text.size() && text[i + 1] == '\n') ++crlf, ++i;
        else ++cr;
    }
    format.mixedLineEndings = (crlf > 0) + (lf > 0) + (cr > 0) > 1;
    if (crlf + lf + cr == 0) return; // Keep the default.
    format.lineEnding = crlf >= lf && crlf >= cr ? LineEnding::CrLf : lf >= cr ? LineEnding::Lf : LineEnding::Cr;
}

} // namespace

DecodedText Decode(std::string_view bytes, const std::optional<TextFormat>& forced) {
    DecodedText out;
    TextFormat& format = out.format;
    if (forced) {
        format = *forced;
        if (format.encoding == Encoding::Utf8Bom && !bytes.starts_with(kUtf8Bom)) format.encoding = Encoding::Utf8;
        else if (format.encoding == Encoding::Utf8 && bytes.starts_with(kUtf8Bom)) format.encoding = Encoding::Utf8Bom;
        format.bom = (format.encoding == Encoding::Utf16Le && bytes.starts_with(kUtf16LeBom)) ||
                     (format.encoding == Encoding::Utf16Be && bytes.starts_with(kUtf16BeBom));
    } else if (bytes.starts_with(kUtf8Bom)) {
        format.encoding = Encoding::Utf8Bom;
    } else if (bytes.starts_with(kUtf16LeBom) && bytes.size() % 2 == 0) {
        format.encoding = Encoding::Utf16Le;
        format.bom = true;
    } else if (bytes.starts_with(kUtf16BeBom) && bytes.size() % 2 == 0) {
        format.encoding = Encoding::Utf16Be;
        format.bom = true;
    } else if (const auto utf16 = GuessUtf16(bytes)) {
        format.encoding = *utf16;
    } else if (!IsValidUtf8(bytes)) {
        format.encoding = Encoding::Ansi;
        format.codePage = GetACP() == CP_UTF8 ? 1252 : GetACP();
    }

    switch (format.encoding) {
    case Encoding::Utf8:
    case Encoding::Utf8Bom: {
        const std::string_view body = bytes.substr(format.encoding == Encoding::Utf8Bom ? kUtf8Bom.size() : 0);
        out.utf8 = body;
        out.exact = IsValidUtf8(body);
        break;
    }
    case Encoding::Utf16Le:
    case Encoding::Utf16Be: {
        const std::string_view body = bytes.substr(format.bom ? 2 : 0);
        std::wstring wide(body.size() / 2, L'\0');
        std::memcpy(wide.data(), body.data(), wide.size() * 2);
        if (format.encoding == Encoding::Utf16Be) SwapBytes(wide);
        auto strict = Narrow(wide, CP_UTF8);
        out.exact = strict.has_value() && body.size() % 2 == 0;
        out.utf8 = strict ? std::move(*strict) : platform::ToUtf8(wide);
        break;
    }
    case Encoding::Ansi: {
        const std::wstring wide = Widen(bytes, format.codePage);
        out.utf8 = platform::ToUtf8(wide);
        const auto back = Narrow(wide, format.codePage);
        out.exact = back && *back == bytes;
        break;
    }
    }
    DetectLineEnding(out.utf8, format);
    return out;
}

std::optional<std::string> Encode(std::string_view utf8, const TextFormat& format) {
    switch (format.encoding) {
    case Encoding::Utf8:
        return std::string(utf8);
    case Encoding::Utf8Bom:
        return std::string(kUtf8Bom).append(utf8);
    case Encoding::Utf16Le:
    case Encoding::Utf16Be: {
        if (utf8.size() > INT_MAX) return std::nullopt;
        std::wstring wide = platform::ToWide(utf8);
        const bool big = format.encoding == Encoding::Utf16Be;
        if (big) SwapBytes(wide);
        std::string out;
        if (format.bom) out = big ? kUtf16BeBom : kUtf16LeBom;
        out.append(reinterpret_cast<const char*>(wide.data()), wide.size() * 2);
        return out;
    }
    case Encoding::Ansi:
        return Narrow(Widen(utf8, CP_UTF8), format.codePage);
    }
    return std::nullopt;
}

std::wstring DescribeEncoding(const TextFormat& format) {
    switch (format.encoding) {
    case Encoding::Utf8: return L"UTF-8";
    case Encoding::Utf8Bom: return L"UTF-8 with BOM";
    case Encoding::Utf16Le: return L"UTF-16 LE";
    case Encoding::Utf16Be: return L"UTF-16 BE";
    case Encoding::Ansi: return L"ANSI (" + std::to_wstring(format.codePage) + L")";
    }
    return {};
}

std::wstring DescribeLineEnding(const TextFormat& format) {
    if (format.mixedLineEndings) return L"Mixed line endings";
    return format.lineEnding == LineEnding::CrLf ? L"Windows (CRLF)" : format.lineEnding == LineEnding::Lf ? L"Unix (LF)" : L"Mac (CR)";
}

FileStamp StampOf(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return {};
    return {static_cast<unsigned long long>(data.nFileSizeHigh) << 32 | data.nFileSizeLow,
            static_cast<unsigned long long>(data.ftLastWriteTime.dwHighDateTime) << 32 | data.ftLastWriteTime.dwLowDateTime, true};
}

ReadResult ReadWholeFile(const std::wstring& path) {
    ReadResult result;
    const UniqueHandle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                        OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    LARGE_INTEGER size{};
    if (file.get() == INVALID_HANDLE_VALUE || !GetFileSizeEx(file.get(), &size)) {
        result.error = ErrorText();
        return result;
    }
    // The stamp is taken first: a write during the read then counts as a change.
    result.stamp = StampOf(path);
    if (size.QuadPart > INT_MAX) {
        result.error = L"Files over 2 GB are not supported.";
        return result;
    }
    result.bytes.resize(static_cast<std::size_t>(size.QuadPart));
    std::size_t done = 0;
    while (done < result.bytes.size()) {
        DWORD got = 0;
        const DWORD want = static_cast<DWORD>(std::min<std::size_t>(kIoChunk, result.bytes.size() - done));
        if (!ReadFile(file.get(), result.bytes.data() + done, want, &got, nullptr)) {
            result.error = ErrorText();
            return result;
        }
        if (got == 0) break; // The file shrank while we were reading.
        done += got;
    }
    result.bytes.resize(done);
    return result;
}

namespace {

// Gives a new file what belongs to the one it will replace: permissions,
// attributes, creation time and small extra streams, such as the mark Windows
// puts on downloads. True if there is no old file.
bool CopyFileTraits(const std::wstring& from, const std::wstring& to) {
    WIN32_FILE_ATTRIBUTE_DATA old{};
    if (!GetFileAttributesExW(from.c_str(), GetFileExInfoStandard, &old)) return GetLastError() == ERROR_FILE_NOT_FOUND;

    PACL permissions = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(from.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &permissions, nullptr, &descriptor) == ERROR_SUCCESS) {
        SECURITY_DESCRIPTOR_CONTROL control = 0;
        DWORD revision = 0;
        GetSecurityDescriptorControl(descriptor, &control, &revision);
        const SECURITY_INFORMATION what =
            DACL_SECURITY_INFORMATION | (control & SE_DACL_PROTECTED ? PROTECTED_DACL_SECURITY_INFORMATION : UNPROTECTED_DACL_SECURITY_INFORMATION);
        std::wstring name = to;
        const DWORD result = SetNamedSecurityInfoW(name.data(), SE_FILE_OBJECT, what, nullptr, nullptr, permissions, nullptr);
        LocalFree(descriptor);
        // Some network and removable drives have no permissions to keep.
        if (result != ERROR_SUCCESS && result != ERROR_NOT_SUPPORTED && result != ERROR_INVALID_FUNCTION) return false;
    }

    constexpr LONGLONG kLargestStream = 1024 * 1024;
    WIN32_FIND_STREAM_DATA stream;
    const HANDLE search = FindFirstStreamW(from.c_str(), FindStreamInfoStandard, &stream, 0);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = stream.cStreamName; // ":name:$DATA"; the text itself is "::$DATA".
            if (name.starts_with(L"::") || stream.StreamSize.QuadPart > kLargestStream) continue;
            const ReadResult content = ReadWholeFile(from + name);
            const UniqueHandle copy(CreateFileW((to + name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr));
            DWORD wrote = 0;
            if (content.error.empty() && copy.get() != INVALID_HANDLE_VALUE) {
                WriteFile(copy.get(), content.bytes.data(), static_cast<DWORD>(content.bytes.size()), &wrote, nullptr);
            }
        } while (FindNextStreamW(search, &stream));
        FindClose(search);
    }

    {
        const UniqueHandle file(CreateFileW(to.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
        if (file.get() != INVALID_HANDLE_VALUE) SetFileTime(file.get(), &old.ftCreationTime, nullptr, nullptr);
    }
    SetFileAttributesW(to.c_str(), old.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED));
    return true;
}

} // namespace

std::wstring WriteFileAtomically(const std::wstring& path, std::string_view bytes) {
    // Follow links, so that saving does not replace a link with a plain file.
    std::wstring target = path;
    {
        const UniqueHandle existing(CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                                OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        if (existing.get() != INVALID_HANDLE_VALUE) {
            const DWORD attributes = GetFileAttributesW(path.c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES && attributes & FILE_ATTRIBUTE_READONLY) return L"The file is read-only.";
            if (attributes != INVALID_FILE_ATTRIBUTES && attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                wchar_t resolved[32768];
                const DWORD length = GetFinalPathNameByHandleW(existing.get(), resolved, ARRAYSIZE(resolved), 0);
                if (length > 0 && length < ARRAYSIZE(resolved)) target = resolved;
            }
        }
    }
    const std::wstring temporary = target + L".mdpp-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::wstring error;
    {
        const UniqueHandle file(CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (file.get() == INVALID_HANDLE_VALUE) return ErrorText();
        for (std::size_t done = 0; done < bytes.size() && error.empty();) {
            DWORD wrote = 0;
            const DWORD want = static_cast<DWORD>(std::min<std::size_t>(kIoChunk, bytes.size() - done));
            if (!WriteFile(file.get(), bytes.data() + done, want, &wrote, nullptr) || wrote == 0) error = ErrorText();
            done += wrote;
        }
        if (error.empty() && !FlushFileBuffers(file.get())) error = ErrorText();
    }
    if (error.empty()) {
        // Not ReplaceFile: it moves the old file away first, so being killed
        // halfway leaves no file at all. One rename has no such moment.
        if (!CopyFileTraits(target, temporary)) error = L"Its permissions could not be kept.";
        else if (MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return {};
        else error = ErrorText();
    }
    DeleteFileW(temporary.c_str());
    return error;
}

} // namespace mdpp::editor
