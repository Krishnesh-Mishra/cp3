// =============================================================================
// cp3/std/string.hpp - primitive `string` method backing (spec §09 surface).
//
// OWNERSHIP: the std/string family (src/std/string/**). Additive to the generated-code
// ABI (D14): all functions are `inline`, header-only.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   `s.<method>(args)` on a `string` receiver lowers to
//   `::cp3::runtime::strings::<method>(s, args)`. `s.length` lowers to
//   `static_cast<double>(s.size())` (no runtime call).
//
// -----------------------------------------------------------------------------
// SEMANTICS
// -----------------------------------------------------------------------------
//   * `.length` is the UTF-8 byte count (D63; str_length_utf8 pins "😀" == 4),
//     and every index-taking method here counts *codepoints*, matching
//     charAt("😀", 0) returning the whole 4-byte emoji (D63 corpus evidence).
//   * `charAt(i)` past the end returns "" (JS behavior; the out-of-range
//     question is parked - this is the defensive JS-faithful reading).
//   * `str[i]` is the raw UTF-8 byte as a number (docs 09); out-of-range or
//     fractional positions panic with a RangeError, the same rule as arrays.
//   * `repeat` clamps a negative count to 0 (JS throws RangeError; no case
//     pins the throw yet).
//   * `trim`/`trimStart`/`trimEnd` strip the ASCII whitespace set; the full
//     Unicode whitespace table is not needed by any case.
//   * `toUpperCase`/`toLowerCase` are ASCII-only: the corpus is ASCII and a
//     full Unicode case mapping needs ICU (a non-starter for a std-only
//     runtime).
//   * `slice`/`substring` follow JS argument normalization on byte indices
//     (consistent with `.length` bytes): slice counts negatives from the end,
//     substring clamps at 0 and swaps start/end when start > end. `substr`
//     (the JS legacy (start, length) form) uses the same byte unit as
//     `slice`: a negative start counts back from the byte length (clamped
//     at 0), an omitted/NaN length runs to the end, and a negative length
//     yields "".
//   * `isWellFormed` is strict UTF-8 validation (overlong forms, UTF-16
//     surrogates, code points above U+10FFFF and truncated/invalid
//     sequences are all rejected; arbitrary bytes can enter a string via
//     `String.fromCharCode`, which is byte-oriented). `toWellFormed`
//     replaces each ill-formed maximal subpart with one U+FFFD, the
//     WHATWG UTF-8 decode-with-replacement rule (the same rule
//     `std/text`'s decoder uses).
//   * `indexOf`/`lastIndexOf` report *code-point* indices (not bytes and
//     not JS UTF-16 units); `Regex::search` converts its byte offset to
//     the same code-point unit so the two agree. Their optional position
//     argument counts code points in the same unit: `indexOf` searches at
//     or after it, `lastIndexOf` searches backwards from it (a match may
//     start at the position and extend past it), both follow the JS
//     normalization (truncate toward zero, clamp to the string, NaN reads
//     as 0 for `indexOf` and as the end for `lastIndexOf`).
//   * `codePointAt(i)` counts code points (like `charAt`), not JS's UTF-16
//     code units, because CP3 strings are UTF-8; `fromCodePoint` encodes the
//     scalar as UTF-8 and fatally rejects surrogates (no UTF-8 encoding).
//   * `matchAll` is the eager `Array<Array<string>>` of every match of a
//     global regexp (JS's lazy iterator has no CP3 spelling); the scan stops
//     after the first empty match because the regexp engine exposes no
//     `lastIndex` write to advance past it.
//   * `String.raw` is the call form (`raw(parts, subs...)`); CP3 has no
//     tagged templates, so there is no `` String.raw`...` `` spelling.
// =============================================================================
#pragma once

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <limits>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#if defined(__x86_64__) && (defined(__clang__) || defined(__GNUC__)) && !defined(_MSC_VER)
#define CP3_STRING_DISPATCH_AVX2 1
#endif

#if defined(__AVX2__) || defined(CP3_STRING_DISPATCH_AVX2)
#include <immintrin.h>
#endif

#include "cp3/core/regex.hpp"

#if defined(CP3_STRING_STRINGZILLA)
// StringZilla C ABI, declared locally instead of including
// <stringzilla/find.h> in this most-included header
// (vendor/third_party/stringzilla/INTEGRATION.md section 5.2): under
// SZ_DYNAMIC_DISPATCH on Windows the vendored declarations expand to
// __declspec(dllexport), which is wrong for a consumer linking the static
// archive. sz_cptr_t is `char const *` and sz_size_t is `size_t` in the
// vendored types.h, so these plain spellings are ABI-identical and linkage
// is by symbol name against libstringzilla.a. Only the entry points used
// below are declared; forward single-byte search deliberately keeps
// std::memchr (CRT parity, INTEGRATION.md section 5.3.1). The archive is
// linked exactly where the std/string native row defines the macro
// (src/std/string/native.hpp), so the symbols exist exactly when this
// block compiles. All three return nullptr when the needle is absent.
extern "C" const char* sz_find(const char* haystack, std::size_t haystack_length,
                               const char* needle, std::size_t needle_length);
extern "C" const char* sz_rfind(const char* haystack, std::size_t haystack_length,
                                const char* needle, std::size_t needle_length);
extern "C" const char* sz_rfind_byte(const char* haystack,
                                     std::size_t haystack_length,
                                     const char* needle);
#endif

