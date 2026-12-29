// =============================================================================
// cp3/std/collections.hpp - `Map` / `Set` / `LRUCache` / `Queue` / `Stack` /
// `PriorityQueue` / `RingBuffer` / `BitSet` / `MultiMap` / `ConcurrentMap`
// (std/collections) backing: the insertion-ordered + FIFO/LIFO + heap +
// ring + flag-word + grouped + mutex-guarded collection types. The latter
// seven were folded in from the former queue, stack, priority-queue,
// ring-buffer, bitset, multimap and concurrent-map families; all live in `cp3::runtime::collections` under
// the single `std/collections` import per ROADMAP ledger A.
//
// OWNERSHIP: the std/collections family (src/std/collections/**). Additive to
// the generated-code ABI (D14): all types are header-only and mirror the
// STDLIB docs §04 Map/Set signature tables one-to-one.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   `new Map<K, V>()`      -> `::cp3::runtime::collections::makeMap<K, V>()`
//   `new Set<T>()`         -> `::cp3::runtime::collections::makeSet<T>()`
//   `m.set(k, v)` / `m.get(k)` / `m.has(k)` / `m.delete(k)`
//                          -> the MapData member calls (delete -> `remove`)
//   `s.add(v)` / `s.has(v)` / `s.delete(v)`
//                          -> the SetData member calls (delete -> `remove`);
//                             `add` returns the set handle itself (JS
//                             chaining, `s.add(1).add(2)`)
//   `m.size` / `s.size`    -> `->size()`, a plain element count
//   `m.keys()` / `m.values()` / `m.entries()` / `s.keys()` / `s.values()` /
//   `s.entries()`          -> `Array` results (a Map entry is a
//                             `std::pair<K, V>`, a Set entry a
//                             `std::pair<T, T>`)
//   `m.forEach(cb)` / `s.forEach(cb)`
//                          -> `->forEach(lambda)` with the callback's
//                             parameters in (value, key) / (value) order
//
// -----------------------------------------------------------------------------
// SEMANTICS (pinned by tests/areas/executions/cases/data/methods/collections/*)
// -----------------------------------------------------------------------------
//   * Insertion-ordered (DECISIONS D44): iteration visits the entries in the
//     order the keys were first set, `Set` likewise for values; deleting a key
//     removes just that entry. `Map` keeps dense entry indices in an
//     insertion-ordered vector and probes the hash index by key, so
//     `set`/`get`/`has` are constant-time and a lookup
//     is one probe (an index that only mapped key -> row would add a dependent
//     load to every update). `remove` erases from both.
//   * `get` on a missing key yields no value (`V | undefined` in sema terms);
//     `delete` returns whether the key was present.
//   * Map keys use SameValueZero equality (numbers and strings are the M1 key
//     types): `==` for everything, with NaN matching itself like JS `Map`. A
//     repeated `set` updates the value in place without moving the entry.
// =============================================================================
#pragma once

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "ankerl/unordered_dense.h"
#include "concurrentqueue.h"
#include "cp3/core/bucket_hash.hpp"
#include "cp3/core/runtime.hpp"
#include "cp3/core/value.hpp"

namespace cp3::runtime::collections {

// The compiler uses this only for a counted sequence of distinct keys.
// Reserve on empty collections, so neither insertion indices nor accounting
// change if just one of the two allocations succeeds.
template <class Index, class Order>
void reserveEmptyCountedCollection(Index& index, Order& order, __int128 count) noexcept {
    constexpr std::size_t bytesPerEntry =
        sizeof(typename Index::value_type) + sizeof(typename Order::value_type) + 16;
    constexpr std::size_t maxCount = 268435456 / bytesPerEntry;
    if (count < 128 || count > maxCount || !order.empty() || !index.empty()) return;
    const auto size = static_cast<std::size_t>(count);
    try {
        order.reserve(size);
        index.reserve(size);
    } catch (...) {
        // Capacity is optional. Ordinary insertions handle subsequent growth.
    }
}

// -----------------------------------------------------------------------------
// Map
// -----------------------------------------------------------------------------

// SameValueZero key equality (the JS `Map` rule): `==` for everything, with a
// NaN matching itself. `+0` and `-0` are already equal under `==`.
template <class K>
bool sameKey(const K& a, const K& b) {
    if constexpr (std::is_floating_point_v<K>) {
        if (a != a) return b != b;
        return a == b;
    } else {
        return a == b;
    }
}

// A hash consistent with `sameKey`: every NaN goes to one bucket and `-0` hashes
// like `+0` (a bitwise number hash would split both groups).
//
// INTERNAL BUCKET HASH ONLY (Roadmap E, docs/design/hash-placement.md):
// seeded hash with a per-process random seed from libsodium (HashDoS
// defense). Extents of at most 16 bytes -- every fixed-width branch below
// (1-byte bool, 8-byte number/integer/pointer words) and most string keys --
// take the inlined splitmix64-style avalanche and inline seed read in
// cp3/core/bucket_hash.hpp (bucketHashBytesFast / bucketHashString), so a
// probe pays no cross-TU call; longer string keys keep the XXH3 path in
// bucket_hash.cpp. Bucket values are internal-only, so changing the small
// mix changes only bucket placement, never observable behavior.
// Never exposed: no bucket value, seed, or family domain tag reaches cp3 user
// code, and no wyhash/xxhash name exists under std/hash or std/crypto.
// `std::hash` is deliberately NOT used: it is unseeded in libstdc++
// (deterministic for strings/integers across runs), so an attacker can
// precompute collision keys offline. Seeds differ per process, so collisions
// cannot be precomputed. Do not replace this with std::hash.
//
// Domain tags separate key families so string/number/bool bytes cannot be
// cross-predicted into one bucket layout:
//   string = 0x100000001, floating = 0x200000002, integer = 0x300000003,
//   bool = 0x400000004, other/fallback = 0x500000005.
//
// Heterogeneous lookup: only the `std::string` key family is transparent.
// `KeyHash<std::string>`/`KeyEqual<std::string>` inherit `is_transparent`
// and accept a `string_view` probe, so unordered_dense can hash/compare the
// probe in place instead of materializing a `std::string` probe key first.
// The probe hash is the same seeded string hash the owning key uses
// (`bucketHashString` of the identical bytes), and equality is byte
// equality against the stored key, so a view probe finds exactly the entry
// its owning-string form would. Every other key type stays opaque: no
// heterogeneous overload is enabled for it.
struct TransparentStringKey {
    using is_transparent = void;
};
struct OpaqueKey {};
template <class K>
using KeyTransparency =
    std::conditional_t<std::is_same_v<K, std::string>, TransparentStringKey,
                       OpaqueKey>;

template <class K>
struct KeyHash : KeyTransparency<K> {
    // The seeded bucket-mix output is avalanching (every bit is mixed), so
    // tell the dense table not to re-mix it; the per-process seed above is
    // what keeps this HashDoS-safe.
    using is_avalanching = void;

    // The `string_view` probe overload, viable only for string keys (see
    // `TransparentStringKey` above). The owning `operator()(const K&)` for
    // `K == std::string` hashes through the same `bucketHashString`, so
    // probe and key hash identically.
    template <class Q>
        requires (std::is_same_v<K, std::string> &&
                  std::is_same_v<std::decay_t<Q>, std::string_view>)
    std::size_t operator()(const Q& key) const {
        return static_cast<std::size_t>(detail::bucketHashString(key));
    }

    std::size_t operator()(const K& key) const {
        if constexpr (std::is_floating_point_v<K>) {
            std::uint64_t bits = 0;
            if (key != key) {
                bits = 0x7ff8000000000000ULL;  // canonical NaN (double layout)
            } else if (key == 0) {
                bits = 0;  // canonical +0: -0 hashes like +0 (SameValueZero)
            } else {
                // Canonical width: float keys widen to double bits so
                // float(1.5) and double(1.5) address the same bucket when a
                // map mixes widths through codegen (number is double).
                const double d = static_cast<double>(key);
                static_assert(sizeof(d) == 8, "double must be 64-bit");
                std::memcpy(&bits, &d, sizeof(bits));
            }
            return static_cast<std::size_t>(
                detail::bucketHashBytesFast(&bits, sizeof(bits), 0x200000002ULL));
        } else if constexpr (std::is_same_v<K, bool>) {
            const unsigned char b = key ? 1u : 0u;
            return static_cast<std::size_t>(
                detail::bucketHashBytesFast(&b, sizeof(b), 0x400000004ULL));
        } else if constexpr (std::is_integral_v<K>) {
            // Normalize to the uint64 value bits: int -1 and uint max are
            // distinct keys under == and must not share a canonical encoding.
            // sign-extend signed types, zero-extend unsigned types.
            std::uint64_t v = 0;
            if constexpr (std::is_signed_v<K>) {
                v = static_cast<std::uint64_t>(static_cast<std::int64_t>(key));
            } else {
                v = static_cast<std::uint64_t>(key);
            }
            return static_cast<std::size_t>(
                detail::bucketHashBytesFast(&v, sizeof(v), 0x300000003ULL));
        } else if constexpr (std::is_same_v<K, std::string>) {
            return static_cast<std::size_t>(
                detail::bucketHashString(key));
        } else if constexpr (std::is_same_v<std::decay_t<K>, std::string_view>) {
            return static_cast<std::size_t>(
                detail::bucketHashString(key));
        } else if constexpr (std::is_same_v<K, std::nullptr_t>) {
            constexpr std::uint64_t tag = 0x600000006ULL;
            return static_cast<std::size_t>(
                detail::bucketHashBytesFast(&tag, sizeof(tag), tag));
        } else {
            // Handles (Ref/Cell/Ref-wrapped objects, arrays) and any other
            // key the fallback can hold: salt std::hash's pointer/identity
            // word with the per-process seed so HashDoS defense still holds
            // without exposing the raw pointer hash. Never leak `h` itself.
            const auto h = [&] {
                if constexpr (requires { static_cast<const void*>(key.get()); }) {
                    return std::hash<const void*>{}(key.get());
                } else {
                    return std::hash<K>{}(key);
                }
            }();
            std::uint64_t mixed = static_cast<std::uint64_t>(h);
            return static_cast<std::size_t>(
                detail::bucketHashBytesFast(&mixed, sizeof(mixed), 0x500000005ULL));
        }
    }
};

template <class K>
struct KeyEqual : KeyTransparency<K> {
    bool operator()(const K& a, const K& b) const { return sameKey(a, b); }

