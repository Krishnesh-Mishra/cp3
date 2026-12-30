---
title: "Arrays, maps and sets"
---

| Implemented | Eligibility and behavior |
| --- | --- |
| Counted array transforms | A zero-based `for` loop with a unit increment, `i < input.length` and one unconditional final `push` can reserve output capacity from the input length. Simple local declarations may precede the push. Both arrays must be plain identifiers. Native integer indices and optional length casts must be at least 32 bits wide. The checked cast stays in the condition. Filters, early exits and multiple pushes skip this hint. In 12 alternating Windows x64 runs with 20 integers per input, median elapsed time fell from 55.87 to 38.87 ms for 200,000 transforms producing strings and from 29.27 to 28.22 ms for 500,000 producing integers. |
| Inline numeric array storage | The first four elements of eligible arrays fit in the managed storage object. Larger arrays spill into a growable contiguous buffer. Array aliases share backing storage. |
| Scalar Array.copyWithin | Ordinary arithmetic and enum arrays move contiguous live elements overlap-safely without a temporary snapshot. Boolean and nontrivial elements retain their existing path. |
| Raw backing for typed arrays | `Uint8Array`, `Float64Array`, and other typed views use a contiguous `ArrayBuffer`. Element loads and stores use fixed-width copies, including views whose byte offset requires unaligned access. |
| Capacity and representation proofs | Counted pushes can reserve a bounded capacity. Proven local arrays of eligible classes store values directly, with read-only specializations for some small closed interface sets. See [Escape analysis](/internal-engineering/06-optimization-inventory/01-escape-analysis). |
| Sparse counted pushes | A native integer loop that pushes only when its counter is divisible by a literal reserves for those indices. The count widens both endpoints and handles signed counters, inclusive or exclusive bounds, and empty ranges. Other eligible loops keep the ordinary upper-bound reservation. |
| Native integer sorting | Numeric ordering can use counting sort on narrow ranges or SIMD on mixed wide ranges. Custom predicates keep stable ordering. `parallelSort` uses the oneTBB backend for eligible work. |
| Dense Map/Set tables | Tables use per-process seeded bucket hashing with insertion order maintained separately. Keys up to 16 bytes hash inline (seed read plus a splitmix64 avalanche over xor-folded key bytes, same domain tags as before); longer keys keep the XXH3 path. The seed initializes on first use. Map grows its hash index on demand. Stored keys cache their hash alongside the entry (in the key half of the dense entry pair), so growth, rehash, compaction, and erase-backfill never recompute a stored key's hash; probes still hash the external key once. Sets allocate their index lazily on first insert. |
| Single-copy Map keys | Map keeps each key in the dense table and stores its entry position in insertion order. Deletion repairs the position of the entry moved into the empty slot. Compaction allocates its replacement order vector before updating entry positions. Ordered enumeration reads entries directly. |
| Single-copy Set keys | Set uses the ordered table with an empty payload and compacts its order vector in place. String Set entries grow in fixed-size blocks, with the first value block allocated on insertion. Scalar Sets keep contiguous entry storage. |
| Counted Map and Set reservation | An eligible counted `while` loop with one `set` or `add` site can reserve space for the remaining iterations. Repeated keys are allowed. A literal remainder divisor can lower the estimate. |

## Adaptive integer sorting

For `i32[]`, `u32[]`, `i64[]` and `u64[]`, the compiler selects the integer path for default numeric order or a recognized ascending or descending comparison. Equal integers are indistinguishable. A custom predicate can group distinct values, so it keeps the stable sort. `toSorted` copies the input before sorting.

On Windows and Linux x64, the CLI adds `integer_sort.cpp` only when generated code uses the integer path and the SDK supplies the source and SIMD headers. The target must already enable AVX2 and POPCNT. Other builds use the ordinary counting sort and stable sort paths.

The SIMD path requires at least 4,096 elements. Each of four 32-element samples must contain at least five rises and five falls between adjacent values. The samples start at the beginning, one third, halfway and 32 elements from the end. This leaves ordered runs available to Timsort. Counting sort still takes priority when the range is narrow enough. Otherwise, qualifying mixed inputs use `x86-simd-sort`.

All three `numeric-sorting` CLI cases passed. They check native and `--no-native` ordering, copy semantics and stable grouping by parity.

