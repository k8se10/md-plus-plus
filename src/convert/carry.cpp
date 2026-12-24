// Writing a changed block in the place of an old one of the same file, so that what
// Markdown Plus cannot say about it (spacing, indents, borders, numbering, bookmarks) stays.
#include <algorithm>
#include <iterator>
#include <utility>

#include "rich_text.h"

namespace mdpp::convert {
namespace {

// How much of two texts is the same at both ends, from 0 to 1.
double Likeness(std::string_view one, std::string_view other) {
    const std::size_t most = std::max(one.size(), other.size()), least = std::min(one.size(), other.size());
    if (most == 0) return 1;
    std::size_t begin = 0, end = 0;
    while (begin < least && one[begin] == other[begin]) ++begin;
    while (end < least - begin && one[one.size() - 1 - end] == other[other.size() - 1 - end]) ++end;
    return static_cast<double>(begin + end) / static_cast<double>(most);
}

bool IsEmptyParagraph(const XmlNode& node) {
    constexpr std::string_view kShown[] = {"w:drawing", "w:pict", "w:object", "w:sym", "w:footnoteReference", "w:endnoteReference", "w:br", "w:fldChar", "w:sectPr", "draw:frame", "text:note"};
    if (node.name.empty()) return Trim(node.text).empty();
    if (std::ranges::find(kShown, node.name) != std::end(kShown)) return false;
    return std::ranges::all_of(node.children, IsEmptyParagraph);
}

bool IsBlankText(const Node& node) { return node.tag.empty() && Trim(node.text).empty(); }

void RowsOf(const Node& table, std::vector<const Node*>& rows, bool& caption) {
    for (const Node& child : table.children) {
        if (child.Is("tr")) rows.push_back(&child);
        else if (child.Is("caption")) caption = true;
        else if (child.Is("thead") || child.Is("tbody") || child.Is("tfoot")) RowsOf(child, rows, caption);
    }
}

std::vector<const Node*> CellsOf(const Node& row) {
    std::vector<const Node*> cells;
    for (const Node& cell : row.children) {
        if (cell.Is("td") || cell.Is("th")) cells.push_back(&cell);
    }
    return cells;
}

} // namespace

bool IsEmptyHead(const Node& row) {
    const auto cells = CellsOf(row);
    return !cells.empty() && std::ranges::all_of(cells, [](const Node* cell) { return cell->Is("th") && std::ranges::all_of(cell->children, IsBlankText); });
}

namespace {

class Matcher {
public:
    Matcher(const std::vector<std::string>& before, const std::vector<std::string>& after, const std::function<bool(std::size_t, std::size_t)>& fits) : before_(before), after_(after), fits_(fits), found(after.size()) {
        Between(0, before.size(), 0, after.size(), true);
    }

private:
    const std::vector<std::string>&before_, &after_;
    const std::function<bool(std::size_t, std::size_t)>& fits_;

public:
    std::vector<std::optional<std::size_t>> found;

private:
    void Between(std::size_t oldBegin, std::size_t oldEnd, std::size_t newBegin, std::size_t newEnd, bool split) {
        const auto same = [&](std::size_t i, std::size_t j) { return before_[i] == after_[j] && fits_(i, j); };
        while (oldBegin < oldEnd && newBegin < newEnd && same(oldBegin, newBegin)) found[newBegin++] = oldBegin++;
        while (oldEnd > oldBegin && newEnd > newBegin && same(oldEnd - 1, newEnd - 1)) --oldEnd, --newEnd, found[newEnd] = oldEnd;
        const std::size_t rows = oldEnd - oldBegin, columns = newEnd - newBegin;
        if (!rows || !columns) return;
        constexpr std::size_t kLargest = 1'000'000; // Pairs to weigh.
        if (rows <= kLargest / columns) Weigh(oldBegin, oldEnd, newBegin, newEnd);
        else if (split) Split(oldBegin, oldEnd, newBegin, newEnd);
    }

