// ChangeSet: random edits by an AI and a user. Undoing the AI must leave exactly
// what the user alone would have.
#include <algorithm>
#include <cstdio>
#include <random>
#include <string>

#include "../src/editor/change_set.h"

using mdpp::editor::ChangeSet;

namespace {

int failures = 0;

void Check(const char* name, bool good) {
    if (good) return;
    std::printf("FAIL %s\n", name);
    ++failures;
}

std::string UndoAll(std::string text, ChangeSet set) {
    const auto all = set.TakeAll();
    for (auto each = all.rbegin(); each != all.rend(); ++each) text.replace(each->begin, each->end - each->begin, each->original);
    return text;
}

struct Document {
    std::string text;
    ChangeSet set;
    void Ai(std::size_t begin, std::size_t end, const std::string& with) {
        set.AiEdit(text, begin, end, with.size());
        text.replace(begin, end - begin, with);
    }
    void Type(std::size_t at, const std::string& typed) {
        text.insert(at, typed);
        set.Inserted(at, typed);
    }
    void Delete(std::size_t at, std::size_t length) {
        text.erase(at, length);
        set.Removed(at, length);
    }
};

} // namespace

int main() {
    Document one{"one two three"};
    one.Ai(4, 7, "TWO");
    Check("one change", one.set.All().size() == 1 && UndoAll(one.text, one.set) == "one two three");
    one.Ai(7, 7, " AND");
    Check("touching edits join", one.set.All().size() == 1 && UndoAll(one.text, one.set) == "one two three");
    one.Type(6, "mine");
    Check("typing inside is kept", UndoAll(one.text, one.set) == "one twomine three");
    one.Type(0, "0 ");
    Check("typing before moves it", UndoAll(one.text, one.set) == "0 one twomine three");

    Document gone{"keep drop"};
    gone.Ai(4, 9, "");
    Check("a removal is a change", gone.set.All().size() == 1 && UndoAll(gone.text, gone.set) == "keep drop");

    // What Ctrl+Z does to a replacement: takes the new text out, then puts the old back.
    Document undone{"a old z"};
    undone.Ai(2, 5, "new!");
    undone.Delete(2, 4);
    undone.text.insert(2, "old");
    using By = ChangeSet::By;
    undone.set.Inserted(2, "old", By::Undo);
    Check("undone by hand leaves nothing", undone.text == "a old z" && undone.set.All().empty());

    // Ctrl+Z and Ctrl+Y as the editor reports them: the AI's work must come back marked.
    Document redone{"a old z"};
    redone.Ai(2, 5, "new!");
    const auto undo = [&] {
        redone.text.replace(2, 4, "old");
        redone.set.Removed(2, 4, By::Undo, false);
        redone.set.Inserted(2, "old", By::Undo, true);
    };
    const auto redo = [&] {
        redone.text.replace(2, 3, "new!");
        redone.set.Removed(2, 3, By::Redo, false);
        redone.set.Inserted(2, "new!", By::Redo, true);
    };
    for (int i = 0; i < 3; ++i) {
        undo();
        Check("undo takes the mark away", redone.set.All().empty());
        redo();
        Check("redo brings it back", redone.set.All().size() == 1 && redone.set.All()[0].begin == 2 && redone.set.All()[0].end == 6 && UndoAll(redone.text, redone.set) == "a old z");
    }
    redone.Type(0, "me ");
    redone.text.erase(0, 3);
    redone.set.Removed(0, 3, By::Undo);
    undo();
    redo();
    redone.text.insert(0, "me ");
    redone.set.Inserted(0, "me ", By::Redo);
    Check("several steps back and forth", UndoAll(redone.text, redone.set) == "me a old z");
    redone.set.Clear();
    redone.text.erase(0, 3);
    redone.set.Removed(0, 3, By::Undo);
    redone.text.insert(0, "me ");
    redone.set.Inserted(0, "me ", By::Redo);
    Check("what the user kept stays kept", redone.set.All().empty());

    std::mt19937 random(7);
    for (int round = 0; round < 20'000; ++round) {
        Document doc{"abcdefghijklmnopqrstuvwxyz"};
        const std::string before = doc.text;
        for (int step = 0; step < 12; ++step) {
            const std::size_t a = random() % (doc.text.size() + 1), b = a + random() % (doc.text.size() - a + 1);
            doc.Ai(a, std::min(b, a + 5), std::string(random() % 4, 'A'));
            std::size_t last = 0;
            for (const auto& each : doc.set.All()) {
                Check("in order and inside", each.begin >= last && each.begin <= each.end && each.end <= doc.text.size());
                last = each.end;
            }
        }
        if (UndoAll(doc.text, doc.set) != before) Check("random edits undo", false), round = 20'000;
        // Digits are the user's: none may be lost, and no AI letter may stay.
        for (int step = 0; step < 4; ++step) doc.Type(random() % (doc.text.size() + 1), std::to_string(random() % 10));
        const std::string left = UndoAll(doc.text, doc.set);
        std::string letters, digits;
        for (const char c : left) (c >= '0' && c <= '9' ? digits : letters) += c;
        if (letters != before || digits.size() != 4) Check("the user's text survives", false), round = 20'000;
        for (int step = 0; step < 4 && !doc.text.empty(); ++step) {
            const std::size_t at = random() % doc.text.size();
            doc.Delete(at, 1 + random() % (doc.text.size() - at));
        }
        if (UndoAll(doc.text, doc.set).find('A') != std::string::npos) Check("deleting keeps ranges right", false), round = 20'000;
    }
    std::printf(failures ? "%d failed\n" : "All change tests passed\n", failures);
    return failures ? 1 : 0;
}
