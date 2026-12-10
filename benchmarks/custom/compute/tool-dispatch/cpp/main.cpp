// tool-dispatch (cpp entry) -- 1,000 named tools in a string-keyed map,
// 600,000 LCG-driven calls, hand-built serialization and byte fold.
//
// Build:  g++ -std=c++20 -O3 -o tool-dispatch.exe main.cpp
// Run:    tool-dispatch.exe
//
// Same workload and output in every language entry (README has the
// table/formulas/LCG/expected values). Map: std::unordered_map<string,
// std::function<...>>; factory makeTool(i) returns a lambda capturing
// kind/p/q by value.

#include <cstdint>
#include <functional>
#include <iostream>
#include <string>
#include <unordered_map>

static const long long MOD = 1000003LL;

static std::function<long long(long long)> makeTool(long long i) {
    long long kind = i % 8;
    long long p = i % 97;
    long long q = i % 53;
    return [kind, p, q](long long x) -> long long {
        long long r;
        if (kind == 0) r = x + p;
        else if (kind == 1) r = x * p + q;
        else if (kind == 2) r = x + q * 31;
        else if (kind == 3) r = x * x + p;
        else if (kind == 4) r = x * 3 + q;
        else if (kind == 5) r = x - p + MOD;
        else if (kind == 6) r = x + q * q;
        else r = (x + p) * (q + 1);
        return r % MOD;
    };
}

int main() {
    std::unordered_map<std::string, std::function<long long(long long)>> tools;
    tools.reserve(1000);
    for (long long i = 0; i < 1000; ++i) {
        tools["tool_" + std::to_string(i)] = makeTool(i);
    }

    std::uint32_t state = 123456789u;
    auto next = [&state]() -> std::uint32_t {
        state = state * 1664525u + 1013904223u;
        return state;
    };

    long long success = 0;
    long long fail = 0;
    long long h = 0;
    for (long long call = 0; call < 600000; ++call) {
        long long idx = next() % 1000;
        long long arg = next() % 100000;
        long long valid = next() % 100;
        std::string name;
        if (valid < 5) {
            long long bad = 1000 + (next() % 500);
            name = "tool_" + std::to_string(bad);
            ++fail;
            continue;
        }
        name = "tool_" + std::to_string(idx);
        auto it = tools.find(name);
        long long r = it->second(arg);
        std::string s = "{\"t\":\"" + name + "\",\"r\":" + std::to_string(r) + "}";
        for (char ch : s) {
            h = (h * 31 + (unsigned char)ch) % MOD;
        }
        ++success;
    }

    std::cout << success << "\n" << fail << "\n" << h << "\n";
    return 0;
}
