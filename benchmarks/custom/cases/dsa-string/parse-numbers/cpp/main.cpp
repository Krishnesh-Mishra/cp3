#include <cstdint>
#include <iostream>
#include <vector>

const int COUNT = 200000;
const int MOD = 65521;

std::uint64_t xs_next(std::uint64_t x) {
    std::uint64_t y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

int norm(int v) {
    return ((v % MOD) + MOD) % MOD;
}

// Hand-written parse of the integer part only: optional '-' (45), then
// digits (48..57) until '.' (46). No library conversion is used.
int parseIntHand(const std::vector<int>& codes) {
    int n = static_cast<int>(codes.size());
    int idx = 0;
    int sign = 1;
    if (codes[idx] == 45) {
        sign = -1;
        idx = idx + 1;
    }
    int v = 0;
    while (idx < n && codes[idx] != 46) {
        v = v * 10 + (codes[idx] - 48);
        idx = idx + 1;
    }
    return sign * v;
}

// Hand-written parse in integer thousandths: sign * (intPart * 1000 + frac),
// where the exactly three fractional digits form frac (e.g. 007 -> 7).
int parseThousandthsHand(const std::vector<int>& codes) {
    int n = static_cast<int>(codes.size());
    int idx = 0;
    int sign = 1;
    if (codes[idx] == 45) {
        sign = -1;
        idx = idx + 1;
    }
    int intPart = 0;
    while (idx < n && codes[idx] != 46) {
        intPart = intPart * 10 + (codes[idx] - 48);
        idx = idx + 1;
    }
    idx = idx + 1;  // skip '.'
    int frac = 0;
    while (idx < n) {
        frac = frac * 10 + (codes[idx] - 48);
        idx = idx + 1;
    }
    return sign * (intPart * 1000 + frac);
}

// Hand-written format of a thousandths value back to codes by divmod:
// optional '-', integer digits via a reversed buffer, '.', then three
// zero-padded fractional digits. Writes into buf, returns its length.
int formatBack(int v, std::vector<int>& buf) {
    int len = 0;
    bool neg = v < 0;
    int mag = v;
    if (neg) mag = -v;
    if (neg) {
        buf[len] = 45;
        len = len + 1;
    }
    int intPart = mag / 1000;
    int fracPart = mag % 1000;
    if (intPart == 0) {
        buf[len] = 48;
        len = len + 1;
    } else {
        int rev[8];
        int revLen = 0;
        int t = intPart;
        while (t > 0) {
            rev[revLen] = 48 + (t % 10);
            revLen = revLen + 1;
            t = t / 10;
        }
        int k = revLen - 1;
        while (k >= 0) {
            buf[len] = rev[k];
            len = len + 1;
            k = k - 1;
        }
    }
    buf[len] = 46;
    len = len + 1;
    buf[len] = 48 + fracPart / 100;
    len = len + 1;
    buf[len] = 48 + (fracPart / 10) % 10;
    len = len + 1;
    buf[len] = 48 + fracPart % 10;
    len = len + 1;
    return len;
}

int main() {
    std::vector<std::vector<int>> entries;
    entries.reserve(COUNT);
    std::uint64_t r = 1357;
    for (int i = 0; i < COUNT; ++i) {
        r = xs_next(r);
        bool neg = (r % 4) == 0;
        r = xs_next(r);
        int intPart = static_cast<int>(r % 100000);
        r = xs_next(r);
        int fracPart = static_cast<int>(r % 1000);
        std::vector<int> codes;
        if (neg) codes.push_back(45);
        if (intPart == 0) {
            codes.push_back(48);
        } else {
            int rev[8];
            int revLen = 0;
            int t = intPart;
            while (t > 0) {
                rev[revLen] = 48 + (t % 10);
                revLen = revLen + 1;
                t = t / 10;
            }
            int k = revLen - 1;
            while (k >= 0) {
                codes.push_back(rev[k]);
                k = k - 1;
            }
        }
        codes.push_back(46);
        codes.push_back(48 + fracPart / 100);
        codes.push_back(48 + (fracPart / 10) % 10);
        codes.push_back(48 + fracPart % 10);
        entries.push_back(codes);
    }

    int total = 0;
    std::vector<int> fmtBuf(16);
    for (int i = 0; i < COUNT; ++i) {
        const std::vector<int>& codes = entries[i];
        int vi = parseIntHand(codes);
        total = (total * 31 + norm(vi)) % MOD;
        int vt = parseThousandthsHand(codes);
        total = (total * 31 + norm(vt)) % MOD;
        int flen = formatBack(vt, fmtBuf);
        for (int k = 0; k < flen; ++k) {
            total = (total * 31 + fmtBuf[k]) % MOD;
        }
    }
    std::cout << COUNT << '\n' << total << '\n';
}
