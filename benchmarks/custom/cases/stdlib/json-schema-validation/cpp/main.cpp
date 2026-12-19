// json-schema-validation (cpp entry) -- generate DOCS JSON texts, parse each
// with a small hand-rolled dynamic parser (the C++ standard library has no
// JSON parser; the parser below follows the same Map/List/scalar design as
// the Java precedent in json-parse-large, written into this entry only), and
// validate the resulting tree against a schema-as-data structure. Prints six
// comma-joined counts: valid,missing,type,enum,range,item.
//
// Build:  g++ -std=c++20 -O2 -o json-schema-validation.exe main.cpp
// Run:    json-schema-validation.exe
// Expected output: 35232,937,923,994,966,948 (see the task README).
//
// Generation (identical in every language): doc i (0 <= i < 40000) is
// {"id":i,"name":NAMES[i%4],"score":(i*29)%100000,"tags":["t"+(i%10),"x"],
// "profile":{"age":18+(i%60),"active":true}}, built as JSON text. A separate
// LCG32 (seed 305419896, a=1664525, c=1013904223, mod 2^32) advances once per
// doc: if next()%100 < 12 the doc is defective and a second draw picks the
// class next()%5 (0 missing, 1 type, 2 enum, 3 range, 4 item-type), with the
// exact injection rules in the README. The validator checks in the global
// class order missing -> type -> enum -> range -> item-type and counts only
// the first failure per doc.

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

static const int DOCS = 40000;
static const char* NAMES[4] = {"alpha", "beta", "gamma", "delta"};

// ----- minimal dynamic JSON parser (hand-rolled, this entry only) ----------

struct Value {
    enum Kind { Null, Bool, Int, Double, String, Array, Object } kind = Null;
    bool b = false;
    long long i = 0;
    double d = 0.0;
    std::string s;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;

    static Value makeBool(bool v) { Value x; x.kind = Bool; x.b = v; return x; }
    static Value makeInt(long long v) { Value x; x.kind = Int; x.i = v; return x; }
    static Value makeDouble(double v) { Value x; x.kind = Double; x.d = v; return x; }
    static Value makeString(std::string v) { Value x; x.kind = String; x.s = std::move(v); return x; }
};

struct Parser {
    const std::string& text;
    std::size_t pos = 0;
    explicit Parser(const std::string& t) : text(t) {}

    void skipWs() {
        while (pos < text.size()) {
            char c = text[pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') pos++;
            else break;
        }
    }

    bool consume(char c) {
        skipWs();
        if (pos < text.size() && text[pos] == c) { pos++; return true; }
        return false;
    }

    void expectLit(const char* lit) {
        std::size_t n = std::string(lit).size();
        if (text.compare(pos, n, lit) != 0) std::abort();
        pos += n;
    }

    Value parseValue() {
        skipWs();
        char c = text[pos];
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == '"') return Value::makeString(parseString());
        if (c == 't') { expectLit("true"); return Value::makeBool(true); }
        if (c == 'f') { expectLit("false"); return Value::makeBool(false); }
        if (c == 'n') { expectLit("null"); return Value(); }
        return parseNumber();
    }

    Value parseObject() {
        Value v; v.kind = Value::Object;
        pos++; // '{'
        skipWs();
        if (text[pos] == '}') { pos++; return v; }
        while (true) {
            skipWs();
            std::string key = parseString();
            skipWs();
            pos++; // ':'
            Value val = parseValue();
            v.obj.emplace_back(std::move(key), std::move(val));
            skipWs();
            char n = text[pos++];
            if (n == '}') break;
        }
        return v;
    }

    Value parseArray() {
        Value v; v.kind = Value::Array;
        pos++; // '['
        skipWs();
        if (text[pos] == ']') { pos++; return v; }
        while (true) {
            v.arr.push_back(parseValue());
            skipWs();
            char n = text[pos++];
            if (n == ']') break;
        }
        return v;
    }

