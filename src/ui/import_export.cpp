#include "import_export.h"

#include <shobjidl.h>
#include <shlwapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <vector>

namespace mdpp::ui {
namespace {

using convert::Format;
using Microsoft::WRL::ComPtr;

struct Known {
    Format format;
    const wchar_t* name;
    const wchar_t* pattern; // The first one is used for new files.
};
constexpr Known kKnown[] = {
    {Format::Docx, L"Word", L"*.docx;*.docm;*.dotx;*.dotm"},
    {Format::Odt, L"OpenOffice", L"*.odt;*.ott"},
    {Format::Html, L"HTML", L"*.html;*.htm;*.xhtml"},
    {Format::BBCode, L"BBCode", L"*.bbcode;*.bb"},
    {Format::Textile, L"Textile", L"*.textile"},
    {Format::MediaWiki, L"MediaWiki", L"*.wiki;*.mediawiki"},
    {Format::ReStructuredText, L"reStructuredText", L"*.rst;*.rest"},
    {Format::Rtf, L"Rich Text (RTF)", L"*.rtf"},
    {Format::Xml, L"XML", L"*.xml"},
    {Format::PlainText, L"Plain text", L"*.txt"},
};

const Known* Find(const std::wstring& path) {
    const std::wstring name = std::filesystem::path(path).filename().wstring();
    const auto found = std::ranges::find_if(kKnown, [&](const Known& each) { return PathMatchSpecW(name.c_str(), each.pattern); });
    return found == std::end(kKnown) ? nullptr : &*found;
}

std::optional<std::wstring> Pick(HWND owner, IFileDialog& dialog) {
    ComPtr<IShellItem> item;
    PWSTR chosen = nullptr;
    if (dialog.Show(owner) != S_OK || FAILED(dialog.GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &chosen))) return std::nullopt;
    const std::wstring path = chosen;
    CoTaskMemFree(chosen);
    return path;
}

} // namespace

std::optional<Format> FormatOf(const std::wstring& path) {
    const Known* known = Find(path);
    return known ? std::optional(known->format) : std::nullopt;
}

std::wstring FormatExtension(Format format) {
    const std::wstring pattern = std::ranges::find(kKnown, format, &Known::format)->pattern;
    return pattern.substr(1, pattern.find(L';') - 1);
}

std::wstring FormatName(Format format) { return std::ranges::find(kKnown, format, &Known::format)->name; }

void OfferFormats(IFileSaveDialog& dialog, const std::wstring& name, bool isNew) {
    std::vector<COMDLG_FILTERSPEC> filters{{L"MDP document: everything in one file", L"*.mdp"}, {L"Markdown", L"*.md;*.markdown"}};
    for (const Known& each : kKnown) filters.push_back({each.name, each.pattern});
    filters.push_back({L"All files", L"*.*"});
    const auto own = std::ranges::find_if(filters, [&](const COMDLG_FILTERSPEC& each) { return PathMatchSpecW(name.c_str(), each.pszSpec); });
    const bool all = std::next(own) == filters.end();
    dialog.SetFileTypes(static_cast<UINT>(filters.size()), filters.data());
    dialog.SetFileTypeIndex(all && isNew ? 1 : static_cast<UINT>(own - filters.begin()) + 1);
    if (!all || isNew) dialog.SetDefaultExtension(all ? L"mdp" : std::filesystem::path(name).extension().c_str() + 1); // Follows the chosen type from here on.
    dialog.SetFileName(name.c_str());
}

std::optional<std::wstring> PickImport(HWND owner) {
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return std::nullopt;
    std::wstring all;
    for (const Known& each : kKnown) all += (all.empty() ? L"" : L";") + std::wstring(each.pattern);
    std::vector<COMDLG_FILTERSPEC> filters{{L"All convertible files", all.c_str()}};
    for (const Known& each : kKnown) filters.push_back({each.name, each.pattern});
    dialog->SetFileTypes(static_cast<UINT>(filters.size()), filters.data());
    dialog->SetTitle(L"Import into a new MDP document");
    dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
    return Pick(owner, *dialog.Get());
}

std::optional<std::wstring> PickAttachment(HWND owner) {
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return std::nullopt;
    dialog->SetTitle(L"Pack a file into this document");
    dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
    return Pick(owner, *dialog.Get());
}

std::optional<std::wstring> PickSaveName(HWND owner, const std::wstring& name) {
    ComPtr<IFileSaveDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return std::nullopt;
    dialog->SetFileName(name.c_str());
    dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST);
    return Pick(owner, *dialog.Get());
}

std::optional<ExportTarget> PickExport(HWND owner, const std::wstring& name) {
    ComPtr<IFileSaveDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return std::nullopt;
    std::vector<COMDLG_FILTERSPEC> filters;
    for (const Known& each : kKnown) filters.push_back({each.name, each.pattern});
    dialog->SetFileTypes(static_cast<UINT>(filters.size()), filters.data());
    dialog->SetDefaultExtension(L"docx"); // Follows the chosen type from here on.
    dialog->SetTitle(L"Export a copy");
    dialog->SetFileName(std::filesystem::path(name).stem().c_str());
    dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST);
    const auto path = Pick(owner, *dialog.Get());
    if (!path) return std::nullopt;
    UINT type = 1; // Counts from 1.
    dialog->GetFileTypeIndex(&type);
    const auto byName = FormatOf(*path); // A typed extension beats the list.
    return ExportTarget{*path, byName ? *byName : kKnown[std::clamp<UINT>(type, 1, static_cast<UINT>(std::size(kKnown))) - 1].format};
}

} // namespace mdpp::ui