namespace cp3::runtime::strings {

namespace detail {

// Every byte except a UTF-8 continuation byte (0b10xxxxxx) counts as a
// code-point start, even on malformed input or a partial string view.
inline bool isCodePointStart(unsigned char c) {
    return (static_cast<unsigned char>(c) & 0xC0u) != 0x80u;
}

#if defined(CP3_STRING_DISPATCH_AVX2)
inline bool canScanCodePointsAvx2() {
    return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("popcnt");
}

// Scan complete blocks only. When seeking a position, leave the block
// that may contain it for the word and byte loops below.
template <bool Seek>
__attribute__((target("avx2,popcnt")))
inline std::size_t scanCodePointBlocks(std::string_view text, std::size_t& offset,
                                       std::size_t index = 0) {
    std::size_t starts = 0;
    std::size_t i = offset;
    for (; text.size() - i >= 32 && (!Seek || index - starts > 32); i += 32) {
        __m256i bytes;
        std::memcpy(&bytes, text.data() + i, sizeof(bytes));
        // As signed bytes, exactly 0x80..0xbf are less than -64.
        const auto continuation = _mm256_cmpgt_epi8(_mm256_set1_epi8(-64), bytes);
        const auto mask = static_cast<unsigned>(_mm256_movemask_epi8(continuation));
        starts += 32u - __builtin_popcount(mask);
    }
    offset = i;
    return starts;
}
#endif

inline std::size_t countCodePointStarts(std::string_view text) {
    constexpr std::uint64_t highBits = 0x8080808080808080ull;
    std::size_t count = 0;
    std::size_t offset = 0;
#if defined(CP3_STRING_DISPATCH_AVX2)
    if (text.size() >= 32 && canScanCodePointsAvx2())
        count = scanCodePointBlocks<false>(text, offset);
#endif
    while (text.size() - offset >= sizeof(std::uint64_t)) {
        std::uint64_t word;
        std::memcpy(&word, text.data() + offset, sizeof(word));
        const auto continuation = word & ~(word << 1) & highBits;
        count += sizeof(word) - static_cast<std::size_t>(std::popcount(continuation));
        offset += sizeof(word);
    }
    for (; offset < text.size(); ++offset) {
        count += isCodePointStart(static_cast<unsigned char>(text[offset]));
    }
    return count;
}

// Find a zero-based code-point position, or text.size() when it is absent.
// The first byte starts the first group, including on malformed input.
inline std::size_t codePointOffset(std::string_view text, std::size_t index) {
    if (index == 0 || text.empty()) return 0;

    std::size_t offset = 1;
#if defined(CP3_STRING_DISPATCH_AVX2)
    if (index > 32 && text.size() > 32 && canScanCodePointsAvx2())
        index -= scanCodePointBlocks<true>(text, offset, index);
#endif
    constexpr std::uint64_t highBits = 0x8080808080808080ull;
    while (index > sizeof(std::uint64_t) &&
           text.size() - offset >= sizeof(std::uint64_t)) {
        std::uint64_t word;
        std::memcpy(&word, text.data() + offset, sizeof(word));
        // Mark bytes with the 10xxxxxx prefix using their high bit.
        const auto continuation = word & ~(word << 1) & highBits;
        index -= sizeof(word) - static_cast<std::size_t>(std::popcount(continuation));
        offset += sizeof(word);
    }
    while (offset < text.size()) {
        if (isCodePointStart(static_cast<unsigned char>(text[offset])) && --index == 0) {
            break;
        }
        ++offset;
    }
    return offset;
}

#undef CP3_STRING_DISPATCH_AVX2

inline bool isTrimSpace(unsigned char c) {
    // '\t'..'\r' are 9..13 contiguous, plus ' ' (32): one range test
    // instead of a six-way switch in the trim scan loops.
    return c == ' ' || (static_cast<unsigned>(c) - '\t' <= 4u);
}

inline double normalizeIndex(double index, double length, double fallback) {
    if (std::isnan(index)) return fallback;
    index = std::trunc(index);
    if (index < 0.0) {
        index += length;
        if (index < 0.0) return 0.0;
    }
    if (index > length) return length;
    return index;
}

// --- ASCII case mapping, word at a time --------------------------------------
//
// The obvious per-character form (`if (c >= 'a' && c <= 'z') c -= 32`) compiles
// to a data-dependent branch. On mixed-case text that branch is close to
// unpredictable and costs several cycles per byte, which dominates string
// churn workloads. The word form below is branchless: it maps eight bytes per
// word with two SWAR range tests. Bytes >= 0x80 are never matched, so
// UTF-8 sequences pass through untouched (the mapping is ASCII-only by spec,
// see the header note).
//
// The classic subtract-based byte compare (hasless) was avoided on purpose: a
// borrow from a lower lane propagates into the next one, so it can report a
// byte as "less than n" when its neighbour underflowed. The form below is exact
// per lane: bytes are masked to 7 bits and biased with an add, and a biased add
// cannot carry out of a lane because 0x7f + 0x7f < 0x100.
//
// 0x80 in every lane of `bytes` (each lane <= 0x7f) whose value is >= n, for
// n in [1, 127]; 0 in every other lane.
inline std::uint64_t byteAtLeast(std::uint64_t bytes, std::uint64_t n) {
    return (bytes + 0x0101010101010101ull * (0x80u - n)) & 0x8080808080808080ull;
}

// 0x80 in every ASCII byte of `word` in [lo, hi], 0 elsewhere. Lanes with the
// high bit set (non-ASCII, for example UTF-8 continuation bytes) never match.
inline std::uint64_t asciiRangeMask(std::uint64_t word, unsigned char lo,
                                    unsigned char hi) {
    const std::uint64_t ascii = ~word & 0x8080808080808080ull;
    const std::uint64_t bytes = word & 0x7f7f7f7f7f7f7f7f;
    return ascii & byteAtLeast(bytes, lo) &
           ~byteAtLeast(bytes, static_cast<unsigned char>(hi + 1));
}

// 0x80 in every ASCII lowercase byte of `word`, 0 elsewhere.
inline std::uint64_t lowerWordMask(std::uint64_t word) {
    return asciiRangeMask(word, 'a', 'z');
}

// 0x80 in every ASCII uppercase byte of `word`, 0 elsewhere.
inline std::uint64_t upperWordMask(std::uint64_t word) {
    return asciiRangeMask(word, 'A', 'Z');
}

// Branchless single byte forms, used for the word loop tail.
inline char upperByte(unsigned char c) {
    const unsigned char lower =
        static_cast<unsigned char>((static_cast<unsigned>(c) - 'a') <=
                                   (static_cast<unsigned>('z') - 'a'));
    return static_cast<char>(
        static_cast<unsigned char>(c - static_cast<unsigned char>(lower * 0x20u)));
}

inline char lowerByte(unsigned char c) {
    const unsigned char upper =
        static_cast<unsigned char>((static_cast<unsigned>(c) - 'A') <=
                                   (static_cast<unsigned>('Z') - 'A'));
    return static_cast<char>(
        static_cast<unsigned char>(c + static_cast<unsigned char>(upper * 0x20u)));
}

// 32-byte AVX2 front loop for `mapAsciiCase` below, clang only. Generated
// programs compile with clang and `-march=native` in release builds (the
// cli toolchain), so `__AVX2__` here means the TU's target really has AVX2;
// every other target (GCC/MSVC lanes, `--no-native` or an explicit portable
// `-march=`, debug builds, non-x86) keeps the SWAR loops below unchanged.
// `__builtin_shufflevector` and `ext_vector_type` are clang spellings (GCC
// has no `__builtin_shufflevector`), hence the `__clang__` guard. The
// shuffle indices are compile-time constants, so the builtin cannot express
// a PSHUFB-style variable-index lookup; it is used here only to materialize
// the per-byte broadcast constants (the compiler folds it to a broadcast or
// a constant load), while the range classification is vector compares: an
// unsigned-char lane is in range iff `lo - 1 < c < hi + 1`, which excludes
// bytes >= 0x80 exactly like `asciiRangeMask`.
#if defined(__clang__) && defined(__AVX2__) && defined(__SSE2__)
using CaseVec32 = unsigned char __attribute__((__vector_size__(32)));

inline CaseVec32 caseVecSplat(unsigned char x) {
    CaseVec32 v{};
    v[0] = x;
    return __builtin_shufflevector(
        v, v, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}
#endif

// toUpper == true maps to uppercase, false maps to lowercase. Byte-at-a-time
// words are endian agnostic: every lane is transformed independently and the
// mask shift (0x80 -> 0x20) stays inside the lane.
//
// Two words per iteration on purpose: the per-word mask chain is a serial
// dependency, and the compiler does not unroll this loop at -O2. Sixteen bytes per
// iteration measured 1.7x the throughput of eight (16.2 vs 9.5 GB/s on the
// string-churn data); thirty-two added nothing. (That last figure is the
// SWAR loop's; the clang+AVX2 32-byte front loop above is a separate path
// with independent lanes, and the SWAR loops remain its tail and fallback.)
template <bool kToUpper>
inline void mapAsciiCase(char* data, std::size_t size) {
    std::size_t i = 0;
#if defined(__clang__) && defined(__AVX2__) && defined(__SSE2__)
    // 32 bytes per iteration under AVX2 (see `CaseVec32` above); loads and
    // stores go through `memcpy` exactly like the SWAR loops, so unaligned
    // `data` is never dereferenced through a vector pointer. The SWAR
    // loops below take the remaining < 32 bytes unchanged, and strings
    // shorter than one block never enter this branch at all.
    if (size >= 32) {
        const CaseVec32 loBound = caseVecSplat(
            static_cast<unsigned char>(kToUpper ? 'a' - 1 : 'A' - 1));
        const CaseVec32 hiBound = caseVecSplat(
            static_cast<unsigned char>(kToUpper ? 'z' + 1 : 'Z' + 1));
        const CaseVec32 delta = caseVecSplat(0x20);
        for (; i + 32 <= size; i += 32) {
            CaseVec32 v;
            std::memcpy(&v, data + i, 32);
            const CaseVec32 mask = static_cast<CaseVec32>(v > loBound) &
                                   static_cast<CaseVec32>(v < hiBound);
            const CaseVec32 adj = mask & delta;
            if (kToUpper) {
                v -= adj;
            } else {
                v += adj;
            }
            std::memcpy(data + i, &v, 32);
        }
    }
#endif
    for (; i + 16 <= size; i += 16) {
        std::uint64_t a;
        std::uint64_t b;
        std::memcpy(&a, data + i, 8);
        std::memcpy(&b, data + i + 8, 8);
        if (kToUpper) {
            a -= lowerWordMask(a) >> 2;
            b -= lowerWordMask(b) >> 2;
        } else {
            a += upperWordMask(a) >> 2;
            b += upperWordMask(b) >> 2;
        }
        std::memcpy(data + i, &a, 8);
        std::memcpy(data + i + 8, &b, 8);
    }
    for (; i + 8 <= size; i += 8) {
        std::uint64_t word;
        std::memcpy(&word, data + i, 8);
        if (kToUpper) {
            word -= lowerWordMask(word) >> 2;
        } else {
            word += upperWordMask(word) >> 2;
        }
        std::memcpy(data + i, &word, 8);
    }
    for (; i < size; ++i) {
        data[i] = kToUpper ? upperByte(static_cast<unsigned char>(data[i]))
                           : lowerByte(static_cast<unsigned char>(data[i]));
    }
}

// Result buffer for a case mapping. A heap-sized result gets a small growth
// tail because the common JS shape is `s.toLowerCase() + suffix`, and with a
// capacity of exactly size that append reallocates and copies the whole string
// (measured 20% of string-churn before this). Results that fit the small
// string buffer are left alone: reserving there would force the allocation the
// reserve is meant to avoid. Capacity is not observable from cp3.
inline std::string caseMapResult(const std::string& s) {
    std::string out;
    if (s.size() > 15) {
        out.reserve(s.size() + 16);
        out.assign(s);
    } else {
        out = s;
    }
    return out;
}

// --- fused concatenation -----------------------------------------------------
//
// `a + b + c` lowers here instead of nesting `std::string` temporaries: one
// result buffer is reserved from the known part sizes, then every part is
// appended in order. The parts are the string operands the type checker already
// accepted, so the bytes are identical to the left-associative `+` chain.
inline std::size_t concatSize(const std::string& s) { return s.size(); }
inline std::size_t concatSize(std::string_view s) { return s.size(); }
inline std::size_t concatSize(const char* s) {
    return s ? std::strlen(s) : 0;
}
inline std::size_t concatSize(char) { return 1; }

inline void concatAppend(std::string& out, const std::string& s) { out += s; }
inline void concatAppend(std::string& out, std::string_view s) {
    if (!s.empty()) out.append(s.data(), s.size());
}
inline void concatAppend(std::string& out, const char* s) {
    if (s) out += s;
}
inline void concatAppend(std::string& out, char c) { out.push_back(c); }

// Append-reserve hint for loops that grow `out` by known amounts: reserve
// size()+remaining, capped at 256 MiB, and swallow allocation failure.
// A failed reserve changes only how much the following appends allocate,
// never the bytes appended ('reserve' failure is perf, never semantics);
// the cap also saturates instead of overflowing on absurd asks, and a
// `length_error` from an over-max_size ask is swallowed the same way.
inline constexpr std::size_t kReserveAppendHintCap =
    std::size_t{256} * 1024 * 1024;

inline void reserveAppendHint(std::string& s, std::size_t remaining) {
    std::size_t target = kReserveAppendHintCap;
    if (s.size() <= target && remaining <= target - s.size()) {
        target = s.size() + remaining;
    }
    if (target <= s.capacity()) return;
    try {
        s.reserve(target);
    } catch (const std::bad_alloc&) {
    } catch (const std::length_error&) {
    }
}

}  // namespace detail

// Public spelling of the append-reserve hint above (generated code and
// callers outside this header's detail helpers use this name).
inline void reserveAppendHint(std::string& s, std::size_t remaining) {
    detail::reserveAppendHint(s, remaining);
}

template <class... Parts>
std::string concat(const Parts&... parts) {
    std::string out;
    out.reserve((detail::concatSize(parts) + ... + 0));
    (detail::concatAppend(out, parts), ...);
    return out;
}

inline std::string concatViews(std::initializer_list<std::string_view> parts) {
    std::size_t size = 0;
    for (const auto part : parts) {
        if (part.size() > std::numeric_limits<std::size_t>::max() - size) {
            throw std::length_error("string concatenation exceeds maximum length");
        }
        size += part.size();
    }
    std::string out;
#if defined(__cpp_lib_string_resize_and_overwrite)
    out.resize_and_overwrite(size, [&](char* bytes, std::size_t) noexcept {
        for (const auto part : parts) {
            if (part.empty()) continue;
            std::memcpy(bytes, part.data(), part.size());
            bytes += part.size();
        }
        return size;
    });
#else
    out.reserve(size);
    for (const auto part : parts) out.append(part);
#endif
    return out;
}

// The aggregate initializes left before right. Keep the owned left buffer
// available for growth while evaluating the entire right operand.
struct ConcatPair {
    std::string left;
    const std::string& right;
};

inline std::string appendPair(ConcatPair parts) {
    return std::move(parts.left) + parts.right;
}

// --- indexing ----------------------------------------------------------------

inline std::string charAt(const std::string& s, double index) {
    if (!(index >= 0.0 && index < static_cast<double>(s.size()))) return {};
    const auto at = detail::codePointOffset(s, static_cast<std::size_t>(index));
    if (at == s.size()) return {};
    std::size_t next = at + 1;
    while (next < s.size() &&
           !detail::isCodePointStart(static_cast<unsigned char>(s[next]))) {
        ++next;
    }
    return s.substr(at, next - at);
}

// `s.at(index)` (D99): the code point at a relative index — negative values
// count back from the last code point, like array `at`. Fractional indices
// truncate (JS ToIntegerOrInfinity) and NaN reads as 0. Out of range after
// adjustment returns "" exactly like `charAt`. (`charAt` itself is
// unchanged: JS `charAt(-1)` is "".)
inline std::string atView(std::string_view s, double index) {
    if (std::isnan(index)) index = 0.0;
    double i = std::trunc(index);
    if (i < 0.0) {
        // SWAR form of the byte loop this replaced: the old scan counted
        // one group per code-point start, plus the leading group when the
        // first byte is a continuation byte (countCodePointStarts counts
        // only start bytes). Identical count for every input, malformed
        // included; empty input counts 0 either way.
        std::size_t count = detail::countCodePointStarts(s);
        if (!s.empty() &&
            !detail::isCodePointStart(static_cast<unsigned char>(s[0]))) {
            ++count;
        }
        i += static_cast<double>(count);
    }
    if (!(i >= 0.0) || i >= static_cast<double>(s.size())) return {};
    const auto at = detail::codePointOffset(s, static_cast<std::size_t>(i));
    if (at == s.size()) return {};
    std::size_t next = at + 1;
    while (next < s.size() &&
           !detail::isCodePointStart(static_cast<unsigned char>(s[next]))) {
        ++next;
    }
    return std::string(s.substr(at, next - at));
}

inline std::string at(const std::string& s, double index) {
    return atView(s, index);
}

// `charCodeAt(i)`: the raw UTF-8 byte at byte position `i` (docs 09's
// deliberate byte-oriented rule; the same value as `str[i]`). An out-of-range
// or non-integer position returns NaN, matching JS's out-of-range result.
inline double charCodeAtView(std::string_view s, double index) {
    if (std::isnan(index) || std::isinf(index) ||
        std::trunc(index) != index || index < 0.0 ||
        index >= static_cast<double>(s.size())) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return static_cast<double>(
        static_cast<unsigned char>(s[static_cast<std::size_t>(index)]));
}

inline double charCodeAt(const std::string& s, double index) {
    return charCodeAtView(s, index);
}

// Integral-index forms, mirroring the `byteAt`/`byteAtView` pair below: a
// native integer index has no trunc/NaN/Inf cases to handle, and a negative
// or past-the-end index returns NaN exactly as the double forms above (no
// D99 wrap-around here - `charCodeAt(-1)` is NaN, unlike `byteAt`/`str[i]`).
// Bool is excluded (as in `byteAt`) so a `bool` argument keeps converting
// to the double form as today. The signed guard is load-bearing for
// narrow types: the unsigned cast alone would turn -1 as a signed char
// into 255, which a string longer than 255 bytes would wrongly accept.
template <class I>
    requires (std::is_integral_v<I> && !std::is_same_v<I, bool>)
inline double charCodeAtView(std::string_view s, I index) {
    if constexpr (std::is_signed_v<I>) {
        if (index < 0) return std::numeric_limits<double>::quiet_NaN();
    }
    if (static_cast<std::make_unsigned_t<I>>(index) >= s.size()) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return static_cast<double>(
        static_cast<unsigned char>(s[static_cast<std::size_t>(index)]));
}

template <class I>
    requires (std::is_integral_v<I> && !std::is_same_v<I, bool>)
inline double charCodeAt(const std::string& s, I index) {
    return charCodeAtView(s, index);
}

// Only for locals proven to participate exclusively in == / != tests
// against [0,255]. For these tests 256 behaves exactly like NaN.
template <class S, class I>
inline unsigned charCodeForEquality(const S& text, I index) {
    const std::string_view s(text);
    if constexpr (std::is_integral_v<I> && !std::is_same_v<I, bool>) {
        if constexpr (std::is_signed_v<I>) {
            if (index < 0) return 256;
        }
        if (static_cast<std::make_unsigned_t<I>>(index) >= s.size()) return 256;
        return static_cast<unsigned char>(s[static_cast<std::size_t>(index)]);
    } else {
        const double code = charCodeAtView(s, index);
        return std::isnan(code) ? 256 : static_cast<unsigned>(code);
    }
}

// `String.fromCharCode(...codes)`: the inverse of `charCodeAt` on the byte
// surface (docs 09). Each code is reduced modulo 256 and appended as one raw
// UTF-8 byte, so `String.fromCharCode(s.charCodeAt(i))` returns the byte at
// `i`. A non-finite code contributes a zero byte (JS ToUint16 makes NaN 0).
inline std::string fromCharCode(std::initializer_list<double> codes) {
    // Fast path for codes in (-256, 256) - the overwhelmingly common
    // byte-valued case (every codegen `u16` argument below 256 included):
    // a truncating cast replaces trunc+fmod (two libcalls per code) and
    // is exact there, because int->unsigned char conversion is modulo
    // 256, matching fmod(trunc(code), 256) adjusted into [0, 256)
    // (negative truncations wrap the same way, and -0.x truncates to 0).
    // Wider finite codes keep the original fmod form bit-for-bit, and a
    // non-finite code contributes a zero byte, as before.
    const auto byteFor = [](double code) noexcept -> unsigned char {
        if (code > -256.0 && code < 256.0) {
            return static_cast<unsigned char>(static_cast<int>(code));
        }
        if (!std::isfinite(code)) return 0;
        double byte = std::fmod(std::trunc(code), 256.0);
        if (byte < 0.0) byte += 256.0;
        return static_cast<unsigned char>(static_cast<unsigned>(byte));
    };
    std::string out;
#if defined(__cpp_lib_string_resize_and_overwrite)
    out.resize_and_overwrite(codes.size(),
                             [&](char* dst, std::size_t) noexcept {
                                 std::size_t at = 0;
                                 for (double code : codes) {
                                     dst[at++] =
                                         static_cast<char>(byteFor(code));
                                 }
                                 return codes.size();
                             });
#else
    out.reserve(codes.size());
    for (double code : codes) {
        out.push_back(static_cast<char>(byteFor(code)));
    }
#endif
    return out;
}

// CP3 string iteration groups a leading byte with the continuation bytes
// that follow it. This deliberately preserves the existing result for raw
// bytes (including a leading run of continuations); it is not validation.
inline std::size_t nextCodePointBoundary(std::string_view s, std::size_t at) {
    std::size_t next = at + 1;
    while (next < s.size() &&
           !detail::isCodePointStart(static_cast<unsigned char>(s[next]))) {
        ++next;
    }
    return next;
}

// Own a snapshot: the loop body may reassign or destroy the source. Copy
// only its current bytes, not spare capacity of a temporary. The element
// is an owning string, so callers may store it beyond the iteration.
class CodePointCursor {
public:
    explicit CodePointCursor(const std::string& text) : text_(text) {}
    bool hasNext() const noexcept { return at_ < text_.size(); }
    std::string next() {
        const auto begin = at_;
        at_ = nextCodePointBoundary(text_, begin);
        return text_.substr(begin, at_ - begin);
    }
private:
    std::string text_;
    std::size_t at_ = 0;
};

// The string's code points, in order: the elements a `for (const ch of s)`
// walks (the JS for-of order - a whole code point, not a byte). cp3 strings
// are UTF-8 (docs 09), so a multi-byte character is one element.
inline std::vector<std::string> codePoints(const std::string& s) {
    std::vector<std::string> out;
    // Exact group count up front (the same SWAR count `atView` uses):
    // reserved once instead of doubling the vector - and moving every
    // element string - log2(n) times on long strings.
    out.reserve(detail::countCodePointStarts(s) +
                (!s.empty() &&
                         !detail::isCodePointStart(
                             static_cast<unsigned char>(s[0]))
                     ? std::size_t{1}
                     : std::size_t{0}));
    std::size_t at = 0;
    while (at < s.size()) {
        const auto next = nextCodePointBoundary(s, at);
        out.push_back(s.substr(at, next - at));
        at = next;
    }
    return out;
}

// --- Unicode code points (`codePointAt` / `String.fromCodePoint`) -----------

namespace detail {

// Decode the UTF-8 scalar at byte offset `at` (input assumed well-formed).
// A truncated or ill-formed sequence decodes to its leading byte, so this
// never reads past the end.
inline std::uint32_t decodeUtf8(std::string_view s, std::size_t at) {
    const unsigned char lead = static_cast<unsigned char>(s[at]);
    if (lead < 0x80u) return lead;
    if ((lead & 0xE0u) == 0xC0u && at + 1 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[at + 1]);
        if ((b1 & 0xC0u) == 0x80u) {
            return ((lead & 0x1Fu) << 6) | (b1 & 0x3Fu);
        }
    } else if ((lead & 0xF0u) == 0xE0u && at + 2 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[at + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[at + 2]);
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
            return ((lead & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
        }
    } else if ((lead & 0xF8u) == 0xF0u && at + 3 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[at + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[at + 2]);
        const unsigned char b3 = static_cast<unsigned char>(s[at + 3]);
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u &&
            (b3 & 0xC0u) == 0x80u) {
            return ((lead & 0x07u) << 18) | ((b1 & 0x3Fu) << 12) |
                   ((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu);
        }
    }
    return lead;
}

// The UTF-8 bytes of U+FFFD, emitted for each ill-formed maximal subpart
// by `toWellFormed`.
inline constexpr char kReplacementChar[] = "\xEF\xBF\xBD";

// Strict UTF-8 sequence check at byte offset `at` (the WHATWG/Unicode
// table the `std/text` decoder uses): the second-byte ranges exclude
// overlong forms (C0/C1 leads, E0 with a low second byte, F0 with a low
// second byte), encoded UTF-16 surrogates (ED with a second byte above
// 9F) and code points above U+10FFFF (F4 above 8F); F5..FF and bare
// continuation bytes never start a sequence. Returns the sequence
// length when a well-formed sequence starts at `at`; otherwise returns
// 0 and `consumed` holds the maximal subpart length (the lead byte plus
// the well-formed continuations before the failure - the unit
// `toWellFormed` replaces with one U+FFFD).
inline std::size_t utf8Sequence(std::string_view s, std::size_t at,
                                std::size_t& consumed) {
    const unsigned char lead = static_cast<unsigned char>(s[at]);
    if (lead < 0x80u) {
        consumed = 1;
        return 1;
    }
    std::size_t length = 0;
    unsigned char lo = 0x80u;
    unsigned char hi = 0xBFu;
    if (lead >= 0xC2u && lead <= 0xDFu) {
        length = 2;
    } else if (lead == 0xE0u) {
        length = 3;
        lo = 0xA0u;
    } else if (lead >= 0xE1u && lead <= 0xECu) {
        length = 3;
    } else if (lead == 0xEDu) {
        length = 3;
        hi = 0x9Fu;
    } else if (lead == 0xEEu || lead == 0xEFu) {
        length = 3;
    } else if (lead == 0xF0u) {
        length = 4;
        lo = 0x90u;
    } else if (lead >= 0xF1u && lead <= 0xF3u) {
        length = 4;
    } else if (lead == 0xF4u) {
        length = 4;
        hi = 0x8Fu;
    } else {
        consumed = 1;
        return 0;
    }
    consumed = 1;
    for (std::size_t k = 1; k < length; ++k) {
        if (at + k >= s.size()) return 0;
        const unsigned char byte = static_cast<unsigned char>(s[at + k]);
        const unsigned char byteLo = k == 1 ? lo : 0x80u;
        const unsigned char byteHi = k == 1 ? hi : 0xBFu;
        if (byte < byteLo || byte > byteHi) return 0;
        ++consumed;
    }
    consumed = length;
    return length;
}

// Encode one Unicode scalar as UTF-8. The bytes are staged in a stack
// buffer so the append does one capacity check per code point instead
// of one per byte.
inline void appendUtf8(std::string& out, std::uint32_t cp) {
    char buf[4];
    std::size_t n = 0;
    if (cp < 0x80u) {
        buf[n++] = static_cast<char>(cp);
    } else if (cp < 0x800u) {
        buf[n++] = static_cast<char>(0xC0u | (cp >> 6));
        buf[n++] = static_cast<char>(0x80u | (cp & 0x3Fu));
    } else if (cp < 0x10000u) {
        buf[n++] = static_cast<char>(0xE0u | (cp >> 12));
        buf[n++] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
        buf[n++] = static_cast<char>(0x80u | (cp & 0x3Fu));
    } else {
        buf[n++] = static_cast<char>(0xF0u | (cp >> 18));
        buf[n++] = static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu));
        buf[n++] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
        buf[n++] = static_cast<char>(0x80u | (cp & 0x3Fu));
    }
    out.append(buf, n);
}

}  // namespace detail