    // Too long to weigh: what both have exactly once shows where the pieces between belong.
    void Split(std::size_t oldBegin, std::size_t oldEnd, std::size_t newBegin, std::size_t newEnd) {
        struct Seen {
            std::size_t olds = 0, news = 0, at = 0;
        };
        std::map<std::string_view, Seen> seen;
        for (std::size_t i = oldBegin; i < oldEnd; ++i) ++seen[before_[i]].olds, seen[before_[i]].at = i;
        for (std::size_t j = newBegin; j < newEnd; ++j) ++seen[after_[j]].news;
        struct Pair {
            std::size_t i, j, previous;
        };
        std::vector<Pair> pairs;
        std::vector<std::size_t> ends; // Of the longest rising rows, by length.
        for (std::size_t j = newBegin; j < newEnd; ++j) {
            const Seen& one = seen[after_[j]];
            if (one.olds != 1 || one.news != 1 || !fits_(one.at, j)) continue;
            const auto place = std::ranges::lower_bound(ends, one.at, {}, [&](std::size_t each) { return pairs[each].i; });
            pairs.push_back({one.at, j, place == ends.begin() ? pairs.size() : *std::prev(place)});
            if (place == ends.end()) ends.push_back(pairs.size() - 1);
            else *place = pairs.size() - 1;
        }
        std::vector<Pair> row;
        for (std::size_t at = ends.empty() ? 0 : ends.back(); !ends.empty(); at = pairs[at].previous) {
            row.push_back(pairs[at]);
            if (pairs[at].previous == at) break;
        }
        for (const Pair& pair : row) { // From the last to the first.
            found[pair.j] = pair.i;
            Between(pair.i + 1, oldEnd, pair.j + 1, newEnd, false);
            oldEnd = pair.i, newEnd = pair.j;
        }
        Between(oldBegin, oldEnd, newBegin, newEnd, false);
    }

    void Weigh(std::size_t oldBegin, std::size_t oldEnd, std::size_t newBegin, std::size_t newEnd) {
        const std::size_t rows = oldEnd - oldBegin, columns = newEnd - newBegin;
        constexpr float kEqual = 3, kAny = 0.05F; // Any partner is better than none, one that is alike better still.
        std::vector<float> worth(rows * columns), best((rows + 1) * (columns + 1));
        const auto at = [&](std::size_t row, std::size_t column) -> float& { return best[row * (columns + 1) + column]; };
        for (std::size_t i = rows; i-- > 0;) {
            for (std::size_t j = columns; j-- > 0;) {
                const std::string &one = before_[oldBegin + i], &other = after_[newBegin + j];
                float& own = worth[i * columns + j];
                own = !fits_(oldBegin + i, newBegin + j) ? -1.0F : one == other ? kEqual : kAny + static_cast<float>(Likeness(one, other));
                at(i, j) = std::max(at(i + 1, j), at(i, j + 1));
                if (own > 0) at(i, j) = std::max(at(i, j), own + at(i + 1, j + 1));
            }
        }
        for (std::size_t i = 0, j = 0; i < rows && j < columns;) {
            const float own = worth[i * columns + j];
            if (own > 0 && at(i, j) == own + at(i + 1, j + 1)) found[newBegin + j++] = oldBegin + i++;
            else if (at(i, j) == at(i + 1, j)) ++i;
            else ++j;
        }
    }
};

} // namespace

std::vector<std::optional<std::size_t>> Match(const std::vector<std::string>& before, const std::vector<std::string>& after, const std::function<bool(std::size_t, std::size_t)>& fits) {
    return std::move(Matcher(before, after, fits).found);
}

std::string RichWriter::Source(const XmlNode& node) const { return std::string(source_.substr(node.begin, node.end - node.begin)); }

std::string RichWriter::Stamp(const Look& look) {
    std::string out = "\1";
    for (const bool on : {look.bold, look.italic, look.underline, look.strike, look.sub, look.sup, look.code}) out += on ? '1' : '0';
    return out + std::to_string(look.size) + "," + look.color + "," + look.background + "," + look.font + "\2";
}

std::string RichWriter::Emit(const Paragraph& paragraph, const std::string& words) {
    if (dry_) {
        met_.push_back({paragraph, words});
        return "x"; // Only to be something.
    }
    if (!plan_ || next_ >= plan_->size()) return WriteParagraph(paragraph, words);
    const Choice& choice = (*plan_)[next_++];
    if (choice.same) {
        carried.kept.emplace_back(choice.like->begin, choice.like->end);
        return choice.before + Source(*choice.like) + choice.after;
    }
    Paragraph again = paragraph;
    again.like = choice.like;
    again.copy = choice.copy;
    again.turned = paragraph.align != choice.align;
    return choice.before + WriteParagraph(again, words) + choice.after;
}

std::optional<std::vector<RichWriter::Choice>> RichWriter::Plan(const std::vector<Met>& was, const std::vector<Met>& now, const std::vector<const XmlNode*>& all, bool copy) const {
    std::vector<std::size_t> full; // Those that show something.
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (!IsEmptyParagraph(*all[i])) full.push_back(i);
    }
    if (full.empty()) {
        for (std::size_t i = 0; i < all.size(); ++i) full.push_back(i);
    }
    if (full.empty() || now.empty()) return std::nullopt;
    const bool known = was.size() == full.size(); // Which old text is in which old paragraph.
    const auto keys = [](const std::vector<Met>& of) {
        std::vector<std::string> out;
        for (const Met& each : of) out.push_back(std::to_string(static_cast<int>(each.at.kind)) + "," + std::to_string(each.at.level) + "," + each.at.align + "\3" + each.words);
        return out;
    };
    const std::vector<std::string> after = keys(now), before = known ? keys(was) : std::vector<std::string>(full.size());
    const auto fits = [&](std::size_t i, std::size_t j) { return Fits(now[j].at, *all[full[i]]) && (!known || was[i].at.kind == now[j].at.kind); };
    const auto partners = Match(before, after, fits);
    std::vector<Choice> plan(now.size());
    std::size_t from = 0; // The first old paragraph not passed yet.
    std::optional<std::size_t> last;
    for (std::size_t j = 0; j < now.size(); ++j) {
        Choice& choice = plan[j];
        std::optional<std::size_t> partner = partners[j];
        if (partner) {
            for (const std::size_t end = full[*partner]; from < end; ++from) {
                if (IsEmptyParagraph(*all[from])) choice.before += Source(*all[from]);
            }
            ++from;
            choice.copy = copy;
            choice.same = known && !copy && before[*partner] == after[j];
        } else { // A new one looks like the one before it, or like any that it could.
            if (last && fits(*last, j)) partner = last;
            for (std::size_t i = 0; i < full.size() && !partner; ++i) {
                if (fits(i, j)) partner = i;
            }
            if (!partner) return std::nullopt;
            choice.copy = true;
        }
        last = partner;
        choice.like = all[full[*partner]];
        choice.align = known ? was[*partner].at.align : now[j].at.align;
        if (choice.copy && !MayCopy(*choice.like)) return std::nullopt;
        if (copy) choice.before.clear();
    }
    for (; !copy && from < all.size(); ++from) {
        if (IsEmptyParagraph(*all[from])) plan.back().after += Source(*all[from]);
    }
    return plan;
}

