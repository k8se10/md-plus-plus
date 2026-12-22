// Which other markup formats the app converts, and the dialogs to pick files.
#pragma once

#include <windows.h>

#include <shobjidl.h>

#include <optional>
#include <string>

#include "../convert/formats.h"

namespace mdpp::ui {

// By file extension; nothing for Markdown, MDP and other files.
std::optional<convert::Format> FormatOf(const std::wstring& path);
std::wstring FormatName(convert::Format format);
std::wstring FormatExtension(convert::Format format); // With its dot.

struct ExportTarget {
    std::wstring path;
    convert::Format format;
};
// Fills a Save As dialog with every format, starting with the document's own.
void OfferFormats(IFileSaveDialog& dialog, const std::wstring& name, bool isNew);
std::optional<std::wstring> PickImport(HWND owner);
std::optional<std::wstring> PickAttachment(HWND owner);
std::optional<std::wstring> PickSaveName(HWND owner, const std::wstring& name);
std::optional<ExportTarget> PickExport(HWND owner, const std::wstring& name);

} // namespace mdpp::ui
