// template-format (cpp entry) -- hand-written template formatter over
// integer codes: records from xorshift64 seeded with 13579 are substituted
// into the template code array by scanning for '{' (123) ... '}' (125),
// hand-comparing the placeholder name codes to the known key code arrays,
// and appending hand-formatted value codes to an output code array. No
// library string substitution/format function is used anywhere.
//
// Build:  g++ -std=c++20 -O3 -o template-format.exe main.cpp
// Run:    template-format.exe

#include <cstdint>
#include <iostream>

static const std::int64_t kRecords = 20000;
static const std::int64_t kMod = 65521;

// Template codes for:
// user={name} score={score} ratio={ratio} ok={ok} items={items}
static const std::int64_t kTemplate[] = {
    117, 115, 101, 114, 61, 123, 110, 97, 109, 101, 125, 32,
    115, 99, 111, 114, 101, 61, 123, 115, 99, 111, 114, 101, 125, 32,
    114, 97, 116, 105, 111, 61, 123, 114, 97, 116, 105, 111, 125, 32,
    111, 107, 61, 123, 111, 107, 125, 32,
    105, 116, 101, 109, 115, 61, 123, 105, 116, 101, 109, 115, 125,
};
static const std::int64_t kKeyName[] = {110, 97, 109, 101};
static const std::int64_t kKeyScore[] = {115, 99, 111, 114, 101};
static const std::int64_t kKeyRatio[] = {114, 97, 116, 105, 111};
static const std::int64_t kKeyOk[] = {111, 107};
static const std::int64_t kKeyItems[] = {105, 116, 101, 109, 115};

static std::uint64_t xsNext(std::uint64_t x) {
    std::uint64_t y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    return y;
}

// Hand-written decimal formatting by divmod: digits via a reversed buffer,
// no leading zeros except 0 itself. Writes into out at outLen, returns
// the new length.
static std::int64_t appendDecimal(std::int64_t* out, std::int64_t outLen,
                                  std::int64_t value) {
    if (value == 0) {
        out[outLen] = 48;
        return outLen + 1;
    }
    std::int64_t rev[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    std::int64_t revLen = 0;
    std::int64_t t = value;
    while (t > 0) {
        rev[revLen] = 48 + (t % 10);
        revLen += 1;
        t /= 10;
    }
    std::int64_t k = revLen - 1;
    while (k >= 0) {
        out[outLen] = rev[k];
        outLen += 1;
        k -= 1;
    }
    return outLen;
}

// Hand comparison of aLen codes in a against bLen codes in b.
static bool equalCodes(const std::int64_t* a, std::int64_t aLen,
                       const std::int64_t* b, std::int64_t bLen) {
    if (aLen != bLen) return false;
    std::int64_t i = 0;
    while (i < aLen) {
        if (a[i] != b[i]) return false;
        i += 1;
    }
    return true;
}

int main() {
    const std::int64_t templateLen =
        static_cast<std::int64_t>(sizeof(kTemplate) / sizeof(kTemplate[0]));
    std::uint64_t state = 13579;
    std::int64_t total = 0;
    std::int64_t out[128] = {};
    for (std::int64_t rec = 0; rec < kRecords; ++rec) {
        std::int64_t nameCodes[5] = {};
        for (std::int64_t j = 0; j < 5; ++j) {
            state = xsNext(state);
            nameCodes[j] = 97 + static_cast<std::int64_t>(state % 26);
        }
        state = xsNext(state);
        const std::int64_t score = static_cast<std::int64_t>(state % 100000);
        state = xsNext(state);
        const std::int64_t ratioThousandths =
            static_cast<std::int64_t>(state % 100000);
        state = xsNext(state);
        const bool ok = (state % 2) == 0;
        std::int64_t items[3] = {};
        for (std::int64_t j = 0; j < 3; ++j) {
            state = xsNext(state);
            items[j] = static_cast<std::int64_t>(state % 1000);
        }

        std::int64_t outLen = 0;
        std::int64_t ti = 0;
        while (ti < templateLen) {
            const std::int64_t code = kTemplate[ti];
            if (code != 123) {
                out[outLen] = code;
                outLen += 1;
                ti += 1;
            } else {
                ti += 1; // skip '{'
                std::int64_t ph[8] = {};
                std::int64_t phLen = 0;
                while (ti < templateLen && kTemplate[ti] != 125) {
                    ph[phLen] = kTemplate[ti];
                    phLen += 1;
                    ti += 1;
                }
                ti += 1; // skip '}'
                if (equalCodes(ph, phLen, kKeyName, 4)) {
                    std::int64_t j = 0;
                    while (j < 5) {
                        out[outLen] = nameCodes[j];
                        outLen += 1;
                        j += 1;
                    }
                } else if (equalCodes(ph, phLen, kKeyScore, 5)) {
                    outLen = appendDecimal(out, outLen, score);
                } else if (equalCodes(ph, phLen, kKeyRatio, 5)) {
                    const std::int64_t intPart = ratioThousandths / 1000;
                    const std::int64_t frac = ratioThousandths % 1000;
                    outLen = appendDecimal(out, outLen, intPart);
                    out[outLen] = 46;
                    outLen += 1;
                    out[outLen] = 48 + frac / 100;
                    outLen += 1;
                    out[outLen] = 48 + (frac / 10) % 10;
                    outLen += 1;
                    out[outLen] = 48 + frac % 10;
                    outLen += 1;
                } else if (equalCodes(ph, phLen, kKeyOk, 2)) {
                    if (ok) {
                        out[outLen] = 116;
                        outLen += 1;
                        out[outLen] = 114;
                        outLen += 1;
                        out[outLen] = 117;
                        outLen += 1;
                        out[outLen] = 101;
                        outLen += 1;
                    } else {
                        out[outLen] = 102;
                        outLen += 1;
                        out[outLen] = 97;
                        outLen += 1;
                        out[outLen] = 108;
                        outLen += 1;
                        out[outLen] = 115;
                        outLen += 1;
                        out[outLen] = 101;
                        outLen += 1;
                    }
                } else if (equalCodes(ph, phLen, kKeyItems, 5)) {
                    out[outLen] = 91;
                    outLen += 1;
                    outLen = appendDecimal(out, outLen, items[0]);
                    out[outLen] = 44;
                    outLen += 1;
                    out[outLen] = 32;
                    outLen += 1;
                    outLen = appendDecimal(out, outLen, items[1]);
                    out[outLen] = 44;
                    outLen += 1;
                    out[outLen] = 32;
                    outLen += 1;
                    outLen = appendDecimal(out, outLen, items[2]);
                    out[outLen] = 93;
                    outLen += 1;
                }
            }
        }

        total = (total * 31 + outLen) % kMod;
        std::int64_t i = 0;
        while (i < outLen) {
            total = (total * 31 + out[i]) % kMod;
            i += 1;
        }
    }

    std::cout << kRecords << '\n' << total << '\n';
    return 0;
}
