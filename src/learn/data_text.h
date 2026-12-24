// Data files as a program reads them, for the lessons: every value with the way to it, or
// what is wrong and in which line. Small on purpose: enough of each language to learn it.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace mdpp::learn {

struct Entry {
    std::string path;  // "pets.0.name", counting from 0.
    std::string value; // Words in quotes, everything else as it is: "Rex", 4, true, null.
};

struct Data {
    std::vector<Entry> entries;
    std::string problem; // For people. Empty if all is well.
};

// Input is untrusted and may be anything.
Data ReadJson(std::string_view text);
Data ReadYaml(std::string_view text); // Names, lists and plain values; no anchors, tags or blocks of text.
Data ReadIni(std::string_view text);
Data ReadXmlData(std::string_view text);

} // namespace mdpp::learn
