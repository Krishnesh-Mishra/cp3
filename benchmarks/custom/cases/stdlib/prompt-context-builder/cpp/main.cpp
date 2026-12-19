// prompt-context-builder (cpp entry) -- simulated chat prompt context:
// an 8192-character system string, a sliding window of at most 400 messages
// (oldest evicted from the front of a vector), and every 25 steps a
// hand-written serialization of the whole context built from a parts
// vector plus a manual join. The escape rule is backslash -> "\\" and
// quote -> "\"; no JSON library is used for serialization. Same workload
// and output as every other entry (see the case README).
//
// Build:  g++ -std=c++20 -O3 -o prompt-context-builder.exe main.cpp
// Run:    prompt-context-builder.exe

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

static const std::int64_t kSystemLen = 8192;
static const std::int64_t kWindow = 400;
static const std::int64_t kSteps = 30000;
static const std::int64_t kMod = 1000000007;

// C++ std::string has no replace-all spelling, so the same escape rule
// (backslash -> "\\", quote -> "\") is written out directly here.
static std::string escapeText(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        if (c == '\\' || c == '"') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

static std::string buildSystem() {
    std::string system;
    system.reserve(kSystemLen);
    for (std::int64_t i = 0; i < kSystemLen; ++i) {
        system.push_back(static_cast<char>(32 + ((i * 31) % 95)));
    }
    return system;
}

int main() {
    const std::string system = buildSystem();
    std::vector<std::string> window;
    std::int64_t total = 0;
    for (std::int64_t s = 0; s < kSteps; ++s) {
        const std::int64_t start = (s * 7919) % (kSystemLen - 512);
        const std::int64_t toolLen = 128 + (s % 128);
        std::string tool;
        tool.reserve(toolLen);
        for (std::int64_t j = 0; j < toolLen; ++j) {
            tool.push_back(static_cast<char>(32 + (((s * 131 + j * 17) % 95))));
        }
        const std::string message =
            system.substr(static_cast<std::size_t>(start), 512) + "|" + tool;
        window.push_back(message);
        if (static_cast<std::int64_t>(window.size()) > kWindow) {
            window.erase(window.begin());
        }
        if (s % 25 == 24) {
            std::vector<std::string> parts;
            parts.reserve(window.size() * 3 + 4);
            parts.push_back("{\"system\":\"");
            parts.push_back(escapeText(system));
            parts.push_back("\",\"messages\":[");
            for (std::size_t idx = 0; idx < window.size(); ++idx) {
                if (idx > 0) {
                    parts.push_back(",");
                }
                parts.push_back("\"");
                parts.push_back(escapeText(window[idx]));
                parts.push_back("\"");
            }
            parts.push_back("]}");
            // Manual join over the parts array (std::string has no join).
            std::size_t textLen = 0;
            for (const std::string& part : parts) {
                textLen += part.size();
            }
            std::string text;
            text.reserve(textLen);
            for (const std::string& part : parts) {
                text += part;
            }
            total = (total + static_cast<std::int64_t>(text.size()) * 31 +
                     static_cast<unsigned char>(text[0]) +
                     static_cast<unsigned char>(text[text.size() - 1])) % kMod;
        }
    }
    std::cout << total << '\n';
    return 0;
}
