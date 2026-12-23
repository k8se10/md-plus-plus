// MainWindow's part of updating: asking, progress and restarting. src/update does
// the work.
#include <windows.h>

#include <filesystem>
#include <thread>

#include "commands.h"
#include "main_window.h"
#include "../mdp/version.h"
#include "../setup/install.h"

namespace mdpp::ui {
namespace {

enum News { kChecked = 1, kCheckedForUser, kProgress, kInstalled, kFailed };

std::filesystem::path AppFolder() {
    std::wstring path(32768, L'\0'); // The longest there is.
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return std::filesystem::path(path).parent_path();
}

std::wstring Named(int version) { return L"Version " + std::to_wstring(version); }

} // namespace

// Both threads below are left to themselves when the app closes: a download
// that stops half way is thrown away, and an installation is finished or
// undone at the next start.
void MainWindow::CheckForUpdates(bool asked) {
    if (std::exchange(updating_, true)) return;
    if (asked) SetUpdateText(L"Looking for a new version...");
    std::thread([window = window_, news = news_, asked] {
        update::Result result = update::Check(MDPP_VERSION);
        {
            const std::scoped_lock hold(news->lock);
            news->result = std::move(result);
        }
        PostMessageW(window, kUpdateMessage, asked ? kCheckedForUser : kChecked, 0);
    }).detach();
}

void MainWindow::StartInstalling(int version) {
    if (std::exchange(updating_, true)) return;
    SetUpdateText(L"Downloading " + Named(version) + L"...");
    std::thread([window = window_, news = news_, version] {
        std::wstring problem = update::Install(version, AppFolder(), [&](int percent) { PostMessageW(window, kUpdateMessage, kProgress, percent); });
        const bool good = problem.empty();
        {
            const std::scoped_lock hold(news->lock);
            news->problem = std::move(problem);
        }
        PostMessageW(window, kUpdateMessage, good ? kInstalled : kFailed, version);
    }).detach();
}

void MainWindow::OnUpdateNews(int kind, int value) {
    if (kind == kProgress) {
        if (updating_) SetUpdateText(L"Downloading the new version: " + std::to_wstring(value) + L"%");
        return;
    }
    updating_ = false;
    SetUpdateText({});
    if (kind == kInstalled) {
        installed_ = value;
        setup::NoteVersion(AppFolder(), value, setup::UsualPlaces()); // For the list in Windows' settings.
        SetUpdateText(Named(value) + L" is installed and starts next time");
        return; // Asks at a quiet moment.
    }
    if (kind == kFailed) {
        std::wstring problem;
        {
            const std::scoped_lock hold(news_->lock);
            problem = news_->problem;
        }
        Ask(Named(value) + L" was not installed.\n\n" + problem, MB_OK | MB_ICONWARNING);
        return;
    }
    if (kind != kChecked && kind != kCheckedForUser) return;
    update::Result result;
    {
        const std::scoped_lock hold(news_->lock);
        result = std::exchange(news_->result, {});
    }
    const bool asked = kind == kCheckedForUser;
    if (!result.versions) {
        if (asked) Ask(result.problem, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (!result.versions->yours.empty()) settings_.versionStatus = std::to_wstring(MDPP_VERSION) + L" " + platform::ToWide(result.versions->yours);
    const auto& offer = result.versions->offer;
    if (!offer) {
        if (asked) Ask(L"You have the newest version of MD++, " + Named(MDPP_VERSION) + L".", MB_OK | MB_ICONINFORMATION);
    } else if (offer->required) {
        StartInstalling(offer->version); // It fixes something critical in this version.
    } else if (asked || offer->version != settings_.skippedVersion) {
        offered_ = offer->version;
        if (asked) OfferUpdate();
    }
}

void MainWindow::OfferUpdate() {
    if (const int version = std::exchange(installed_, 0)) {
        const auto chosen = Choose(Named(version) + L" of MD++ is ready", {{L"Restart now", {}, {}, 0, settings_.session ? L"Your documents come back as they are, unsaved text included." : L"You are asked about unsaved changes first."},
                                                                          {L"Later", {}, {}, 0, L"It starts the next time you open MD++."}});
        if (!chosen || *chosen != 0) return;
        restart_ = true;
        SendMessageW(window_, WM_CLOSE, 0, 0);
        restart_ = restart_ && !IsWindow(window_); // Not if closing was cancelled.
        return;
    }
    const int version = std::exchange(offered_, 0);
    if (!version) return;
    std::wstring yours = L"You have " + Named(MDPP_VERSION);
    if (const auto status = settings_.versionStatus.find(L' '); status != std::wstring::npos && _wtoi(settings_.versionStatus.c_str()) == MDPP_VERSION) yours += L" (" + settings_.versionStatus.substr(status + 1) + L")";
    const auto chosen = Choose(Named(version) + L" of MD++ is out", {{L"Install it", {}, {}, 0, yours + L". Keep working while it downloads."},
                                                                    {L"Not now", {}, {}, 0, L"Asks again next time."},
                                                                    {L"Skip " + Named(version), {}, {}, 0, L"Asks again when there is a newer one."}});
    if (chosen == 0) StartInstalling(version);
    if (chosen == 2) {
        settings_.skippedVersion = version;
        settings_.Save();
    }
}

void MainWindow::SetUpdateText(std::wstring text) {
    updateText_ = std::move(text);
    UpdateStatus();
}

void MainWindow::ShowAbout() {
    std::wstring status;
    if (const auto space = settings_.versionStatus.find(L' '); space != std::wstring::npos && _wtoi(settings_.versionStatus.c_str()) == MDPP_VERSION) status = L" (" + settings_.versionStatus.substr(space + 1) + L")";
    Ask(L"MD++ " + Named(MDPP_VERSION) + status + L"\nReads and writes Markdown Plus v" + std::to_wstring(mdp::kFormatVersion) + L" (.mdp)" + L"\n\nA Markdown and MDP editor by Kye Savage.\ngithub.com/k8se10/md-plus-plus", MB_OK | MB_ICONINFORMATION);
}

} // namespace mdpp::ui
