// JSON for the AI connection. Input comes from another program, so depth is
// limited and broken UTF-8 is refused.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mdpp::mcp {

class Json {
public:
    enum class Kind { Null, Bool, Number, String, Array, Object };

    Json() = default;
    static Json Text(std::string_view text);
    static Json Bool(bool value);
    static Json Integer(long long value);
    static Json Array(std::vector<Json> items = {});
    static Json Object(std::vector<std::pair<std::string, Json>> members = {});
    static std::optional<Json> Parse(std::string_view text);

    Kind Type() const { return kind_; }
    bool IsObject() const { return kind_ == Kind::Object; }
    // Each gives an empty value if this is something else.
    const std::string& AsText() const;
    std::optional<long long> AsInteger() const;
    bool AsBool() const { return kind_ == Kind::Bool && text_ == "true"; }
    const std::vector<Json>& Items() const { return items_; }
    const Json& operator[](std::string_view name) const; // Null if not there.
    bool Has(std::string_view name) const;
    void Set(std::string name, Json value);

    std::string Write() const; // On one line.

private:
    friend class JsonReader;
    void WriteTo(std::string& out) const;

    Kind kind_ = Kind::Null;
    std::string text_; // A string's text, or a number or true/false as written.
    std::vector<Json> items_;
    std::vector<std::string> names_; // An object's, beside items_.
};

} // namespace mdpp::mcp
