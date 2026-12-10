// json-stream-incremental (cpp entry) -- feed a 7,804,373-byte JSON array
// text to a hand-written incremental scanner in 64-byte fragments, extract
// each record object when its closing brace completes, hand-extract its
// fields from the record substring, and fold them.
//
// The C++ standard library has no JSON parser, so no JSON library is used:
// the hand extraction below finds "id":, "score":, "name":" and "tags":[
// in the single completed record and reads the unsigned integers and
// quoted-string lengths there (see README). The scanner state transitions
// are the shared pseudocode in the README.
//
// Build: g++ -std=c++20 -O2 -o json-stream-incremental.exe main.cpp
// Run:   json-stream-incremental.exe
//
// Expected output: 647211,120000.
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string>

static const int RECORDS = 120000;
static const std::size_t FRAG = 64;
static const long long MOD = 1000003;

static std::string buildText() {
    std::string out;
    out.reserve(7900000);
    out.push_back('[');
    for (int n = 0; n < RECORDS; n++) {
        if (n > 0) out.push_back(',');
        out += "{\"id\":";
        out += std::to_string(n);
        out += ",\"score\":";
        out += std::to_string((n * 29) % 100000);
        out += ",\"name\":\"item-";
        out += std::to_string(n);
        out += "\",\"tags\":[\"a\",\"bb\"]}";
    }
    out.push_back(']');
    return out;
}

// Unsigned integer immediately after pat in s.
static long long parseUintAfter(const std::string& s, const char* pat) {
    std::size_t p = s.find(pat) + std::string(pat).size();
    long long v = 0;
    while (p < s.size() && s[p] >= '0' && s[p] <= '9') {
        v = v * 10 + (s[p] - '0');
        p++;
    }
    return v;
}

// Length of the quoted string immediately after pat in s.
static long long quotedLenAfter(const std::string& s, const char* pat) {
    std::size_t p = s.find(pat) + std::string(pat).size();
    std::size_t q = s.find('"', p);
    return static_cast<long long>(q - p);
}

// Sum of the lengths of the quoted strings in the tags array of s.
static long long tagLenSum(const std::string& s) {
    const char* pat = "\"tags\":[";
    std::size_t p = s.find(pat) + std::string(pat).size();
    long long sum = 0;
    while (p < s.size() && s[p] != ']') {
        if (s[p] == '"') {
            std::size_t q = s.find('"', p + 1);
            sum += static_cast<long long>(q - (p + 1));
            p = q + 1;
        } else {
            p++;
        }
    }
    return sum;
}

int main() {
    std::string text = buildText();

    int depth = 0;
    bool inStr = false;
    bool esc = false;
    bool inRec = false;
    std::string rec;
    long long h = 0;
    long long count = 0;

    for (std::size_t off = 0; off < text.size(); off += FRAG) {
        std::size_t end = std::min(off + FRAG, text.size());
        for (std::size_t k = off; k < end; k++) {
            char c = text[k];
            if (inRec) {
                rec.push_back(c);
            }
            if (inStr) {
                if (esc) {
                    esc = false;
                } else if (c == '\\') {
                    esc = true;
                } else if (c == '"') {
                    inStr = false;
                }
            } else {
                if (c == '"') {
                    inStr = true;
                    esc = false;
                } else if (c == '{') {
                    if (depth == 1 && !inRec) {
                        inRec = true;
                        rec.assign(1, c);
                    }
                    depth++;
                } else if (c == '[') {
                    depth++;
                } else if (c == '}') {
                    depth--;
                    if (inRec && depth == 1) {
                        long long id = parseUintAfter(rec, "\"id\":");
                        long long score = parseUintAfter(rec, "\"score\":");
                        long long nameLen = quotedLenAfter(rec, "\"name\":\"");
                        long long tagSum = tagLenSum(rec);
                        h = (h * 31 + id + score + nameLen + tagSum) % MOD;
                        count++;
                        inRec = false;
                        rec.clear();
                    }
                } else if (c == ']') {
                    depth--;
                }
            }
        }
    }

    std::printf("%lld,%lld\n", h, count);
    return 0;
}
