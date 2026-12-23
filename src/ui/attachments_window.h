// Lists the files packed in an .mdp document.
#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "../mdp/data_block.h"

namespace mdpp::ui {

struct AttachmentActions {
    std::function<std::vector<mdp::Attachment>()> list;
    std::function<void()> add;
    std::function<void(const mdp::Attachment&)> save;
    std::function<void(const std::string& path)> remove;
};

void ShowAttachments(HWND parent, HINSTANCE instance, const AttachmentActions& actions);

} // namespace mdpp::ui