std::string RichWriter::Planned(const std::function<std::string()>& was, const std::function<std::string()>& now, const std::vector<const XmlNode*>& from, bool copy, bool& whole) {
    whole = false;
    std::vector<const XmlNode*> all;
    const XmlNode* list = nullptr;
    const bool known = std::ranges::all_of(from, [&](const XmlNode* each) { return Paragraphs(*each, all, list); });
    complex_ = false;
    const auto practise = [&](const std::function<std::string()>& write) {
        dry_ = true;
        write();
        dry_ = false;
        return std::exchange(met_, {});
    };
    const std::vector<Met> before = practise(was), after = practise(now);
    const auto plan = known && !complex_ ? Plan(before, after, all, copy) : std::nullopt;
    if (!plan) return now();
    plan_ = &*plan;
    next_ = 0;
    listLike_ = list;
    partly_ = false;
    std::string out = now();
    plan_ = nullptr;
    listLike_ = nullptr;
    whole = !partly_;
    return out;
}

std::string RichWriter::CellAgain(const Node& was, const Node& now, const XmlNode& cell, bool copy) {
    std::string fill, wasFill;
    std::vector<const XmlNode*> from;
    for (const XmlNode& child : cell.children) {
        if (child.IsElement()) from.push_back(&child);
    }
    const Look outer = look_;
    bool whole = false;
    const std::string content = Planned([&] { return CellBlocks(was, outer, wasFill); }, [&] { return CellBlocks(now, outer, fill); }, from, copy, whole);
    partly_ = false;
    const std::string out = OldCell(cell, content, fill, fill != wasFill);
    if (whole && !partly_ && !copy) carried.shaped.emplace_back(cell.begin, cell.end);
    look_ = outer;
    return out;
}

