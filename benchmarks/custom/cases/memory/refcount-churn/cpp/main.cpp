// refcount-churn (cpp entry) -- ZERO allocation inside the hot loop: 1024
// preallocated shared objects and a 4096-slot ring of shared references;
// 8,000,000 iterations of LCG pick -> 3-deep identity pass -> ring store
// (overwriting drops the previous reference) -> fold read. Each by-value
// shared_ptr pass/store/drop is an atomic-free retain/release pair on the
// control block. One checksum at the end.
//
// Build:  g++ -std=c++20 -O3 -o refcount-churn.exe main.cpp
// Run:    refcount-churn.exe
//
// Same workload and same output in every language entry (expected value in
// the task README). The pool and ring are fully preallocated; the loop body
// creates no objects, arrays or collections in any entry.

#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

static const std::int64_t kPool = 1024;
static const std::int64_t kRing = 4096;
static const std::int64_t kIter = 8000000;
static const std::int64_t kMod = 1000000007;

struct Obj {
    std::int64_t id;
    std::int64_t val;
};

using ObjPtr = std::shared_ptr<Obj>;

static ObjPtr f1(ObjPtr o) { return o; }
static ObjPtr f2(ObjPtr o) { return o; }
static ObjPtr f3(ObjPtr o) { return o; }

int main() {
    std::vector<ObjPtr> pool;
    pool.reserve((size_t)kPool);
    for (std::int64_t i = 0; i < kPool; ++i) {
        pool.push_back(std::make_shared<Obj>(
            Obj{i, (i * 1103515245 + 12345) % 1000003}));
    }
    std::vector<ObjPtr> ring((size_t)kRing);  // all null

    std::uint32_t state = 123456789u;
    std::int64_t total = 0;
    for (std::int64_t iter = 0; iter < kIter; ++iter) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        ObjPtr obj = f3(f2(f1(pool[state % 1024])));
        ring[iter % kRing] = obj;
        total = (total + obj->val) % kMod;
        if (iter % 1024 == 0) {
            ObjPtr temp = obj;
            temp = nullptr;
        }
    }
    std::cout << total << "\n";
    return 0;
}
