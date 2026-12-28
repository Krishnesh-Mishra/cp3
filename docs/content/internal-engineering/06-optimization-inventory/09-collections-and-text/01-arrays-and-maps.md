---
title: "Arrays, maps and sets"
---

| Implemented | Eligibility and behavior |
| --- | --- |
| Counted array transforms | A zero-based `for` loop with a unit increment, `i < input.length` and one unconditional final `push` can reserve output capacity from the input length. Simple local declarations may precede the push. Both arrays must be plain identifiers. Native integer indices and optional length casts must be at least 32 bits wide. The checked cast stays in the condition. Filters, early exits and multiple pushes skip this hint. In 12 alternating Windows x64 runs with 20 integers per input, median elapsed time fell from 55.87 to 38.87 ms for 200,000 transforms producing strings and from 29.27 to 28.22 ms for 500,000 producing integers. |
| Inline numeric array storage | The first four elements of eligible arrays fit in the managed storage object. Larger arrays spill into a growable contiguous buffer. |
| Scalar Array.copyWithin | Ordinary arithmetic and enum arrays move contiguous live elements overlap-safely without a temporary snapshot. Boolean and nontrivial elements retain their existing path. |
| Raw backing for typed arrays | `Uint8Array`, `Float64Array`, and other typed views use a contiguous `ArrayBuffer`. Element loads and stores use fixed-width copies, including views whose byte offset requires unaligned access. |
| Capacity and representation proofs | Counted pushes can reserve a bounded capacity. Proven local arrays of eligible classes store values directly, with read-only specializations for some small closed interface sets. See [Escape analysis](/internal-engineering/06-optimization-inventory/01-escape-analysis). |
| Sparse counted pushes | A native integer loop that pushes only when its counter is divisible by a literal reserves for those indices. The count widens both endpoints and handles signed counters, inclusive or exclusive bounds, and empty ranges. Other eligible loops keep the ordinary upper-bound reservation. |
| Stable native sorting | Default ascending sort can use counting sort when a native integer range is narrow enough. Other shapes use the regular stable sort path. `parallelSort` uses the oneTBB backend for eligible work. |
| Dense Map/Set tables | Tables use per-process seeded bucket hashing with insertion order maintained separately. Keys up to 16 bytes hash inline (seed read plus a splitmix64 avalanche over xor-folded key bytes, same domain tags as before); longer keys keep the XXH3 path. The seed initializes on first use. Map grows its hash index on demand. Stored keys cache their hash alongside the entry (in the key half of the dense entry pair), so growth, rehash, compaction, and erase-backfill never recompute a stored key's hash; probes still hash the external key once. Sets allocate their index lazily on first insert. |
| Single-copy Map keys | Map keeps each key in the dense table and stores its entry position in insertion order. Deletion repairs the position of the entry moved into the empty slot. Compaction allocates its replacement order vector before updating entry positions. Ordered enumeration reads entries directly. |
| Single-copy Set keys | Set uses the ordered table with an empty payload and compacts its order vector in place. String Set entries grow in fixed-size blocks, with the first value block allocated on insertion. Scalar Sets keep contiguous entry storage. |
| Counted Map and Set reservation | A native integer loop with a known bound and one insertion per distinct counter value can reserve its index and insertion-order storage before filling. The runtime applies the hint only to an empty collection with at least 128 entries remaining. |

## Fused Map updates

For an eligible adjacent pair `const before = m.get(k) ?? fallback;` followed by `m.set(k, value)`, where the value reads `before`, the compiler uses one lookup on a hit and updates the slot directly. Repeatability and effect checks cover the receiver, key, fallback and new value. The fallback executes only on a miss, the new value is computed before mutation, and the binding retains its pre-update value. Unsupported types, cell bindings or overlapping rewrites retain both operations.

Set insertion rolls back a newly appended key if its index insertion fails. Deletion preserves insertion order. Array aliases share backing storage.

Source: `src/std/collections/codegen_map.cpp`, `src/std/collections`, `src/language/typed-arrays/include/cp3/array_sort.hpp` and `src/runtime/include/cp3/core/array_storage.hpp`.
