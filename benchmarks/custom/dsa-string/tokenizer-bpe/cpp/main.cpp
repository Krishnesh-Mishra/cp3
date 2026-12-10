#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

const int TEXT_BYTES = 300000;
const int MERGES = 64;
const int MOD = 1000003;

const char* WORDS[64] = {
    "time", "year", "work", "home", "over", "under", "river", "stone",
    "forest", "mountain", "garden", "silver", "golden", "winter",
    "summer", "spring", "autumn", "morning", "evening", "window",
    "village", "planet", "harbor", "meadow", "breeze", "cloud", "storm",
    "thunder", "lightning", "rainbow", "sunshine", "moonlight",
    "starlight", "firefly", "butterfly", "dragonfly", "ladybug",
    "grasshopper", "caterpillar", "honeybee", "dragon", "phoenix",
    "unicorn", "griffin", "wizard", "knight", "warrior", "healer",
    "archer", "rogue", "bard", "monk", "priest", "temple", "castle",
    "tower", "bridge", "tunnel", "canyon", "valley", "desert", "oasis",
    "island", "lagoon",
};

int main() {
    // Text: LCG32 seed 4242; append WORDS[next() % 64] + " " until the
    // byte length reaches TEXT_BYTES (the final word may overshoot).
    std::uint32_t state = 4242;
    std::vector<int> text;
    text.reserve(TEXT_BYTES + 16);
    while (static_cast<int>(text.size()) < TEXT_BYTES) {
        state = state * 1664525u + 1013904223u;
        const std::string word = WORDS[state % 64];
        for (char ch : word) {
            text.push_back(static_cast<unsigned char>(ch));
        }
        text.push_back(32);
    }

    // Fixed merge table: LCG32 seed 777 picks a word, then a position
    // inside it; the pair is the two bytes at that position. Rank r
    // creates token id 256 + r. (See README for why this differs from
    // the naive next() % (256 + r) draw.)
    state = 777;
    std::vector<int> pair_a;
    std::vector<int> pair_b;
    pair_a.reserve(MERGES);
    pair_b.reserve(MERGES);
    for (int r = 0; r < MERGES; ++r) {
        state = state * 1664525u + 1013904223u;
        const std::string word = WORDS[state % 64];
        state = state * 1664525u + 1013904223u;
        const int pos = static_cast<int>(state % (word.size() - 1));
        pair_a.push_back(static_cast<unsigned char>(word[pos]));
        pair_b.push_back(static_cast<unsigned char>(word[pos + 1]));
    }

    // Encode: token ids start as the text bytes; one left-to-right pass
    // per rank merges every non-overlapping occurrence of the pair.
    std::vector<int> toks = text;
    long long merged_total = 0;
    for (int r = 0; r < MERGES; ++r) {
        const int a = pair_a[r];
        const int b = pair_b[r];
        const int new_id = 256 + r;
        std::vector<int> out;
        out.reserve(toks.size());
        const int n = static_cast<int>(toks.size());
        int i = 0;
        while (i < n) {
            if (i + 1 < n && toks[i] == a && toks[i + 1] == b) {
                out.push_back(new_id);
                i += 2;
                ++merged_total;
            } else {
                out.push_back(toks[i]);
                ++i;
            }
        }
        toks.swap(out);
    }

    // Fold the encoded ids.
    int h = 0;
    for (int tok : toks) {
        h = (h * 31 + tok) % MOD;
    }

    // Decode by iterative expansion over an explicit stack, then fold
    // both byte sequences and compare them (and the bytes themselves).
    std::vector<int> decoded;
    decoded.reserve(text.size());
    std::vector<int> stack(2 * toks.size() + 64, 0);
    int sp = 0;
    for (int tok : toks) {
        stack[sp] = tok;
        ++sp;
        while (sp > 0) {
            --sp;
            const int x = stack[sp];
            if (x < 256) {
                decoded.push_back(x);
            } else {
                stack[sp] = pair_b[x - 256];
                ++sp;
                stack[sp] = pair_a[x - 256];
                ++sp;
            }
        }
    }

    int decoded_match = 1;
    int h_text = 0;
    int h_decoded = 0;
    if (decoded.size() != text.size()) {
        decoded_match = 0;
    } else {
        const int n = static_cast<int>(text.size());
        for (int i = 0; i < n; ++i) {
            h_text = (h_text * 31 + text[i]) % MOD;
            h_decoded = (h_decoded * 31 + decoded[i]) % MOD;
            if (text[i] != decoded[i]) decoded_match = 0;
        }
        if (h_text != h_decoded) decoded_match = 0;
    }

    std::cout << toks.size() << '\n' << h << '\n' << merged_total << '\n'
              << decoded_match << '\n';
}
