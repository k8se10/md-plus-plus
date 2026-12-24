#include "data_text.h"

#include <algorithm>
#include <optional>

#include "../markup/document_tree.h"
#include "../markup/xml.h"

namespace mdpp::learn {
namespace {

constexpr int kDeepest = 50;
constexpr std::size_t kMostEntries = 500;

std::string Joined(const std::string& path, const std::string& name) { return path.empty() ? name : path + "." + name; }
std::string InLine(std::size_t line, const std::string& what) { return "Line " + std::to_string(line) + ": " + what; }

void Add(Data& data, const std::string& path, std::string value) {
    if (data.entries.size() < kMostEntries) data.entries.push_back({path, std::move(value)});
}

bool IsNumber(std::string_view word) {
    std::size_t at = word.starts_with('-') ? 1 : 0;
    const auto digits = [&] {
        const std::size_t from = at;
        while (at < word.size() && word[at] >= '0' && word[at] <= '9') ++at;
        return at > from;
    };
    const std::size_t first = at;
    if (!digits() || (word[first] == '0' && at - first > 1)) return false;
    if (at < word.size() && word[at] == '.' && (++at, !digits())) return false;
    if (at < word.size() && (word[at] == 'e' || word[at] == 'E')) {
        ++at;
        if (at < word.size() && (word[at] == '+' || word[at] == '-')) ++at;
        if (!digits()) return false;
    }
    return at == word.size();
}

class JsonReader {
public:
    explicit JsonReader(std::string_view text) : text_(text) {}

    Data Read() {
        Space();
        if (at_ == text_.size()) return Data{{}, "There is nothing here yet. JSON starts with {"};
        if (Value("", 0)) {
            Space();
            if (at_ < text_.size()) Fail("something is left over after the end");
        }
        if (!data_.problem.empty()) data_.entries.clear();
        return std::move(data_);
    }

private:
    void Space() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\n' || text_[at_] == '\r')) ++at_;
    }
    bool Fail(const std::string& what) { return FailAt(at_, what); }
    bool FailAt(std::size_t place, const std::string& what) {
        const auto line = std::ranges::count(text_.substr(0, std::min(place, text_.size())), '\n') + 1;
        if (data_.problem.empty()) data_.problem = InLine(static_cast<std::size_t>(line), what);
        return false;
    }
    std::size_t LastWritten() const { // Before the space that was just passed.
        const std::size_t end = text_.substr(0, at_).find_last_not_of(" \t\r\n");
        return end == std::string_view::npos ? 0 : end;
    }
    bool Text(std::string& out) { // At the opening quote.
        const std::size_t open = at_++;
        for (; at_ < text_.size() && text_[at_] != '"'; ++at_) {
            if (text_[at_] == '\n') return FailAt(open, "a closing \" is missing");
            if (text_[at_] == '\\') {
                if (++at_ == text_.size()) break;
                if (std::string_view("\"\\/bfnrtu").find(text_[at_]) == std::string_view::npos) return Fail("after a \\ only certain letters may come");
                out += '\\';
            }
            out += text_[at_];
        }
        if (at_ == text_.size()) return FailAt(open, "a closing \" is missing");
        ++at_;
        return true;
    }
    bool Value(const std::string& path, int depth) {
        if (depth > kDeepest) return Fail("too many boxes inside each other");
        if (at_ == text_.size()) return Fail("a value is missing");
        const char c = text_[at_];
        if (c == '{' || c == '[') return Group(path, depth, c == '{');
        if (c == '"') {
            std::string words;
            if (!Text(words)) return false;
            Add(data_, path, "\"" + words + "\"");
            return true;
        }
        if (c == '\'') return Fail("words need double quotes, \"like this\"");
        const std::size_t end = std::min(text_.find_first_of(" \t\r\n,:{}[]\"", at_), text_.size());
        const std::string word(text_.substr(at_, end - at_));
        if (word.empty()) return Fail("a value is missing");
        if (word != "true" && word != "false" && word != "null" && !IsNumber(word)) {
            return Fail(word[0] >= '0' && word[0] <= '9' ? word + " is not a number, so it needs quotes" : word + " needs quotes: \"" + word + "\"");
        }
        at_ = end;
        Add(data_, path, word);
        return true;
    }
    bool Group(const std::string& path, int depth, bool names) {
        const std::size_t open = at_++;
        const char close = names ? '}' : ']';
        const std::string missing = std::string("this ") + (names ? "{" : "[") + " has no closing " + close;
        Space();
        if (at_ < text_.size() && text_[at_] == close) {
            ++at_;
            Add(data_, path, names ? "{}" : "[]");
            return true;
        }
        for (int i = 0;; ++i) {
            if (at_ == text_.size()) return FailAt(open, missing);
            std::string name = std::to_string(i);
            if (names) {
                if (text_[at_] != '"') return Fail(text_[at_] == close ? "there is a comma too many before the }" : "a name in \"quotes\" has to come here");
                name.clear();
                if (!Text(name)) return false;
                Space();
                if (at_ == text_.size() || text_[at_] != ':') return Fail("a : is missing after \"" + name + "\"");
                ++at_;
                Space();
            } else if (text_[at_] == close) return Fail("there is a comma too many before the ]");
            if (!Value(Joined(path, name), depth + 1)) return false;
            Space();
            if (at_ == text_.size()) return FailAt(open, missing);
            if (text_[at_] == close) {
                ++at_;
                return true;
            }
            if (text_[at_] != ',') return FailAt(LastWritten(), "a comma is missing at the end");
            ++at_;
            Space();
        }
    }