A temporary cp3dev release probe on this AVX2 host checked order and checksum for five calls to `toSorted((a,b) => a < b)` on a pseudo-random 500,000-element `i32[]` spanning a wide range. Each batch included all five copies. The three batch times were 230, 254 and 235 ms before the change and 13, 11 and 24 ms afterward. These measurements come from the local probe only.

## Windows bucket seed

`src/runtime/src/core/bucket_hash.cpp` initializes the collection bucket seed once per process. On Windows it looks up an already loaded `bcryptprimitives.dll` by its full system path, holds a module reference while calling `ProcessPrng` and releases the reference afterwards. A missing module or export, a failed call or a zero seed takes the existing libsodium path. The bucket hash algorithms and public `std/crypto` and `std/hash` APIs are unchanged.

## Insertion order and dense slots

Each position in an ordered Map or Set stores a 32-bit index into the dense table. This halves the order vector's element size on 64-bit targets. Each live entry keeps its position in that vector as `size_t` because deleted entries leave tombstones and the vector can outgrow the live table.

At exactly 2³² live keys, the last dense index and the tombstone marker both equal `UINT32_MAX`. Enumeration visits that slot only where the entry points back to the current order position. Compaction runs after deletion, when the marker is unambiguous. If appending an order slot fails, the runtime removes the newly inserted table entry.

The CLI case `dense-order-slots.json` checks enumeration after deletion, compaction, updates and reinsertion, then clears and reuses both collections.

## Reserving for remainder keys

For a key or element `x % d` with a native integer dividend and an integer literal divisor from 1 through 2³¹, the compiler caps the remaining iteration count at `d` for unsigned inputs or `2 * d - 1` for signed inputs. Signed remainders can range from `1 - d` through `d - 1`. The hint leaves the original insertion and operand evaluation unchanged. Other eligible keys keep the iteration estimate.

The compiler omits the hint for fewer than 128 possible remainders. At runtime the collection must be empty and the estimate must be at least 128 entries and fit the 256 MiB reservation budget. Failed reservations leave ordinary growth available.

`modulo-reserve.json` checks the generated limits and resulting sizes for signed `% 100` (199 keys) and unsigned `% 200` (200 elements). The native collection case in `push-reserve-lowering.json` checks ordinary counted fills and the skipped hint for `% 7`.

## Native integer arguments

`Map` and `LRUCache` use their key and value types for fitting integer literals in `set`, `get`, `has` and `delete`. `Set` uses its element type in `add`, `has` and `delete`. This keeps adjacent `u64` keys such as `9007199254740992` and `9007199254740993` distinct. The rule also covers a directly negated literal and literals in a statically expanded argument list.

## Fused Map updates

For an eligible adjacent pair `const before = m.get(k) ?? fallback;` followed by `m.set(k, value)`, where the value reads `before`, the compiler uses one lookup on a hit and updates the slot directly. Repeatability and effect checks cover the receiver, key, fallback and new value. The fallback executes only on a miss, the new value is computed before mutation, and the binding retains its pre-update value. Unsupported types, cell bindings or overlapping rewrites retain both operations.

Both key expressions use the Map's key type. A [native integer fallback](../07-loops-and-arithmetic/01-range-and-induction.md#native-integer-fallbacks) keeps the value width. The generator registers the type of `before` when it reaches the second statement, so `before + 1` retains the ordinary checked addition. If evaluating the fallback or update throws, an existing value stays intact and a missing key stays absent.

For string keys in maps with at most 16 entries, `findRef` scans the entries directly and hashes only on a miss. Larger maps hash the key for lookup and reuse that hash on a miss. In both cases `setProbed` inserts the computed value directly. Scalar keys keep the existing `getOrInsert` path with no extra hash variable.

The CLI case `fused-map-width.json` checks wide keys and values, literal fallbacks, checked addition and overflow on a hit. `fused-map-string-hash.json` checks hash reuse in generated code, growth, reinsertion and overflow on a miss.

Source: `src/std/collections/codegen_map.cpp`, `src/std/collections/codegen.cpp`, `src/std/collections/include/cp3/std/collections.hpp`, `src/language/typed-arrays/include/cp3/array_sort.hpp` and `src/runtime/include/cp3/core/array_storage.hpp`.