// Unicode-wide C strings use the target's wchar_t width. Convert directly
// between the final string buffers, with the same malformed-sequence
// replacement behavior as the ordinary CP3 string codecs.
inline std::wstring nativeWideText(const std::string& input) {
    std::wstring out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size();) {
        std::size_t consumed = 0;
        const auto width = detail::utf8Sequence(input, i, consumed);
        auto scalar = width == 0 ? std::uint32_t{0xfffd} : detail::decodeUtf8(input, i);
        i += consumed;
        if constexpr (sizeof(wchar_t) == 2) {
            if (scalar >= 0x10000u) {
                scalar -= 0x10000u;
                out.push_back(static_cast<wchar_t>(0xd800u + (scalar >> 10)));
                out.push_back(static_cast<wchar_t>(0xdc00u + (scalar & 0x3ffu)));
                continue;
            }
        }
        out.push_back(static_cast<wchar_t>(scalar));
    }
    return out;
}

template <class Unit>
std::string nativeWideString(const Unit* input) {
    static_assert(sizeof(Unit) == 2 || sizeof(Unit) == 4);
    std::string out;
    if (input == nullptr) return out;
    while (*input) {
        auto scalar = static_cast<std::make_unsigned_t<Unit>>(*input++);
        std::uint32_t codePoint = scalar;
        if constexpr (sizeof(Unit) == 2) {
            if (scalar >= 0xd800u && scalar <= 0xdbffu) {
                const auto next = static_cast<std::make_unsigned_t<Unit>>(*input);
                if (next >= 0xdc00u && next <= 0xdfffu) {
                    ++input;
                    codePoint = 0x10000u + ((std::uint32_t(scalar) - 0xd800u) << 10) +
                                (std::uint32_t(next) - 0xdc00u);
                }
            }
        }
        if ((codePoint >= 0xd800u && codePoint <= 0xdfffu) || codePoint > 0x10ffffu)
            codePoint = 0xfffd;
        detail::appendUtf8(out, codePoint);
    }
    return out;
}

