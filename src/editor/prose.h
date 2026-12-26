// What in a document is meant to be read, for the spell checker: not its code, links, tags
// or names of files. Plain text in and out, so it needs no window.
#pragma once

#include <string>
#include <string_view>

#include "markup_colors.h"

namespace mdpp::editor {

bool HasProse(Highlight highlight); // Programs and RTF do not, as far as we can tell.
// The text with a space for every byte that is not to be checked, so that places stay the same.
std::string OnlyProse(std::string_view text, Highlight highlight);

} // namespace mdpp::editor
