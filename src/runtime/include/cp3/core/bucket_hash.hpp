// =============================================================================
// cp3/core/bucket_hash.hpp - internal seeded bucket hash (XXH3).
//
// OWNERSHIP: runtime module. INTERNAL - never exposed to cp3 user code.
//
// Placement (docs/design/hash-placement.md, Roadmap E):
//   * Map/Set/LRU bucket hash = seeded hash with a per-process random seed
//     from the system RNG or libsodium (bucketSeed()). Keys of at most
//     16 bytes take the inlined splitmix64-style avalanche in this header
//     (bucketHashBytesFast) so a probe pays no cross-TU call; longer keys
//     delegate to XXH3_64bits_withSeed in bucket_hash.cpp. This is the ONLY
//     place an XXH3 hash exists. It is a non-crypto hash for bucket
//     distribution and HashDoS defense only; the HashDoS defense comes from
//     the per-process seed, not from the algorithm.
//   * std/crypto exposes libsodium-safe primitives only (SHA-256/512, AES-GCM,
//     randomBytes/UUID). No xxhash name exists under crypto.
//   * std/hash exposes crc32/crc32c/fnv1a32/fnv1a64 checksums plus xxhash64,
//     which is a DIFFERENT function: XXH64 (frozen checksum, seed 0,
//     deterministic across runs, safe for persisted cache keys) exposed as
//     the user-facing hash.xxhash64. No xxhash name is re-exported as crypto,
//     and XXH3 is never exposed under any std/hash name: bucket values are
//     per-process and must never be persisted or compared across runs.
//
// NEVER expose: the seed (bucketSeed()) and the raw bucket hash value must
// not be surfaced to cp3 user code, serialized, logged, or compared across
// processes/hosts. Bucket values are per-process, per-run only.
//
// Backend: the vendored XXHash static archive (vendor/third_party/xxhash, v0.8.3,
// BSD-2-Clause; vendor/third_party/MANIFEST.md Ledger F). The archive is linked at
// generated-program link time by the std/collections native row
// (src/std/collections/native.hpp) alongside the libsodium archive; the
// xxhash64 path links the same archive via the std/hash native row - one
// archive, two consumers, no second vendored instance. The previous wyhash
// final4 implementation is gone: it was retired in favor of XXH3 (a single
// audited archive serves both the bucket hash and xxhash64; docs/design/
// xxhash64.md). The wyhash constants and mix code must not come back.
//
// The XXH3 symbol is declared in bucket_hash.cpp (not via <xxhash.h>) so the
// cp3_runtime unit build keeps compiling without a new include root; the
// declaration there is signature-identical to xxhash.h's. bucketHashBytes is
// declared here and defined in bucket_hash.cpp (headers declare, .cpp
// defines), so generated programs only link libxxhash.a and never need
// <xxhash.h> in their TUs.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace cp3::runtime::detail {

// Per-process random seed, generated once from the system RNG or libsodium (see
// src/runtime/src/core/bucket_hash.cpp). Thread-safe. Never returned by any
// user-facing std/hash or std/crypto API.
//
// bucketSeedSlow() is the out-of-line initializer (defined in
// bucket_hash.cpp) for the inline accessor below: it returns the canonical
// cached seed there, so the value is generated once per process exactly as
// before. Direct callers use bucketSeed(), never the slow path.
std::uint64_t bucketSeedSlow() noexcept;

inline std::uint64_t bucketSeed() noexcept {
    // Function-local static: C++ initializes it exactly once, thread-safely,
    // on first use (calling bucketSeedSlow()); afterwards the guard folds to
    // one acquire load, so the seed read inlines at every probe site instead
    // of paying a cross-TU call. The slow path returns the same cachedSeed()
    // value ensureBucketSeed() initializes, so per-process uniqueness holds
    // whichever entry point runs first.
    static const std::uint64_t seed = bucketSeedSlow();
    return seed;
}

// Internal forward declaration for seed initialization hook (for tests).
// Generated code must never call this directly; lazy init inside bucketSeed()
// is automatic.
void ensureBucketSeed() noexcept;

// Seeded bucket hash of a byte extent (string key bytes, canonical number
// bit pattern, boolean byte, pointer word, ...), implemented as
// XXH3_64bits_withSeed(data, len, bucketSeed() ^ domainTag) in
// bucket_hash.cpp. This out-of-line XXH3 path serves extents longer than
// 16 bytes (see bucketHashBytesFast below). The caller owns domain
// separation via domainTag when bytes from different key families could
// otherwise alias (e.g. string "1" vs number 1): pass a distinct tag per
// family. Default domainTag 0 hashes the bytes with the bare per-process
// seed; KeyHash always passes a non-zero family tag.
std::uint64_t bucketHashBytes(const void* data, std::size_t len,
                              std::uint64_t domainTag) noexcept;

// splitmix64-style avalanche finalizer: every input bit influences every
// output bit, so sequential small keys (0, 1, 2, ...) and short strings
// differing in one byte spread across buckets. This is what lets callers
// mark their hash avalanching (no dense-table re-mix).
inline std::uint64_t bucketMix64(std::uint64_t x) noexcept {
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return x;
}

// Inlined seeded hash for small extents (len <= 16; bucketHashBytesFast
// guarantees this precondition). The bytes are loaded with memcpy (no
// unaligned-load UB, no read past len) into one uint64 word for len <= 8
// or two for 9..16 bytes, zero-padded; the length is folded in with a
// golden-ratio multiple so trailing-NUL / zero-padding variants ("" vs
// "\0", "a" vs "a\0") do not collapse onto the padded word. The second
// word, when present, is avalanched on its own before being folded in, so
// bytes 8..15 spread as strongly as bytes 0..7. Domain separation is the
// same seed ^ domainTag xor the XXH3 path uses.
inline std::uint64_t bucketHashBytesSmall(const void* data, std::size_t len,
                                          std::uint64_t domainTag) noexcept {
    std::uint64_t lo = 0;
    std::uint64_t hi = 0;
    if (len > 8) {
        std::memcpy(&lo, data, 8);
        std::memcpy(&hi, static_cast<const unsigned char*>(data) + 8, len - 8);
    } else if (len > 0) {
        std::memcpy(&lo, data, len);
    }
    const std::uint64_t seed = bucketSeed() ^ domainTag;
    std::uint64_t x = lo ^ seed ^
                      (static_cast<std::uint64_t>(len) * 0x9e3779b97f4a7c15ULL);
    if (len > 8) {
        x ^= bucketMix64(hi ^ seed);
    }
    return bucketMix64(x);
}

// Inlinable dispatch: extents of at most 16 bytes (every fixed-width
// KeyHash branch, and most string keys) hash inline via
// bucketHashBytesSmall with the inline bucketSeed() read above; longer
// extents keep the existing XXH3 path. A null data pointer counts as
// length 0, exactly as bucketHashBytes spells the empty case. For
// compile-time-constant lengths <= 16 the dispatch folds away entirely.
inline std::uint64_t bucketHashBytesFast(const void* data, std::size_t len,
                                         std::uint64_t domainTag) noexcept {
    const std::size_t count = data != nullptr ? len : 0;
    if (count <= 16) {
        return bucketHashBytesSmall(data, count, domainTag);
    }
    return bucketHashBytes(data, len, domainTag);
}

inline std::uint64_t bucketHash(const void* data, std::size_t len) noexcept {
    return bucketHashBytesFast(data, len, 0);
}

inline std::uint64_t bucketHashString(std::string_view s) noexcept {
    return bucketHashBytesFast(s.data(), s.size(), 0x100000001ULL);
}

}  // namespace cp3::runtime::detail