// `s.codePointAt(i)`: the Unicode scalar value of the code point at code-
// point position `i` (the unit `charAt` counts - NOT JS's UTF-16 code
// units). An out-of-range, non-integer or non-finite position returns NaN,
// the same result `charCodeAt` gives off the end.
inline double codePointAtView(std::string_view s, double index) {
    if (!(index >= 0.0 && index < static_cast<double>(s.size())) ||
        std::trunc(index) != index) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const auto at = detail::codePointOffset(s, static_cast<std::size_t>(index));
    if (at == s.size()) return std::numeric_limits<double>::quiet_NaN();
    return static_cast<double>(detail::decodeUtf8(s, at));
}

inline double codePointAt(const std::string& s, double index) {
    return codePointAtView(s, index);
}

// `String.fromCodePoint(...codes)`: each code is a Unicode scalar in
// 0..0x10FFFF and is UTF-8 encoded, the inverse of `codePointAt` (unlike
// `fromCharCode`, which is byte-oriented). A non-finite code follows JS's
// ToNumber-then-truncate rule: NaN becomes 0 (like `fromCharCode`), while
// +Infinity is out of range. A value outside the scalar range (negative,
// greater than 0x10FFFF, or a UTF-16 surrogate D800..DFFF, which UTF-8
// cannot encode) is a hard RangeError (exit 1, like `str[i]` indexing).
// Fractional codes truncate toward zero, as in JS.
[[noreturn]] inline void rangeFail(const char* what) {
    std::fprintf(stderr, "cp3: RangeError: %s\n", what);
    std::fflush(stderr);
    std::exit(1);
}

