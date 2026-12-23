#include "change_set.h"

#include <algorithm>
#include <utility>

namespace mdpp::editor {

void ChangeSet::AiEdit(std::string_view text, std::size_t begin, std::size_t end, std::size_t inserted) {
    undone_.clear(); // Nothing can be done again after an edit.
    const auto first = std::ranges::find_if(changes_, [&](const AiChange& each) { return each.end >= begin; });
    const auto last = std::find_if(first, changes_.end(), [&](const AiChange& each) { return each.begin > end; });
    AiChange joined{begin, end, {}};
    if (first != last) {
        joined.begin = std::min(begin, first->begin);
        joined.end = std::max(end, std::prev(last)->end);
    }
    std::size_t at = joined.begin;
    for (auto each = first; each != last; ++each) {
        joined.original.append(text.substr(at, each->begin - at)).append(each->original);
        at = each->end;
    }
    joined.original.append(text.substr(at, joined.end - at));
    joined.end = joined.end - (end - begin) + inserted;
    for (auto each = last; each != changes_.end(); ++each) {
        each->begin = each->begin - (end - begin) + inserted;
        each->end = each->end - (end - begin) + inserted;
    }
    changes_.insert(changes_.erase(first, last), std::move(joined));
    DropEmpty();
}

void ChangeSet::Before(By by) {
    if (by == By::Typing) undone_.clear();
    else if (by == By::Undo && !within_) undone_.push_back(changes_);
    within_ = by != By::Typing;
}

void ChangeSet::After(By by, bool last) {
    DropEmpty();
    if (by == By::Typing || !last) return;
    within_ = false;
    if (by == By::Undo || undone_.empty()) return;
    changes_ = std::move(undone_.back());
    undone_.pop_back();
}

void ChangeSet::Removed(std::size_t at, std::size_t length, By by, bool last) {
    Before(by);
    const auto moved = [&](std::size_t offset) { return offset <= at ? offset : offset >= at + length ? offset - length : at; };
    for (AiChange& each : changes_) {
        each.begin = moved(each.begin);
        each.end = moved(each.end);
    }
    After(by, last);
}

void ChangeSet::Inserted(std::size_t at, std::string_view text, By by, bool last) {
    Before(by);
    const bool undoing = by == By::Undo;
    for (std::size_t i = 0; i < changes_.size(); ++i) {
        AiChange& each = changes_[i];
        if (undoing && each.begin == at && each.end == at && !text.empty() && each.original.find(text) != std::string::npos) {
            // Undo puts back what the AI had removed.
            if (each.original.starts_with(text)) {
                each.original.erase(0, text.size());
                each.begin = each.end = at + text.size();
                continue;
            }
            if (each.original.ends_with(text)) {
                each.original.resize(each.original.size() - text.size());
                continue;
            }
        }
        if (at <= each.begin) {
            each.begin += text.size();
            each.end += text.size();
        } else if (at < each.end) {
            // The user's text stands between the two halves.
            AiChange after{at + text.size(), each.end + text.size(), {}};
            each.end = at;
            changes_.insert(changes_.begin() + static_cast<std::ptrdiff_t>(++i), std::move(after));
        }
    }
    After(by, last);
}

std::vector<AiChange> ChangeSet::TakeAll() { return std::exchange(changes_, {}); }

void ChangeSet::DropEmpty() {
    std::erase_if(changes_, [](const AiChange& each) { return each.begin == each.end && each.original.empty(); });
}

} // namespace mdpp::editor