    // The heterogeneous counterpart of the hash probe above: byte equality
    // between a stored `std::string` key and a `string_view` probe, in
    // either argument order (the dense table probes stored-key-last, other
    // callers may not).
    template <class A, class B>
        requires (std::is_same_v<K, std::string> &&
                  ((std::is_same_v<std::decay_t<A>, std::string> &&
                    std::is_same_v<std::decay_t<B>, std::string_view>) ||
                   (std::is_same_v<std::decay_t<A>, std::string_view> &&
                    std::is_same_v<std::decay_t<B>, std::string>)))
    bool operator()(const A& a, const B& b) const {
        return std::string_view(a) == std::string_view(b);
    }
};

// -----------------------------------------------------------------------------
// Cached key hash for the dense table
// -----------------------------------------------------------------------------
//
// Growth/rehash (`fill_buckets_from_values`), the erase backfill
// (`finish_erase`) and `locate()` (behind `erase(iterator)`) all need the
// hash of an ALREADY-STORED entry, and the table derives it solely as
// `mixed_hash(get_key(entry))` -- i.e. from the stored KEY (pair::first),
// never from the mapped value. A hash field parked in `ValueEntry` would
// therefore be unreachable dead storage. Instead the stored key is
// `CachedKey<K>`, which carries the full `KeyHash<K>` result computed once
// at insert, and `CachedKeyHash` returns it verbatim for stored keys while
// still computing (via the untouched `KeyHash<K>`) for probe keys (`K`,
// `KeyProbe`, and `string_view` for string keys). Inserts pass a
// `KeyProbe{key, hash}` (a reference + the hash, no key copy): the table
// probes with the carried hash, and only on a miss constructs the stored
// `CachedKey` from the probe -- one key copy, exactly as the old
// `try_emplace(key, ...)` made. Every move of a stored pair (vector /
// segment growth, erase backfill, `MapData` order compaction, which does
// not touch keys at all) moves the cached hash along with the key, so it
// stays valid for the entry's whole life; keys in the table are never
// mutated through any API `MapData` uses.
//
// `CachedKeyHash`/`CachedKeyEqual` are unconditionally transparent (the
// old functors were transparent only for `std::string`): that is what
// enables the table's heterogeneous `find`/`try_emplace` overloads for
// `KeyProbe` probes of every key type. Transparency is an internal
// overload-selection detail only -- the table is private to `MapData`.
// The avalanching marker is propagated from `KeyHash<K>` rather than
// asserted: a `KeyHash` specialization without the marker (the runtime
// tests carry one) must keep the table's mixing step, or placement
// changes and a weak hash clusters catastrophically.
template <class K>
struct KeyProbe {
    const K& key;
    std::size_t hash;
};

template <class K>
struct CachedKey {
    K key;
    std::size_t hash = 0;

    CachedKey() = default;
    CachedKey(const K& k, std::size_t h) : key(k), hash(h) {}
    CachedKey(const KeyProbe<K>& probe) : key(probe.key), hash(probe.hash) {}
};

template <class K>
struct CachedKeyHash {
    using is_transparent = void;
    using is_avalanching = std::conditional_t<
        ankerl::unordered_dense::hash_is_avalanching_v<KeyHash<K>>, void,
        std::false_type>;

    // Stored key: the cached full hash, no recomputation on rehash/grow.
    std::size_t operator()(const CachedKey<K>& stored) const {
        return stored.hash;
    }
    // Insert probe carrying its precomputed hash.
    std::size_t operator()(const KeyProbe<K>& probe) const { return probe.hash; }
    // Owning-key probe (lookups): compute through the untouched KeyHash.
    std::size_t operator()(const K& key) const { return KeyHash<K>{}(key); }
    // Heterogeneous `string_view` probe (string keys), as in KeyHash.
    template <class Q>
        requires (std::is_same_v<K, std::string> &&
                  std::is_same_v<std::decay_t<Q>, std::string_view>)
    std::size_t operator()(const Q& probe) const {
        return KeyHash<K>{}(probe);
    }
};

template <class K>
struct CachedKeyEqual {
    using is_transparent = void;

    bool operator()(const CachedKey<K>& a, const CachedKey<K>& b) const {
        return sameKey(a.key, b.key);
    }
    bool operator()(const KeyProbe<K>& probe, const CachedKey<K>& stored) const {
        return sameKey(probe.key, stored.key);
    }
    bool operator()(const CachedKey<K>& stored, const KeyProbe<K>& probe) const {
        return sameKey(stored.key, probe.key);
    }
    bool operator()(const K& a, const CachedKey<K>& stored) const {
        return sameKey(a, stored.key);
    }
    bool operator()(const CachedKey<K>& stored, const K& b) const {
        return sameKey(stored.key, b);
    }
    // Heterogeneous `string_view` probe (string keys), either order.
    template <class Q>
        requires (std::is_same_v<K, std::string> &&
                  std::is_same_v<std::decay_t<Q>, std::string_view>)
    bool operator()(const Q& probe, const CachedKey<K>& stored) const {
        return std::string_view(stored.key) == std::string_view(probe);
    }
    template <class Q>
        requires (std::is_same_v<K, std::string> &&
                  std::is_same_v<std::decay_t<Q>, std::string_view>)
    bool operator()(const CachedKey<K>& stored, const Q& probe) const {
        return std::string_view(stored.key) == std::string_view(probe);
    }
};

// The backing store of `Map<K, V>`: an insertion-ordered key vector (the
// iteration order, D44) plus a hash index that owns the values. A lookup is one
// probe; keeping the values behind a key -> row index instead would put a
// dependent load on every update (measured: 25% on word-frequency). The index
// is ankerl::unordered_dense::map (v5.3.3, vendored under vendor/third_party/): a
// dense open-addressing table that stores values inline in a vector instead
// of per-node allocations, while the side `order_` vector still pins D44
// iteration order. NOTE the deliberate tradeoff versus the old node-based
// index: values live inline, so a `V*`/`V&` from `findRef`/`getOrInsert` is
// NOT stable across a later insert that grows the table -- callers must
// re-fetch after any `set` that may have grown the map. Within one probe
// (`get`/`findRef`/`getOrInsert` return before any other insert) the
// reference is valid.
// The dense index grows on demand so an empty or tiny map does not reserve a
// large table. The small-map-churn and word-frequency benchmarks cover both
// ends of this allocation trade-off.
//
// `TrackOrder` (list item #20): when a whole-program proof shows no code can
// observe this instantiation's iteration order (no keys/values/entries/
// forEach, no escape, no clone/worker crossing), codegen spells
// `MapData<K, V, false, false>` and the `order_` maintenance is compiled out
// entirely -- no per-insert push, no tombstone bookkeeping on remove.
// `ValueEntry::orderIndex` stays in the layout either way (it just keeps its
// default 0 and is never maintained or read when `!TrackOrder`); only the
// side vector's work disappears. The stored key is always `CachedKey<K>`
// (see above), in both variants alike.
// The iteration readers static_assert on `TrackOrder`, so an unproved
// instantiation that reaches one is a compile error in the generated code,
// never a silently wrong order. The default is `true` (today's behaviour);
// `Set` pins it to `true` below and must stay ordered.
template <class K, class V, bool KeepOrderCapacity = false, bool TrackOrder = true>
class MapData {
    struct ValueEntry {
        [[no_unique_address]] V value;
        std::size_t orderIndex = 0;
    };
    // Slots address the dense table. Positions in the insertion log stay
    // size_t because that log can contain both live entries and tombstones.
    using DenseSlot = std::uint32_t;
    static constexpr DenseSlot erasedSlot = static_cast<DenseSlot>(-1);
    static constexpr bool segmentedStringKeys =
        KeepOrderCapacity && std::is_same_v<K, std::string>;

public:
    MapData() = default;
    explicit MapData(std::size_t indexCapacity) {
        // Keep the initial buckets, but let the first insertion allocate
        // a segmented table's first value block. (No in-tree caller passes
        // a capacity today; sets start lazy -- see SetData::entries_.)
        if constexpr (segmentedStringKeys) values_.rehash(indexCapacity);
        else values_.reserve(indexCapacity);
    }

