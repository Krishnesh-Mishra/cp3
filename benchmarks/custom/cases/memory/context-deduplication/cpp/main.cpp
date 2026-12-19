// context-deduplication (cpp entry) -- 4,000 conversations all assigning the
// one 64 KiB PROMPT string; every 100th is mutated to PROMPT+"|suffix-"+id;
// rolling hash over every 50th conversation's full prompt. Output: mutated
// count, then hash. See ../README.md.
//
// Build:  g++ -std=c++20 -O3 -o context-deduplication.exe main.cpp
// Run:    context-deduplication.exe
//
// std::string has value semantics: Conversation{i, prompt} copies the prompt
// buffer into each object (one allocation + copy per conversation), which
// is exactly the copying side of this row. The sharing entries (Go, Java,
// JS, Python) keep one prompt buffer total.

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

static const std::int64_t kPromptLen = 65536;
static const std::int64_t kConvs = 4000;
static const std::int64_t kMod = 1000003;

struct Conversation {
    std::int64_t id;
    std::string prompt;
};

int main() {
    std::string prompt;
    prompt.reserve((std::size_t)kPromptLen);
    for (std::int64_t i = 0; i < kPromptLen; ++i) {
        prompt.push_back(static_cast<char>(32 + ((i * 31) % 95)));
    }

    std::vector<Conversation> convs;
    convs.reserve((std::size_t)kConvs);
    for (std::int64_t i = 0; i < kConvs; ++i) {
        convs.push_back(Conversation{i, prompt});
    }

    std::int64_t mutated = 0;
    for (std::int64_t i = 0; i < kConvs; i += 100) {
        convs[(std::size_t)i].prompt =
            prompt + "|suffix-" + std::to_string(i);
        ++mutated;
    }

    std::int64_t h = 0;
    for (std::int64_t idx = 0; idx < kConvs; idx += 50) {
        for (unsigned char ch : convs[(std::size_t)idx].prompt) {
            h = (h * 31 + ch) % kMod;
        }
    }

    std::cout << mutated << "\n" << h << "\n";
    return 0;
}