    std::string parseString() {
        pos++; // opening quote
        std::string out;
        while (true) {
            char c = text[pos++];
            if (c == '"') break;
            if (c != '\\') { out.push_back(c); continue; }
            char e = text[pos++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned cp = 0;
                    for (int k = 0; k < 4; k++) {
                        char h = text[pos++];
                        cp *= 16;
                        if (h >= '0' && h <= '9') cp += (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') cp += (unsigned)(h - 'a' + 10);
                        else cp += (unsigned)(h - 'A' + 10);
                    }
                    // Generated texts are ASCII; emit the BMP scalar as UTF-8.
                    if (cp < 0x80) out.push_back((char)cp);
                    else if (cp < 0x800) {
                        out.push_back((char)(0xC0 | (cp >> 6)));
                        out.push_back((char)(0x80 | (cp & 0x3F)));
                    } else {
                        out.push_back((char)(0xE0 | (cp >> 12)));
                        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
                        out.push_back((char)(0x80 | (cp & 0x3F)));
                    }
                    break;
                }
                default: std::abort();
            }
        }
        return out;
    }

    Value parseNumber() {
        std::size_t start = pos;
        bool floating = false;
        while (pos < text.size()) {
            char c = text[pos];
            if (std::isdigit((unsigned char)c) || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
                if (c == '.' || c == 'e' || c == 'E') floating = true;
                pos++;
            } else break;
        }
        std::string tok = text.substr(start, pos - start);
        if (floating) return Value::makeDouble(std::strtod(tok.c_str(), nullptr));
        return Value::makeInt(std::strtoll(tok.c_str(), nullptr, 10));
    }
};

// ----- schema as data --------------------------------------------------------

struct FieldSpec {
    std::string name;
    std::string type; // integer|string|boolean|array|object
    bool hasRange = false;
    long long min = 0;
    long long max = 0;
    std::vector<std::string> enumValues; // empty = no enum rule
    std::string item;                    // empty = no item rule
    std::vector<FieldSpec> fields;       // nested object fields
};

struct FlatField {
    std::string path;
    const FieldSpec* spec;
};

static FieldSpec intField(const std::string& name, long long mn, long long mx) {
    FieldSpec f; f.name = name; f.type = "integer"; f.hasRange = true; f.min = mn; f.max = mx;
    return f;
}

static std::vector<FieldSpec> schemaFields() {
    std::vector<FieldSpec> fields;
    fields.push_back(intField("id", 0, 1000000));
    FieldSpec name; name.name = "name"; name.type = "string";
    name.enumValues = {"alpha", "beta", "gamma", "delta"};
    fields.push_back(name);
    fields.push_back(intField("score", 0, 100000));
    FieldSpec tags; tags.name = "tags"; tags.type = "array"; tags.item = "string";
    fields.push_back(tags);
    FieldSpec profile; profile.name = "profile"; profile.type = "object";
    profile.fields.push_back(intField("age", 0, 120));
    FieldSpec active; active.name = "active"; active.type = "boolean";
    profile.fields.push_back(active);
    fields.push_back(profile);
    return fields;
}

static void flattenInto(const std::vector<FieldSpec>& fields, const std::string& prefix,
                        std::vector<FlatField>& out) {
    for (const FieldSpec& f : fields) {
        std::string path = prefix + f.name;
        out.push_back({path, &f});
        if (!f.fields.empty()) flattenInto(f.fields, path + ".", out);
    }
}

// Lookup status: 0 found, 1 missing, 2 skip (ancestor missing / not object).
static const Value* lookup(const Value& doc, const std::string& path, int& status) {
    std::vector<std::string> parts;
    std::size_t at = 0;
    while (true) {
        std::size_t dot = path.find('.', at);
        parts.push_back(path.substr(at, dot == std::string::npos ? std::string::npos : dot - at));
        if (dot == std::string::npos) break;
        at = dot + 1;
    }
    const Value* cur = &doc;
    for (std::size_t k = 0; k + 1 < parts.size(); k++) {
        if (cur->kind != Value::Object) { status = 2; return nullptr; }
        const Value* next = nullptr;
        for (const auto& kv : cur->obj) if (kv.first == parts[k]) { next = &kv.second; break; }
        if (!next) { status = 2; return nullptr; }
        cur = next;
    }
    if (cur->kind != Value::Object) { status = 2; return nullptr; }
    for (const auto& kv : cur->obj) {
        if (kv.first == parts.back()) { status = 0; return &kv.second; }
    }
    status = 1;
    return nullptr;
}

static bool typeMatches(const Value& v, const std::string& typeName) {
    if (typeName == "integer") {
        if (v.kind == Value::Int) return true;
        if (v.kind == Value::Double) return v.d == (double)(long long)v.d;
        return false;
    }
    if (typeName == "string") return v.kind == Value::String;
    if (typeName == "boolean") return v.kind == Value::Bool;
    if (typeName == "array") return v.kind == Value::Array;
    if (typeName == "object") return v.kind == Value::Object;
    return false;
}