    std::string_view text_;
    std::size_t at_ = 0;
    Data data_;
};

struct Row {
    std::size_t line = 0, indent = 0;
    std::string text;
};

class YamlReader {
public:
    explicit YamlReader(std::string_view text) {
        std::size_t number = 0;
        for (const std::string& line : convert::Lines(text)) {
            ++number;
            const std::size_t indent = line.find_first_not_of(' ');
            if (indent == std::string::npos || line[indent] == '#' || line == "---") continue;
            if (line[indent] == '\t') {
                Fail(number, "YAML does not allow tabs at the start of a line; use spaces");
                return;
            }
            std::string words = line.substr(indent);
            char quote = 0;
            for (std::size_t i = 0; i < words.size(); ++i) { // A comment after the value.
                if (quote) quote = words[i] == quote ? 0 : quote;
                else if (words[i] == '"' || words[i] == '\'') quote = words[i];
                else if (words[i] == '#' && words[i - 1] == ' ') words.resize(i);
            }
            rows_.push_back({number, indent, std::string(convert::Trim(words))});
        }
    }

    Data Read() {
        if (data_.problem.empty() && rows_.empty()) data_.problem = "There is nothing here yet.";
        if (data_.problem.empty()) {
            Block("", rows_[0].indent, 0);
            if (data_.problem.empty() && at_ < rows_.size()) Fail(rows_[at_].line, "this line does not start as far in as the ones it belongs to");
        }
        if (!data_.problem.empty()) data_.entries.clear();
        return std::move(data_);
    }

private:
    bool Fail(std::size_t line, const std::string& what) {
        if (data_.problem.empty()) data_.problem = InLine(line, what);
        return false;
    }
    static std::size_t Colon(std::string_view text) { // The one after a name.
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '"' || text[i] == '\'' || text[i] == '[' || text[i] == '{') return std::string_view::npos;
            if (text[i] == ':' && (i + 1 == text.size() || text[i + 1] == ' ')) return i;
        }
        return std::string_view::npos;
    }
    bool Scalar(const std::string& path, std::string_view value, std::size_t line) {
        if (value[0] == '"' || value[0] == '\'') {
            if (value.size() < 2 || value.back() != value[0]) return Fail(line, "a closing quote is missing");
            Add(data_, path, "\"" + std::string(value.substr(1, value.size() - 2)) + "\"");
        } else if (value[0] == '[') {
            if (value.back() != ']') return Fail(line, "a closing ] is missing");
            value = convert::Trim(value.substr(1, value.size() - 2));
            if (value.empty()) Add(data_, path, "[]");
            for (int i = 0; !value.empty(); ++i) {
                const std::size_t end = std::min(value.find(','), value.size());
                const std::string_view item = convert::Trim(value.substr(0, end));
                if (item.empty() || item[0] == '[') return Fail(line, "this list has something in it that is not a plain value");
                if (!Scalar(Joined(path, std::to_string(i)), item, line)) return false;
                value.remove_prefix(std::min(end + 1, value.size()));
            }
        } else if (std::string_view("{&*!|>%@").find(value[0]) != std::string_view::npos) {
            return Fail(line, std::string("this lesson does not cover values that start with ") + value[0]);
        } else if (Colon(value) != std::string_view::npos) {
            return Fail(line, "there are two names in this line");
        } else {
            const bool plain = value == "true" || value == "false" || value == "null" || IsNumber(value);
            Add(data_, path, plain ? std::string(value) : "\"" + std::string(value) + "\"");
        }
        return true;
    }
    // beside: a list that starts no further in than its name, which ends with the next name.
    bool Block(const std::string& path, std::size_t indent, int depth, bool beside = false) {
        if (depth > kDeepest) return Fail(rows_[at_].line, "too many levels inside each other");
        const bool list = rows_[at_].text == "-" || rows_[at_].text.starts_with("- ");
        for (int i = 0; at_ < rows_.size() && rows_[at_].indent == indent; ++i) {
            Row& row = rows_[at_];
            const std::size_t line = row.line;
            const bool item = row.text == "-" || row.text.starts_with("- ");
            if (!item && beside) return true;
            if (item != list) return Fail(line, list ? "this line needs a - like the ones above" : "a - does not fit here");
            if (item) {
                const std::string place = Joined(path, std::to_string(i));
                const std::size_t inside = row.text.find_first_not_of(' ', 1);
                if (inside == std::string::npos) {
                    ++at_;
                    if (!Below(place, indent, depth, false)) return false;
                } else if (Colon(std::string_view(row.text).substr(inside)) != std::string_view::npos) { // "- name: Rex" starts a group.
                    row.indent += inside;
                    row.text.erase(0, inside);
                    if (!Block(place, row.indent, depth + 1)) return false;
                } else {
                    if (!Scalar(place, std::string_view(row.text).substr(inside), line)) return false;
                    ++at_;
                }
                continue;
            }
            const std::size_t colon = Colon(row.text);
            if (colon == std::string::npos) {
                const std::size_t tight = row.text.find(':');
                return Fail(line, tight != std::string::npos && tight > 0 ? "a space is missing after the :" : "a : is missing after the name");
            }
            if (colon == 0) return Fail(line, "a name is missing before the :");
            const std::string place = Joined(path, std::string(convert::Trim(std::string_view(row.text).substr(0, colon))));
            const std::string value(convert::Trim(std::string_view(row.text).substr(colon + 1)));
            ++at_;
            if (value.empty() ? !Below(place, indent, depth, true) : !Scalar(place, value, line)) return false;
        }
        if (at_ < rows_.size() && rows_[at_].indent > indent) {
            return Fail(rows_[at_].line, rows_[at_ - 1].indent > rows_[at_].indent ? "this line does not start as far in as the ones it belongs to" : "this line starts too far in");
        }
        return true;
    }
    bool Below(const std::string& path, std::size_t indent, int depth, bool named) {
        const bool deeper = at_ < rows_.size() && rows_[at_].indent > indent;
        const bool listBeside = named && at_ < rows_.size() && rows_[at_].indent == indent && rows_[at_].text.starts_with("- "); // Allowed below a name.
        if (deeper || listBeside) return Block(path, rows_[at_].indent, depth + 1, listBeside);
        Add(data_, path, "null");
        return true;
    }

    std::vector<Row> rows_;
    std::size_t at_ = 0;
    Data data_;
};