inline std::string fromCodePoint(std::initializer_list<double> codes) {
    std::string out;
    // Lower-bound sizing: every code contributes at least one byte.
    out.reserve(codes.size());
    for (double code : codes) {
        if (std::isinf(code)) rangeFail("String.fromCodePoint: infinite code point");
        if (std::isnan(code)) {
            out.push_back('\0');
            continue;
        }
        // Range-testing the untruncated value is exact: for finite
        // `code`, trunc(code) < 0 iff code <= -1 (a value in (-1, 0)
        // truncates to -0.0, which is not < 0), and trunc(code) >
        // 0x10FFFF iff code >= 1114112 (0x110000). The cast below then
        // truncates toward zero in range, exactly as trunc+cast did,
        // without the trunc call per code.
        if (code <= -1.0 || code >= 1114112.0) {
            rangeFail("String.fromCodePoint: code point out of range");
        }
        const std::uint32_t cp = static_cast<std::uint32_t>(code);
        if (cp >= 0xD800u && cp <= 0xDFFFu) {
            rangeFail("String.fromCodePoint: lone surrogate has no UTF-8 encoding");
        }
        detail::appendUtf8(out, cp);
    }
    return out;
}

// --- well-formedness ----------------------------------------------------------

// `s.isWellFormed()`: strict UTF-8 validity of the whole byte string
// (overlong forms, encoded surrogates, code points above U+10FFFF and
// truncated or invalid sequences are all ill-formed). CP3 strings are
// normally well-formed UTF-8, but arbitrary bytes can enter via the
// byte-oriented `String.fromCharCode` or `Buffer` decoding, so the
// check is meaningful. Hand-written strict decoder (detail::utf8Sequence,
// the WHATWG table): `simdutf.h` is not on this header's include path
// (no native row links it for `std/string`), so there is no SIMD
// fast path here.
inline bool isWellFormed(const std::string& s) {
    std::size_t at = 0;
    std::size_t consumed = 0;
    while (at < s.size()) {
        if (detail::utf8Sequence(s, at, consumed) == 0) return false;
        at += consumed;
    }
    return true;
}

// `s.toWellFormed()`: the string with each ill-formed maximal subpart
// replaced by one U+FFFD (WHATWG UTF-8 decode-with-replacement; a broken
// three-byte sequence whose first continuation is valid becomes ONE
// U+FFFD, not three). Well-formed input is returned unchanged.
inline std::string toWellFormed(const std::string& s) {
    std::size_t at = 0;
    std::size_t consumed = 0;
    std::string out;
    out.reserve(s.size());
    while (at < s.size()) {
        const std::size_t length = detail::utf8Sequence(s, at, consumed);
        if (length == 0) {
            out.append(detail::kReplacementChar,
                       sizeof(detail::kReplacementChar) - 1);
        } else {
            out.append(s, at, length);
        }
        at += consumed;
    }
    return out;
}

// --- matchAll + raw ---------------------------------------------------------

// `s.matchAll(regexp)`: every match of a GLOBAL regular expression, one
// `string[]` per match ([full, group1, ...], the same shape `RegExp.exec`
// returns). JS returns a lazy iterator; CP3 returns the eager
// `Array<Array<string>>` of every match instead (there is no iterator for
// the elements to flow through). A non-global regexp is a hard TypeError.
// The scan runs on a fresh clone of the regexp (JS's matchAll clones, so a
// shared `g` regexp's `lastIndex` is not disturbed); a sticky `y` regexp
// is honored. An empty match is collected and then stops the scan: the
// engine exposes no `lastIndex` write to advance past it the way JS's
// AdvanceStringIndex does, so continuing would revisit the same match.
inline ::cp3::runtime::Array<::cp3::runtime::Array<std::string>> matchAll(
    const std::string& s, const ::cp3::runtime::regex::Regex& regexp) {
    const std::string flags = regexp.flags();
    if (flags.find('g') == std::string::npos) {
        std::fprintf(stderr,
                     "cp3: TypeError: String.matchAll requires a global "
                     "regular expression (flag 'g')\n");
        std::fflush(stderr);
        std::exit(1);
    }
    const ::cp3::runtime::regex::Regex clone = regexp.clone();
    std::vector<::cp3::runtime::Array<std::string>> out;
    while (true) {
        const ::cp3::runtime::Array<std::string> match = clone.exec(s);
        if (!match || match->empty()) break;
        const bool empty = (*match)[0].empty();
        out.push_back(match);
        if (empty) break;
    }
    return ::cp3::runtime::makeArray<::cp3::runtime::Array<std::string>>(
        std::move(out));
}

// `String.raw(...)`: the raw form of a tagged template, in the CALL form
// (CP3 has no tagged templates). `String.raw(chunk)` is the identity on
// one chunk (no escape processing, so it stays raw); `String.raw(parts)`
// joins the `parts` chunks; `String.raw(parts, sub0, ...)` interleaves the
// interpolated substitutions between the chunks, converting each with the
// usual `toString` (numbers, strings, booleans). Substitutions past
// `parts.length - 1` are ignored, as in JS.
inline std::string raw(const std::string& chunk) { return chunk; }

inline std::string raw(const ::cp3::runtime::Array<std::string>& parts) {
    if (!parts) return std::string();
    std::string out;
    std::size_t total = 0;
    for (const std::string& part : *parts) total += part.size();
    out.reserve(total);
    for (const std::string& part : *parts) out += part;
    return out;
}

inline std::string raw(const ::cp3::runtime::Array<std::string>& parts,
                       std::initializer_list<std::string> subs) {
    if (!parts || parts->empty()) return std::string();
    std::string out;
    {
        std::size_t total = 0;
        for (const std::string& part : *parts) total += part.size();
        const std::size_t subsUsed = subs.size() < parts->size() - 1
                                         ? subs.size()
                                         : parts->size() - 1;
        for (std::size_t i = 0; i < subsUsed; ++i) {
            total += subs.begin()[i].size();
        }
        out.reserve(total);
    }
    out = (*parts)[0];
    for (std::size_t i = 1; i < parts->size(); ++i) {
        if (i - 1 < subs.size()) out += subs.begin()[i - 1];
        out += (*parts)[i];
    }
    return out;
}

/// Docs 09: `str[i]` is the raw UTF-8 byte at byte position `i` as a number
/// (a deliberate departure from JS's UTF-16 code unit: a multi-byte character
/// yields one of its bytes, not the character). An out-of-range or
/// non-integer position is the same hard RangeError as array indexing
/// (exit 1, not catchable by a cp3 catch).
[[noreturn]] inline void indexFail() {
    std::fprintf(stderr, "cp3: RangeError: String index out of range\n");
    std::fflush(stderr);
    std::exit(1);
}

// The result is the exact std byte-value width (`u8`): an out-of-range
// position panics (above), so there is no NaN sentinel to widen for.
// Codegen casts to `double` only in a TypeScript project. (Unlike
// `charCodeAt`, which returns NaN off the end and therefore stays `number`.)
inline std::uint8_t byteAt(const std::string& s, double index) {
    if (std::isnan(index) || std::isinf(index) || std::trunc(index) != index) {
        indexFail();
    }
    // D99: a negative bracket index counts back from the last byte.
    double i = index;
    if (i < 0.0) i += static_cast<double>(s.size());
    if (i < 0.0 || i >= static_cast<double>(s.size())) indexFail();
    return static_cast<unsigned char>(s[static_cast<std::size_t>(i)]);
}

template <class I>
    requires (std::is_integral_v<I> && !std::is_same_v<I, bool>)
inline std::uint8_t byteAt(const std::string& s, I index) {
    I i = index;
    if constexpr (std::is_signed_v<I>) {
        if (i < 0) {
            using Unsigned = std::make_unsigned_t<I>;
            const Unsigned mag = static_cast<Unsigned>(-(i + 1)) + 1;
            if (mag > s.size()) indexFail();
            i = static_cast<I>(s.size() - mag);
        }
    }
    if (static_cast<std::make_unsigned_t<I>>(i) >= s.size()) indexFail();
    return static_cast<unsigned char>(s[static_cast<std::size_t>(i)]);
}

// Borrowing forms of `byteAt` for a caller that has already materialized a
// `string_view` range (e.g. `sliceView`): the byte read and the range-check
// panic happen inside this call, while the borrowed source is still live.
// The `str[i]` codegen consumer lives outside this module
// (src/language/typed-arrays/codegen_methods.cpp) and keeps the owning form
// until it adopts these.
inline std::uint8_t byteAtView(std::string_view s, double index) {
    if (std::isnan(index) || std::isinf(index) || std::trunc(index) != index) {
        indexFail();
    }
    double i = index;
    if (i < 0.0) i += static_cast<double>(s.size());
    if (i < 0.0 || i >= static_cast<double>(s.size())) indexFail();
    return static_cast<unsigned char>(s[static_cast<std::size_t>(i)]);
}

template <class I>
    requires (std::is_integral_v<I> && !std::is_same_v<I, bool>)
inline std::uint8_t byteAtView(std::string_view s, I index) {
    I i = index;
    if constexpr (std::is_signed_v<I>) {
        if (i < 0) {
            using Unsigned = std::make_unsigned_t<I>;
            const Unsigned mag = static_cast<Unsigned>(-(i + 1)) + 1;
            if (mag > s.size()) indexFail();
            i = static_cast<I>(s.size() - mag);
        }
    }
    if (static_cast<std::make_unsigned_t<I>>(i) >= s.size()) indexFail();
    return static_cast<unsigned char>(s[static_cast<std::size_t>(i)]);
}

