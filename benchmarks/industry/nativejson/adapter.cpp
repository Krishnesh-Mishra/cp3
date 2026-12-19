// A participant in Milo Yip's nativejson-benchmark (pinned in upstream.json).
// This adapter calls the existing private CP3 runtime; no public CP3 DOM API.
#include "test.h"

#include <memory>
#include <string>
#include <utility>

#include "cp3/std/json.hpp"

namespace {
namespace json = cp3::runtime::json;

class Document final : public ParseResultBase {
public:
    explicit Document(json::Value result) : value(std::move(result)) {}
    json::Value value;
};

class Text final : public StringResultBase {
public:
    explicit Text(std::string result) : value_(std::move(result)) {}
    const char* c_str() const override { return value_.c_str(); }
private:
    std::string value_;
};

void count(const json::Value& v, Stat& stat) {
    switch (v.kind) {
        case json::Value::Kind::Null: ++stat.nullCount; break;
        case json::Value::Kind::Bool:
            if (v.boolean) ++stat.trueCount;
            else ++stat.falseCount;
            break;
        case json::Value::Kind::Number: ++stat.numberCount; break;
        case json::Value::Kind::String:
            ++stat.stringCount;
            stat.stringLength += v.text.size();
            break;
        case json::Value::Kind::Array:
            ++stat.arrayCount;
            stat.elementCount += v.items.size();
            for (const auto& item : v.items) count(item, stat);
            break;
        case json::Value::Kind::Object:
            ++stat.objectCount;
            stat.memberCount += v.fields.size();
            for (const auto& field : v.fields) {
                // The upstream oracle counts member names as strings too.
                ++stat.stringCount;
                stat.stringLength += field.key.size();
                count(field.value, stat);
            }
            break;
        case json::Value::Kind::Undefined: break; // Cannot come from parseText().
    }
}

template <class Read>
bool parseSingleton(const char* input, json::Value::Kind kind, Read read) {
    try {
        auto root = json::parseText(std::string(input));
        if (root.kind != json::Value::Kind::Array || root.items.size() != 1 ||
            root.items.front().kind != kind) return false;
        read(root.items.front());
        return true;
    } catch (const json::ParseError&) {
        return false;
    }
}

class CP3RuntimeTest final : public TestBase {
public:
    CP3RuntimeTest() { name_ = GetName(); }
    const char* GetName() const override { return "CP3 runtime (C++)"; }
    const char* GetFilename() const override { return __FILE__; }

    ParseResultBase* Parse(const char* input, std::size_t length) const override {
        try {
            // CP3's private parser accepts an owning std::string, so this
            // length-respecting API adaptation belongs to the Parse cost.
            return new Document(json::parseText(std::string(input, length)));
        } catch (const json::ParseError&) {
            return nullptr;
        }
    }
    StringResultBase* Stringify(const ParseResultBase* parsed) const override {
        return new Text(json::stringify(static_cast<const Document*>(parsed)->value));
    }
    StringResultBase* Prettify(const ParseResultBase* parsed) const override {
        return new Text(json::stringify(static_cast<const Document*>(parsed)->value, 4));
    }
    bool Statistics(const ParseResultBase* parsed, Stat* stat) const override {
        *stat = {};
        count(static_cast<const Document*>(parsed)->value, *stat);
        return true;
    }
    bool ParseDouble(const char* input, double* out) const override {
        return parseSingleton(input, json::Value::Kind::Number,
            [out](const json::Value& value) { *out = value.number; });
    }
    bool ParseString(const char* input, std::string& out) const override {
        return parseSingleton(input, json::Value::Kind::String,
            [&out](json::Value& value) { out = std::move(value.text); });
    }
    // No SAX override: traversing this DOM would not be a comparable SAX test.
};

REGISTER_TEST(CP3RuntimeTest);
} // namespace