static long long asInt(const Value& v) {
    return v.kind == Value::Int ? v.i : (long long)v.d;
}

static int classify(const Value& doc, const std::vector<FlatField>& flat) {
    int status = 0;
    // 1: missing, in flattened field order (every field is required).
    for (const FlatField& f : flat) {
        lookup(doc, f.path, status);
        if (status == 1) return 1;
    }
    // 2: type, in the same field order.
    for (const FlatField& f : flat) {
        const Value* v = lookup(doc, f.path, status);
        if (status != 0) continue;
        if (!typeMatches(*v, f.spec->type)) return 2;
    }
    // 3: enum.
    for (const FlatField& f : flat) {
        if (!f.spec->enumValues.empty()) {
            const Value* v = lookup(doc, f.path, status);
            if (status != 0) continue;
            bool found = false;
            for (const std::string& allowed : f.spec->enumValues) {
                if (v->s == allowed) { found = true; break; }
            }
            if (!found) return 3;
        }
    }
    // 4: range.
    for (const FlatField& f : flat) {
        if (f.spec->hasRange) {
            const Value* v = lookup(doc, f.path, status);
            if (status != 0) continue;
            long long n = asInt(*v);
            if (n < f.spec->min || n > f.spec->max) return 4;
        }
    }
    // 5: item-type.
    for (const FlatField& f : flat) {
        if (!f.spec->item.empty()) {
            const Value* v = lookup(doc, f.path, status);
            if (status != 0) continue;
            for (const Value& element : v->arr) {
                if (!typeMatches(element, f.spec->item)) return 5;
            }
        }
    }
    return 0;
}

// ----- generation ------------------------------------------------------------

struct Lcg32 {
    uint32_t state;
    explicit Lcg32(uint32_t seed) : state(seed) {}
    uint32_t next() { state = state * 1664525u + 1013904223u; return state; }
};

static std::string buildText(int i, int defect) {
    // defect: -1 none, else 0..4. Fragment values are ready JSON text.
    std::string idFrag = std::to_string(i);
    std::string nameFrag = std::string("\"") + NAMES[i % 4] + "\"";
    std::string scoreFrag = std::to_string((i * 29) % 100000);
    std::string tagsFrag = std::string("[\"t") + std::to_string(i % 10) + "\",\"x\"]";
    std::string ageFrag = std::to_string(18 + (i % 60));

    int missingChoice = defect == 0 ? i % 5 : -1;
    if (defect == 1) {
        switch (i % 3) { // 0 id, 1 score, 2 profile.age
            case 0: idFrag = "\"bad\""; break;
            case 1: scoreFrag = "\"bad\""; break;
            default: ageFrag = "\"bad\""; break;
        }
    } else if (defect == 2) {
        nameFrag = "\"omega\"";
    } else if (defect == 3) {
        if (i % 2 == 0) scoreFrag = "100001";
        else ageFrag = "121";
    } else if (defect == 4) {
        tagsFrag = "[7,\"x\"]";
    }

    std::string out = "{";
    bool first = true;
    auto add = [&](const std::string& part) {
        if (!first) out += ",";
        first = false;
        out += part;
    };
    if (missingChoice != 0) add("\"id\":" + idFrag);
    if (missingChoice != 1) add("\"name\":" + nameFrag);
    if (missingChoice != 2) add("\"score\":" + scoreFrag);
    if (missingChoice != 3) add("\"tags\":" + tagsFrag);
    if (missingChoice != 4) add("\"profile\":{\"age\":" + ageFrag + ",\"active\":true}");
    else add("\"profile\":{\"active\":true}");
    out += "}";
    return out;
}

int main() {
    std::vector<FieldSpec> schema = schemaFields();
    std::vector<FlatField> flat;
    flattenInto(schema, "", flat);

    long long counts[6] = {0, 0, 0, 0, 0, 0};
    Lcg32 rng(305419896u);
    for (int i = 0; i < DOCS; i++) {
        int defect = -1;
        if (rng.next() % 100 < 12) defect = (int)(rng.next() % 5);
        std::string text = buildText(i, defect);
        Parser parser(text);
        Value doc = parser.parseValue();
        counts[classify(doc, flat)]++;
    }
    std::printf("%lld,%lld,%lld,%lld,%lld,%lld\n",
                counts[0], counts[1], counts[2], counts[3], counts[4], counts[5]);
    return 0;
}