namespace detail {

// --- byte search -----------------------------------------------------------------
//
// Byte-offset search shared by includes/indexOf/lastIndexOf/replace/
// replaceAll/split. This layer is byte-oriented on purpose: matching is over
// raw UTF-8 bytes, exactly as string_view::find/rfind matched before, and
// the code-point conversion stays in indexOfView/lastIndexOfView, which
// feed the identical prefix view s.substr(0, pos) to countCodePointStarts.
// The byte offset found is algorithm-independent (the first/last exact byte
// occurrence), so that conversion -- including its treatment of invalid
// UTF-8, where countCodePointStarts counts every byte that is not a
// continuation byte -- is unchanged for every needle: a needle byte may
// match inside a multi-byte sequence, and the prefix fed to the counter
// may end mid-sequence, exactly as a find/rfind offset could before.

inline bool useHorspoolSearch(std::string_view haystack,
                              std::string_view needle) {
    // Boyer-Moore-Horspool preprocessing copies the pattern and builds a
    // skip table, so it only pays off on longer needles over haystacks
    // several times their length: needle >= 4 keeps the maximum useful
    // shift worthwhile, and haystack > 4 * needle gives the scan at least
    // a few needle-lengths over which to amortize that build. Shorter
    // needles keep string_view::find, whose scan (traits::find in
    // libstdc++, not memmem) has no setup cost. The bounded size keeps
    // needle.size() * 4 overflow-free.
    return needle.size() >= 4 &&
           needle.size() <= std::numeric_limits<std::size_t>::max() / 4 &&
           haystack.size() > needle.size() * 4;
}

// Last byte offset of `c` in `s`, or string_view::npos. std::memrchr is a
// GNU/BSD extension (absent on Windows/MSVC and not standard), so the
// portable form scans block by block from the end: memchr is a fast
// presence test for a block, and only a block known to contain `c` is
// scanned backwards byte by byte (at most kBlockSize iterations). An
// absent needle costs one memchr pass over the string, as memrchr would.
inline std::size_t rfindSingleByte(std::string_view s, unsigned char c) {
    constexpr std::size_t kBlockSize = 1024;
    std::size_t end = s.size();
    while (end > 0) {
        const std::size_t begin = end > kBlockSize ? end - kBlockSize : 0;
        if (std::memchr(s.data() + begin, c, end - begin) != nullptr) {
            std::size_t at = end;
            while (at > begin) {
                --at;
                if (static_cast<unsigned char>(s[at]) == c) return at;
            }
        }
        end = begin;
    }
    return std::string_view::npos;
}

// One needle's forward search plan, built once and reused for every search
// over (suffixes of) the same haystack: split/replaceAll search repeatedly
// from an advancing offset, so the Horspool skip table is constructed once
// for the whole operation instead of once per piece/match. Both views
// borrow; callers keep the backing strings live for the whole operation,
// as the find calls this replaces required. string_view iterators are
// random-access, which boyer_moore_horspool_searcher requires.
class ByteSearcher {
  public:
    ByteSearcher(std::string_view haystack, std::string_view needle)
        : needle_(needle) {
#if defined(CP3_STRING_STRINGZILLA)
        // find() dispatches multi-byte searches over a >=256-byte suffix
        // to sz_find before consulting searcher_ (see find() below), so
        // for a search over this haystack from offset 0 -- suffix ==
        // haystack -- the predicate below is exactly find()'s dispatch
        // predicate and a Horspool table built here would never be used:
        // skip it in that case. A later find() at a from-offset leaving
        // a <256-byte suffix falls back to string_view::find, which
        // returns the identical first-match byte offset (see the byte
        // layer note above), so skipping changes only the algorithm,
        // never the result. Whenever the predicate does not hold, build
        // exactly as before (fail-safe: in doubt, build).
        const bool willSzFind = needle.size() >= 2 && haystack.size() >= 256;
#else
        const bool willSzFind = false;
#endif
        if (!willSzFind && useHorspoolSearch(haystack, needle)) {
            searcher_.emplace(needle.begin(), needle.end());
        }
    }

    // First byte offset >= `from`, or string_view::npos. The empty-needle
    // case delegates to find(needle_, from) (0 when from == 0, even on an
    // empty haystack); a needle longer than the remaining suffix, or a
    // `from` past the end, is npos, mirroring string_view::find.
    std::size_t find(std::string_view haystack, std::size_t from = 0) const {
        if (needle_.empty()) return haystack.find(needle_, from);
        if (from > haystack.size() ||
            needle_.size() > haystack.size() - from) {
            return std::string_view::npos;
        }
        const std::string_view suffix = haystack.substr(from);
        if (needle_.size() == 1) {
            const void* hit = std::memchr(
                suffix.data(), static_cast<unsigned char>(needle_[0]),
                suffix.size());
            return hit ? from + static_cast<std::size_t>(
                                     static_cast<const char*>(hit) -
                                     suffix.data())
                       : std::string_view::npos;
        }
#if defined(CP3_STRING_STRINGZILLA)
        // Multi-byte searches over a long suffix dispatch to StringZilla's
        // SIMD/SWAR scan (zero skip-table setup). Below the 256-byte gate
        // the dispatch-table call is not worth it: the Horspool searcher
        // and string_view::find below are already optimal there, and the
        // dominant CP3 shapes (short needles in short strings, e.g. the
        // 2-byte "\r\n" in a 46-byte text) stay on those paths unchanged.
        if (needle_.size() >= 2 && suffix.size() >= 256) {
            const char* hit = ::sz_find(suffix.data(), suffix.size(),
                                        needle_.data(), needle_.size());
            return hit ? from + static_cast<std::size_t>(hit - suffix.data())
                       : std::string_view::npos;
        }
#endif
        if (searcher_) {
            // Invoke the searcher directly rather than
            // std::search(begin, end, searcher): that overload takes the
            // searcher by value, copying its pattern/skip table on every
            // repeated search in split/replaceAll. A searcher's
            // operator() returns pair<iterator, iterator> (the standard
            // searcher requirements since C++17; libstdc++ and libc++
            // alike): .first is the match position, or the range end
            // when absent, and .second echoes the range end. std::search
            // unwraps .first into its iterator return; we do the same.
            const auto hit = (*searcher_)(suffix.begin(), suffix.end());
            return hit.first == suffix.end()
                       ? std::string_view::npos
                       : static_cast<std::size_t>(hit.first -
                                                   haystack.begin());
        }
        return haystack.find(needle_, from);
    }

  private:
    using HorspoolSearcher =
        std::boyer_moore_horspool_searcher<std::string_view::const_iterator>;
    std::string_view needle_;
    std::optional<HorspoolSearcher> searcher_;
};

}  // namespace detail

// --- predicates ---------------------------------------------------------------

inline bool startsWithView(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() &&
           s.compare(0, prefix.size(), prefix) == 0;
}

