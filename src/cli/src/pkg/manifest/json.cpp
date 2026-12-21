// =============================================================================
// src/cli/src/pkg/json.cpp - a minimal JSON reader/writer for the CLI DEFINITIONS.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/json.hpp.
//
// Recursive-descent parser. Depth-limited (a hostile file cannot blow the
// stack) and strict enough for package metadata: trailing garbage, trailing
// commas and control characters in strings are rejected. Object field order
// is preserved.
// =============================================================================
#include "detail/pkg/json.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace cp3::cli {

namespace {

constexpr int kMaxDepth = 64;

void appendUtf8(std::uint32_t cp, std::string& out) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

struct Parser {
    std::string_view text;
    std::size_t pos = 0;
    std::string err;

    bool fail(const std::string& message) {
        if (err.empty()) {
            err = message + " at offset " + std::to_string(pos);
        }
        return false;
    }

    bool atEnd() const { return pos >= text.size(); }
    char peek() const { return text[pos]; }

    void skipWs() {
        while (!atEnd() && (peek() == ' ' || peek() == '\t' || peek() == '\r' ||
                            peek() == '\n')) {
            ++pos;
        }
    }

    bool parseValue(JsonValue& out, int depth) {
        if (depth > kMaxDepth) return fail("JSON nesting too deep");
        skipWs();
        if (atEnd()) return fail("unexpected end of JSON");
        const char c = peek();
        if (c == '{') return parseObject(out, depth);
        if (c == '[') return parseArray(out, depth);
        if (c == '"') {
            out = JsonValue{};
            out.type = JsonValue::Type::String;
            return parseString(out.string);
        }
        if (c == 't' || c == 'f') return parseBool(out, c == 't');
        if (c == 'n') return parseNull(out);
        if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
        return fail("unexpected character in JSON");
    }

    bool parseObject(JsonValue& out, int depth) {
        out = JsonValue{};
        out.type = JsonValue::Type::Object;
        ++pos;  // '{'
        skipWs();
        if (!atEnd() && peek() == '}') {
            ++pos;
            return true;
        }
        for (;;) {
            skipWs();
            std::string key;
            if (atEnd() || peek() != '"') return fail("expected object key");
            if (!parseString(key)) return false;
            skipWs();
            if (atEnd() || peek() != ':') return fail("expected ':'");
            ++pos;
            JsonValue value;
            if (!parseValue(value, depth + 1)) return false;
            out.keys.push_back(std::move(key));
            out.values.push_back(std::move(value));
            skipWs();
            if (atEnd()) return fail("unterminated object");
            if (peek() == ',') {
                ++pos;
                continue;
            }
            if (peek() == '}') {
                ++pos;
                return true;
            }
            return fail("expected ',' or '}'");
        }
    }

    bool parseArray(JsonValue& out, int depth) {
        out = JsonValue{};
        out.type = JsonValue::Type::Array;
        ++pos;  // '['
        skipWs();
        if (!atEnd() && peek() == ']') {
            ++pos;
            return true;
        }
        for (;;) {
            JsonValue value;
            if (!parseValue(value, depth + 1)) return false;
            out.array.push_back(std::move(value));
            skipWs();
            if (atEnd()) return fail("unterminated array");
            if (peek() == ',') {
                ++pos;
                continue;
            }
            if (peek() == ']') {
                ++pos;
                return true;
            }
            return fail("expected ',' or ']'");
        }
    }

    bool parseString(std::string& out) {
        ++pos;  // '"'
        out.clear();
        while (!atEnd()) {
            const unsigned char c = static_cast<unsigned char>(text[pos]);
            if (c == '"') {
                ++pos;
                return true;
            }
            if (c < 0x20) return fail("control character in string");
            if (c != '\\') {
                out.push_back(static_cast<char>(c));
                ++pos;
                continue;
            }
            ++pos;
            if (atEnd()) return fail("unterminated escape");
            const char esc = text[pos++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = 0;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        cp = combineSurrogate(cp);
                    }
                    appendUtf8(cp, out);
                    break;
                }
                default: return fail("invalid escape");
            }
        }
        return fail("unterminated string");
    }

    bool parseHex4(std::uint32_t& cp) {
        if (pos + 4 > text.size()) return fail("truncated \\u escape");
        cp = 0;
        for (int i = 0; i < 4; ++i) {
            const int d = hexDigit(text[pos++]);
            if (d < 0) return fail("bad hex digit in \\u escape");
            cp = (cp << 4) | static_cast<std::uint32_t>(d);
        }
        return true;
    }

    // High surrogate: consume a following "\uDCxx" low surrogate when
    // present; otherwise keep the lone surrogate's code point.
    std::uint32_t combineSurrogate(std::uint32_t high) {
        if (pos + 6 <= text.size() && text[pos] == '\\' && text[pos + 1] == 'u') {
            std::uint32_t low = 0;
            const std::size_t save = pos;
            pos += 2;
            if (parseHex4(low) && low >= 0xDC00 && low <= 0xDFFF) {
                return 0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00);
            }
            pos = save;
        }
        return high;
    }

    bool parseBool(JsonValue& out, bool value) {
        const std::string_view word = value ? "true" : "false";
        if (text.substr(pos, word.size()) != word) return fail("invalid literal");
        pos += word.size();
        out = JsonValue{};
        out.type = JsonValue::Type::Bool;
        out.boolean = value;
        return true;
    }

    bool parseNull(JsonValue& out) {
        if (text.substr(pos, 4) != "null") return fail("invalid literal");
        pos += 4;
        out = JsonValue{};
        out.type = JsonValue::Type::Null;
        return true;
    }

    bool parseNumber(JsonValue& out) {
        const std::size_t start = pos;
        if (!atEnd() && peek() == '-') ++pos;
        bool anyDigit = false;
        while (!atEnd() && peek() >= '0' && peek() <= '9') {
            ++pos;
            anyDigit = true;
        }
        if (!anyDigit) return fail("invalid number");
        if (!atEnd() && peek() == '.') {
            ++pos;
            bool frac = false;
            while (!atEnd() && peek() >= '0' && peek() <= '9') {
                ++pos;
                frac = true;
            }
            if (!frac) return fail("invalid number");
        }
        if (!atEnd() && (peek() == 'e' || peek() == 'E')) {
            ++pos;
            if (!atEnd() && (peek() == '+' || peek() == '-')) ++pos;
            bool exp = false;
            while (!atEnd() && peek() >= '0' && peek() <= '9') {
                ++pos;
                exp = true;
            }
            if (!exp) return fail("invalid number");
        }
        const std::string token(text.substr(start, pos - start));
        out = JsonValue{};
        out.type = JsonValue::Type::Number;
        out.number = std::strtod(token.c_str(), nullptr);
        // Preserve exact digits for integer identifiers larger than a double can hold.
        out.string = token;
        return true;
    }
};