void Walk(const convert::XmlNode& node, const std::string& path, Data& data, int depth) {
    for (const auto& [name, value] : node.attributes) Add(data, path + "@" + name, "\"" + value + "\"");
    const bool parts = std::ranges::any_of(node.children, &convert::XmlNode::IsElement);
    if (!parts || depth > kDeepest) {
        Add(data, path, "\"" + std::string(convert::Trim(convert::XmlText(node))) + "\"");
        return;
    }
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        const convert::XmlNode& child = node.children[i];
        if (!child.IsElement()) continue;
        const auto same = [&](const convert::XmlNode& other) { return other.name == child.name; };
        const auto before = std::count_if(node.children.begin(), node.children.begin() + static_cast<std::ptrdiff_t>(i), same);
        const bool several = std::ranges::count_if(node.children, same) > 1;
        Walk(child, path + "." + child.name + (several ? "." + std::to_string(before) : ""), data, depth + 1);
    }
}

} // namespace

Data ReadJson(std::string_view text) { return JsonReader(text).Read(); }
Data ReadYaml(std::string_view text) { return YamlReader(text).Read(); }

Data ReadIni(std::string_view text) {
    Data data;
    std::string section;
    std::size_t number = 0;
    for (const std::string& whole : convert::Lines(text)) {
        ++number;
        const std::string_view line = convert::Trim(whole);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            if (line.back() != ']') return {{}, InLine(number, "a closing ] is missing")};
            section = convert::Trim(line.substr(1, line.size() - 2));
            if (section.empty()) return {{}, InLine(number, "the section has no name")};
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) return {{}, InLine(number, "a = is missing")};
        const std::string name(convert::Trim(line.substr(0, equals)));
        if (name.empty()) return {{}, InLine(number, "a name is missing before the =")};
        const std::string value(convert::Trim(line.substr(equals + 1)));
        Add(data, Joined(section, name), IsNumber(value) ? value : "\"" + value + "\"");
    }
    if (data.entries.empty()) data.problem = "There are no settings here yet.";
    return data;
}

Data ReadXmlData(std::string_view text) {
    if (convert::Trim(text).empty()) return {{}, "There is nothing here yet."};
    const auto document = convert::ParseXml(text);
    const convert::XmlNode* root = document ? convert::RootOf(*document) : nullptr;
    if (!root) return {{}, "This does not fit together yet. Every <tag> needs its </tag>, everything is inside one outer pair, and values are in quotes."};
    Data data;
    Walk(*root, root->name, data, 0);
    return data;
}

} // namespace mdpp::learn
