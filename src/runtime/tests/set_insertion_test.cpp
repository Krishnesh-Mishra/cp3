#include "harness.hpp"

#include <cstdlib>
#include <new>
#include <stdexcept>

#include "cp3/std/collections.hpp"

namespace {

std::size_t rejectedAllocation = 0;
bool allocationRejected = false;

struct CopyCheckedKey {
    int value;
    static inline int copiesRemaining = -1;

    explicit CopyCheckedKey(int v) : value(v) {}
    CopyCheckedKey(const CopyCheckedKey& other) : value(other.value) {
        if (copiesRemaining == 0) throw std::runtime_error("copy failed");
        if (copiesRemaining > 0) --copiesRemaining;
    }
    CopyCheckedKey(CopyCheckedKey&&) noexcept = default;
    CopyCheckedKey& operator=(CopyCheckedKey&&) noexcept = default;
    bool operator==(const CopyCheckedKey&) const = default;
};

}  // namespace

[[gnu::noinline]] void* operator new(std::size_t size) {
    if (rejectedAllocation != 0 && size == rejectedAllocation) {
        allocationRejected = true;
        throw std::bad_alloc();
    }
    if (void* result = std::malloc(size ? size : 1)) return result;
    throw std::bad_alloc();
}

[[gnu::noinline]] void operator delete(void* ptr) noexcept { std::free(ptr); }
[[gnu::noinline]] void operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }

template <>
struct cp3::runtime::collections::KeyHash<CopyCheckedKey> {
    std::size_t operator()(const CopyCheckedKey& key) const noexcept {
        return std::hash<int>{}(key.value);
    }
};

int main() {
    {
        cp3::runtime::collections::SetData<CopyCheckedKey> set;
        const CopyCheckedKey earlier(5);
        const CopyCheckedKey next(8);
        set.add(earlier);

        CopyCheckedKey::copiesRemaining = 0;
        bool threw = false;
        try {
            set.add(next);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        CopyCheckedKey::copiesRemaining = -1;

        CP3_CHECK(threw);
        CP3_CHECK_EQ(set.size(), std::uint64_t{1});
        CP3_CHECK(set.has(earlier));
        CP3_CHECK(!set.has(next));
        set.add(next);
        CP3_CHECK_EQ(set.size(), std::uint64_t{2});
        CP3_CHECK(set.remove(earlier));
        CP3_CHECK(set.has(next));
    }

    cp3::runtime::collections::SetData<CopyCheckedKey> set;
    CopyCheckedKey::copiesRemaining = 1;
    bool insertedWithoutSecondCopy = true;
    try {
        set.add(CopyCheckedKey(1));
    } catch (const std::runtime_error&) {
        insertedWithoutSecondCopy = false;
    }
    CopyCheckedKey::copiesRemaining = -1;
    CP3_CHECK(insertedWithoutSecondCopy);
    CP3_CHECK(set.has(CopyCheckedKey(1)));

    for (int key = 2; key < 80; ++key) set.add(CopyCheckedKey(key));
    for (int key = 2; key < 55; ++key) CP3_CHECK(set.remove(CopyCheckedKey(key)));
    set.add(CopyCheckedKey(32));
    set.add(CopyCheckedKey(62));
    const auto values = set.values();
    CP3_CHECK_EQ(values->size(), std::size_t{27});
    CP3_CHECK_EQ((*values)[1].value, 55);
    CP3_CHECK_EQ(values->back().value, 32);

    auto other = cp3::runtime::collections::makeSet<CopyCheckedKey>();
    other->add(CopyCheckedKey(56));
    other->add(CopyCheckedKey(90));
    const auto united = set.unionSet(other)->values();
    CP3_CHECK_EQ(united->size(), std::size_t{28});
    CP3_CHECK_EQ((*united)[2].value, 56);
    CP3_CHECK_EQ(united->back().value, 90);

    cp3::runtime::collections::SetData<CopyCheckedKey> crowded;
    for (int key = 0; key < 70; ++key) crowded.add(CopyCheckedKey(key));
    for (int key = 0; key < 35; ++key) crowded.remove(CopyCheckedKey(key));
    // Replacing the 70-slot order vector needs room for the 34 live entries.
    rejectedAllocation = 34 * sizeof(std::size_t);
    bool removed = false;
    try {
        removed = crowded.remove(CopyCheckedKey(35));
    } catch (const std::bad_alloc&) {
    }
    rejectedAllocation = 0;
    CP3_CHECK(!allocationRejected);
    CP3_CHECK(removed);
    CP3_CHECK_EQ(crowded.size(), std::uint64_t{34});
    CP3_CHECK(!crowded.has(CopyCheckedKey(35)));
    const auto survivors = crowded.values();
    CP3_CHECK_EQ(survivors->size(), std::size_t{34});
    CP3_CHECK_EQ(survivors->front().value, 36);
    return cp3test::summary("set_insertion");
}
