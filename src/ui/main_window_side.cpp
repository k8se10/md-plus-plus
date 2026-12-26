// The side bar: a folder's files, and the places a search in them found.
#include <windows.h>

#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <filesystem>

#include "commands.h"
#include "main_window.h"

namespace mdpp::ui {
namespace {

constexpr int kNarrowest = 200, kWidest = 900; // At 96 DPI.

} // namespace

SideBar::Events MainWindow::SideEvents() {
    SideBar::Events events;
    events.open = [this](const std::wstring& path) {
        OpenFiles({path});
        FocusActiveView();
    };
    events.openHit = [this](const std::wstring& path, const editor::FileHit& hit) { OpenAt(path, hit); };
    events.goTo = [this](std::size_t heading) { GoToHeading(heading); };
    events.turned = [this] { UpdateOutline(); };
    events.chooseFolder = [this] { OpenFolder({}); };
    events.close = [this] { ShowSide(false); };
    events.leave = [this] { FocusActiveView(); };
    events.resize = [this](int width) {
        width = std::clamp(width, kNarrowest, kWidest);
        if (width == settings_.sideWidth) return;
        settings_.sideWidth = width;
        Layout();
        UpdateWindow(window_);
    };
    events.unsaved = [this] {
        std::map<std::wstring, std::string> texts;
        for (const auto& tab : tabs_) {
            if (tab->path.empty() || !tab->Dirty() || tab->loading || PackedIn(*tab)) continue;
            Within(*tab, [&] { texts[editor::LowerPath(tab->path)] = editor_->Text(); });
        }
        return texts;
    };
    return events;
}

int MainWindow::SideWidth(int clientWidth) const {
    if (!settings_.side || LessonHere()) return 0;
    const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(dpi_), 96); };
    return std::clamp(scale(settings_.sideWidth), scale(kNarrowest), std::max(scale(kNarrowest), clientWidth - scale(300)));
}

void MainWindow::ShowSide(bool shown) {
    if (settings_.side != shown) {
        settings_.side = shown;
        settings_.Save();
        Layout();
        InvalidateRect(window_, nullptr, FALSE);
        UpdateOutline();
    }
    if (!shown) FocusActiveView();
}

void MainWindow::OpenFolder(std::wstring path) {
    if (path.empty()) {
        Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
        Microsoft::WRL::ComPtr<IShellItem> item;
        PWSTR chosen = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return;
        dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        if (dialog->Show(window_) != S_OK || FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &chosen))) return;
        path = chosen;
        CoTaskMemFree(chosen);
    }
    while (path.size() > 3 && path.ends_with(L'\\')) path.pop_back(); // Not of C:\.
    settings_.folder = path;
    side_.SetFolder(path);
    ShowSide(true);
    settings_.Save();
    if (side_.Shown() != SideBar::Page::Search) side_.Show(SideBar::Page::Files, true);
}

void MainWindow::FindInFiles() {
    const std::string selected = Current().viewing ? std::string() : editor_->SelectedText();
    if (settings_.folder.empty() && !Current().path.empty()) { // The most likely place.
        settings_.folder = std::filesystem::path(Current().path).parent_path().wstring();
        side_.SetFolder(settings_.folder);
    }
    ShowSide(true);
    if (!selected.empty() && selected.size() < 200 && selected.find_first_of("\r\n") == std::string::npos) side_.SearchFor(platform::ToWide(selected));
    side_.Show(SideBar::Page::Search, true);
}

void MainWindow::OpenAt(const std::wstring& path, const editor::FileHit& hit) {
    OpenFiles({path}, true);
    if (Current().path.empty() || editor::LowerPath(Current().path) != editor::LowerPath(path)) return; // It is gone.
    if (Current().loading) Current().goTo = hit;
    else if (!Current().viewing) editor_->SelectPlace(hit.line, hit.column, hit.size);
    FocusActiveView();
}

void MainWindow::SideCommand(int id) {
    switch (id) {
    case kOpenFolder: OpenFolder({}); break;
    case kSideBar:
        ShowSide(!settings_.side);
        if (settings_.side) side_.Show(side_.Shown(), true);
        break;
    case kFindInFiles: FindInFiles(); break;
    case kOutline:
        if (settings_.side && side_.Shown() == SideBar::Page::Outline) return ShowSide(false);
        ShowSide(true);
        side_.Show(SideBar::Page::Outline, true);
        break;
    default:
        if (!side_.Step(id == kNextPlace)) MessageBeep(MB_OK);
        break;
    }
}

} // namespace mdpp::ui