    void reserveForCountedFill(__int128 count) noexcept {
        if constexpr (TrackOrder) {
            reserveEmptyCountedCollection(values_, order_, count);
        } else {
            // Index-only form of the counted reserve above: same empty/
            // size guards, but no `order_` vector exists to reserve.
            constexpr std::size_t bytesPerEntry =
                sizeof(typename Index::value_type) + 16;
            constexpr std::size_t maxCount = 268435456 / bytesPerEntry;
            if (count < 128 || count > maxCount || !values_.empty()) return;
            try {
                values_.reserve(static_cast<std::size_t>(count));
            } catch (...) {
                // Capacity is optional, exactly as in the ordered form.
            }
        }
    }

    void set(const K& key, const V& value) {
        // Hash once here; the probe carries it into the table, and on a miss
        // it becomes the stored CachedKey's cached hash (see CachedKeyHash).
        setProbed({key, KeyHash<K>{}(key)}, value);
    }

    // The fused update keeps the same key alive across the lookup and
    // store. Reuse its hash even when the table must grow on insertion.
    void setProbed(const KeyProbe<K>& probe, const V& value) {
        if constexpr (TrackOrder) {
            const std::size_t orderIndex = order_.size();
            const auto [it, inserted] =
                values_.try_emplace(probe, ValueEntry{value, orderIndex});
            if (!inserted) {
                it->second.value = value;
                return;
            }
            try {
                order_.push_back(static_cast<DenseSlot>(it - values_.begin()));
            } catch (...) {
                values_.erase(it);
                throw;
            }
        } else {
            const auto [it, inserted] =
                values_.try_emplace(probe, ValueEntry{value});
            if (!inserted) it->second.value = value;
        }
    }

    std::optional<V> get(const K& key) const {
        const ValueEntry* entry = findEntry(key);
        return entry ? std::optional<V>(entry->value) : std::nullopt;
    }

    // Heterogeneous `string_view` probe (string keys only): finds the same
    // entry `get(const K&)` would, hashing and comparing the probe in
    // place instead of materializing an owning `std::string` probe first.
    // Constrained to a view probe so a `std::string` argument still selects
    // the owning-key overload above, never this one.
    template <class Q>
        requires (std::is_same_v<K, std::string> &&
                  std::is_same_v<std::decay_t<Q>, std::string_view>)
    std::optional<V> get(const Q& probe) const {
        const ValueEntry* entry = findEntryView(probe);
        return entry ? std::optional<V>(entry->value) : std::nullopt;
    }

    bool has(const K& key) const { return findEntry(key) != nullptr; }

    template <class Q>
        requires (std::is_same_v<K, std::string> &&
                  std::is_same_v<std::decay_t<Q>, std::string_view>)
    bool has(const Q& probe) const { return findEntryView(probe) != nullptr; }

    template <class Predicate>
    bool allKeys(Predicate predicate) const {
        // Dense-order scan: the predicate can observe visit order, so this
        // is an iteration reader for `TrackOrder` purposes (`Set`'s subset
        // tests instantiate it on the always-ordered spelling).
        static_assert(TrackOrder,
                      "MapData iteration requires TrackOrder (insertion "
                      "order is not tracked for this instantiation)");
        for (const auto& entry : values_.values()) {
            if (!predicate(entry.first.key)) return false;
        }
        return true;
    }

    // The stored value for `key`, or nullptr when the key is absent: a mutable
    // pointer so an update can run in place, one probe instead of a `get`
    // followed by a `set`. The dense table stores values inline, so the
    // pointer is valid until the table grows on a later insert of another
    // key (it is NOT node-stable like the old `std::unordered_map` index).
    // The const overload is the zero-copy read path: hot loops that only
    // read the value (or mutate through a handle stored in it, as
    // `groupBy` does) never copy a string/object out of the map. The
    // mutable overloads drop the constness of the same probe result; the
    // map itself is non-const there, so the entry is genuinely mutable.
    const V* findRef(const K& key) const {
        const ValueEntry* entry = findEntry(key);
        return entry ? &entry->value : nullptr;
    }

    V* findRef(const K& key) {
        return const_cast<V*>(
            static_cast<const MapData*>(this)->findRef(key));
    }

    // Keep the linear hit path hash-free. The caller uses missHash only
    // after a miss, and only for this key. Insertion stays deferred until
    // both the fallback and the updated value have succeeded.
    V* findRef(const K& key, std::size_t& missHash) {
        if (values_.size() <= kSmallMapLinearLimit) {
            if (auto* value = findRef(key)) return value;
            missHash = KeyHash<K>{}(key);
            return nullptr;
        }
        missHash = KeyHash<K>{}(key);
        const auto it = values_.find(KeyProbe<K>{key, missHash});
        return it == values_.end() ? nullptr : &it->second.value;
    }

    // The heterogeneous `string_view` forms of the probes above (string
    // keys only, same constraint as `get`/`has`): the fused-update and
    // borrowed-slice callers probe with a view into a live source string
    // and never materialize an owning probe key.
    template <class Q>
        requires (std::is_same_v<K, std::string> &&
                  std::is_same_v<std::decay_t<Q>, std::string_view>)
    const V* findRef(const Q& probe) const {
        const ValueEntry* entry = findEntryView(probe);
        return entry ? &entry->value : nullptr;
    }

    template <class Q>
        requires (std::is_same_v<K, std::string> &&
                  std::is_same_v<std::decay_t<Q>, std::string_view>)
    V* findRef(const Q& probe) {
        return const_cast<V*>(
            static_cast<const MapData*>(this)->findRef(probe));
    }

    // The stored value for `key`, inserting `fallback` first when the key is
    // absent. Used by callers that need a reference to the inserted value.
    V& getOrInsert(const K& key, const V& fallback) {
        // As in `set`: one hash, carried by the probe into the stored key.
        const KeyProbe<K> probe{key, KeyHash<K>{}(key)};
        if constexpr (TrackOrder) {
            const std::size_t orderIndex = order_.size();
            const auto [it, inserted] =
                values_.try_emplace(probe, ValueEntry{fallback, orderIndex});
            if (!inserted) return it->second.value;
            try {
                order_.push_back(static_cast<DenseSlot>(it - values_.begin()));
                return it->second.value;
            } catch (...) {
                values_.erase(it);
                throw;
            }
        } else {
            const auto it = values_.try_emplace(probe, ValueEntry{fallback}).first;
            return it->second.value;
        }
    }

    // The cp3 surface calls this `delete`; `remove` avoids the keyword clash.
    bool remove(const K& key) {
        const auto it = values_.find(key);
        if (it == values_.end()) return false;
        if constexpr (TrackOrder) {
            const auto removedOrder = it->second.orderIndex;
            const auto denseSlot = static_cast<std::size_t>(it - values_.begin());
            values_.erase(it);
            order_[removedOrder] = erasedSlot;
            // unordered_dense moves its last entry into the hole on erase.
            if (denseSlot < values_.size()) {
                order_[values_.values()[denseSlot].second.orderIndex] =
                    static_cast<DenseSlot>(denseSlot);
            }
            ++tombstones_;
            compactOrderIfNeeded();
        } else {
            values_.erase(it);
        }
        return true;
    }

    void clear() {
        values_.clear();
        if constexpr (TrackOrder) {
            order_.clear();
            tombstones_ = 0;
        }
    }

    // `size` is the std count width (`usize` in the language semantics);
    // codegen widens it to a cp3 `number` only in a TypeScript project.
    std::uint64_t size() const { return static_cast<std::uint64_t>(values_.size()); }

    Array<K> keys() const {
        static_assert(TrackOrder,
                      "MapData iteration requires TrackOrder (insertion "
                      "order is not tracked for this instantiation)");
        std::vector<K> keys;
        keys.reserve(values_.size());
        forLiveSlot([&](DenseSlot slot) { keys.push_back(values_.values()[slot].first.key); });
        return makeArray<K>(std::move(keys));
    }

    Array<V> values() const {
        static_assert(TrackOrder,
                      "MapData iteration requires TrackOrder (insertion "
                      "order is not tracked for this instantiation)");
        std::vector<V> values;
        values.reserve(values_.size());
        forLiveSlot([&](DenseSlot slot) { values.push_back(values_.values()[slot].second.value); });
        return makeArray<V>(std::move(values));
    }

    Array<std::pair<K, V>> entries() const {
        static_assert(TrackOrder,
                      "MapData iteration requires TrackOrder (insertion "
                      "order is not tracked for this instantiation)");
        std::vector<std::pair<K, V>> entries;
        entries.reserve(values_.size());
        forLiveSlot([&](DenseSlot slot) {
            const auto& entry = values_.values()[slot];
            entries.emplace_back(entry.first.key, entry.second.value);
        });
        return makeArray<std::pair<K, V>>(std::move(entries));
    }

