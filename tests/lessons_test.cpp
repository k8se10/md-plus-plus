// Every lesson can be solved the way it says, and is not solved before.
#include "../src/learn/lessons.h"

#include <cstdio>
#include <random>

#include "../src/convert/formats.h"
#include "../src/learn/data_text.h"

using namespace mdpp;

namespace {

int failures = 0;

void Equal(const std::string& name, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failures;
    std::printf("FAIL %s\n--- got\n%s\n--- want\n%s\n---\n", name.c_str(), got.c_str(), want.c_str());
}
void True(const std::string& name, bool good) { Equal(name, good ? "yes" : "no", "yes"); }

const learn::Task& TaskIn(const char* course, std::size_t at) { return learn::CourseNamed(course)->tasks[at]; }
bool Solves(const char* course, std::size_t at, const std::string& text) { return learn::Done(*learn::CourseNamed(course), TaskIn(course, at), text); }

void EveryLesson() {
    True("there are lessons", learn::Courses().size() == 16);
    for (const learn::Course& course : learn::Courses()) {
        std::string text;
        for (std::size_t i = 0; i < course.tasks.size(); ++i) {
            const learn::Task& task = course.tasks[i];
            const std::string name = std::string(course.id) + " " + std::to_string(i + 1);
            True(name + " says what to do and helps", !task.title.empty() && !task.say.empty() && !task.hint.empty() && !task.needs.empty() && task.say.size() < 230);
            const std::string begin = learn::Beginning(task, text);
            True(name + " is not done at the start", !learn::Done(course, task, begin));
            text = learn::Solved(task, begin);
            True(name + " is done with its answer:\n" + text, learn::Done(course, task, text));
            True(name + " shows a page", !learn::PageOf(course, begin).text.empty() || begin.find_first_not_of('\n') == std::string::npos);
            True(name + " shows its answer", !learn::PageOf(course, text).text.empty());
            std::string windows;
            for (const char c : text) windows += c == '\n' ? "\r\n" : std::string(1, c);
            True(name + " works with Windows' line endings", learn::Done(course, task, windows));
        }
    }
    True("no lesson of that name", !learn::CourseNamed("latin"));
}

void OwnWords() { // The result counts.
    True("Markdown in one's own words", Solves("markdown", 1, "Some __other__ words"));
    True("not half of it", !Solves("markdown", 1, "Some **other words"));
    True("not with nothing in it", !Solves("html", 0, "<h1></h1>"));
    True("not before the tag is closed", !Solves("html", 0, "<h1>Hello") && Solves("html", 0, "<H1>Hello</H1>"));
    True("a star list", Solves("markdown", 3, "* a\n* b"));
    True("one is not enough", !Solves("markdown", 3, "- a"));
    True("BBCode colour by number", Solves("bbcode", 1, "[color=#00f]x[/color]"));
    True("CSS spread over lines", Solves("css", 0, "<style>\nh1\n{\n  font-size: 3em;\n  COLOR: red\n}\n</style><h1>x</h1>"));
    True("CSS in a comment does not count", !Solves("css", 0, "<style>/* h1 { color: red } */</style>"));
    True("CSS outside the style does not count", !Solves("css", 0, "h1 { color: red }"));
    True("another pattern that finds the same", Solves("patterns", 1, "[0-9]+\nRoom 7, floor 12, 1920\n"));
    True("a pattern that finds more", !Solves("patterns", 0, "c?at\nat cat\n"));
    True("the drawing in a different order", Solves("svg", 0, "```mdp-svg\n<svg><circle fill='red' r='4'/></svg>\n```"));
}

std::string Shown(const learn::Data& data) {
    std::string all = data.problem;
    for (const learn::Entry& each : data.entries) all += (all.empty() ? "" : "; ") + each.path + " " + each.value;
    return all;
}

void Json() {
    const auto is = [](const std::string& text, const std::string& want) { Equal(text, Shown(learn::ReadJson(text)), want); };
    is(R"({"a": 1, "b": [true, null, "x"], "c": {"d": -1.5e3}})", R"(a 1; b.0 true; b.1 null; b.2 "x"; c.d -1.5e3)");
    is(R"({"a": {}, "b": []})", "a {}; b []");
    is("{\n\"a\": 1\n\"b\": 2}", "Line 2: a comma is missing at the end");
    is("{\n\"a\": 1,\n}", "Line 3: there is a comma too many before the }");
    is("[1, ]", "Line 1: there is a comma too many before the ]");
    is("{\"a\" 1}", "Line 1: a : is missing after \"a\"");
    is("{\"a\": Rex}", "Line 1: Rex needs quotes: \"Rex\"");
    is("{\"a\": 012}", "Line 1: 012 is not a number, so it needs quotes");
    is("{\"a\": 'x'}", "Line 1: words need double quotes, \"like this\"");
    is("{\"a\": \"x}", "Line 1: a closing \" is missing");
    is("{\n\"a\": [1,\n2", "Line 2: this [ has no closing ]");
    is("{\"a\": 1} x", "Line 1: something is left over after the end");
    is("{a: 1}", "Line 1: a name in \"quotes\" has to come here");
    is("", "There is nothing here yet. JSON starts with {");
    True("very deep JSON", !learn::ReadJson(std::string(100000, '[')).problem.empty());
}

void Yaml() {
    const auto is = [](const std::string& text, const std::string& want) { Equal(text, Shown(learn::ReadYaml(text)), want); };
    is("a: 1\nb: two words # note\nc: \"3\"\n", "a 1; b \"two words\"; c \"3\"");
    is("a:\n  b:\n    c: true\nd: x", "a.b.c true; d \"x\"");
    is("a:\n- 1\n- 2\nb: [x, 3]", "a.0 1; a.1 2; b.0 \"x\"; b.1 3");
    is("- name: Rex\n  age: 4\n- name: Bo", "0.name \"Rex\"; 0.age 4; 1.name \"Bo\"");
    is("url: https://example.org", "url \"https://example.org\"");
    is("a:1", "Line 1: a space is missing after the :");
    is("a", "Line 1: a : is missing after the name");
    is("a:\n\tb: 1", "Line 2: YAML does not allow tabs at the start of a line; use spaces");
    is("a:\n  b: 1\n c: 2", "Line 3: this line does not start as far in as the ones it belongs to");
    is("a: 1\n  b: 2", "Line 2: this line starts too far in");
    is("a: b: c", "Line 1: there are two names in this line");
    is("a: \"x", "Line 1: a closing quote is missing");
    is("# nothing", "There is nothing here yet.");
    std::string deep;
    for (int i = 0; i < 3000; ++i) deep += std::string(static_cast<std::size_t>(i), ' ') + "a:\n";
    True("very deep YAML", !learn::ReadYaml(deep).problem.empty());
}

void Others() {
    Equal("ini", Shown(learn::ReadIni("; x\na=1\n[s]\nb = two\n")), "a 1; s.b \"two\"");
    Equal("ini without =", Shown(learn::ReadIni("[s]\nb")), "Line 2: a = is missing");
    Equal("ini with an open section", Shown(learn::ReadIni("[s\n")), "Line 1: a closing ] is missing");
    Equal("xml", Shown(learn::ReadXmlData("<a k=\"v\"><b>1</b><b>2</b><c/></a>")), "a@k \"v\"; a.b.0 \"1\"; a.b.1 \"2\"; a.c \"\"");
    True("broken xml", !learn::ReadXmlData("<a><b></a>").problem.empty());
}

void Pages() {
    const auto page = [](const char* course, const std::string& text) { return learn::PageOf(*learn::CourseNamed(course), text).text; };
    True("what a pattern finds lights up", page("patterns", "b+\nabba <x>\n").find("a<mark>bb</mark>a &lt;x&gt;") != std::string::npos);
    True("half a pattern is not a crash", page("patterns", "(a\nabc\n").find("not a complete pattern") != std::string::npos);
    True("a pattern that never ends", !page("patterns", "(a*)*(a*)*(a*)*b\n" + std::string(80, 'a')).empty());
    True("values cannot become markup", page("json", "{\"a\": \"<img src=x>\"}").find("<img") == std::string::npos);
    True("HTML is shown as it is", learn::PageOf(*learn::CourseNamed("html"), "<b>x").html);
}

void AnyInput() { // Someone types, deletes and pastes; nothing may break.
    std::mt19937 random(20261224);
    const std::string letters = "{}[]()<>\"':;,.-_*#=|\\/&%$\n\n  \tabc019\x80\xC3";
    for (const learn::Course& course : learn::Courses()) {
        for (const learn::Task& task : course.tasks) {
            for (int round = 0; round < 60; ++round) {
                std::string text = learn::Solved(task, "");
                for (int i = 0; i < 6 && !text.empty(); ++i) {
                    const std::size_t at = random() % text.size();
                    if (random() % 3 == 0) text.erase(at, random() % 9 + 1);
                    else text.insert(at, 1, letters[random() % letters.size()]);
                }
                (void)learn::Done(course, task, text);
                (void)learn::PageOf(course, text);
            }
        }
    }
}

} // namespace

int main() {
    EveryLesson();
    OwnWords();
    Json();
    Yaml();
    Others();
    Pages();
    AnyInput();
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
