// Lessons that teach a language by doing: one small thing at a time, typed by the learner
// into a real document. What counts is the result, not the exact characters. No window
// needed; main_window_learn shows them.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace mdpp::learn {

enum class Subject { MarkdownPlus, Markdown, Html, Css, Svg, BBCode, MediaWiki, Textile, ReStructuredText, Diagrams, Formulas, Json, Yaml, Ini, Xml, Patterns };

// Something that has to be true of what the learner made.
struct Need {
    enum class Kind {
        Element, // "ul li" or "a[href]" is on the page, with something in it.
        Look,    // An element on the page has this style, such as "color".
        Rule,    // A style sheet gives "h1" a "color".
        Drawn,   // Like Element, inside a drawing.
        Fence,   // The code block of this kind matches a pattern.
        Source,  // What was typed matches a pattern.
        Value,   // The data has "pets.0.name", with this value if one is given.
        Finds,   // The pattern in the first line finds exactly these, with | between.
    };
    Kind kind;
    std::string what, more;
    int count = 1;
};

struct Task {
    std::string title;
    std::string say;    // What to do, for someone who has never seen the language.
    std::string show;   // An example to copy. May have several lines.
    std::string start;  // The whole text to begin with. Empty: goes on below what is there.
    std::string answer; // Then the whole text; otherwise what is added.
    std::vector<Need> needs;
    std::string hint;   // When it does not work out.
};

struct Course {
    Subject subject;
    const char* id;    // In the settings; never changes.
    const char* name;
    const char* about; // One line for the list.
    const char* words; // What else people call it.
    const char* file;  // The name of the document, which decides its language in the app.
    const char* end;   // What the learner can do now.
    std::vector<Task> tasks;
};

const std::vector<Course>& Courses();
const Course* CourseNamed(std::string_view id);

// The text a task begins with, and with its answer in place, after "before".
std::string Beginning(const Task& task, std::string_view before);
std::string Solved(const Task& task, std::string_view beginning);

bool Done(const Course& course, const Task& task, std::string_view text);

// What to show beside the text: for data and patterns, what a program makes of it.
struct Page {
    std::string text; // MDP, or HTML as it is.
    bool html = false;
};
Page PageOf(const Course& course, std::string_view text);

} // namespace mdpp::learn
