// Which parts of a text an AI wrote and what stood there before, kept up to date
// while the user types, so that its work can be shown, kept or undone on its own.
// What the user types inside an AI's text is theirs and survives an undo.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace mdpp::editor {

struct AiChange {
    std::size_t begin = 0, end = 0; // Now. Empty if text was only removed.
    std::string original;
};

class ChangeSet {
public:
    // The AI replaces [begin, end) of text with "inserted" bytes. Call before it happens.
    void AiEdit(std::string_view text, std::size_t begin, std::size_t end, std::size_t inserted);
    // Someone else removed bytes at an offset, or inserted text there. last: the last
    // step of one Undo or Redo. A Redo brings back what the Undo took away.
    enum class By { Typing, Undo, Redo };
    void Removed(std::size_t at, std::size_t length, By by = By::Typing, bool last = true);
    void Inserted(std::size_t at, std::string_view text, By by = By::Typing, bool last = true);

    const std::vector<AiChange>& All() const { return changes_; } // In order, apart from each other.
    std::vector<AiChange> TakeAll();
    void Forget(std::size_t index) { changes_.erase(changes_.begin() + static_cast<std::ptrdiff_t>(index)); }
    void Clear() { changes_.clear(); }

private:
    void DropEmpty();
    void Before(By by);
    void After(By by, bool last);
    std::vector<AiChange> changes_;
    std::vector<std::vector<AiChange>> undone_; // As it was before each Undo that can be done again.
    bool within_ = false; // An Undo or Redo.
};

} // namespace mdpp::editor