    // JS order: (value, key) per entry; codegen matches the callback types.
    template <class F>
    void forEach(F fn) const {
        static_assert(TrackOrder,
                      "MapData iteration requires TrackOrder (insertion "
                      "order is not tracked for this instantiation)");
        forLiveSlot([&](DenseSlot slot) {
            const auto& entry = values_.values()[slot];
            fn(entry.second.value, entry.first.key);
        });
    }

private:
    template <class F>
    void forLiveSlot(F visit) const {
        for (std::size_t i = 0, end = order_.size(); i < end && i < order_.size(); ++i) {
            const auto slot = order_[i];
            // At exactly 2^32 live keys the final index shares the erased
            // marker. Only its back-reference identifies the live occurrence.
            if (slot != erasedSlot ||
                (values_.size() > erasedSlot && values_.values()[slot].second.orderIndex == i)) {
                visit(slot);
            }
        }
    }

    // Reads on a tiny map scan the dense entry vector instead of hashing:
    // entries live in one contiguous `values_` array and keys are unique
    // by construction (every insert goes through the hash index), so a
    // linear scan finds the same entry a probe would, in iteration-free
    // dense order. Past the limit the seeded hash probe wins. Only reads
    // take this path - writes still maintain the hash index exactly as
    // before, which is what keeps the uniqueness invariant the scan
    // relies on.
    static constexpr std::size_t kSmallMapLinearLimit = 16;

    const ValueEntry* findEntry(const K& key) const {
        if (values_.size() <= kSmallMapLinearLimit) {
            const auto& dense = values_.values();
            for (std::size_t i = 0; i < dense.size(); ++i) {
                if (sameKey(dense[i].first.key, key)) return &dense[i].second;
            }
            return nullptr;
        }
        const auto it = values_.find(key);
        return it == values_.end() ? nullptr : &it->second;
    }

    // String-key view probe over the same two paths. The `if constexpr`
    // keeps this body valid (and simply absent) for non-string keys, whose
    // `findEntryView` is never instantiated.
    const ValueEntry* findEntryView(std::string_view probe) const {
        if constexpr (!std::is_same_v<K, std::string>) {
            (void)probe;
            return nullptr;
        } else {
            if (values_.size() <= kSmallMapLinearLimit) {
                const auto& dense = values_.values();
                for (std::size_t i = 0; i < dense.size(); ++i) {
                    if (std::string_view(dense[i].first.key) == probe) {
                        return &dense[i].second;
                    }
                }
                return nullptr;
            }
            const auto it = values_.find(probe);
            return it == values_.end() ? nullptr : &it->second;
        }
    }

    void compactOrderIfNeeded() {
        if constexpr (!TrackOrder) return;
        // Called only immediately after erase, so the table cannot be
        // full and every erasedSlot is unambiguously a tombstone.
        // Rebuild only after tombstones outnumber live entries, so the linear
        // compaction cost is amortized over the deletions that triggered it.
        if (tombstones_ <= values_.size() || order_.size() <= 64) return;
        if constexpr (KeepOrderCapacity) {
            // Set retains its order capacity after erase. Reclaim the slots
            // without allocating a replacement vector or growing it again.
            order_.erase(std::remove(order_.begin(), order_.end(), erasedSlot), order_.end());
        } else {
            std::vector<DenseSlot> compact;
            compact.reserve(values_.size());
            for (const auto slot : order_) {
                if (slot != erasedSlot) compact.push_back(slot);
            }
            order_.swap(compact);
        }
        // Only orderIndex is rewritten; stored keys (and their cached
        // hashes) are untouched, so they stay valid across compaction.
        for (std::size_t i = 0; i < order_.size(); ++i) {
            (values_.begin() + static_cast<std::ptrdiff_t>(order_[i]))->second.orderIndex = i;
        }
        tombstones_ = 0;
    }

    std::vector<DenseSlot> order_;
    // Grow string Set entries in blocks so table growth does not replace
    // their entire contiguous value buffer.
    using Index = std::conditional_t<segmentedStringKeys,
        ankerl::unordered_dense::segmented_map<CachedKey<K>, ValueEntry, CachedKeyHash<K>, CachedKeyEqual<K>>,
        ankerl::unordered_dense::map<CachedKey<K>, ValueEntry, CachedKeyHash<K>, CachedKeyEqual<K>>>;
    static_assert(Index::max_size() - 1 <= erasedSlot);
    Index values_;
    std::size_t tombstones_ = 0;
};

// The `Map` handle spelling. The two trailing parameters mirror `MapData`'s
// and default to today's ordered map, so every existing `Map<K, V>` /
// `makeMap<K, V>()` spelling (the runtime's own C++ callers included) keeps
// its exact meaning; codegen passes `false, false` only for an instantiation
// its whole-program proof showed unobservable (see `MapData` above).
template <class K, class V, bool KeepOrderCapacity = false, bool TrackOrder = true>
using Map = Ref<MapData<K, V, KeepOrderCapacity, TrackOrder>>;

template <class K, class V, bool KeepOrderCapacity = false, bool TrackOrder = true>
Map<K, V, KeepOrderCapacity, TrackOrder> makeMap() {
    return makeRef<MapData<K, V, KeepOrderCapacity, TrackOrder>>();
}

// -----------------------------------------------------------------------------
// Set
// -----------------------------------------------------------------------------

// Set uses Map's ordered hash table with an empty payload. Equality is
// SameValueZero via `sameKey`/`KeyEqual`:
// NaN dedupes with itself, -0 with +0, exactly as JS Set does. Handles
// fall back to the salted-identity branch of KeyHash (identity, JS parity).
template <class T>
class SetData;
template <class T>
using Set = Ref<SetData<T>>;

template <class T>
class SetData : public std::enable_shared_from_this<SetData<T>> {
public:
    void reserveForCountedFill(__int128 count) noexcept {
        entries_.reserveForCountedFill(count);
    }

    // JS: `add` returns the set itself, so calls chain (`s.add(1).add(2)`).
    Set<T> add(const T& value) {
        entries_.getOrInsert(value, Present{});
        return selfHandle();
    }

    bool has(const T& value) const { return entries_.has(value); }

    // Heterogeneous `string_view` probe (string elements only): the same
    // entry `has(const T&)` would find, without an owning probe string.
    template <class Q>
        requires (std::is_same_v<T, std::string> &&
                  std::is_same_v<std::decay_t<Q>, std::string_view>)
    bool has(const Q& probe) const { return entries_.has(probe); }

    // The cp3 surface calls this `delete`; `remove` avoids the keyword clash.
    bool remove(const T& value) { return entries_.remove(value); }

    void clear() { entries_.clear(); }

    std::uint64_t size() const { return entries_.size(); }

    Array<T> values() const { return entries_.keys(); }

    // JS: `Set.prototype.keys` is the same function as `values`.
    Array<T> keys() const { return values(); }

    // JS: `entries()` yields `[value, value]` pairs, in insertion order.
    // The runtime spelling is `Array<std::pair<T, T>>`, the same pair
    // spelling (and sema `$mapEntry` label) `Map::entries()` uses at this
    // ABI boundary.
    Array<std::pair<T, T>> entries() const {
        std::vector<std::pair<T, T>> entries;
        entries.reserve(static_cast<std::size_t>(size()));
        forEach([&](const T& item) { entries.emplace_back(item, item); });
        return makeArray<std::pair<T, T>>(std::move(entries));
    }

    // Set algebra (ES2025): each returns a fresh set; `isSubsetOf` reports
    // whether every element appears in the other set. Order follows JS:
    // union keeps receiver order then new elements; intersection/difference
    // keep receiver order.
    Set<T> unionSet(const Set<T>& other) const {
        Set<T> out = makeRef<SetData<T>>();
        forEach([&](const T& item) { out->add(item); });
        other->forEach([&](const T& item) { out->add(item); });
        return out;
    }
    Set<T> intersectionSet(const Set<T>& other) const {
        Set<T> out = makeRef<SetData<T>>();
        forEach([&](const T& item) {
            if (other->has(item)) out->add(item);
        });
        return out;
    }
    Set<T> differenceSet(const Set<T>& other) const {
        Set<T> out = makeRef<SetData<T>>();
        forEach([&](const T& item) {
            if (!other->has(item)) out->add(item);
        });
        return out;
    }
    bool isSubsetOf(const Set<T>& other) const {
        return entries_.allKeys([&](const T& item) { return other->has(item); });
    }
    bool isSupersetOf(const Set<T>& other) const {
        bool ok = true;
        other->forEach([&](const T& item) {
            if (!has(item)) ok = false;
        });
        return ok;
    }
    bool isDisjointFrom(const Set<T>& other) const {
        return entries_.allKeys([&](const T& item) { return !other->has(item); });
    }
    // JS order: this-only elements first (in this order), then other-only
    // elements (in other's order).
    Set<T> symmetricDifferenceSet(const Set<T>& other) const {
        Set<T> out = differenceSet(other);
        other->forEach([&](const T& item) {
            if (!has(item)) out->add(item);
        });
        return out;
    }
    // The constructor-from-iterable form: add every element (deduplicated).
    void addAll(const Array<T>& elements) {
        for (const auto& item : *elements) add(item);
    }