inline bool endsWithView(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

inline bool includesView(std::string_view s, std::string_view needle) {
    return detail::ByteSearcher(s, needle).find(s) !=
           std::string_view::npos;
}

inline bool startsWith(const std::string& s, const std::string& prefix) {
    return startsWithView(s, prefix);
}

inline bool endsWith(const std::string& s, const std::string& suffix) {
    return endsWithView(s, suffix);
}

inline bool includes(const std::string& s, const std::string& needle) {
    return includesView(s, needle);
}

// Membership by equality: the lowering of `["a", "b"].includes(x)` for a
// literal *element set*. Array values become first-class in wave 3; until
// then this scalar form is what codegen can represent, so it lives here.
inline bool oneOf(const std::string& value,
                  std::initializer_list<std::string> candidates) {
    for (const std::string& candidate : candidates) {
        if (value == candidate) return true;
    }
    return false;
}

// --- search -------------------------------------------------------------------

namespace detail {

// Byte offset of a code-point `position` in `s`, JS-normalized: truncate
// toward zero, clamp negatives to 0 and anything past the end to the byte
// size (>= the code-point count, and `codePointOffset` maps a position at
// or past the code-point count to the byte size). NaN is the omitted
// argument: `indexOf` reads it as 0 (start), `lastIndexOf` as the end
// (its JS default is +infinity, which clamps to the size the same way).
// Cost is O(position): the position-to-byte conversion walks the prefix.
// The result conversion below counts the match prefix from the start
// rather than adding a counted suffix to the clamped position, so a
// malformed prefix (where `codePointOffset` counts a leading continuation
// byte as a code-point start) converts exactly as the position-less forms
// always did.
inline std::size_t codePointPositionByteOffset(std::string_view s,
                                                double position,
                                                bool nanMeansEnd) {
    double cp = position;
    if (std::isnan(cp)) {
        cp = nanMeansEnd ? static_cast<double>(s.size()) : 0.0;
    } else {
        cp = std::trunc(cp);
        if (!(cp > 0.0)) {
            cp = 0.0;  // negative positions and -infinity
        } else if (cp > static_cast<double>(s.size())) {
            cp = static_cast<double>(s.size());  // past the end and +infinity
        }
    }
    if (cp >= static_cast<double>(s.size()) &&
        s.size() <= (std::size_t{1} << 53)) {
        // At (or clamped to) the byte end the walk below always returns
        // s.size(): codePointOffset counts at most one start per byte,
        // first byte included, so a position of s.size() is never
        // reached inside the string. Returning it directly skips a
        // whole-string scan on the common position-less lastIndexOf
        // (NaN/+infinity). The 2^53 bound keeps double(s.size()) exact,
        // matching the cast on the fallthrough path.
        return s.size();
    }
    return codePointOffset(s, static_cast<std::size_t>(cp));
}

// For a proven ASCII receiver, the byte offset is the code-point index.
inline std::int64_t indexOfAscii(std::string_view s, std::string_view needle) {
    const std::size_t pos = ByteSearcher(s, needle).find(s);
    return pos == std::string_view::npos ? -1 : static_cast<std::int64_t>(pos);
}

}  // namespace detail

// Codepoint index of the first occurrence at or after the code-point
// position `position`, or -1 (JS `indexOf(search, position)`). The search
// itself is `ByteSearcher::find` from the converted byte offset -- no
// suffix string is materialized. The result is the exact std signed-index
// width (`isize`/`ptrdiff_t`, canonical `i64`): -1 is the not-found
// sentinel, so an unsigned width cannot be used. Codegen casts to `double`
// only in a TypeScript project.
inline std::int64_t indexOfView(std::string_view s, std::string_view needle,
                                double position) {
    const std::size_t from =
        detail::codePointPositionByteOffset(s, position, /*nanMeansEnd=*/false);
    const std::size_t pos = detail::ByteSearcher(s, needle).find(s, from);
    if (pos == std::string_view::npos) return -1;
    return static_cast<std::int64_t>(detail::countCodePointStarts(s.substr(0, pos)));
}

inline std::int64_t indexOfView(std::string_view s, std::string_view needle) {
    return indexOfView(s, needle, 0.0);
}

namespace detail {

inline std::size_t lastByteMatch(std::string_view window, std::string_view needle) {
    // Single-byte needles use the portable reverse memchr-block scan; the
    // Horspool searcher is forward-only, so multi-byte (and empty)
    // needles delegate to rfind -- no skip table is built for a search
    // that would not use it. With CP3_STRING_STRINGZILLA the non-empty
    // reverse searches dispatch to sz_rfind_byte / sz_rfind instead (a
    // true reverse SIMD/SWAR scan replacing both branches); the empty
    // needle stays on rfind, which returns the end of the window.
    std::size_t pos;
    if (needle.size() == 1) {
#if defined(CP3_STRING_STRINGZILLA)
        const char* hit =
            ::sz_rfind_byte(window.data(), window.size(), needle.data());
        pos = hit ? static_cast<std::size_t>(hit - window.data())
                  : std::string_view::npos;
#else
        pos = rfindSingleByte(
            window, static_cast<unsigned char>(needle[0]));
#endif
    } else if (needle.size() >= 2) {
#if defined(CP3_STRING_STRINGZILLA)
        const char* hit = ::sz_rfind(window.data(), window.size(),
                                     needle.data(), needle.size());
        pos = hit ? static_cast<std::size_t>(hit - window.data())
                  : std::string_view::npos;
#else
        pos = window.rfind(needle);
#endif
    } else {
        pos = window.rfind(needle);
    }
    return pos;
}

inline std::int64_t lastIndexOfAscii(std::string_view s, std::string_view needle) {
    const std::size_t pos = lastByteMatch(s, needle);
    return pos == std::string_view::npos ? -1 : static_cast<std::int64_t>(pos);
}

}  // namespace detail

// Codepoint index of the last occurrence starting at or before the
// code-point position `position`, or -1 (JS `lastIndexOf(search,
// position)`). See `indexOfView` above for the exact width. The backward
// search runs over the prefix view ending one needle-length past the
// converted bound, so a match starting exactly at the position (and
// extending past it, as JS allows) is found, and no match starting after
// the position can be. The view borrows; nothing is allocated.
inline std::int64_t lastIndexOfView(std::string_view s, std::string_view needle,
                                    double position) {
    const std::size_t bound =
        detail::codePointPositionByteOffset(s, position, /*nanMeansEnd=*/true);
    const std::size_t limit =
        needle.size() > s.size() - bound ? s.size() : bound + needle.size();
    const std::size_t pos = detail::lastByteMatch(s.substr(0, limit), needle);
    if (pos == std::string_view::npos) return -1;
    return static_cast<std::int64_t>(detail::countCodePointStarts(s.substr(0, pos)));
}

inline std::int64_t lastIndexOfView(std::string_view s, std::string_view needle) {
    return lastIndexOfView(s, needle,
                           std::numeric_limits<double>::infinity());
}

inline std::int64_t indexOf(const std::string& s, const std::string& needle,
                            double position) {
    return indexOfView(s, needle, position);
}

inline std::int64_t lastIndexOf(const std::string& s, const std::string& needle,
                                double position) {
    return lastIndexOfView(s, needle, position);
}

inline std::int64_t indexOf(const std::string& s, const std::string& needle) {
    return indexOfView(s, needle);
}

inline std::int64_t lastIndexOf(const std::string& s, const std::string& needle) {
    return lastIndexOfView(s, needle);
}

// --- building -----------------------------------------------------------------

// JS `repeat`; a negative count yields "" here (JS throws RangeError).
inline std::string repeat(const std::string& s, double count) {
    if (!(count > 0.0) || s.empty()) return std::string();
    const std::size_t times = static_cast<std::size_t>(std::trunc(count));
    std::string out;
    if (times != 0 &&
        s.size() > std::numeric_limits<std::size_t>::max() / times) {
        // Total size would overflow: keep the original reserve/append
        // path (wrap, then length_error from the appends) unchanged.
        out.reserve(s.size() * times);
        for (std::size_t i = 0; i < times; ++i) out += s;
        return out;
    }
    const std::size_t total = s.size() * times;
#if defined(__cpp_lib_string_resize_and_overwrite)
    // Fill by doubling the built prefix: log2(times) memcpys instead of
    // one append call per repetition, which dominates for short `s`.
    // Each step copies at most `built` bytes to offset `built`, so the
    // source and destination ranges never overlap.
    out.resize_and_overwrite(total, [&](char* dst, std::size_t n) noexcept {
        std::size_t built = s.size() < n ? s.size() : n;
        std::memcpy(dst, s.data(), built);
        while (built < n) {
            const std::size_t step = built < n - built ? built : n - built;
            std::memcpy(dst + built, dst, step);
            built += step;
        }
        return n;
    });
#else
    out.reserve(total);
    for (std::size_t i = 0; i < times; ++i) out += s;
#endif
    return out;
}

namespace detail {

inline std::string pad(const std::string& s, double target, std::string filler,
                       bool atStart) {
    if (!(target > static_cast<double>(s.size())) || filler.empty()) return s;
    const std::size_t width =
        static_cast<std::size_t>(std::trunc(target)) - s.size();
    // One allocation for the result instead of building and truncating
    // a padding string and then concatenating it with `s` (two
    // allocations and a full extra copy of both parts). The filler
    // bytes are the filler repeated and cut to `width`, exactly as
    // fill-then-truncate produced them.
    if (width > std::numeric_limits<std::size_t>::max() - s.size()) {
        throw std::length_error("string padding exceeds maximum length");
    }
    std::string out;
    out.reserve(s.size() + width);
    const auto appendFiller = [&]() {
        std::size_t remaining = width;
        while (remaining > 0) {
            const std::size_t step =
                filler.size() < remaining ? filler.size() : remaining;
            out.append(filler.data(), step);
            remaining -= step;
        }
    };
    if (atStart) {
        appendFiller();
        out += s;
    } else {
        out += s;
        appendFiller();
    }
    return out;
}

}  // namespace detail

inline std::string padStart(const std::string& s, double target,
                            std::string filler = " ") {
    return detail::pad(s, target, std::move(filler), true);
}

inline std::string padEnd(const std::string& s, double target,
                          std::string filler = " ") {
    return detail::pad(s, target, std::move(filler), false);
}

// --- trimming + case mapping ---------------------------------------------------

// Borrowing trim ranges: the views borrow `s` and are only ever consumed
// (copied into a result string, or read) while `s` is live.
// `trim` itself previously copied twice (`trimEnd` materialized a string,
// then `trimStart` copied that); it now narrows one view and copies once.
inline std::string_view trimStartView(std::string_view s) {
    std::size_t at = 0;
    while (at < s.size() && detail::isTrimSpace(static_cast<unsigned char>(s[at]))) {
        ++at;
    }
    return s.substr(at);
}

inline std::string_view trimEndView(std::string_view s) {
    std::size_t end = s.size();
    while (end > 0 && detail::isTrimSpace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(0, end);
}

inline std::string_view trimView(std::string_view s) {
    return trimStartView(trimEndView(s));
}

inline std::string trimStart(const std::string& s) {
    return std::string(trimStartView(s));
}

inline std::string trimEnd(const std::string& s) {
    return std::string(trimEndView(s));
}

inline std::string trim(const std::string& s) {
    return std::string(trimView(s));
}

// ASCII-only case mapping (see the header note). Word at a time and branchless
// (detail::mapAsciiCase): the per-character branch was the single largest cost
// in string-heavy programs, because mixed-case ASCII makes it unpredictable.
inline std::string toUpperCase(const std::string& s) {
    std::string out = detail::caseMapResult(s);
    detail::mapAsciiCase<true>(out.data(), out.size());
    return out;
}

inline std::string toLowerCase(const std::string& s) {
    std::string out = detail::caseMapResult(s);
    detail::mapAsciiCase<false>(out.data(), out.size());
    return out;
}

// --- replacement ---------------------------------------------------------------

// First occurrence only (JS `replace` with a string pattern). An empty pattern
// returns the receiver unchanged (JS would insert at every position).
// The result is assembled from views of the receiver into one reserved
// buffer instead of two `substr` temporaries plus a concatenation: the
// views are consumed by the appends below, before `s` can go anywhere.
inline std::string replace(const std::string& s, const std::string& from,
                           const std::string& to) {
    if (from.empty()) return s;
    const std::string_view hay(s);
    const std::size_t pos =
        detail::ByteSearcher(hay, std::string_view(from)).find(hay);
    if (pos == std::string_view::npos) return s;
    std::string out;
    out.reserve(s.size() - from.size() + to.size());
    out.append(hay.substr(0, pos));
    out += to;
    out.append(hay.substr(pos + from.size()));
    return out;
}

#if defined(__AVX2__) && defined(__cpp_lib_string_resize_and_overwrite)
namespace detail {
// The caller has found a match and proved even an all-match result fits.
// Count the matches first, then copy unchanged runs into the exact result.
inline std::string expandByte(const std::string& s, char from, const std::string& to,
                              std::size_t first) {
    const auto target = _mm256_set1_epi8(from);
    const auto matches = [&](std::size_t i) {
        __m256i bytes;
        std::memcpy(&bytes, s.data() + i, sizeof(bytes));
        return static_cast<unsigned>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(bytes, target)));
    };
    std::size_t count = 0;
    std::size_t i = first;
    for (; s.size() - i >= 32; i += 32) count += std::popcount(matches(i));
    for (; i < s.size(); ++i) count += s[i] == from;
    std::string out;
    const auto size = s.size() + count * (to.size() - 1);
    out.resize_and_overwrite(size, [&](char* dst, std::size_t) noexcept {
        std::size_t start = 0;
        const auto emit = [&](std::size_t pos) {
            if (pos != start) std::memcpy(dst, s.data() + start, pos - start);
            dst += pos - start;
            std::memcpy(dst, to.data(), to.size());
            dst += to.size();
            start = pos + 1;
        };
        std::size_t at = first;
        for (; s.size() - at >= 32; at += 32) {
            for (unsigned mask = matches(at); mask; mask &= mask - 1)
                emit(at + std::countr_zero(mask));
        }
        for (; at < s.size(); ++at) if (s[at] == from) emit(at);
        std::memcpy(dst, s.data() + start, s.size() - start);
        return size;
    });
    return out;
}
}  // namespace detail
#endif

