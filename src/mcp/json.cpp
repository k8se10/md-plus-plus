#include "json.h"

#include <charconv>
#include <cstdint>

namespace mdpp::mcp {
namespace {

constexpr int kMostDepth = 64;
constexpr std::uint32_t kReplacement = 0xFFFD;

bool ValidUtf8(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const std::size_t length = lead < 0x80 ? 1 : lead >= 0xC2 && lead < 0xE0 ? 2 : lead >= 0xE0 && lead < 0xF0 ? 3 : lead >= 0xF0 && lead < 0xF5 ? 4 : 0;
        if (length == 0 || length > text.size() - i) return false;
        for (std::size_t k = 1; k < length; ++k) {
            if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) return false;
        }
        const auto second = length > 1 ? static_cast<unsigned char>(text[i + 1]) : 0;
        if ((lead == 0xE0 && second < 0xA0) || (lead == 0xED && second > 0x9F) || (lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second > 0x8F)) return false;
        i += length;
    }
    return true;
}

void AppendUtf8(std::string& out, std::uint32_t code) {
    const auto put = [&](std::uint32_t byte) { out += static_cast<char>(byte); };
    if (code < 0x80) {
        put(code);
    } else if (code < 0x800) {
        put(0xC0 | code >> 6);
        put(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
        put(0xE0 | code >> 12);
        put(0x80 | (code >> 6 & 0x3F));
        put(0x80 | (code & 0x3F));
    } else {
        put(0xF0 | code >> 18);
        put(0x80 | (code >> 12 & 0x3F));
        put(0x80 | (code >> 6 & 0x3F));
        put(0x80 | (code & 0x3F));
    }
}

void WriteString(std::string& out, std::string_view text) {
    constexpr char kHex[] = "0123456789abcdef";
    out += '"';
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\t') {
            out += "\\t";
        } else if (byte < 0x20) {
            out += '\\';
            out += "u00";
            out += kHex[byte >> 4];
            out += kHex[byte & 15];
        } else {
            out += c;
        }
    }
    out += '"';
}

} // namespace

class JsonReader {
public:
    explicit JsonReader(std::string_view text) : text_(text) {}