// The old table with only the changed cells written anew. Nothing if too much of it is different.
std::optional<std::string> RichWriter::TableAgain(const Node& was, const Node& now, const XmlNode& table) {
    std::vector<const Node*> before, after;
    bool caption = false;
    RowsOf(was, before, caption);
    RowsOf(now, after, caption);
    const Grid grid = OldTable(table);
    if (caption || before.empty() || after.empty()) return std::nullopt;
    if (before.size() == grid.size() + 1 && IsEmptyHead(*before[0])) { // Markdown wants a head where the file has none.
        if (!IsEmptyHead(*after[0])) return std::nullopt;
        before.erase(before.begin()), after.erase(after.begin());
    }
    if (before.size() != grid.size() || after.empty()) return std::nullopt;
    bool tall = false; // Cells that reach over several rows.
    const auto each = [&](const std::vector<const Node*>& rows) {
        std::vector<std::vector<const Node*>> cells;
        for (const Node* row : rows) {
            cells.push_back(CellsOf(*row));
            tall = tall || std::ranges::any_of(cells.back(), [](const Node* cell) { return !cell->Attribute("rowspan").empty(); });
        }
        return cells;
    };
    const auto oldCells = each(before), newCells = each(after);
    for (std::size_t i = 0; i < grid.size(); ++i) {
        if (grid[i].cells.size() != oldCells[i].size()) return std::nullopt;
    }
    const auto fits = [&](std::size_t i, std::size_t j) {
        return std::ranges::equal(oldCells[i], newCells[j], [](const Node* one, const Node* other) {
            return one->tag == other->tag && one->Attribute("colspan") == other->Attribute("colspan") && one->Attribute("rowspan") == other->Attribute("rowspan");
        });
    };
    const auto keys = [](const std::vector<const Node*>& rows) {
        std::vector<std::string> out;
        for (const Node* row : rows) out.push_back(WriteHtml(*row));
        return out;
    };
    const auto partners = Match(keys(before), keys(after), fits);
    std::vector<bool> stays(before.size());
    for (const auto& partner : partners) {
        if (partner) stays[*partner] = true;
    }
    const bool sameRows = before.size() == after.size() && std::ranges::all_of(stays, [](bool each) { return each; });
    if (std::ranges::none_of(stays, [](bool each) { return each; }) || (tall && !sameRows)) return std::nullopt;

    const Paragraph paragraph = std::exchange(now_, {});
    const int depth = std::exchange(depth_, -1), size = std::exchange(base.size, cellSize_);
    const bool first = std::exchange(first_, false);
    struct Edit {
        std::size_t begin, end;
        std::string text;
    };
    std::vector<Edit> edits;
    bool possible = true;
    std::optional<std::size_t> last;
    for (std::size_t j = 0; j < after.size() && possible; ++j) {
        if (const auto partner = partners[j]) {
            for (std::size_t c = 0; c < newCells[j].size(); ++c) {
                const Node &old = *oldCells[*partner][c], &cell = *newCells[j][c];
                const XmlNode& place = *grid[*partner].cells[c];
                if (WriteHtml(old) != WriteHtml(cell)) edits.push_back({place.begin, place.end, CellAgain(old, cell, place, false)});
            }
            last = partner;
            continue;
        }
        std::optional<std::size_t> like = last && fits(*last, j) ? last : std::nullopt;
        for (std::size_t i = 0; i < before.size() && !like; ++i) {
            if (fits(i, j)) like = i;
        }
        const auto next = std::find_if(partners.begin() + static_cast<std::ptrdiff_t>(j), partners.end(), [](const auto& each) { return each.has_value(); });
        const XmlNode& end = *grid.back().row;
        const bool direct = std::ranges::any_of(table.children, [&](const XmlNode& child) { return &child == &end; });
        possible = like && (next != partners.end() || direct);
        if (!possible) break;
        std::string cells;
        for (std::size_t c = 0; c < newCells[j].size(); ++c) cells += CellAgain(*oldCells[*like][c], *newCells[j][c], *grid[*like].cells[c], true);
        const std::size_t place = next != partners.end() ? grid[**next].row->begin : end.end;
        edits.push_back({place, place, OldRow(*grid[*like].row, cells)});
    }
    now_ = paragraph;
    depth_ = depth;
    base.size = size;
    first_ = first;
    if (!possible) return std::nullopt;
    for (std::size_t i = 0; i < before.size(); ++i) {
        if (stays[i]) continue;
        edits.push_back({grid[i].row->begin, grid[i].row->end, {}});
        carried.shaped.emplace_back(grid[i].row->begin, grid[i].row->end); // Taken out on purpose.
    }
    std::ranges::stable_sort(edits, [](const Edit& one, const Edit& other) { return std::pair(one.begin, one.end) < std::pair(other.begin, other.end); });
    std::string out;
    std::size_t at = table.begin;
    for (const Edit& edit : edits) {
        out += source_.substr(at, edit.begin - at);
        out += edit.text;
        carried.kept.emplace_back(at, edit.begin);
        at = edit.end;
    }
    carried.kept.emplace_back(at, table.end);
    return out + std::string(source_.substr(at, table.end - at));
}

std::string RichWriter::Again(const Step& step, const Unit& unit) {
    std::vector<const XmlNode*> from;
    for (const XmlNode& child : body_->children) {
        if (child.IsElement() && child.begin >= unit.begin && child.end <= unit.end) from.push_back(&child);
    }
    if (from.size() == 1 && step.was->Is("table") && step.block->Is("table")) {
        const Carried before = carried;
        if (auto table = TableAgain(*step.was, *step.block, *from[0])) return *table;
        carried = before;
        return Blocks({*step.block});
    }
    bool whole = false;
    std::string out = Planned([&] { return Blocks({*step.was}); }, [&] { return Blocks({*step.block}); }, from, step.copy, whole);
    if (whole && !step.copy) carried.shaped.emplace_back(unit.begin, unit.end);
    return out;
}

} // namespace mdpp::convert