namespace detail {
template <class S>
inline std::string replaceAllImpl(S&& s, const std::string& from,
                                  const std::string& to) {
    // A miss in a chain can transfer the previous temporary unchanged.
    // Lvalues still copy, and a hit reads the original for the whole scan.
    if (from.empty()) return std::forward<S>(s);
    const std::string_view hay(s);
    const ByteSearcher searcher(hay, std::string_view(from));
    std::size_t pos = searcher.find(hay);
    if (pos == std::string::npos) return std::forward<S>(s);
#if defined(__AVX2__) && defined(__cpp_lib_string_resize_and_overwrite)
    if (from.size() == 1 && to.size() > 1 && s.size() >= 256 &&
        s.size() <= s.max_size() / to.size())
        return expandByte(s, from[0], to, pos);
#endif
    std::string out;
    // At least one match is known, so reserve its expansion too.
    if (to.size() >= from.size()) out.reserve(s.size() - from.size() + to.size());
    std::size_t at = 0;
    do {
        out.append(s, at, pos - at);
        out += to;
        at = pos + from.size();
        pos = searcher.find(hay, at);
    } while (pos != std::string::npos);
    out.append(s, at, std::string::npos);
    return out;
}
}  // namespace detail

inline std::string replaceAll(const std::string& s, const std::string& from,
                              const std::string& to) {
    return detail::replaceAllImpl(s, from, to);
}

inline std::string replaceAll(std::string&& s, const std::string& from,
                              const std::string& to) {
    return detail::replaceAllImpl(std::move(s), from, to);
}

// --- extraction ----------------------------------------------------------------

// JS `slice`: negatives count from the end; NaN (an omitted argument) means 0
// for start and "to the end" for end.
inline std::string_view sliceView(
    const std::string& s, double start = std::numeric_limits<double>::quiet_NaN(),
    double end = std::numeric_limits<double>::quiet_NaN()) {
    const double length = static_cast<double>(s.size());
    const double begin = detail::normalizeIndex(start, length, 0.0);
    const double stop = detail::normalizeIndex(end, length, length);
    if (!(stop > begin)) return {};
    return std::string_view(s).substr(static_cast<std::size_t>(begin),
                                      static_cast<std::size_t>(stop - begin));
}

// Borrowing slice over an already-borrowed view (a chained slice whose
// receiver is itself a published borrowed binding). Distinct name, NOT
// a `sliceView(std::string_view, ...)` overload: with both overloads present
// a `const char*`/literal argument is ambiguous (conversion to
// `const std::string&` and to `std::string_view` are both user-defined;
// verified by syntax probe), while `std::string` and `std::string_view`
// arguments each prefer their identity overload. Codegen must therefore
// spell this name when the receiver is borrowed: in
// src/std/string/codegen.cpp, `emitStringMethodCall`/`emitBorrowedStringRange`
// emit `sliceViewFromView`/`substringViewFromView` for a borrowed receiver
// (`borrowSlice` with the receiver binding in `stringRefDecls_`) and
// `sliceView`/`substringView` otherwise. Until that branch lands, the
// emit/decl guard and the string_refs publish gate stay in place and
// chained slices keep the owning spelling -- publishing them earlier
// would bind a converting temporary that dies at declaration end.
// Normalization replicates `sliceView` per layer on the view's size, so
// negative/clamping chains produce byte-identical ranges to the owning
// chain (offsets are not composed into the root owner).
inline std::string_view sliceViewFromView(
    std::string_view s, double start = std::numeric_limits<double>::quiet_NaN(),
    double end = std::numeric_limits<double>::quiet_NaN()) {
    const double length = static_cast<double>(s.size());
    const double begin = detail::normalizeIndex(start, length, 0.0);
    const double stop = detail::normalizeIndex(end, length, length);
    if (!(stop > begin)) return {};
    return s.substr(static_cast<std::size_t>(begin),
                    static_cast<std::size_t>(stop - begin));
}

inline std::string slice(const std::string& s,
                         double start = std::numeric_limits<double>::quiet_NaN(),
                         double end = std::numeric_limits<double>::quiet_NaN()) {
    return std::string(sliceView(s, start, end));
}

// JS `split`: every occurrence of the separator ends a piece; a separator
// that never matches yields the whole receiver. An empty separator splits into
// single bytes (the byte view of a string, D63), not codepoints.
inline std::vector<std::string> split(const std::string& s,
                                      const std::string& sep) {
    std::vector<std::string> out;
    if (sep.empty()) {
        out.reserve(s.size());
        for (char c : s) out.emplace_back(1, c);
        return out;
    }
    const std::string_view hay(s);
    const detail::ByteSearcher searcher(hay, std::string_view(sep));
    std::size_t at = 0;
    while (true) {
        const std::size_t pos = searcher.find(hay, at);
        if (pos == std::string::npos) {
            out.push_back(s.substr(at));
            return out;
        }
        out.push_back(s.substr(at, pos - at));
        at = pos + sep.size();
    }
}

// JS `substring`: negative indices clamp to 0 and start/end swap when needed.
inline std::string_view substringView(
    const std::string& s, double start,
    double end = std::numeric_limits<double>::quiet_NaN()) {
    const double length = static_cast<double>(s.size());
    double begin = detail::normalizeIndex(start, length, 0.0);
    double stop = detail::normalizeIndex(end, length, length);
    if (begin > stop) {
        const double tmp = begin;
        begin = stop;
        stop = tmp;
    }
    return std::string_view(s).substr(static_cast<std::size_t>(begin),
                                      static_cast<std::size_t>(stop - begin));
}

// Borrowing substring over an already-borrowed view: the
// `substringViewFromView` counterpart of `sliceViewFromView` above
// (distinct name for the same overload-ambiguity reason; same codegen
// receiver-is-borrowed branch spells it). Replicates `substringView`
// per layer on the view's size, including the start/end swap.
inline std::string_view substringViewFromView(
    std::string_view s, double start,
    double end = std::numeric_limits<double>::quiet_NaN()) {
    const double length = static_cast<double>(s.size());
    double begin = detail::normalizeIndex(start, length, 0.0);
    double stop = detail::normalizeIndex(end, length, length);
    if (begin > stop) {
        const double tmp = begin;
        begin = stop;
        stop = tmp;
    }
    return s.substr(static_cast<std::size_t>(begin),
                    static_cast<std::size_t>(stop - begin));
}

inline std::string substring(const std::string& s, double start,
                             double end = std::numeric_limits<double>::quiet_NaN()) {
    return std::string(substringView(s, start, end));
}

// JS `substr(start, length)` (legacy; prefer `slice`/`substring`): the
// (start, length) form. Indices are BYTE offsets, the same unit `slice`
// uses (see the header note) - so on multi-byte text `substr` counts
// bytes, exactly like `slice`. A negative start counts back from the
// byte length, clamped at 0 (`max(len + start, 0)`); a start past the
// end yields "". An omitted (or NaN, the omitted-argument sentinel)
// length runs to the end; a negative length yields "".
inline std::string substr(
    const std::string& s, double start,
    double length = std::numeric_limits<double>::quiet_NaN()) {
    const double size = static_cast<double>(s.size());
    const double begin = detail::normalizeIndex(start, size, 0.0);
    double count = size - begin;
    if (!std::isnan(length)) {
        count = std::trunc(length);
        if (count < 0.0) count = 0.0;
        if (count > size - begin) count = size - begin;
    }
    if (!(count > 0.0)) return {};
    return s.substr(static_cast<std::size_t>(begin),
                    static_cast<std::size_t>(count));
}

}  // namespace cp3::runtime::strings