    // JS order: (value) per element; codegen matches the callback type.
    template <class F>
    void forEach(F fn) const {
        entries_.forEach([&](const Present&, const T& item) { fn(item); });
    }

private:
    // The owning handle to *this, for `add`'s JS return-the-set chaining.
    // Every generated-code set is shared-owned (`makeSet`/`makeRef`), so
    // this is `shared_from_this()`. A stack-allocated SetData (the runtime
    // tests in src/runtime/tests) has no owner: hand back a non-owning
    // alias instead of throwing `bad_weak_ptr`, so a discarded result is
    // harmless and a chained one still reaches this object, which the
    // caller necessarily keeps alive across the call.
    Set<T> selfHandle() {
        if (const Set<T> self = this->weak_from_this().lock()) return self;
        return Set<T>(this, [](SetData<T>*) {});
    }

    struct Present {};
    // `Set` iteration IS its order (values/keys/entries/forEach), so the
    // tracking spelling is pinned here and never optimised away. No initial
    // bucket reserve: capacity is unobservable, and an eager reserve(64)
    // allocated an index (and, off the segmented path, a 64-entry values
    // vector) for every set ever constructed, including empty ones from
    // set-algebra results. The table allocates its smallest index on the
    // first insert and grows from there, like `Map`; counted fills still
    // reserve up front via `reserveForCountedFill`.
    MapData<T, Present, true, true> entries_;
};

// -----------------------------------------------------------------------------
// LRUCache
// -----------------------------------------------------------------------------

// The backing store of `LRUCache<K, V>`: a flat hash map from key to entry
// index plus an intrusive doubly-linked list stored as indices inside the
// entries (no pointer chasing, no per-node allocation). Head is the most
// recently used entry, tail the least recently used; `get` and `set` move
// the entry to the head, and inserting beyond capacity evicts the tail.
// Evicted and removed slots go on a free list and are reused by later
// inserts, so `entries_` holds at most `capacity` live slots (plus the slot
// being inserted) rather than one slot per insert ever made: a cache that
// only unlinked its evictions would retain every key and value ever stored.
// `size_` and `capacity_` are the exact `std::uint64_t` count width (the
// same width `size()`/`capacity()` return), never `size_t`, so a capacity
// above the 32-bit `size_t` range is preserved rather than truncated.
template <class K, class V>
class LRUData {
    struct Entry {
        // Mirrors the index's stored key (see `index_` below) as a
        // `CachedKey`, so eviction erases by the cached hash instead of
        // rehashing the key, and moves of the entry carry the hash along.
        CachedKey<K> key;
        V value;
        std::int64_t prev = -1;
        std::int64_t next = -1;
    };

public:
    explicit LRUData(std::uint64_t capacity)
        : capacity_(capacity) {
        index_.reserve(capacity_ > 64 ? 64 : static_cast<std::size_t>(capacity_));
    }

    void set(const K& key, const V& value) {
        // Hash once here; the probe drives the lookup and, on a miss,
        // becomes the cached hash of both stored keys (index and entry),
        // with no extra key copy beyond the two the plain-`K` form made.
        const KeyProbe<K> probe{key, KeyHash<K>{}(key)};
        const auto it = index_.find(probe);
        if (it != index_.end()) {
            const std::size_t idx = it->second;
            entries_[idx].value = value;
            moveToHead(idx);
            return;
        }
        std::size_t idx;
        if (!free_.empty()) {
            idx = free_.back();
            free_.pop_back();
            entries_[idx] = Entry{CachedKey<K>(probe), value, -1, head_};
        } else {
            idx = entries_.size();
            entries_.push_back(Entry{CachedKey<K>(probe), value, -1, head_});
        }
        index_.try_emplace(probe, idx);
        if (head_ >= 0) entries_[static_cast<std::size_t>(head_)].prev =
                            static_cast<std::int64_t>(idx);
        head_ = static_cast<std::int64_t>(idx);
        if (tail_ < 0) tail_ = head_;
        ++size_;
        while (size_ > capacity_) evictTail();
    }

    std::optional<V> get(const K& key) {
        const auto it = index_.find(key);
        if (it == index_.end()) return std::nullopt;
        moveToHead(it->second);
        return entries_[it->second].value;
    }

    bool has(const K& key) const { return index_.count(key) != 0; }

    bool remove(const K& key) {
        const auto it = index_.find(key);
        if (it == index_.end()) return false;
        const std::size_t idx = it->second;
        unlink(idx);
        index_.erase(it);
        free_.push_back(idx);
        --size_;
        return true;
    }

    void clear() {
        entries_.clear();
        index_.clear();
        free_.clear();
        head_ = tail_ = -1;
        size_ = 0;
    }

    std::uint64_t size() const { return size_; }
    std::uint64_t capacity() const { return capacity_; }

    // Keys in most-recently-used-first order.
    Array<K> keys() const {
        std::vector<K> ks;
        ks.reserve(static_cast<std::size_t>(size_));
        for (std::int64_t i = head_; i >= 0;
             i = entries_[static_cast<std::size_t>(i)].next) {
            ks.push_back(entries_[static_cast<std::size_t>(i)].key.key);
        }
        return makeArray<K>(ks);
    }

private:
    void unlink(std::size_t idx) {
        const std::int64_t p = entries_[idx].prev;
        const std::int64_t n = entries_[idx].next;
        if (p >= 0) entries_[static_cast<std::size_t>(p)].next = n;
        else head_ = n;
        if (n >= 0) entries_[static_cast<std::size_t>(n)].prev = p;
        else tail_ = p;
        entries_[idx].prev = entries_[idx].next = -1;
    }

    void moveToHead(std::size_t idx) {
        if (head_ == static_cast<std::int64_t>(idx)) return;
        unlink(idx);
        entries_[idx].prev = -1;
        entries_[idx].next = head_;
        if (head_ >= 0) entries_[static_cast<std::size_t>(head_)].prev =
                            static_cast<std::int64_t>(idx);
        head_ = static_cast<std::int64_t>(idx);
        if (tail_ < 0) tail_ = head_;
    }

    void evictTail() {
        if (tail_ < 0) return;
        const std::size_t idx = static_cast<std::size_t>(tail_);
        index_.erase(entries_[idx].key);
        unlink(idx);
        free_.push_back(idx);
        --size_;
    }

    std::uint64_t capacity_;
    std::uint64_t size_ = 0;
    std::vector<Entry> entries_;
    std::vector<std::size_t> free_;
    ankerl::unordered_dense::map<CachedKey<K>, std::size_t, CachedKeyHash<K>,
                                CachedKeyEqual<K>> index_;
    std::int64_t head_ = -1;
    std::int64_t tail_ = -1;
};

template <class K, class V>
using LRUCache = Ref<LRUData<K, V>>;

template <class K, class V>
LRUCache<K, V> makeLRU(std::uint64_t capacity) {
    return makeRef<LRUData<K, V>>(capacity);
}

template <class T>
Set<T> makeSet() {
    return makeRef<SetData<T>>();
}

// `new Set<T>(elements)`: a set with every array element added (deduplicated).
template <class T>
Set<T> makeSetFromArray(const Array<T>& elements) {
    Set<T> out = makeRef<SetData<T>>();
    out->addAll(elements);
    return out;
}

// `new Map<K, V>(entries)`: a map with every `[key, value]` pair set.
// `entries()` returns `Array<std::pair<K, V>>`; array literals of entry
// tuples lower to the same pair spelling at this ABI boundary.
template <class K, class V>
Map<K, V> makeMapFromEntries(const Array<std::pair<K, V>>& entries) {
    Map<K, V> out = makeMap<K, V>();
    for (const auto& e : *entries) out->set(e.first, e.second);
    return out;
}

// `Map.groupBy(list, keyFn)`: groups the list items by the callback's key
// (insertion-ordered keys, like every other collection here). The grouping
// result is a `Map<K, Array<T>>`, matching the JS static's shape.
template <class K, class T, class F>
Map<K, Array<T>> groupBy(const Array<T>& list, F fn) {
    Map<K, Array<T>> out = makeMap<K, Array<T>>();
    for (std::size_t i = 0; i < list->size(); ++i) {
        const T& item = (*list)[i];
        // JS context (item, index, array): a callback may declare any
        // prefix, so pick the widest invocable call (as callArrayCallback
        // does for array methods); a 1-parameter lambda cannot be called
        // with extra arguments.
        K key;
        if constexpr (std::is_invocable_v<F&, const T&, double,
                                          const Array<T>&>) {
            key = fn(item, static_cast<double>(i), list);
        } else if constexpr (std::is_invocable_v<F&, const T&, double>) {
            key = fn(item, static_cast<double>(i));
        } else if constexpr (std::is_invocable_v<F&, const T&>) {
            key = fn(item);
        } else {
            key = fn();
        }
        // Zero-copy read: on a hit the stored group array is pushed in
        // place through the `findRef` slot (no `get` copy of the handle,
        // no second probe to `set` the same handle back). Nothing inserts
        // into `out` between the probe and the push, so the slot pointer
        // stays valid; the push itself only grows the group's own array.
        if (auto* existing = out->findRef(key)) {
            (*existing)->push_back(item);
            continue;
        }
        Array<T> group = makeArray<T>(std::vector<T>{});
        group->push_back(item);
        out->set(key, group);
    }
    return out;
}

// -----------------------------------------------------------------------------
// Queue (folded in from the former queue module)
// -----------------------------------------------------------------------------

// The backing store of `Queue<T>`: the vendored moodycamel `concurrentqueue`
// (vendor/third_party/moodycamel, v1.0.4, header-only, BSD-2-Clause) -
// `moodycamel::ConcurrentQueue<T>`, an MPMC lock-free queue. Elements are
// stored and returned in FIFO order (first in, first out): `enqueue` appends
// to the back, `dequeue` removes and returns the front, `peek` returns the
// front without removing it. `dequeue`/`peek` on an empty queue yield no
// value (`std::nullopt`); they never throw or read out of bounds. No
// equality, hashing or ordering of `T` is required - a queue only stores and
// returns its elements in FIFO order. `enqueue` on allocation failure throws
// `std::bad_alloc` (the circular buffer it replaced threw the same type from
// its `grow()` path); the element is never silently dropped.
//
// `concurrentqueue` has no front/`peek` and no exact size, so two adaptations
// ride on top of it; both are invisible to the user-visible surface:
//   * `size()`/`isEmpty()` are exact, never `size_approx()`: an atomic
//     `count_` is maintained by the push/pop paths only. A push adds one
//     BEFORE the element is enqueued (so the counter never wraps negative,
//     and a concurrent pop can never drive it below the number of owned
//     elements); a pop or a `clear()` subtracts one per element that leaves.
//     Elements parked in the head cache count as owned by the queue.
//     In sequential execution every read is exact; under concurrency the
//     counter is exact at quiescence and can overcount (never undercount,
//     never wrap) by at most the pushes in flight between an `enqueue` and
//     the atomic increment.
//   * `peek()` needs the front without removing it, but `concurrentqueue`
//     hands elements out only by dequeuing: peek dequeues the front into
//     `headCache_` (a single-slot cache) and `dequeue`/`clear`/`peek` all
//     consume `headCache_` before touching the underlying queue. The cache
//     check and the queue pop are serialized by `headMutex_`, so a peek
//     racing a dequeue can never cause the cached front to be skipped (FIFO),
//     lost or handed out twice. The mutex is uncontended on the owner thread;
//     `enqueue` stays fully lock-free. After `clear()` drains the queue the
//     cache is empty, so a fresh front element is visible immediately.
//
// Threading: enqueues from several threads are safe; every element is linked
// exactly once and FIFO order is per producer (cross-producer order is
// contention-arbitrated, exactly as it is for any MPMC queue; the queue this
// replaced was not synchronized at all). The front-side handoff above is
// serialized, so dequeues are linearizable. `clear()` removes every element
// it observes (in sequential execution: everything, deterministically); an
// element enqueued concurrently behind a drain in progress survives, which is
// inherent to any multi-producer clear.
//
// Element semantics: elements are MOVED into the underlying storage where the
// caller passes an rvalue (Ref handles are refcounted, so a move is a handle
// copy with zero object traffic); lvalues are copied at the call site as
// before. `peek()` returns a COPY of the front element (`Ref<T>` copies bump
// the handle count and never steal ownership), matching the previous
// circular-buffer behavior.
template <class T>
class QueueData {
public:
    void enqueue(const T& value) { pushElement(value); }
    void enqueue(T&& value) { pushElement(std::move(value)); }