    std::optional<Json> Read() {
        Json value;
        if (!Value(value, 0)) return {};
        Space();
        if (at_ != text_.size()) return {};
        return value;
    }

private:
    void Space() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\r' || text_[at_] == '\n')) ++at_;
    }
    bool Take(char c) {
        Space();
        if (at_ >= text_.size() || text_[at_] != c) return false;
        ++at_;
        return true;
    }
    bool Word(std::string_view word) {
        if (text_.substr(at_, word.size()) != word) return false;
        at_ += word.size();
        return true;
    }
    std::optional<std::uint32_t> Hex() {
        if (text_.size() - at_ < 4) return {};
        std::uint32_t code = 0;
        const auto [end, error] = std::from_chars(text_.data() + at_, text_.data() + at_ + 4, code, 16);
        if (error != std::errc{} || end != text_.data() + at_ + 4) return {};
        at_ += 4;
        return code;
    }
    bool String(std::string& out) {
        if (!Take('"')) return false;
        while (at_ < text_.size()) {
            const char c = text_[at_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (at_ >= text_.size()) return false;
            switch (const char escape = text_[at_++]) {
            case '"': case '\\': case '/': out += escape; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                auto code = Hex();
                if (!code) return false;
                if (*code >= 0xD800 && *code < 0xDC00 && text_.substr(at_, 2) == "\\u") {
                    const std::size_t back = at_;
                    at_ += 2;
                    const auto low = Hex();
                    if (!low) return false;
                    if (*low >= 0xDC00 && *low < 0xE000) code = 0x10000 + ((*code - 0xD800) << 10) + (*low - 0xDC00);
                    else at_ = back;
                }
                // Half a pair is not a character, and no text file holds NUL.
                AppendUtf8(out, *code == 0 || (*code >= 0xD800 && *code < 0xE000) ? kReplacement : *code);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool Number(std::string& out) {
        const std::size_t begin = at_;
        const auto digits = [&] {
            const std::size_t first = at_;
            while (at_ < text_.size() && text_[at_] >= '0' && text_[at_] <= '9') ++at_;
            return at_ > first;
        };
        if (at_ < text_.size() && text_[at_] == '-') ++at_;
        const std::size_t whole = at_;
        if (!digits() || (text_[whole] == '0' && at_ > whole + 1)) return false;
        if (at_ < text_.size() && text_[at_] == '.' && (++at_, !digits())) return false;
        if (at_ < text_.size() && (text_[at_] == 'e' || text_[at_] == 'E')) {
            ++at_;
            if (at_ < text_.size() && (text_[at_] == '+' || text_[at_] == '-')) ++at_;
            if (!digits()) return false;
        }
        out = text_.substr(begin, at_ - begin);
        return true;
    }
    bool Value(Json& out, int depth) {
        if (depth > kMostDepth) return false;
        Space();
        if (at_ >= text_.size()) return false;
        switch (text_[at_]) {
        case '"': out.kind_ = Json::Kind::String; return String(out.text_);
        case 't': out = Json::Bool(true); return Word("true");
        case 'f': out = Json::Bool(false); return Word("false");
        case 'n': return Word("null");
        case '[':
            ++at_;
            out.kind_ = Json::Kind::Array;
            if (Take(']')) return true;
            do {
                if (!Value(out.items_.emplace_back(), depth + 1)) return false;
            } while (Take(','));
            return Take(']');
        case '{':
            ++at_;
            out.kind_ = Json::Kind::Object;
            if (Take('}')) return true;
            do {
                if (!String(out.names_.emplace_back()) || !Take(':') || !Value(out.items_.emplace_back(), depth + 1)) return false;
            } while (Take(','));
            return Take('}');
        default: out.kind_ = Json::Kind::Number; return Number(out.text_);
        }
    }

    std::string_view text_;
    std::size_t at_ = 0;
};

std::optional<Json> Json::Parse(std::string_view text) {
    if (!ValidUtf8(text)) return {};
    return JsonReader(text).Read();
}

Json Json::Text(std::string_view text) {
    Json value;
    value.kind_ = Kind::String;
    value.text_ = text;
    return value;
}

Json Json::Bool(bool flag) {
    Json value;
    value.kind_ = Kind::Bool;
    value.text_ = flag ? "true" : "false";
    return value;
}

Json Json::Integer(long long number) {
    Json value;
    value.kind_ = Kind::Number;
    value.text_ = std::to_string(number);
    return value;
}

Json Json::Array(std::vector<Json> items) {
    Json value;
    value.kind_ = Kind::Array;
    value.items_ = std::move(items);
    return value;
}

Json Json::Object(std::vector<std::pair<std::string, Json>> members) {
    Json value;
    value.kind_ = Kind::Object;
    for (auto& [name, member] : members) value.Set(std::move(name), std::move(member));
    return value;
}

const std::string& Json::AsText() const {
    static const std::string kNone;
    return kind_ == Kind::String ? text_ : kNone;
}

std::optional<long long> Json::AsInteger() const {
    long long number = 0;
    if (kind_ != Kind::Number) return {};
    const auto [end, error] = std::from_chars(text_.data(), text_.data() + text_.size(), number);
    if (error != std::errc{} || end != text_.data() + text_.size()) return {};
    return number;
}

const Json& Json::operator[](std::string_view name) const {
    static const Json kNone;
    for (std::size_t i = 0; i < names_.size(); ++i) {
        if (names_[i] == name) return items_[i];
    }
    return kNone;
}

bool Json::Has(std::string_view name) const {
    for (const std::string& each : names_) {
        if (each == name) return true;
    }
    return false;
}

void Json::Set(std::string name, Json value) {
    kind_ = Kind::Object;
    names_.push_back(std::move(name));
    items_.push_back(std::move(value));
}

void Json::WriteTo(std::string& out) const {
    switch (kind_) {
    case Kind::Null: out += "null"; break;
    case Kind::Bool:
    case Kind::Number: out += text_; break;
    case Kind::String: WriteString(out, text_); break;
    case Kind::Array:
    case Kind::Object:
        out += kind_ == Kind::Array ? '[' : '{';
        for (std::size_t i = 0; i < items_.size(); ++i) {
            if (i) out += ',';
            if (kind_ == Kind::Object) {
                WriteString(out, names_[i]);
                out += ':';
            }
            items_[i].WriteTo(out);
        }
        out += kind_ == Kind::Array ? ']' : '}';
        break;
    }
}

std::string Json::Write() const {
    std::string out;
    WriteTo(out);
    return out;
}

} // namespace mdpp::mcp
