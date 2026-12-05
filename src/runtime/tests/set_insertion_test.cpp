#include "harness.hpp"

#include <stdexcept>

#include "cp3/std/collections.hpp"

namespace {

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

template <>
struct cp3::runtime::collections::KeyHash<CopyCheckedKey> {
    std::size_t operator()(const CopyCheckedKey& key) const noexcept {
        return std::hash<int>{}(key.value);
    }
};

int main() {
    for (int successfulCopies : {0, 1}) {
        cp3::runtime::collections::SetData<CopyCheckedKey> set;
        const CopyCheckedKey earlier(5);
        const CopyCheckedKey next(8);
        set.add(earlier);

        CopyCheckedKey::copiesRemaining = successfulCopies;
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
    return cp3test::summary("set_insertion");
}
