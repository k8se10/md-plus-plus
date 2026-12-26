#include "clipboard_picture.h"

#include <objidl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <filesystem>

#include "../editor/text_file.h"

namespace mdpp::platform {
namespace {

using Microsoft::WRL::ComPtr;

constexpr std::size_t kLargest = 100 * 1024 * 1024; // Of a file. What is packed may have less.

struct Clipboard {
    explicit Clipboard(HWND owner) : open(OpenClipboard(owner) != FALSE) {}
    ~Clipboard() { if (open) CloseClipboard(); }
    Clipboard(const Clipboard&) = delete;
    Clipboard& operator=(const Clipboard&) = delete;
    bool open;
};

std::string Bytes(HANDLE memory) {
    const SIZE_T size = memory ? GlobalSize(memory) : 0;
    const void* const at = size ? GlobalLock(memory) : nullptr;
    if (!at) return {};
    std::string bytes(static_cast<const char*>(at), size);
    GlobalUnlock(memory);
    return bytes;
}

std::string Png(HBITMAP bitmap) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmap> source;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (!bitmap || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) || FAILED(factory->CreateBitmapFromHBITMAP(bitmap, nullptr, WICBitmapIgnoreAlpha, &source)) ||
        FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) || FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) || FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) || FAILED(frame->WriteSource(source.Get(), nullptr)) || FAILED(frame->Commit()) || FAILED(encoder->Commit())) {
        return {};
    }
    STATSTG size{};
    HGLOBAL memory = nullptr;
    if (FAILED(stream->Stat(&size, STATFLAG_NONAME)) || FAILED(GetHGlobalFromStream(stream.Get(), &memory))) return {};
    std::string bytes = Bytes(memory);
    bytes.resize(std::min(bytes.size(), static_cast<std::size_t>(size.cbSize.QuadPart))); // The memory is a little larger.
    return bytes;
}

} // namespace

bool IsPictureFile(const std::wstring& path) { return PathMatchSpecW(path.c_str(), L"*.png;*.jpg;*.jpeg;*.gif;*.webp;*.svg;*.avif") != FALSE; }

std::vector<Picture> ClipboardPictures(HWND owner) {
    std::vector<Picture> pictures;
    if (IsClipboardFormatAvailable(CF_UNICODETEXT)) return pictures;
    const Clipboard clipboard(owner);
    if (!clipboard.open) return pictures;
    if (const auto drop = static_cast<HDROP>(GetClipboardData(CF_HDROP))) {
        for (UINT i = 0, count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0); i < count; ++i) {
            std::wstring path(DragQueryFileW(drop, i, nullptr, 0), L'\0');
            DragQueryFileW(drop, i, path.data(), static_cast<UINT>(path.size()) + 1);
            if (!IsPictureFile(path) || editor::StampOf(path).size > kLargest) continue;
            editor::ReadResult file = editor::ReadWholeFile(path);
            if (file.error.empty()) pictures.push_back({std::move(file.bytes), std::filesystem::path(path).filename().wstring()});
        }
        return pictures;
    }
    // Browsers and others give it as they have it, with what is see-through.
    std::string bytes = Bytes(GetClipboardData(RegisterClipboardFormatW(L"PNG")));
    if (!bytes.starts_with("\x89PNG")) bytes = Png(static_cast<HBITMAP>(GetClipboardData(CF_BITMAP))); // Windows makes one of any picture there.
    if (!bytes.empty()) pictures.push_back({std::move(bytes), L"picture.png"});
    return pictures;
}

} // namespace mdpp::platform
