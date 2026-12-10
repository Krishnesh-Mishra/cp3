// actor-mailbox (cpp entry) -- hand-rolled per-actor queues, simulated
// sequentially in one thread (no stdlib actor primitive is used).
//
// Phase 1 (sequential fill): MSGS messages; each draws target from a
// xorshift32 generator (seed 2654435769, shifts 13/17/5, 32-bit wrap)
// and enqueues value (msg * 31 + 7) % 10007 on that actor if its
// queue length (vector size minus head index) is below CAP, else
// counts an overflow.
// Phase 2 (drain): passes over actors in index order, up to 64 items
// per actor per pass via head indices, folding drained values into
// sum. No async in C++ std, so this is a plain loop.
//
// Same workload and same output as every other language entry (see
// the task README).

#include <cstdint>
#include <iostream>
#include <vector>

static const long long ACTORS = 2000;
static const long long CAP = 128;
static const long long MSGS = 3000000;
static const long long DRAIN_PER_PASS = 64;

int main() {
    std::vector<std::vector<long long>> queues((size_t)ACTORS);
    std::vector<long long> heads((size_t)ACTORS, 0);

    uint32_t state = 2654435769u;
    long long overflow = 0;
    for (long long msg = 0; msg < MSGS; ++msg) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        long long target = (long long)(state % (uint32_t)ACTORS);
        long long value = (msg * 31 + 7) % 10007;
        if ((long long)queues[(size_t)target].size() - heads[(size_t)target] < CAP) {
            queues[(size_t)target].push_back(value);
        } else {
            overflow = overflow + 1;
        }
    }

    long long drained = 0;
    long long sum = 0;
    while (true) {
        long long drainedThisPass = 0;
        for (long long actor = 0; actor < ACTORS; ++actor) {
            long long taken = 0;
            while (taken < DRAIN_PER_PASS &&
                   heads[(size_t)actor] < (long long)queues[(size_t)actor].size()) {
                sum = sum + queues[(size_t)actor][(size_t)heads[(size_t)actor]];
                heads[(size_t)actor] = heads[(size_t)actor] + 1;
                drained = drained + 1;
                drainedThisPass = drainedThisPass + 1;
                taken = taken + 1;
            }
        }
        if (drainedThisPass == 0) break;
    }

    std::cout << drained << '\n' << sum << '\n' << overflow << '\n';
    return 0;
}
