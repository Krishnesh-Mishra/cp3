// =============================================================================
// cp3/std/hash.hpp - `std/hash` backing: fast non-crypto checksums.
//
// OWNERSHIP: the std/hash family (src/std/hash/**). The header is the
// generated-code contract, so keep it additive like every cp3/std header, D14.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   hash.crc32(s)     -> ::cp3::runtime::hash::crc32(s)      (std::uint32_t)
//   hash.crc32c(s)    -> ::cp3::runtime::hash::crc32c(s)     (std::uint32_t)
//   hash.fnv1a32(s)   -> ::cp3::runtime::hash::fnv1a32(s)    (std::uint32_t)
//   hash.fnv1a64(s)   -> ::cp3::runtime::hash::fnv1a64(s)    (std::uint64_t)
//   hash.xxhash64(s)  -> ::cp3::runtime::hash::xxhash64(s)   (std::uint64_t)
//
// A Buffer argument lowers to its byte view
// (`::cp3::runtime::buffer::view`, cp3/std/buffer.hpp); a string argument
// lowers unchanged. This C++ surface takes a non-owning `std::string_view`
// over the exact input bytes (a CP3 string is already UTF-8).
//
// A TypeScript project sees every return as `number`; a Rust/C++ project
// sees the exact native width (`u32` / `u64`). Codegen widens with
// `static_cast<double>` only in a TypeScript project (the fs/process
// pattern), so only the 64-bit result can lose precision there.
//
// -----------------------------------------------------------------------------
// SEMANTICS / LIMITATIONS
// -----------------------------------------------------------------------------
//   * These are checksums, NOT security. Fast non-crypto checksums are easy
//     to forge and must never be used for passwords, signatures, tokens, or
//     integrity against an adversary. Use std/crypto for that.
//   * crc32 is IEEE 802.3 CRC-32 (reflected poly 0xEDB88320), crc32c is
//     Castagnoli CRC-32C (reflected poly 0x82F63B78). Both use init/xorout
//     0xFFFFFFFF and are table-driven (256-entry tables built constexpr).
//     crc32c additionally dispatches to the SSE4.2 `crc32` instruction
//     (`_mm_crc32_u64`/`_mm_crc32_u8`) at runtime when the CPU supports it
//     and the input is at least 8 bytes: that instruction computes ONLY
//     the Castagnoli polynomial above, so it is used for crc32c and never
//     for the IEEE crc32 (using it there would silently change the
//     polynomial). Every other input keeps the exact table path below.
//   * fnv1a32 / fnv1a64 are FNV-1a (offset basis, xor-then-multiply) at
//     32 and 64 bits.
//   * xxhash64 is the XXH64 checksum (vendor/third_party/xxhash, v0.8.3) with the
//     seed fixed to 0: deterministic across runs, hence safe for persisted
//     cache keys. It takes no seed parameter by design (a caller-chosen
//     seed would invite HashDoS-style seed games); only this exact wrapper
//     name exists under std/hash. The internal Map/Set bucket hash is the
//     DIFFERENT XXH3 (`src/runtime/.../bucket_hash.hpp`) seeded per-process
//     from libsodium; no XXH3 name exists under std/hash and it is never
//     user-facing.
//   * Header-only for crc32/crc32c/fnv stays header-only; xxhash64 is
//     declared here and defined in src/std/hash/runtime.cpp, which is
//     compiled + linked (against vendor/third_party/xxhash/lib/windows-x64/
//     libxxhash.a) only when a program imports "std/hash"
//     (src/std/hash/native.hpp, D68). A program that imports std/hash but
//     never calls xxhash64 still links the archive (harmless); only
//     windows-x64 is vendored so far - other targets fail the build loudly
//     (NativePackage::platforms), see the native row.
// =============================================================================
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

// SSE4.2 hardware CRC32C is x86-64 only. GCC/Clang get the intrinsic via
// <immintrin.h> plus a per-function target attribute (no global -msse4.2
// needed, and none is assumed: generated programs build for the baseline
// target); MSVC x64 gets it via <nmmintrin.h> (MSVC does not gate these
// intrinsics by function). All other compilers/targets keep the table
// path unconditionally - the feature test still runs at runtime either
// way, because an intrinsic the CPU cannot execute faults instead of
// degrading.
#if (defined(__x86_64__) || defined(_M_X64)) && \
    (defined(__GNUC__) || defined(__clang__) || defined(_MSC_VER))
#define CP3_HASH_HAVE_X86_CRC32C 1
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>      // __cpuid
#include <nmmintrin.h>   // _mm_crc32_u64 / _mm_crc32_u8
#else
#include <cpuid.h>       // __get_cpuid, bit_SSE4_2
#include <immintrin.h>   // _mm_crc32_u64 / _mm_crc32_u8, under target attr
#endif
#endif

