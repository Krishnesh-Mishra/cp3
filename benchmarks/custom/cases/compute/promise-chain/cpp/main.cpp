// promise-chain (cpp entry) -- a 2,000,000-link chained-future drive.
//
// Build:  g++ -std=c++20 -O3 -o promise-chain.exe main.cpp
// Run:    promise-chain.exe
//
// The C++ standard library has no promise continuations before C++26
// (std::packaged_task has no then()), so this entry hand-rolls a minimal
// Future with the same shape as the Go, Python and Rust hand-rolled
// entries: then() queues the continuation (fn, next future) on this future
// and returns the next future without running anything. The loop below
// calls then() CHAIN times, building the whole chain of pending futures
// before anything runs; resolve(0) on the head then drives every queued
// continuation iteratively with an explicit worklist (no recursion: each
// continuation's result resolves its next future, which is appended to the
// worklist, and each future's continuation list is moved out and cleared as
// the drive passes it, so the 2,000,000-deep shared_ptr chain is severed
// link by link instead of being destroyed recursively). Awaiting the tail
// is reading its value after the drive.
//
// Every continuation takes the previous value v, counts one side-effect
// increment, and returns v + 1.
//
// The output is identical to every other language entry (see ../README.md).

#include <functional>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

namespace {

const long long kChain = 2000000;

struct Future {
    bool done = false;
    long long value = 0;
    std::vector<std::pair<std::function<long long(long long)>,
                          std::shared_ptr<Future>>>
        continuations;
};

using FuturePtr = std::shared_ptr<Future>;
using Continuation = std::function<long long(long long)>;

// Future is a minimal queueing future: then() queues, resolve() drives.
FuturePtr then(FuturePtr future, Continuation fn) {
    FuturePtr next = std::make_shared<Future>();
    future->continuations.emplace_back(std::move(fn), next);
    return next;
}

void resolve(FuturePtr future, long long value) {
    future->value = value;
    future->done = true;
    std::vector<FuturePtr> queue;
    queue.push_back(future);
    for (size_t index = 0; index < queue.size(); ++index) {
        FuturePtr current = queue[index];
        queue[index] = nullptr;
        auto continuations = std::move(current->continuations);
        current->continuations.clear();
        for (auto& c : continuations) {
            c.second->value = c.first(current->value);
            c.second->done = true;
            queue.push_back(c.second);
        }
    }
}

}  // namespace

int main() {
    long long side = 0;
    Continuation step = [&side](long long v) {
        side += 1;
        return v + 1;
    };

    FuturePtr head = std::make_shared<Future>();
    FuturePtr p = head;
    for (long long i = 0; i < kChain; ++i) {
        p = then(p, step);
    }

    resolve(head, 0);

    std::cout << "final=" << p->value << "\n";
    std::cout << "side=" << side << "\n";
    return 0;
}
