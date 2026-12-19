// runtime-soak (cpp entry) -- 2,000 sessions x 160 rounds of
// sequential mailbox receive + sleep(0) mock response + LCG update,
// with four persist/drop/reload cycles and a boolean RSS-growth check.
//
// Build:  g++ -std=c++20 -O3 -o runtime-soak.exe main.cpp
// Run:    runtime-soak.exe
//
// Same workload, same constants and same output in every language
// entry. State init: state[a] = (97*a + 13) % MOD, so session 0's
// initial constant is 13. Each round r, sessions run in order
// a = 0..1999: msg reads the predecessor's current state (session 0
// reads its initial constant 13), msg = (pred + r) % MOD; after
// std::this_thread::sleep_for(0), h = (msg*31 + a + r) % MOD;
// state[a] = (state[a]*1103515245 + 12345 + h) % MOD;
// acc = (acc + h) % MOD. After rounds 39/79/119/159 all states are
// written to a temp file (one integer per line), dropped, reloaded
// and removed. Output: acc, then 1 iff RSS growth < 512 MiB.
//
// RSS: 0 fallback, documented. Reading real RSS needs a platform
// API (GetProcessMemoryInfo/psapi on Windows), which is not C++
// stdlib; this entry stays stdlib-only, so growth is 0 and the
// boolean is 1. Raw RSS is never folded. The suite's benchlib
// peak-RSS sampler is the primary RSS observation. The loop is
// sequential, so the stdlib blocking zero sleep is the mock
// response and no event loop is needed (contrast async-fanout).

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>

namespace {

constexpr long long kSessions = 2000;
constexpr long long kRounds = 160;
constexpr long long kMod = 1000003;
constexpr long long kInit0 = 13;
constexpr long long kRssLimit = 512LL * 1024 * 1024;

long long rssBytes() { return 0; }  // stdlib-only fallback (see header)

std::vector<long long> persistAndReload(const std::vector<long long>& state,
                                        const std::filesystem::path& file) {
    {
        std::ofstream out(file, std::ios::trunc);
        for (long long value : state) {
            out << value << '\n';
        }
        out.close();
        if (!out) {
            std::cerr << "write failed\n";
            std::exit(1);
        }
    }
    std::vector<long long> loaded;
    loaded.reserve(static_cast<std::size_t>(kSessions));
    {
        std::ifstream in(file);
        long long value = 0;
        while (in >> value) {
            loaded.push_back(value);
        }
    }  // close the input before removing the file (Windows locks it)
    if (loaded.size() != static_cast<std::size_t>(kSessions)) {
        std::cerr << "wrong session count after reload\n";
        std::exit(1);
    }
    std::filesystem::remove(file);
    return loaded;
}

}  // namespace

int main() {
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "cp3-bench-runtime-soak.txt";
    const long long rssStart = rssBytes();

    std::vector<long long> state(static_cast<std::size_t>(kSessions), 0);
    for (long long a = 0; a < kSessions; ++a) {
        state[static_cast<std::size_t>(a)] = (97 * a + 13) % kMod;
    }
    long long acc = 0;

    for (long long r = 0; r < kRounds; ++r) {
        for (long long a = 0; a < kSessions; ++a) {
            const long long pred =
                a == 0 ? kInit0 : state[static_cast<std::size_t>(a - 1)];
            const long long msg = (pred + r) % kMod;
            std::this_thread::sleep_for(std::chrono::milliseconds(0));
            const long long h = (msg * 31 + a + r) % kMod;
            long long& slot = state[static_cast<std::size_t>(a)];
            slot = (slot * 1103515245LL + 12345 + h) % kMod;
            acc = (acc + h) % kMod;
        }
        if ((r + 1) % 40 == 0) {
            std::vector<long long> loaded = persistAndReload(state, file);
            state.clear();  // drop the old array
            state.swap(loaded);
        }
    }

    const long long rssOk = rssBytes() - rssStart < kRssLimit ? 1 : 0;
    std::cout << acc << "\n" << rssOk << "\n";
    return 0;
}