namespace cp3::runtime::hash {

namespace detail {

// --- CRC32 tables (hand-written, constexpr) ---
// Reflected algorithm: for each byte, crc = table[(crc ^ byte) & 0xFF] ^
// (crc >> 8). The tables are generated from the polynomial directly, so no
// vendored CRC archive is needed and no bit-by-byte loop is kept.
constexpr std::array<std::uint32_t, 256> makeCrcTable(std::uint32_t poly) {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t crc = i;
        for (int k = 0; k < 8; ++k) {
            crc = (crc & 1u) ? ((crc >> 1) ^ poly) : (crc >> 1);
        }
        table[i] = crc;
    }
    return table;
}

// IEEE 802.3 reflected polynomial 0xEDB88320.
inline constexpr std::array<std::uint32_t, 256> kCrc32Table =
    makeCrcTable(0xEDB88320u);
// Castagnoli reflected polynomial 0x82F63B78.
inline constexpr std::array<std::uint32_t, 256> kCrc32cTable =
    makeCrcTable(0x82F63B78u);

inline std::uint32_t crcImpl(std::string_view data,
                             const std::array<std::uint32_t, 256>& table) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (char ch : data) {
        const std::uint32_t byte = static_cast<unsigned char>(ch);
        crc = table[(crc ^ byte) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

#if defined(CP3_HASH_HAVE_X86_CRC32C)

// --- SSE4.2 hardware CRC32C (Castagnoli only) ---------------------------------
// The `crc32` instruction computes CRC-32C (reflected poly 0x82F63B78) with
// the same init/xorout 0xFFFFFFFF convention as the table above, processing
// the input low byte first, so a word-at-a-time loop over unaligned
// little-endian loads plus a byte tail is bit-identical to crcImpl: the
// known vector "123456789" -> 0xE3069283 holds for both paths (verified
// against the table on random and unaligned inputs of every length).
// It must NEVER be substituted for the IEEE crc32 above - the polynomials
// differ and the instruction has no IEEE mode.
inline bool cpuHasSse42() {
#if defined(_MSC_VER) && !defined(__clang__)
    int info[4] = {};
    __cpuid(info, 1);
    return (info[2] & (1 << 20)) != 0;  // ECX bit 20: SSE4.2 present
#else
    unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
    if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx)) return false;
    return (ecx & bit_SSE4_2) != 0;
#endif
}

// Cached: CPUID is serializing and would cost more than it saves on the
// short inputs that dominate checksum calls. A magic static runs the test
// exactly once per process (thread-safe initialization).
inline bool crc32cHwAvailable() {
    static const bool available = cpuHasSse42();
    return available;
}

#if defined(__GNUC__) || defined(__clang__)
// noinline + target: keep the crc32 instruction out of baseline-target
// callers even when this header is inlined into generated code. The runtime
// check in crc32c() gates every call, so the instruction is unreachable on
// a CPU without it.
__attribute__((target("sse4.2"), noinline))
#endif
inline std::uint32_t crc32cHw(std::string_view data) {
    std::uint32_t crc = 0xFFFFFFFFu;
    const unsigned char* bytes =
        reinterpret_cast<const unsigned char*>(data.data());
    std::size_t i = 0;
    for (; i + 8 <= data.size(); i += 8) {
        std::uint64_t word = 0;
        std::memcpy(&word, bytes + i, sizeof(word));  // unaligned-safe
        crc = static_cast<std::uint32_t>(
            _mm_crc32_u64(static_cast<unsigned long long>(crc),
                          static_cast<unsigned long long>(word)));
    }
    for (; i < data.size(); ++i) {
        crc = static_cast<std::uint32_t>(_mm_crc32_u8(crc, bytes[i]));
    }
    return crc ^ 0xFFFFFFFFu;
}

#endif  // CP3_HASH_HAVE_X86_CRC32C

}  // namespace detail

/// `hash.crc32(data)`: IEEE CRC-32 as an unsigned 32-bit value.
inline std::uint32_t crc32(std::string_view data) {
    return detail::crcImpl(data, detail::kCrc32Table);
}

/// `hash.crc32c(data)`: Castagnoli CRC-32C as an unsigned 32-bit value.
/// Uses the SSE4.2 hardware instruction on x86-64 CPUs that report it
/// (inputs of 8+ bytes; shorter inputs stay on the table, where the call
/// and dispatch would cost more than the bytes saved) and the table
/// everywhere else. Both paths are the same function - same polynomial,
/// same init/xorout - so the result never depends on the host CPU.
inline std::uint32_t crc32c(std::string_view data) {
#if defined(CP3_HASH_HAVE_X86_CRC32C)
    if (data.size() >= 8 && detail::crc32cHwAvailable()) {
        return detail::crc32cHw(data);
    }
#endif
    return detail::crcImpl(data, detail::kCrc32cTable);
}

/// `hash.fnv1a32(data)`: FNV-1a 32-bit as an unsigned 32-bit value.
inline std::uint32_t fnv1a32(std::string_view data) {
    constexpr std::uint32_t kOffset = 2166136261u;   // 0x811C9DC5
    constexpr std::uint32_t kPrime = 16777619u;      // 0x01000193
    std::uint32_t h = kOffset;
    for (char ch : data) {
        h ^= static_cast<unsigned char>(ch);
        h *= kPrime;
    }
    return h;
}

/// `hash.fnv1a64(data)`: FNV-1a 64-bit as an unsigned 64-bit value.
inline std::uint64_t fnv1a64(std::string_view data) {
    constexpr std::uint64_t kOffset = 14695981039346656037ULL;
    constexpr std::uint64_t kPrime = 1099511628211ULL;
    std::uint64_t h = kOffset;
    for (char ch : data) {
        h ^= static_cast<unsigned char>(ch);
        h *= kPrime;
    }
    return h;
}

/// `hash.xxhash64(data)`: XXH64 (vendor/third_party/xxhash v0.8.3) with seed 0 as
/// an unsigned 64-bit value. Deterministic across runs (safe for persisted
/// cache keys); a fast non-crypto checksum, not security - use std/crypto
/// for authentication or adversarial integrity. The seed is fixed to 0 and
/// is deliberately not a parameter. Defined in src/std/hash/runtime.cpp;
/// the archive is linked via the std/hash native row (windows-x64 only).
std::uint64_t xxhash64(std::string_view data);

}  // namespace cp3::runtime::hash

#if defined(CP3_HASH_HAVE_X86_CRC32C)
#undef CP3_HASH_HAVE_X86_CRC32C
#endif
