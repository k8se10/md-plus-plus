// SPDX-License-Identifier: MIT
// Reads the optional data block at the end of an .mdp file. Text added after it, and
// an unresolved Git conflict inside it, do not cost any files.
// Format: docs/MDP_FORMAT.md. All input is untrusted.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace mdpp::mdp {

struct Attachment {
    std::string path; // Relative, '/' separated, validated by IsSafePath.
    std::string bytes;
};

struct SplitDocument {
    std::string_view body; // The text up to the data block. Points into the source.
    std::string after;     // Text that something else added after it; part of the document too.
    std::vector<Attachment> attachments;
    std::vector<std::string> warnings;
};

SplitDocument SplitDataBlock(std::string_view source);

// The text of a data block holding these attachments; empty if there are none.
// SplitDataBlock reads it back unchanged.
std::string WriteDataBlock(const std::vector<Attachment>& attachments);

std::string Base64(std::string_view bytes);
// Ignores what does not belong.
std::string FromBase64(std::string_view text);

// True if the path can be created below a chosen folder on Windows without
// escaping it.
bool IsSafePath(std::string_view path);

// Folds ASCII case, for comparing paths the way Windows does.
std::string FoldCase(std::string_view text);

// Parses `key=value key="two words"`. Keys are lower-cased.
std::map<std::string, std::string> ParseAttributes(std::string_view text);

} // namespace mdpp::mdp
