#include "harness.hpp"

#include <stdexcept>

#include "cp3/std/collections.hpp"

namespace {

struct CopyCheckedKey {
    int value;
    static inline int copiesRemaining = -1;

    explicit CopyCheckedKey(int v) : value(v) {}
    CopyCheckedKey(const CopyCheckedKey& other) : value(other.value) {
        if (copiesRemaining == 0) throw std::runtime_error("key copy failed");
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
    cp3::runtime::collections::MapData<CopyCheckedKey, int> map;
    for (int key = 0; key < 70; ++key) map.set(CopyCheckedKey(key), key);
    for (int key = 0; key < 35; ++key) CP3_CHECK(map.remove(CopyCheckedKey(key)));

    // The next two deletions cross the order-compaction threshold. A key
    // copy failure during either compaction must leave the order consistent.
    for (int key = 35; key < 37; ++key) {
        CopyCheckedKey::copiesRemaining = 36 - key;
        try {
            CP3_CHECK(map.remove(CopyCheckedKey(key)));
        } catch (const std::runtime_error&) {
            // The entry can already be erased when order maintenance fails.
        }
    }
    CopyCheckedKey::copiesRemaining = -1;
    const auto keys = map.keys();
    CP3_CHECK_EQ(map.size(), std::uint64_t{33});
    CP3_CHECK_EQ(keys->size(), std::size_t{33});
    for (std::size_t i = 0; i < keys->size(); ++i) {
        CP3_CHECK_EQ((*keys)[i].value, 37 + static_cast<int>(i));
    }

    CP3_CHECK(map.remove(CopyCheckedKey(39)));
    map.getOrInsert(CopyCheckedKey(39), 139) += 1;
    map.set(CopyCheckedKey(40), 140);
    const auto entries = map.entries();
    CP3_CHECK_EQ(entries->size(), std::size_t{33});
    CP3_CHECK_EQ((*entries)[2].first.value, 40);
    CP3_CHECK_EQ((*entries)[2].second, 140);
    CP3_CHECK_EQ(entries->back().first.value, 39);
    CP3_CHECK_EQ(entries->back().second, 140);
    return cp3test::summary("map_order");
}