    std::optional<T> dequeue() {
        std::lock_guard<std::mutex> lock(headMutex_);
        return popFront();
    }

    std::optional<T> peek() const {
        std::lock_guard<std::mutex> lock(headMutex_);
        if (headCache_) return *headCache_;
        // Park the front in the head cache. The element does not leave the
        // FIFO, so the exact counter stays unchanged. The `try_dequeue`
        // receiver is the optional itself: `optional<T>::operator=(T&&)`
        // move-constructs in place, so `T` needs no default constructor.
        try {
            if (!queue_.try_dequeue(headCache_)) return std::nullopt;
        } catch (...) {
            // A throwing move constructor destroyed the block element inside
            // try_dequeue; fold it out of the exact counter before rethrowing.
            count_.fetch_sub(1, std::memory_order_relaxed);
            throw;
        }
        return *headCache_;
    }

    void clear() {
        // Drain through dequeue() so the head-cache handoff stays in one
        // place: every element is popped exactly once with exactly one
        // decrement. No spin, no element recount. In sequential execution the
        // queue is empty (count_ == 0, head cache empty) when this returns.
        while (dequeue().has_value()) {
        }
    }

    bool isEmpty() const {
        return count_.load(std::memory_order_relaxed) == 0;
    }

    std::uint64_t size() const {
        const std::int64_t n = count_.load(std::memory_order_relaxed);
        return static_cast<std::uint64_t>(n > 0 ? n : 0);
    }

private:
    template <class U>
    void pushElement(U&& value) {
        // Count before the element is linkable: a concurrent dequeue can
        // never observe a count below the number of owned elements, and the
        // counter never goes negative. Rolled back when the element does not
        // make it into the queue.
        count_.fetch_add(1, std::memory_order_relaxed);
        bool linked = false;
        try {
            linked = queue_.enqueue(std::forward<U>(value));
        } catch (...) {
            count_.fetch_sub(1, std::memory_order_relaxed);
            throw;
        }
        if (!linked) {
            count_.fetch_sub(1, std::memory_order_relaxed);
            // moodycamel reports allocation failure (malloc failure / queue
            // full traits) as `false`; the circular buffer threw std::bad_alloc
            // from its grow path, so raise the same exception type rather
            // than drop the element.
            throw std::bad_alloc();
        }
    }

    std::optional<T> popFront() {
        if (headCache_) {
            std::optional<T> front = std::move(headCache_);
            headCache_.reset();
            count_.fetch_sub(1, std::memory_order_relaxed);
            return front;
        }
        std::optional<T> out;
        try {
            if (!queue_.try_dequeue(out)) return std::nullopt;
        } catch (...) {
            // As in peek(): the element was destroyed inside try_dequeue.
            count_.fetch_sub(1, std::memory_order_relaxed);
            throw;
        }
        count_.fetch_sub(1, std::memory_order_relaxed);
        return out;
    }

    // The front-side mutex: serializes the head-cache check/fill with the
    // queue pop so a racing peek/dequeue/clear cannot skip the cached front
    // (FIFO), duplicate it, or drop it. Enqueues never touch it.
    mutable std::mutex headMutex_;
    // The single parked front element (empty when no peek is outstanding).
    mutable std::optional<T> headCache_;
    // Exact element count (includes elements parked in headCache_). Never
    // derived from size_approx(); see the notes above. Mutable so the const
    // peek() path can fold out an element whose move destroyed it inside
    // try_dequeue; every other path is non-const.
    mutable std::atomic<std::int64_t> count_{0};
    // Zero pre-allocated blocks: storage grows on demand, like the circular
    // buffer's grow-from-empty policy (unbounded stays unbounded). Mutable
    // because peek() (const) parks the front element from the queue.
    mutable moodycamel::ConcurrentQueue<T> queue_{0};
};

template <class T>
using Queue = Ref<QueueData<T>>;

template <class T>
Queue<T> makeQueue() {
    return makeRef<QueueData<T>>();
}

// -----------------------------------------------------------------------------
// Stack (folded in from the former stack module)
// -----------------------------------------------------------------------------

// The backing store of `Stack<T>`: a vector whose back is the top of the
// stack. No equality, hashing or ordering of `T` is required - unlike a
// `Set`, a stack only stores and returns its elements in reverse order.
// LIFO (last in, first out): `push` appends to the top, `pop` removes and
// returns the top, `peek` returns the top without removing it.
// `pop`/`peek` on an empty stack yield no value (`std::nullopt`).
template <class T>
class StackData {
public:
    void push(const T& value) { items_.push_back(value); }

    std::optional<T> pop() {
        if (items_.empty()) return std::nullopt;
        T value = std::move(items_.back());
        items_.pop_back();
        return value;
    }

    std::optional<T> peek() const {
        if (items_.empty()) return std::nullopt;
        return items_.back();
    }

    void clear() { items_.clear(); }

    bool isEmpty() const { return items_.empty(); }

    std::uint64_t size() const { return static_cast<std::uint64_t>(items_.size()); }

private:
    std::vector<T> items_;
};

template <class T>
using Stack = Ref<StackData<T>>;

template <class T>
Stack<T> makeStack() {
    return makeRef<StackData<T>>();
}

// -----------------------------------------------------------------------------
// PriorityQueue (folded in from the former priority-queue module)
// -----------------------------------------------------------------------------

// The backing store of `PriorityQueue<T>`: a binary heap in one contiguous
// vector. Element 0 is the root; the children of i are 2i+1 and 2i+2, the
// parent is (i-1)/2. Ordering: `outranks(a, b)` means `a` pops before `b`.
// With no comparator the default is a MIN-heap on `<`: the smallest element
// pops first. A custom comparator returns true when its first argument
// outranks its second; a max-heap is `(a, b) => a > b`. `pop`/`peek` on an
// empty queue throw a cp3 `Error` (catchable by the usual `catch (e)`), never
// an undefined value; `peek` does not remove the element.
template <class T>
class PriorityQueueData {
public:
    using Comparator = std::function<bool(const T&, const T&)>;

    PriorityQueueData() = default;

    explicit PriorityQueueData(Comparator comparator)
        : comparator_(std::move(comparator)) {}

    void push(const T& value) {
        heap_.push_back(value);
        siftUp(heap_.size() - 1);
    }