void writeQuoted(std::string_view s, std::string& out) {
    out.push_back('"');
    for (char raw : s) {
        const unsigned char c = static_cast<unsigned char>(raw);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    static const char* hex = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(hex[(c >> 4) & 0xF]);
                    out.push_back(hex[c & 0xF]);
                } else {
                    out.push_back(raw);
                }
                break;
        }
    }
    out.push_back('"');
}

}  // namespace

const JsonValue* JsonValue::find(std::string_view key) const noexcept {
    if (type != Type::Object) return nullptr;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (keys[i] == key) return &values[i];
    }
    return nullptr;
}

JsonValue* JsonValue::find(std::string_view key) noexcept {
    return const_cast<JsonValue*>(static_cast<const JsonValue&>(*this).find(key));
}

JsonValue JsonValue::object() {
    JsonValue value;
    value.type = Type::Object;
    return value;
}

JsonValue JsonValue::arrayValue() {
    JsonValue value;
    value.type = Type::Array;
    return value;
}

JsonValue JsonValue::text(std::string text) {
    JsonValue value;
    value.type = Type::String;
    value.string = std::move(text);
    return value;
}

JsonValue JsonValue::integer(int n) {
    JsonValue value;
    value.type = Type::Number;
    value.number = n;
    return value;
}

JsonValue JsonValue::truth(bool b) {
    JsonValue value;
    value.type = Type::Bool;
    value.boolean = b;
    return value;
}

void JsonValue::set(std::string key, JsonValue value) {
    if (!isObject()) *this = object();
    if (auto* prior = find(key)) *prior = std::move(value);
    else {
        keys.push_back(std::move(key));
        values.push_back(std::move(value));
    }
}

bool JsonValue::erase(std::string_view key) {
    if (!isObject()) return false;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (keys[i] != key) continue;
        keys.erase(keys.begin() + i);
        values.erase(values.begin() + i);
        return true;
    }
    return false;
}

namespace {
void dumpJson(const JsonValue& value, unsigned indent, unsigned depth,
              std::string& out) {
    switch (value.type) {
        case JsonValue::Type::Null: out += "null"; return;
        case JsonValue::Type::Bool: out += value.boolean ? "true" : "false"; return;
        case JsonValue::Type::Number: {
            char buffer[64];
            std::snprintf(buffer, sizeof(buffer), "%.17g", value.number);
            out += buffer;
            return;
        }
        case JsonValue::Type::String: out += jsonQuote(value.string); return;
        default: break;
    }
    const bool object = value.isObject();
    out += object ? '{' : '[';
    const auto& values = object ? value.values : value.array;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i) out += ',';
        if (indent) out += "\n" + std::string((depth + 1) * indent, ' ');
        if (object) {
            out += jsonQuote(value.keys[i]);
            out += indent ? ": " : ":";
        }
        dumpJson(values[i], indent, depth + 1, out);
    }
    if (indent && !values.empty()) out += "\n" + std::string(depth * indent, ' ');
    out += object ? '}' : ']';
}
}  // namespace

std::string JsonValue::dump(unsigned indent) const {
    std::string out;
    dumpJson(*this, indent, 0, out);
    if (indent) out += '\n';
    return out;
}

const std::string* JsonValue::stringField(std::string_view key) const noexcept {
    const JsonValue* value = find(key);
    if (value == nullptr || value->type != Type::String) return nullptr;
    return &value->string;
}

const JsonValue* JsonValue::arrayField(std::string_view key) const noexcept {
    const JsonValue* value = find(key);
    if (value == nullptr || value->type != Type::Array) return nullptr;
    return value;
}

bool JsonValue::parse(std::string_view text, JsonValue& out, std::string& err) {
    // Strip a leading UTF-8 BOM when present. Many editors and tools emit one,
    // and package.json/.cp3pak manifests are commonly hand-touched; the parse
    // should not fail at offset 0 on a file a text editor wrote. The offset
    // bookkeeping stays in original bytes by starting the cursor after the
    // BOM rather than shortening the buffer.
    std::size_t bom = 0;
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        bom = 3;
    }
    Parser parser;
    parser.text = text;
    parser.pos = bom;
    JsonValue value;
    if (!parser.parseValue(value, 0)) {
        err = parser.err.empty() ? "invalid JSON" : parser.err;
        return false;
    }
    parser.skipWs();
    if (!parser.atEnd()) {
        err = "trailing characters after JSON value at offset " +
              std::to_string(parser.pos);
        return false;
    }
    out = std::move(value);
    return true;
}

std::string jsonQuote(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    writeQuoted(s, out);
    return out;
}

}  // namespace cp3::cli
