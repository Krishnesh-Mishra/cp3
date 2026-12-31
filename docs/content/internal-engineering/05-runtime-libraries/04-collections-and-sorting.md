---
title: "Collections and sorting"
---

## Lookup and order

`Map` and `Set` use ankerl::unordered_dense 5.3.3 (MIT) for lookup. CP3 tracks insertion order separately. When erasure moves an entry into a vacant slot, CP3 repairs the corresponding order position. Stored keys carry their hashes so table growth can reuse them.

`LRUCache` uses a dense index into its recency list. `ConcurrentMap` protects one dense table with a mutex and copies values out under the lock. Each operation holds the lock separately, so another thread can remove a key between `has` and `get`. `MultiMap` owns a separate flat table and `BitSet` stores a vector of words.

## Bucket hashes and checksums

xxHash 0.8.3 (BSD-2-Clause) supplies two distinct algorithms.

- **Internal lookup.** A key of up to 16 bytes uses an inline mixer. Longer keys use `XXH3_64bits_withSeed`. Both paths mix a per-process seed with a key-family tag. The seed initializes on first use. Windows tries the already loaded system provider first, then falls back to libsodium. A failed seed initialization can use `std::random_device`.
- **Public checksum.** `hash.xxhash64` from `std/hash` uses XXH64 with seed zero so the same bytes give the same result across processes. Changing internal bucket placement leaves this result unchanged.

See `src/runtime/include/cp3/core/bucket_hash.hpp`, `src/std/hash/runtime.cpp` and the `hash-input-representations.cp3` case. The [collections inventory](../06-optimization-inventory/09-collections-and-text/01-arrays-and-maps.md) covers order repair and the Windows seed path.

## Sorting arrays

For default numeric order or a recognized ascending or descending comparison on `i32[]`, `u32[]`, `i64[]` and `u64[]`, the compiler can select a specialized path for `sort` and `toSorted`. The latter copies the array first. Equal integers have identical representations, so changing their relative order is unobservable.

1. Counting sort takes priority for eligible integers up to 32 bits with at least 2,048 elements and a range of at most 512 consecutive values.
2. For a mixed input of at least 4,096 elements, x86-simd-sort 8.0 (BSD-3-Clause) can sort the wider range. Four samples of 32 elements must each have at least five rises and five falls. The SDK must supply the source and headers, and the Windows or Linux x64 target must already enable AVX2 and POPCNT.
3. Other cases use the stable path. Timsort (MIT) exploits existing runs. The runtime uses `std::stable_sort` where the iterator fails the C++ sortable requirement. Custom predicates retain stable ordering because distinct values can compare equal.

The [adaptive sorting inventory](../06-optimization-inventory/09-collections-and-text/01-arrays-and-maps.md#adaptive-integer-sorting) lists the `numeric-sorting` CLI cases. See `src/language/typed-arrays/include/cp3/array_sort.hpp` and [parallel sorting](./05-tasks-and-workers.md#parallel-work).