    void push(T&& value) {
        heap_.push_back(std::move(value));
        siftUp(heap_.size() - 1);
    }

    T pop() {
        if (heap_.empty()) {
            throw Error("PriorityQueue.pop on an empty PriorityQueue");
        }
        T top = std::move(heap_.front());
        if (heap_.size() > 1) {
            heap_.front() = std::move(heap_.back());
        }
        heap_.pop_back();
        if (!heap_.empty()) siftDown(0);
        return top;
    }

    const T& peek() const {
        if (heap_.empty()) {
            throw Error("PriorityQueue.peek on an empty PriorityQueue");
        }
        return heap_.front();
    }

private:
    bool outranks(const T& a, const T& b) const {
        if (comparator_) return comparator_(a, b);
        return a < b;
    }

    void siftUp(std::size_t i) {
        while (i > 0) {
            const std::size_t parent = (i - 1) / 2;
            if (!outranks(heap_[i], heap_[parent])) break;
            std::swap(heap_[i], heap_[parent]);
            i = parent;
        }
    }

    void siftDown(std::size_t i) {
        const std::size_t n = heap_.size();
        for (;;) {
            const std::size_t left = 2 * i + 1;
            if (left >= n) break;
            const std::size_t right = left + 1;
            std::size_t best = left;
            if (right < n && outranks(heap_[right], heap_[left])) best = right;
            if (!outranks(heap_[best], heap_[i])) break;
            std::swap(heap_[best], heap_[i]);
            i = best;
        }
    }

    std::vector<T> heap_;
    Comparator comparator_;
};

template <class T>
using PriorityQueue = Ref<PriorityQueueData<T>>;

template <class T>
PriorityQueue<T> makePriorityQueue() {
    return makeRef<PriorityQueueData<T>>();
}

template <class T, class F>
PriorityQueue<T> makePriorityQueue(F comparator) {
    return makeRef<PriorityQueueData<T>>(
        typename PriorityQueueData<T>::Comparator(std::move(comparator)));
}

// -----------------------------------------------------------------------------
// RingBuffer (folded in from the former ring-buffer module)
// -----------------------------------------------------------------------------

// The backing store of `RingBuffer<T>`: a fixed-capacity FIFO ring in
// overwrite mode. One contiguous vector with a head index and a live count,
// with the overwrite flag fixed on: `push` never grows or
// fails - on a full ring it overwrites the oldest element (the head advances
// one slot and the count stays at capacity). `pop`/`peek` on an empty ring
// yield no value (`std::nullopt`). Capacity zero is a degenerate ring: it
// holds nothing, `isFull` is true, and `push` is a no-op.
template <class T>
class RingData {
public:
    explicit RingData(std::uint64_t capacity)
        : capacity_(capacity), storage_(static_cast<std::size_t>(capacity)) {}

    void push(const T& value) {
        if (capacity_ == 0) return;
        if (isFull()) {
            storage_[head_] = value;
            head_ = next(head_);
            return;
        }
        storage_[tail()] = value;
        ++size_;
    }

    std::optional<T> pop() {
        if (size_ == 0) return std::nullopt;
        T value = storage_[head_];
        head_ = next(head_);
        --size_;
        return value;
    }

    std::optional<T> peek() const {
        if (size_ == 0) return std::nullopt;
        return storage_[head_];
    }

    void clear() {
        head_ = 0;
        size_ = 0;
        if (capacity_ != 0) storage_.assign(static_cast<std::size_t>(capacity_), T{});
    }

    std::uint64_t size() const { return size_; }
    std::uint64_t capacity() const { return capacity_; }
    bool isFull() const { return size_ == capacity_; }

private:
    std::size_t tail() const {
        return static_cast<std::size_t>((head_ + static_cast<std::size_t>(size_)) %
                                        static_cast<std::size_t>(capacity_));
    }
    std::size_t next(std::size_t index) const {
        return (index + 1) % static_cast<std::size_t>(capacity_);
    }

    std::uint64_t capacity_;
    std::uint64_t size_ = 0;
    std::vector<T> storage_;
    std::size_t head_ = 0;
};

template <class T>
using RingBuffer = Ref<RingData<T>>;

template <class T>
RingBuffer<T> makeRingBuffer(std::uint64_t capacity) {
    return makeRef<RingData<T>>(capacity);
}

// -----------------------------------------------------------------------------
// BitSet (folded in from the former bitset module)
// -----------------------------------------------------------------------------

// The backing store of `BitSet`: one contiguous word vector, 64 flags per
// word. `size_` is the number of addressable bits (the constructor's size,
// grown by `set`); `words_.size()` is always `ceil(size_ / 64)`, so a word
// lookup can never go out of bounds. `set(i)` grows the set when `i` is at
// or beyond the current size. `get(i)` returns false at or beyond the size.
// `clear(i)` beyond the size is a no-op. `count()` is a word-parallel
// popcount. `andSet`/`orSet`/`xorSet` return a fresh set sized to the larger
// operand; neither operand is modified.
class BitSetData;
using BitSet = ::cp3::runtime::Ref<BitSetData>;
class BitSetData {
public:
    explicit BitSetData(std::uint64_t size = 0)
        : size_(size), words_(wordsFor(size), 0) {}

    void set(std::uint64_t i) {
        growTo(i + 1);
        words_[wordOf(i)] |= bitOf(i);
    }

    bool get(std::uint64_t i) const {
        if (i >= size_) return false;
        return (words_[wordOf(i)] & bitOf(i)) != 0;
    }

    void clear(std::uint64_t i) {
        if (i >= size_) return;
        words_[wordOf(i)] &= ~bitOf(i);
    }

    std::uint64_t count() const {
        std::uint64_t total = 0;
        for (std::uint64_t word : words_) total += popcount(word);
        return total;
    }

    std::uint64_t size() const { return size_; }

    BitSet andSet(const BitSetData& other) const {
        return makeRef<BitSetData>(combine(other, [](std::uint64_t a, std::uint64_t b) {
            return a & b;
        }));
    }
    BitSet orSet(const BitSetData& other) const {
        return makeRef<BitSetData>(combine(other, [](std::uint64_t a, std::uint64_t b) {
            return a | b;
        }));
    }
    BitSet xorSet(const BitSetData& other) const {
        return makeRef<BitSetData>(combine(other, [](std::uint64_t a, std::uint64_t b) {
            return a ^ b;
        }));
    }
    BitSet andSet(const BitSet& other) const { return andSet(*other); }
    BitSet orSet(const BitSet& other) const { return orSet(*other); }
    BitSet xorSet(const BitSet& other) const { return xorSet(*other); }

private:
    static constexpr std::uint64_t kBitsPerWord = 64;

    static std::size_t wordsFor(std::uint64_t size) {
        return static_cast<std::size_t>((size + kBitsPerWord - 1) /
                                        kBitsPerWord);
    }

    static std::size_t wordOf(std::uint64_t i) {
        return static_cast<std::size_t>(i / kBitsPerWord);
    }

    static std::uint64_t bitOf(std::uint64_t i) {
        return std::uint64_t{1} << (i % kBitsPerWord);
    }

    static std::uint64_t popcount(std::uint64_t word) {
#if defined(__GNUC__) || defined(__clang__)
        return static_cast<std::uint64_t>(__builtin_popcountll(word));
#else
        return static_cast<std::uint64_t>(std::popcount(word));
#endif
    }

    void growTo(std::uint64_t size) {
        if (size <= size_) return;
        size_ = size;
        words_.resize(wordsFor(size_), 0);
    }

    template <class Op>
    BitSetData combine(const BitSetData& other, Op op) const {
        const std::uint64_t size = std::max(size_, other.size_);
        BitSetData out(size);
        const std::size_t span = wordsFor(size);
        for (std::size_t w = 0; w < span; ++w) {
            const std::uint64_t a = w < words_.size() ? words_[w] : 0;
            const std::uint64_t b =
                w < other.words_.size() ? other.words_[w] : 0;
            out.words_[w] = op(a, b);
        }
        return out;
    }

    std::uint64_t size_;
    std::vector<std::uint64_t> words_;
};

using BitSet = Ref<BitSetData>;

inline BitSet makeBitSet(std::uint64_t size = 0) {
    return makeRef<BitSetData>(size);
}

// Codegen lowers `b.and(other)` / `b.or(other)` / `b.xor(other)` onto these
// member spellings (C++ alternative tokens cannot name a member, exactly
// like `delete` -> `remove` in Map/Set above). The expression-level return
// is a `BitSet` handle; the value-level ops above return `BitSetData` by
// value, and the `->` on the handle unwraps to the same call. Codegen emits
// the value-level spelling through the handle (see emitCollectionsMemberCall).

// -----------------------------------------------------------------------------
// MultiMap (folded in from the former multimap module)
// -----------------------------------------------------------------------------

// One value lives inline (no allocation, ever); further values live in a
// single spilling `std::vector<V>`. `Inline` is always 1 here: the ledger
// names SmallVector<V,1>, and the common multi-value key is still just one
// allocation, not one per pair. Handled as first + rest so any copyable V
// works without aligned-storage lifetime tricks.
template <class V, std::size_t Inline = 1>
class SmallVector {
    static_assert(Inline == 1, "this module instantiates SmallVector<V, 1>");

