// Pictures from the clipboard. Not from the user's: this runs in a window station of its own,
// and each of those has its own clipboard.
#include <windows.h>

#include <objbase.h>
#include <shlobj.h>

#include <cstdio>
#include <string>

#include "../src/platform/clipboard_picture.h"

using namespace mdpp::platform;

namespace {
int failures = 0;

void Check(const char* name, bool good) {
    if (good) return;
    ++failures;
    std::printf("FAIL %s\n", name);
}

HGLOBAL Memory(const void* bytes, std::size_t size) {
    const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    std::memcpy(GlobalLock(memory), bytes, size);
    GlobalUnlock(memory);
    return memory;
}

void Put(HWND window, UINT format, HGLOBAL memory) {
    if (!OpenClipboard(window)) return Check("the clipboard opens", false);
    EmptyClipboard();
    SetClipboardData(format, memory);
    CloseClipboard();
}
} // namespace

int main() {
    const HWINSTA before = GetProcessWindowStation(), station = CreateWindowStationW(nullptr, 0, WINSTA_ALL_ACCESS, nullptr);
    if (!station || station == before || !SetProcessWindowStation(station)) return std::puts("No window station of its own; nothing was tested."), 1;
    const HDESK desktop = CreateDesktopW(L"clipboard test", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) return std::puts("No desktop there; nothing was tested."), 1;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);

    Check("nothing there", ClipboardPictures(window).empty());
    struct {
        BITMAPINFOHEADER head{sizeof(BITMAPINFOHEADER), 3, 2, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        DWORD pixels[6] = {0x0000FF, 0x00FF00, 0xFF0000, 0, 0xFFFFFF, 0x808080};
    } screenshot;
    Put(window, CF_DIB, Memory(&screenshot, sizeof screenshot));
    auto pictures = ClipboardPictures(window);
    Check("a screenshot becomes a PNG", pictures.size() == 1 && pictures[0].name == L"picture.png" && pictures[0].bytes.starts_with("\x89PNG\r\n") && pictures[0].bytes.substr(12, 4) == "IHDR" && pictures[0].bytes[19] == 3 && pictures[0].bytes[23] == 2);
    Check("whole", !pictures.empty() && pictures[0].bytes.substr(pictures[0].bytes.size() - 8, 4) == "IEND");
    const std::string png = pictures.empty() ? "\x89PNG" : pictures[0].bytes;
    Put(window, RegisterClipboardFormatW(L"PNG"), Memory(png.data(), png.size()));
    pictures = ClipboardPictures(window);
    Check("a PNG stays as it is", pictures.size() == 1 && pictures[0].bytes.substr(0, png.size()) == png);
    Put(window, CF_UNICODETEXT, Memory(L"words", 12));
    Check("text is no picture", ClipboardPictures(window).empty());

    wchar_t folder[MAX_PATH], file[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    swprintf_s(file, L"%smdpp clipboard %lu.png", folder, GetCurrentProcessId());
    FILE* out = nullptr;
    if (_wfopen_s(&out, file, L"wb") == 0 && out) std::fwrite(png.data(), 1, png.size(), out), std::fclose(out);
    std::wstring list(reinterpret_cast<const wchar_t*>("\0"), 0);
    list.append(file).append(1, L'\0').append(L"C:\\no picture.txt").append(2, L'\0');
    std::string drop(sizeof(DROPFILES), '\0');
    reinterpret_cast<DROPFILES*>(drop.data())->pFiles = sizeof(DROPFILES);
    reinterpret_cast<DROPFILES*>(drop.data())->fWide = TRUE;
    drop.append(reinterpret_cast<const char*>(list.data()), list.size() * sizeof(wchar_t));
    Put(window, CF_HDROP, Memory(drop.data(), drop.size()));
    pictures = ClipboardPictures(window);
    Check("copied files, only the pictures", pictures.size() == 1 && pictures[0].bytes == png && pictures[0].name.starts_with(L"mdpp clipboard"));
    DeleteFileW(file);

    DestroyWindow(window);
    CoUninitialize();
    std::puts(failures ? "FAILED" : "All passed");
    return failures != 0;
}