    std::optional<V> first_;
    std::vector<V> rest_;

public:
    SmallVector() = default;

    bool empty() const { return !first_.has_value(); }

    std::size_t size() const {
        return (first_.has_value() ? 1 : 0) + rest_.size();
    }

    void clear() {
        first_.reset();
        rest_.clear();
    }

    void push_back(const V& value) {
        if (!first_.has_value()) {
            first_ = value;
            return;
        }
        // `first_` is emitted by toVector itself; `rest_` holds only the
        // 2nd..nth values, so the second push appends just the new value.
        rest_.push_back(value);
    }

    void push_back(V&& value) {
        if (!first_.has_value()) {
            first_ = std::move(value);
            return;
        }
        rest_.push_back(std::move(value));
    }

    std::vector<V> toVector() const {
        std::vector<V> out;
        out.reserve(size());
        if (first_.has_value()) {
            out.push_back(*first_);
            for (const V& v : rest_) out.push_back(v);
        }
        return out;
    }
};

// The backing store of `MultiMap<K, V>`: open-addressed flat table
// (power-of-two, linear probing, tombstones) that stores each key's values
// inline in the slot. No `std::unordered_map` nodes and no per-pair
// allocation: the table owns one SmallVector per live key. `add(k, v)`
// appends `v` to `key`'s list; `get(k)` returns a defensive `Array<V>` copy
// (empty if absent) - it never returns `undefined`; `size` counts distinct
// live keys, not pairs. Keys use the same SameValueZero equality and seeded
// hash as `Map` (reusing the file-level `sameKey`/`KeyHash` above instead of
// a local `std::hash` copy), with the stored key wrapped in `CachedKey`
// so `rehash` reuses the hash computed by the `KeyProbe` at insert. Key
// order across different keys is NOT insertion-ordered, but value order
// within one key is add order.
template <class K, class V>
class MultiMapData {
    struct Entry {
        // The stored key carries its insert-time hash (as in `MapData`'s
        // index), so `rehash` reuses it instead of rehashing every key.
        std::optional<CachedKey<K>> key;
        SmallVector<V, 1> values;
        bool occupied = false;
        bool tombstone = false;
    };

public:
    MultiMapData() : buckets_(kMinCapacity) {}

    void add(const K& key, const V& value) {
        // Hash once here; the probe's hash addresses the slot and, on a
        // miss, becomes the stored `CachedKey`'s cached hash.
        const KeyProbe<K> probe{key, KeyHash<K>{}(key)};
        const std::size_t i = findOrInsertSlot(probe);
        buckets_[i].values.push_back(value);
    }

    Array<V> get(const K& key) const {
        const std::size_t i = findSlot(key);
        if (i == kNpos) return makeArray<V>(std::vector<V>{});
        return makeArray<V>(buckets_[i].values.toVector());
    }

    bool has(const K& key) const { return findSlot(key) != kNpos; }

    bool remove(const K& key) {
        const std::size_t i = findSlot(key);
        if (i == kNpos) return false;
        Entry& e = buckets_[i];
        e.key.reset();
        e.values.clear();
        e.occupied = false;
        e.tombstone = true;
        --live_;
        ++tombstones_;
        return true;
    }

    void clear() {
        for (Entry& e : buckets_) {
            e.key.reset();
            e.values.clear();
            e.occupied = false;
            e.tombstone = false;
        }
        buckets_.assign(kMinCapacity, Entry{});
        live_ = 0;
        tombstones_ = 0;
    }

    std::uint64_t size() const { return live_; }

    std::uint64_t pairCount() const {
        std::uint64_t total = 0;
        for (const Entry& e : buckets_) {
            if (e.occupied) total += e.values.size();
        }
        return total;
    }

    template <class F>
    void forEach(F fn) const {
        for (const Entry& e : buckets_) {
            if (!e.occupied) continue;
            for (const V& v : e.values.toVector()) fn(v, e.key->key);
        }
    }

private:
    static constexpr std::size_t kMinCapacity = 16;
    static constexpr std::size_t kNpos = static_cast<std::size_t>(-1);

    void rehash(std::size_t cap) {
        std::vector<Entry> fresh(cap);
        for (const Entry& e : buckets_) {
            if (!e.occupied) continue;
            const std::size_t h = e.key->hash;  // cached at insert, not rehashed
            std::size_t i = h & (cap - 1);
            while (fresh[i].occupied) i = (i + 1) & (cap - 1);
            fresh[i].key = e.key;
            fresh[i].values = e.values;
            fresh[i].occupied = true;
        }
        buckets_ = std::move(fresh);
        tombstones_ = 0;
    }

    void growForInsertStep() {
        if ((live_ + tombstones_ + 1) * 10 > buckets_.size() * 7) {
            const std::size_t target =
                (tombstones_ > live_) ? buckets_.size() : buckets_.size() * 2;
            rehash(target);
        }
    }

    std::size_t findSlot(const K& key) const {
        const std::size_t mask = buckets_.size() - 1;
        std::size_t i = KeyHash<K>{}(key) & mask;
        for (std::size_t probed = 0; probed <= mask; ++probed) {
            const Entry& e = buckets_[i];
            if (e.occupied) {
                if (sameKey(e.key->key, key)) return i;
            } else if (!e.tombstone) {
                return kNpos;
            }
            i = (i + 1) & mask;
        }
        return kNpos;
    }

    std::size_t findOrInsertSlot(const KeyProbe<K>& probe) {
        growForInsertStep();
        const std::size_t mask = buckets_.size() - 1;
        std::size_t i = probe.hash & mask;
        std::size_t firstTomb = kNpos;
        for (std::size_t probed = 0; probed <= mask; ++probed) {
            Entry& e = buckets_[i];
            if (e.occupied) {
                if (sameKey(e.key->key, probe.key)) return i;
            } else if (e.tombstone) {
                if (firstTomb == kNpos) firstTomb = i;
            } else {
                const std::size_t target = (firstTomb != kNpos) ? firstTomb : i;
                Entry& slot = buckets_[target];
                slot.key = CachedKey<K>(probe);
                slot.values.clear();
                slot.occupied = true;
                slot.tombstone = false;
                if (target == firstTomb) --tombstones_;
                ++live_;
                return target;
            }
            i = (i + 1) & mask;
        }
        rehash(buckets_.size() * 2);
        return findOrInsertSlot(probe);
    }

    std::vector<Entry> buckets_;
    std::uint64_t live_ = 0;
    std::size_t tombstones_ = 0;
};

template <class K, class V>
using MultiMap = Ref<MultiMapData<K, V>>;

template <class K, class V>
MultiMap<K, V> makeMultiMap() {
    return makeRef<MultiMapData<K, V>>();
}

// -----------------------------------------------------------------------------
// ConcurrentMap (folded in from the former concurrent-map module)
// -----------------------------------------------------------------------------

// The backing store of `ConcurrentMap<K, V>`: a plain (not segmented)
// `ankerl::unordered_dense::map` keyed by `CachedKey<K>` (the same
// SameValueZero hashing as `Map`, via `CachedKeyHash`/`CachedKeyEqual`)
// behind one mutex. Plain rather than segmented is deliberate: no
// reference or iterator escapes this class --
// `get` copies the value out under the lock -- so the dense table's
// invalidation on growth/erase (entries move) is invisible to callers and
// there is no stable-reference surface to preserve. Every public member
// locks exactly once and performs its whole lookup/update while holding it,
// so the check-then-act sequence `has` + `get` is two separate atomic steps
// (a key may be removed between them) - callers that need an atomic pair
// must synchronize externally. There is no atomic get-or-insert, no
// snapshot iteration, and no cross-thread ordering guarantee; iteration
// order is unspecified (unlike the insertion-ordered `Map`) and must not be
// relied on.
template <class K, class V>
class ConcurrentMapData {
public:
    void set(const K& key, const V& value) {
        std::lock_guard<std::mutex> lock(mutex_);
        // Hash once under the lock (as `operator[]` did before); the probe
        // becomes the stored `CachedKey`'s cached hash on a miss, and the
        // hit path overwrites in place exactly as `operator[]` did.
        const KeyProbe<K> probe{key, KeyHash<K>{}(key)};
        const auto [it, inserted] = values_.try_emplace(probe, value);
        if (!inserted) it->second = value;
    }

    std::optional<V> get(const K& key) const {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = values_.find(key);
        if (it == values_.end()) return std::nullopt;
        return it->second;
    }

    bool has(const K& key) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return values_.find(key) != values_.end();
    }

    bool remove(const K& key) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = values_.find(key);
        if (it == values_.end()) return false;
        values_.erase(it);
        return true;
    }

    std::uint64_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return static_cast<std::uint64_t>(values_.size());
    }

private:
    mutable std::mutex mutex_;
    ankerl::unordered_dense::map<CachedKey<K>, V, CachedKeyHash<K>,
                                CachedKeyEqual<K>> values_;
};

template <class K, class V>
using ConcurrentMap = Ref<ConcurrentMapData<K, V>>;

template <class K, class V>
ConcurrentMap<K, V> makeConcurrentMap() {
    return makeRef<ConcurrentMapData<K, V>>();
}

}  // namespace cp3::runtime::collections
