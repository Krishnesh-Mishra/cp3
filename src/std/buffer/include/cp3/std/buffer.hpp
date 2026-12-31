// =============================================================================
// cp3/std/data.hpp - `std/data` `Buffer` backing surface.
//
// OWNERSHIP: the std/data family (src/std/data/**). Additive to the
// generated-code ABI (D14): everything is `inline`, header-only, and mirrors
// the STDLIB docs §04 buffer class one-to-one.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT (docs/standard-library/04 section buffer)
// -----------------------------------------------------------------------------
//   Buffer.from(input)             -> ::cp3::runtime::buffer::from(input)
//   Buffer.from(input, encoding)   -> ::cp3::runtime::buffer::from(input, enc)
//   Buffer.from(arrayBuffer[, off[, len]])
//                                    -> buffer::fromArrayBuffer(...) (copy)
//   Buffer.from(typedArray/dataView) -> buffer::fromTypedArray/fromDataView
//                                       (copy of the viewed bytes, templated)
//   Buffer.alloc(size)             -> ::cp3::runtime::buffer::alloc(size)
//   buf.toString()                 -> ::cp3::runtime::buffer::toString(buf)
//   buf.toString(encoding)         -> ::cp3::runtime::buffer::toString(buf, enc)
//   buf.slice(start)               -> ::cp3::runtime::buffer::slice(buf, start)
//   buf.slice(start, end)          -> ::cp3::runtime::buffer::slice(buf, a, b)
//   buf.length                     -> ::cp3::runtime::buffer::size(buf)
// (the encoding argument is always `std::string`). The C++ spelling of the cp3
// `Buffer` type itself is `::cp3::runtime::buffer::Buffer` (codegen classify).
//
// -----------------------------------------------------------------------------
// SEMANTICS (pinned by tests/areas/executions/cases/data/methods/buffer/*)
// -----------------------------------------------------------------------------
//   * A Buffer is a MUTABLE Node-style byte sequence: `slice`/`subarray`
//     share the same backing storage as the receiver, so a write through one
//     view (`buf[i] = v`, `fill`, `write`, ...) is observable through every
//     alias. `Buffer.from(buffer)` is the copying form. `==`/`!=` compare
//     the bytes.
//   * Encodings: "utf8"/"utf-8" (default; a cp3 string is already a UTF-8
//     byte string), "base64" (RFC 4648 with padding), "base64url" (unpadded),
//     "hex" (lowercase on encode; decode accepts either case), "ascii"
//     (encode keeps the low byte of each code point, decode masks & 0x7f),
//     "latin1"/"binary" (byte = code & 0xFF both ways) and
//     "utf16le"/"ucs2" (UTF-16LE with surrogate pairs; a lone surrogate
//     decodes to U+FFFD). A literal in any other encoding is rejected at
//     compile time by sema (CP3401); when the encoding is not a literal this
//     header still validates it and throws a catchable cp3 error instead of
//     decoding wrongly.
//   * `alloc(size)` is zero-filled; `size` must be a non-negative integer (a
//     negative, fractional or absurd size is a catchable cp3 error, never a
//     std::bad_alloc that no cp3 `catch` could take).
//   * `slice(start, end)` follows JS `Buffer.prototype.slice`: fractional
//     indices truncate, negative indices count from the end, out-of-range
//     indices clamp, and an omitted `end` is the current length.
//   * `console.log(buf)` renders Node's `<Buffer 68 65 6c 6c 6f>` form
//     (`inspect`), and a Buffer is always truthy (it is an object; the
//     generated prelude provides the `cp3_ts`/`cp3_truthy` overloads).
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#if defined(__SSSE3__)
#include <tmmintrin.h>
#endif

#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

#if defined(CP3_BUFFER_SIMDUTF)
#include <simdutf.h>
#endif

#include "cp3/async/promise.hpp"
#include "cp3/core/error.hpp"
#include "cp3/core/stringzilla.hpp"
#include "cp3/core/value.hpp"

namespace cp3::runtime::buffer {

namespace detail {

// Node's cap for `alloc`: keeps an absurd size a catchable cp3 error instead
// of a std::bad_alloc (the same cap crypto.randomBytes uses).
inline constexpr double kMaxSize = 2147483647.0;  // 2^31 - 1

// A catchable cp3 error value (docs/language-spec/07): the generated
// `catch (e)` binds the boxed message this carries.
[[noreturn]] inline void fail(const std::string& message) {
    throw Thrown::make(message);
}

inline int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// --- bulk hex codec ---------------------------------------------------------
// Use SSSE3 only when the compilation target guarantees it. The portable
// path uses a pair table for encoding and validates eight digits at once
// before decoding via the value table. Short inputs use scalar loops.
inline constexpr std::size_t kHexBulkMin = 16;

inline constexpr std::array<std::array<char, 2>, 256> makeHexPairs() {
    std::array<std::array<char, 2>, 256> table{};
    constexpr char kDigits[] = "0123456789abcdef";
    for (unsigned b = 0; b < 256; ++b) {
        table[b] = {kDigits[b >> 4], kDigits[b & 0x0f]};
    }
    return table;
}

inline constexpr std::array<std::int8_t, 256> makeHexValues() {
    std::array<std::int8_t, 256> table{};
    for (auto& value : table) value = -1;
    for (unsigned b = 0; b < 256; ++b) {
        if (b >= '0' && b <= '9') table[b] = static_cast<std::int8_t>(b - '0');
        else if (b >= 'a' && b <= 'f') table[b] = static_cast<std::int8_t>(b - 'a' + 10);
        else if (b >= 'A' && b <= 'F') table[b] = static_cast<std::int8_t>(b - 'A' + 10);
    }
    return table;
}

inline constexpr std::array<std::array<char, 2>, 256> kHexPairs = makeHexPairs();
inline constexpr std::array<std::int8_t, 256> kHexValues = makeHexValues();

// 0x80 in every lane of `bytes` (each lane <= 0x7f) whose value is >= n, for
// n in [1, 127]; 0 in every other lane. Copied verbatim from
// `strings::detail` - the biased add cannot carry out of a lane because
// 0x7f + 0x7f < 0x100, so every lane's test is exact.
inline std::uint64_t hexByteAtLeast(std::uint64_t bytes, std::uint64_t n) {
    return (bytes + 0x0101010101010101ull * (0x80u - n)) & 0x8080808080808080ull;
}

// 0x80 in every ASCII byte of `word` in [lo, hi], 0 elsewhere.
inline std::uint64_t hexAsciiRangeMask(std::uint64_t word, unsigned char lo,
                                       unsigned char hi) {
    const std::uint64_t ascii = ~word & 0x8080808080808080ull;
    const std::uint64_t bytes = word & 0x7f7f7f7f7f7f7f7f;
    return ascii & hexByteAtLeast(bytes, lo) &
           ~hexByteAtLeast(bytes, static_cast<unsigned char>(hi + 1));
}

inline bool allHexWord(std::uint64_t word) {
    return (hexAsciiRangeMask(word, '0', '9') |
            hexAsciiRangeMask(word, 'a', 'f') |
            hexAsciiRangeMask(word, 'A', 'F')) == 0x8080808080808080ull;
}

inline std::string hexEncode(std::string_view bytes) {
    if (bytes.size() >= kHexBulkMin) {
        std::string out;
        auto fill = [&bytes](char* dst) {
            std::size_t i = 0;
#if defined(__SSSE3__)
            const auto digits = _mm_setr_epi8('0', '1', '2', '3', '4', '5', '6', '7',
                                               '8', '9', 'a', 'b', 'c', 'd', 'e', 'f');
            const auto mask = _mm_set1_epi8(15);
            for (; i + 16 <= bytes.size(); i += 16) {
                __m128i block;
                std::memcpy(&block, bytes.data() + i, sizeof(block));
                const auto hi = _mm_shuffle_epi8(digits, _mm_and_si128(_mm_srli_epi16(block, 4), mask));
                const auto lo = _mm_shuffle_epi8(digits, _mm_and_si128(block, mask));
                const auto first = _mm_unpacklo_epi8(hi, lo);
                const auto last = _mm_unpackhi_epi8(hi, lo);
                std::memcpy(dst + i * 2, &first, 16);
                std::memcpy(dst + i * 2 + 16, &last, 16);
            }
#endif
            for (; i < bytes.size(); ++i) {
                std::memcpy(dst + i * 2,
                            kHexPairs[static_cast<unsigned char>(bytes[i])].data(), 2);
            }
        };
#if defined(__cpp_lib_string_resize_and_overwrite)
        out.resize_and_overwrite(bytes.size() * 2,
            [&](char* dst, std::size_t n) {
                fill(dst);
                return n;
            });
#else
        out.resize(bytes.size() * 2);
        fill(out.data());
#endif
        return out;
    }
    static const char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (char c : bytes) {
        const unsigned char b = static_cast<unsigned char>(c);
        out.push_back(kDigits[b >> 4]);
        out.push_back(kDigits[b & 0x0f]);
    }
    return out;
}

// The bulk decode, or `nullopt` when any digit is invalid. On a decline
// the caller reruns the original scalar loop from the start, which fails
// at the first invalid pair with the original message - so the bulk path
// accepting is the only way it can change anything. All lanes must be
// valid, including the final pairs checked via the generated table.
template <class Output>
inline std::optional<Output> hexDecodeBulk(std::string_view text) {
    Output out;
    out.resize(text.size() / 2);
    char* dst = out.data();
    std::size_t i = 0;
#if defined(__SSSE3__)
    // Unsigned subtraction maps each valid range to [0,9] or [0,5].
    // Check every lane before merging the high and low nibbles.
    for (; i + 16 <= text.size(); i += 16) {
        __m128i chars;
        std::memcpy(&chars, text.data() + i, sizeof(chars));
        const auto digits = _mm_sub_epi8(chars, _mm_set1_epi8('0'));
        const auto letters = _mm_sub_epi8(_mm_or_si128(chars, _mm_set1_epi8(32)),
                                          _mm_set1_epi8('a'));
        const auto invalid = _mm_min_epu8(_mm_subs_epu8(digits, _mm_set1_epi8(9)),
                                           _mm_subs_epu8(letters, _mm_set1_epi8(5)));
        if (_mm_movemask_epi8(_mm_cmpeq_epi8(invalid, _mm_setzero_si128())) != 0xffff)
            return std::nullopt;
        const auto values = _mm_min_epu8(digits, _mm_add_epi8(letters, _mm_set1_epi8(10)));
        const auto pairs = _mm_maddubs_epi16(values, _mm_set1_epi16(0x0110));
        const auto packed = _mm_packus_epi16(pairs, pairs);
        std::memcpy(dst + i / 2, &packed, 8);
    }
#endif
    for (; i + 8 <= text.size(); i += 8) {
        std::uint64_t word;
        std::memcpy(&word, text.data() + i, sizeof(word));
        if (!allHexWord(word)) return std::nullopt;
        for (std::size_t k = 0; k < 8; k += 2) {
            const int hi = kHexValues[static_cast<unsigned char>(text[i + k])];
            const int lo = kHexValues[static_cast<unsigned char>(text[i + k + 1])];
            dst[(i + k) / 2] = static_cast<char>((hi << 4) | lo);
        }
    }
    for (; i < text.size(); i += 2) {
        const int hi = kHexValues[static_cast<unsigned char>(text[i])];
        const int lo = kHexValues[static_cast<unsigned char>(text[i + 1])];
        if (hi < 0 || lo < 0) return std::nullopt;
        dst[i / 2] = static_cast<char>((hi << 4) | lo);
    }
    return out;
}

template <class Output = std::string>
inline Output hexDecode(std::string_view text) {
    if (text.size() % 2 != 0) {
        fail("Buffer.from: hex input must have an even number of digits");
    }
    if (text.size() >= kHexBulkMin) {
        if (auto bulk = hexDecodeBulk<Output>(text)) return std::move(*bulk);
    }
    Output out;
    out.reserve(text.size() / 2);
    for (std::size_t i = 0; i < text.size(); i += 2) {
        const int hi = hexValue(text[i]);
        const int lo = hexValue(text[i + 1]);
        if (hi < 0 || lo < 0) {
            fail("Buffer.from: invalid hex digit in \"" + std::string(text) + "\"");
        }
        out.push_back(static_cast<char>((hi << 4) | lo));
    }
    return out;
}

#if defined(CP3_BUFFER_SIMDUTF)
inline constexpr std::size_t kMinSimdBase64 = 256;

inline std::string encodeBase64Simd(std::string_view bytes, simdutf::base64_options options) {
    std::string output;
    output.resize_and_overwrite(simdutf::base64_length_from_binary(bytes.size(), options),
        [&](char* data, std::size_t) {
            return simdutf::binary_to_base64(bytes.data(), bytes.size(), data, options);
        });
    return output;
}

template <class Output>
inline std::optional<Output> decodeBase64Simd(std::string_view text,
                                                  simdutf::base64_options options) {
    // The scalar decoder accepts only spaces, tabs and line breaks as
    // whitespace. Leave alternate whitespace and errors to that decoder.
    if (text.find('\f') != text.npos || text.find('\v') != text.npos) return std::nullopt;
    Output output;
    bool valid = false;
    output.resize_and_overwrite(simdutf::maximal_binary_length_from_base64(text.data(), text.size()),
        [&](char* data, std::size_t) {
            const auto result = simdutf::base64_to_binary(text.data(), text.size(), data, options);
            valid = result.error == simdutf::SUCCESS;
            return valid ? result.count : std::size_t{0};
        });
    if (!valid) return std::nullopt;
    return output;
}
#endif

inline std::string base64Encode(std::string_view bytes) {
#if defined(CP3_BUFFER_SIMDUTF)
    if (bytes.size() >= kMinSimdBase64) return encodeBase64Simd(bytes, simdutf::base64_default);
#endif
    static const char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    std::size_t i = 0;
    for (; i + 3 <= bytes.size(); i += 3) {
        const unsigned triple =
            (static_cast<unsigned char>(bytes[i]) << 16) |
            (static_cast<unsigned char>(bytes[i + 1]) << 8) |
            static_cast<unsigned char>(bytes[i + 2]);
        out.push_back(kAlphabet[(triple >> 18) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 6) & 0x3f]);
        out.push_back(kAlphabet[triple & 0x3f]);
    }
    const std::size_t rest = bytes.size() - i;
    if (rest == 1) {
        const unsigned triple = static_cast<unsigned char>(bytes[i]) << 16;
        out.push_back(kAlphabet[(triple >> 18) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3f]);
        out.push_back('=');
        out.push_back('=');
    } else if (rest == 2) {
        const unsigned triple =
            (static_cast<unsigned char>(bytes[i]) << 16) |
            (static_cast<unsigned char>(bytes[i + 1]) << 8);
        out.push_back(kAlphabet[(triple >> 18) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 6) & 0x3f]);
        out.push_back('=');
    }
    return out;
}

inline int base64Value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// Whitespace is ignored (PEM-style wrapped input); `=` is accepted only as the
// trailing padding, and the final group must not leave a dangling 6-bit unit.
template <class Output = std::string>
inline Output base64Decode(const std::string& text) {
#if defined(CP3_BUFFER_SIMDUTF)
    if (text.size() >= kMinSimdBase64) {
        if (auto decoded = decodeBase64Simd<Output>(text, simdutf::base64_default)) return std::move(*decoded);
    }
#endif
    Output out;
    out.reserve(text.size() / 4 * 3 + 3);
    unsigned acc = 0;
    int bits = 0;
    int padding = 0;
    for (char c : text) {
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        if (c == '=') {
            ++padding;
            continue;
        }
        if (padding != 0) {
            fail("Buffer.from: \"=\" is only allowed at the end of base64 input");
        }
        const int value = base64Value(c);
        if (value < 0) fail("Buffer.from: invalid base64 input");
        acc = (acc << 6) | static_cast<unsigned>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((acc >> bits) & 0xffu));
        }
    }
    if (bits >= 6 || padding > 2) fail("Buffer.from: invalid base64 input");
    return out;
}

// --- Ledger D extension: base64url (RFC 4648 §5, unpadded) ------------------
// Same 6-bit packing as base64, with '-'/'_' in place of '+'/'/' and no
// trailing '=' padding on encode. Decode accepts both padded and unpadded
// input and still rejects '+'/'/'.
inline std::string base64UrlEncode(std::string_view bytes) {
#if defined(CP3_BUFFER_SIMDUTF)
    if (bytes.size() >= kMinSimdBase64) return encodeBase64Simd(bytes, simdutf::base64_url);
#endif
    static const char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    std::size_t i = 0;
    for (; i + 3 <= bytes.size(); i += 3) {
        const unsigned triple =
            (static_cast<unsigned char>(bytes[i]) << 16) |
            (static_cast<unsigned char>(bytes[i + 1]) << 8) |
            static_cast<unsigned char>(bytes[i + 2]);
        out.push_back(kAlphabet[(triple >> 18) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 6) & 0x3f]);
        out.push_back(kAlphabet[triple & 0x3f]);
    }
    const std::size_t rest = bytes.size() - i;
    if (rest == 1) {
        const unsigned triple = static_cast<unsigned char>(bytes[i]) << 16;
        out.push_back(kAlphabet[(triple >> 18) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3f]);
    } else if (rest == 2) {
        const unsigned triple =
            (static_cast<unsigned char>(bytes[i]) << 16) |
            (static_cast<unsigned char>(bytes[i + 1]) << 8);
        out.push_back(kAlphabet[(triple >> 18) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3f]);
        out.push_back(kAlphabet[(triple >> 6) & 0x3f]);
    }
    return out;
}

inline int base64UrlValue(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '-') return 62;
    if (c == '_') return 63;
    return -1;
}

template <class Output = std::string>
inline Output base64UrlDecode(const std::string& text) {
#if defined(CP3_BUFFER_SIMDUTF)
    if (text.size() >= kMinSimdBase64) {
        if (auto decoded = decodeBase64Simd<Output>(text, simdutf::base64_url)) return std::move(*decoded);
    }
#endif
    Output out;
    out.reserve(text.size() / 4 * 3 + 3);
    unsigned acc = 0;
    int bits = 0;
    int padding = 0;
    for (char c : text) {
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        if (c == '=') {
            ++padding;
            continue;
        }
        if (padding != 0) {
            fail("Buffer.from: \"=\" is only allowed at the end of base64url input");
        }
        const int value = base64UrlValue(c);
        if (value < 0) fail("Buffer.from: invalid base64url input");
        acc = (acc << 6) | static_cast<unsigned>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((acc >> bits) & 0xffu));
        }
    }
    if (bits >= 6 || padding > 2) fail("Buffer.from: invalid base64url input");
    return out;
}

// --- Node encoding set: ascii / latin1 / utf16le ----------------------------
// A cp3 string is a UTF-8 byte string, so the single-byte and UTF-16 codecs
// walk its code points. Invalid UTF-8 decodes leniently (U+FFFD per bad
// byte); Node's exact replacement policy for malformed UTF-8 is not pinned.
inline void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xc0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xe0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
    } else {
        out.push_back(static_cast<char>(0xf0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
    }
}

// The code points of a UTF-8 byte string (invalid bytes become U+FFFD).
inline std::vector<std::uint32_t> utf8CodePoints(std::string_view text) {
    std::vector<std::uint32_t> out;
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        if (lead < 0x80) {
            out.push_back(lead);
            ++i;
            continue;
        }
        std::size_t width = 0;
        std::uint32_t cp = 0;
        if ((lead & 0xe0u) == 0xc0u) { width = 2; cp = lead & 0x1fu; }
        else if ((lead & 0xf0u) == 0xe0u) { width = 3; cp = lead & 0x0fu; }
        else if ((lead & 0xf8u) == 0xf0u) { width = 4; cp = lead & 0x07u; }
        bool valid = width != 0 && i + width <= text.size();
        if (valid) {
            for (std::size_t k = 1; k < width; ++k) {
                const unsigned char cont = static_cast<unsigned char>(text[i + k]);
                if ((cont & 0xc0u) != 0x80u) { valid = false; break; }
                cp = (cp << 6) | (cont & 0x3fu);
            }
        }
        if (!valid || (width == 2 && cp < 0x80) || (width == 3 && cp < 0x800) ||
            (width == 4 && cp < 0x10000) || cp > 0x10ffff ||
            (cp >= 0xd800 && cp <= 0xdfff)) {
            out.push_back(0xfffd);
            ++i;
            continue;
        }
        out.push_back(cp);
        i += width;
    }
    return out;
}

inline bool isUtf16Encoding(const std::string& encoding) {
    return encoding == "utf16le" || encoding == "ucs2" || encoding == "utf-16le";
}

inline bool isEncodingName(const std::string& encoding) {
    return encoding == "utf8" || encoding == "utf-8" || encoding == "ascii" ||
           encoding == "latin1" || encoding == "binary" || encoding == "base64" ||
           encoding == "base64url" || encoding == "base64Url" ||
           encoding == "hex" || isUtf16Encoding(encoding);
}

// Encode a cp3 (UTF-8) string into bytes under `encoding`.
inline std::string encodeStringToBytes(const std::string& input,
                                       const std::string& encoding) {
    if (encoding == "utf8" || encoding == "utf-8") return input;
    if (encoding == "hex") return hexDecode(input);
    if (encoding == "base64") return base64Decode(input);
    if (encoding == "base64url" || encoding == "base64Url")
        return base64UrlDecode(input);
    if (encoding == "ascii" || encoding == "latin1" || encoding == "binary") {
#if defined(CP3_BUFFER_SIMDUTF)
        // All three encodings keep the low byte. For valid Latin-1 scalars
        // this is the whole code point. A zero result on a nonempty input
        // requires the scalar truncation or per-invalid-byte replacement.
        if (input.size() >= 64) {
            std::string out;
            out.resize_and_overwrite(input.size(), [&](char* dst, std::size_t) {
                return simdutf::convert_utf8_to_latin1(input.data(), input.size(), dst);
            });
            if (!out.empty()) return out;
        }
#endif
        std::string out;
        out.reserve(input.size());
        for (const std::uint32_t cp : utf8CodePoints(input)) {
            // ascii and latin1/binary share the low-byte encode; ascii decode
            // is where the high bit is stripped (see below).
            out.push_back(static_cast<char>(cp & 0xffu));
        }
        return out;
    }
    if (isUtf16Encoding(encoding)) {
#if defined(CP3_BUFFER_SIMDUTF)
        // simdutf fast path for bulk valid UTF-8: `convert_utf8_to_utf16le`
        // validates while converting and returns 0 on any invalid input,
        // which falls through to the lenient scalar path below (U+FFFD per
        // bad byte) unchanged. Guarded to little-endian hosts (every
        // supported target) and to inputs without a leading UTF-8 BOM,
        // whose U+FEFF unit the scalar path always emits. The scratch
        // vector keeps the `char16_t` output aligned; each UTF-16 unit
        // consumes at least one input byte, so `input.size()` units bound
        // the output. Byte-identical to the scalar units for valid input
        // because both are the standard UTF-8 -> UTF-16LE mapping.
        if (input.size() >= 64 &&
            std::endian::native == std::endian::little &&
            !(input.size() >= 3 &&
              static_cast<unsigned char>(input[0]) == 0xEFu &&
              static_cast<unsigned char>(input[1]) == 0xBBu &&
              static_cast<unsigned char>(input[2]) == 0xBFu)) {
            std::vector<char16_t> scratch(input.size());
            const std::size_t units = simdutf::convert_utf8_to_utf16le(
                input.data(), input.size(), scratch.data());
            if (units != 0) {
                std::string out;
#if defined(__cpp_lib_string_resize_and_overwrite)
                out.resize_and_overwrite(units * 2,
                    [&](char* dst, std::size_t n) {
                        std::memcpy(dst, scratch.data(), n);
                        return n;
                    });
#else
                out.resize(units * 2);
                std::memcpy(out.data(), scratch.data(), units * 2);
#endif
                return out;
            }
        }
#endif
        std::string out;
        out.reserve(input.size() * 2);
        auto unit = [&out](std::uint16_t u) {
            out.push_back(static_cast<char>(u & 0xffu));
            out.push_back(static_cast<char>((u >> 8) & 0xffu));
        };
        for (const std::uint32_t cp : utf8CodePoints(input)) {
            if (cp < 0x10000) {
                unit(static_cast<std::uint16_t>(cp));
            } else {
                const std::uint32_t v = cp - 0x10000;
                unit(static_cast<std::uint16_t>(0xd800u + (v >> 10)));
                unit(static_cast<std::uint16_t>(0xdc00u + (v & 0x3ffu)));
            }
        }
        return out;
    }
    fail("Buffer.from: unsupported encoding \"" + encoding + "\"");
}

// Decode bytes into a cp3 (UTF-8) string under `encoding`.
inline std::string decodeBytesToString(std::string_view bytes,
                                       const std::string& encoding) {
    if (encoding == "utf8" || encoding == "utf-8") return std::string(bytes);
    if (encoding == "hex") return hexEncode(bytes);
    if (encoding == "base64") return base64Encode(bytes);
    if (encoding == "base64url" || encoding == "base64Url")
        return base64UrlEncode(bytes);
    if (encoding == "ascii") {
        std::string out;
        out.reserve(bytes.size());
        for (char c : bytes) appendUtf8(out, static_cast<unsigned char>(c) & 0x7fu);
        return out;
    }
    if (encoding == "latin1" || encoding == "binary") {
        std::string out;
#if defined(CP3_BUFFER_SIMDUTF)
        // Every byte maps to one or two UTF-8 bytes, including NUL.
        if (bytes.size() >= 64 && bytes.size() <= out.max_size() / 2) {
            out.resize_and_overwrite(bytes.size() * 2, [&](char* dst, std::size_t) {
                return simdutf::convert_latin1_to_utf8(bytes.data(), bytes.size(), dst);
            });
            if (!out.empty()) return out;
        }
#endif
        out.reserve(bytes.size());
        for (char c : bytes) appendUtf8(out, static_cast<unsigned char>(c));
        return out;
    }
    if (isUtf16Encoding(encoding)) {
#if defined(CP3_BUFFER_SIMDUTF)
        // simdutf fast path for bulk well-formed UTF-16LE:
        // `convert_utf16le_to_utf8` is not BOM-aware (a leading U+FEFF
        // converts like any other unit, exactly as the scalar path emits
        // it) and returns 0 on any lone surrogate, which falls through to
        // the lenient scalar path below (U+FFFD per lone surrogate)
        // unchanged. Even byte length only - the odd trailing byte the
        // scalar path replaces with U+FFFD must never reach the converter
        // - and the input pointer must be `char16_t`-aligned, which a
        // `Buffer` view at an odd offset is not. Little-endian hosts only,
        // as on the encode side.
        if (bytes.size() >= 64 && bytes.size() % 2 == 0 &&
            std::endian::native == std::endian::little &&
            reinterpret_cast<std::uintptr_t>(bytes.data()) % alignof(char16_t) == 0) {
            std::string out;
            bool converted = false;
            out.resize_and_overwrite(bytes.size() / 2 * 3,
                [&](char* dst, std::size_t) {
                    const std::size_t n = simdutf::convert_utf16le_to_utf8(
                        reinterpret_cast<const char16_t*>(bytes.data()),
                        bytes.size() / 2, dst);
                    converted = n != 0;
                    return n;
                });
            if (converted) return out;
        }
#endif
        std::string out;
        std::size_t i = 0;
        auto unitAt = [&bytes](std::size_t pos) {
            return static_cast<std::uint16_t>(static_cast<unsigned char>(bytes[pos]) |
                (static_cast<unsigned char>(bytes[pos + 1]) << 8));
        };
        while (i + 2 <= bytes.size()) {
            const std::uint16_t first = unitAt(i);
            i += 2;
            if (first >= 0xd800 && first <= 0xdbff) {
                if (i + 2 <= bytes.size()) {
                    const std::uint16_t second = unitAt(i);
                    if (second >= 0xdc00 && second <= 0xdfff) {
                        i += 2;
                        appendUtf8(out, 0x10000u +
                            ((static_cast<std::uint32_t>(first - 0xd800) << 10) |
                             (second - 0xdc00)));
                        continue;
                    }
                }
                appendUtf8(out, 0xfffd);  // lone high surrogate
                continue;
            }
            if (first >= 0xdc00 && first <= 0xdfff) {
                appendUtf8(out, 0xfffd);  // lone low surrogate
                continue;
            }
            appendUtf8(out, first);
        }
        if (i < bytes.size()) appendUtf8(out, 0xfffd);  // trailing odd byte
        return out;
    }
    fail("Buffer.toString: unsupported encoding \"" + encoding + "\"");
}

// --- numeric read/write helpers ----------------------------------------------
// Offsets truncate toward zero (JS `ToIntegerOrInfinity` for the common
// cases); a negative or overrunning offset/width is a catchable range error,
// never a wild access.
inline std::size_t checkedOffset(double offset, std::size_t width,
                                 std::size_t length, const char* what) {
    if (std::isnan(offset) || offset < 0.0 || offset > static_cast<double>(length)) {
        fail(std::string(what) + ": offset out of range");
    }
    const std::size_t at = static_cast<std::size_t>(std::trunc(offset));
    if (width > length - at) {
        fail(std::string(what) + ": offset out of range");
    }
    return at;
}

inline double checkedInteger(double value, double lo, double hi, const char* what) {
    const double v = std::trunc(value);
    if (std::isnan(v) || v < lo || v > hi) {
        fail(std::string(what) + ": value out of range");
    }
    return v;
}

inline std::size_t checkedByteLength(double byteLength, const char* what) {
    const double v = std::trunc(byteLength);
    if (std::isnan(v) || v < 1.0 || v > 6.0) {
        fail(std::string(what) + ": byteLength must be between 1 and 6");
    }
    return static_cast<std::size_t>(v);
}

// The start index of a search (`includes`/`indexOf`): negatives count from
// the end and clamp into [0, len] (JS semantics).
inline std::size_t searchStart(double offset, std::size_t len) {
    double from = std::isnan(offset) ? 0.0 : std::trunc(offset);
    if (from < 0.0) from = std::max(0.0, static_cast<double>(len) + from);
    if (from > static_cast<double>(len)) from = static_cast<double>(len);
    return static_cast<std::size_t>(from);
}

inline std::string lowerAscii(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

// The `start`/`end` pair of `slice` as absolute [from, to) bounds (JS
// `Buffer.prototype.slice`: truncate, count negatives from the end, clamp).
inline std::size_t sliceBegin(double start, double len) {
    double from = std::isnan(start) ? 0.0 : std::trunc(start);
    if (from < 0.0) from = std::max(0.0, len + from);
    if (from > len) from = len;
    return static_cast<std::size_t>(from);
}

inline std::size_t sliceEnd(double end, double len) {
    double to = std::isnan(end) ? len : std::trunc(end);
    if (to < 0.0) to = std::max(0.0, len + to);
    if (to > len) to = len;
    return static_cast<std::size_t>(to);
}

// Buffer payloads in copy-heavy programs are frequently destroyed at the end
// of one iteration and replaced with another payload of the same size. Cache
// freed byte blocks per thread so those cycles reuse their backing allocation.
// Deallocation may happen on a different thread than allocation; each thread
// simply adopts blocks it frees, so no block is shared between unsynchronized
// caches.
class ByteBlockPool {
    struct Block {
        void* data;
        std::size_t size;
    };
    static constexpr std::size_t kMaxRetainedBytes = 2 * 1024 * 1024;

    std::vector<Block> free_;
    std::size_t retained_ = 0;

public:
    ByteBlockPool() = default;
    ByteBlockPool(const ByteBlockPool&) = delete;
    ByteBlockPool& operator=(const ByteBlockPool&) = delete;

    ~ByteBlockPool() {
        for (const Block& block : free_) ::operator delete(block.data);
    }

    void* allocate(std::size_t size) {
        for (std::size_t i = free_.size(); i != 0; --i) {
            const Block block = free_[i - 1];
            if (block.size != size) continue;
            free_[i - 1] = free_.back();
            free_.pop_back();
            retained_ -= block.size;
            return block.data;
        }
        return ::operator new(size == 0 ? 1 : size);
    }

    void deallocate(void* data, std::size_t size) noexcept {
        if (!data) return;
        const std::size_t actualSize = size == 0 ? 1 : size;
        if (actualSize <= kMaxRetainedBytes - retained_) {
            try {
                free_.push_back({data, actualSize});
                retained_ += actualSize;
                return;
            } catch (...) {
                // Allocation failure while caching must not escape a string
                // destructor. Release the block normally instead.
            }
        }
        ::operator delete(data);
    }
};

inline ByteBlockPool& byteBlockPool() {
    thread_local ByteBlockPool pool;
    return pool;
}

template <class T>
class ByteBlockAllocator {
public:
    using value_type = T;
    using is_always_equal = std::true_type;
    template <class U> struct rebind { using other = ByteBlockAllocator<U>; };

    ByteBlockAllocator() noexcept = default;
    template <class U>
    ByteBlockAllocator(const ByteBlockAllocator<U>&) noexcept {}

    [[nodiscard]] T* allocate(std::size_t count) {
        if (count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
            throw std::bad_array_new_length();
        }
        return static_cast<T*>(byteBlockPool().allocate(count * sizeof(T)));
    }

    void deallocate(T* data, std::size_t count) noexcept {
        byteBlockPool().deallocate(data, count * sizeof(T));
    }

    template <class U>
    bool operator==(const ByteBlockAllocator<U>&) const noexcept { return true; }
    template <class U>
    bool operator!=(const ByteBlockAllocator<U>&) const noexcept { return false; }
};

using BufferString = std::basic_string<char, std::char_traits<char>,
                                       ByteBlockAllocator<char>>;

}  // namespace detail

// The `atob` / `btoa` globals: base64 text <-> byte text. `atob` rejects
// malformed input with a catchable cp3 error (the decoder's message names
// Buffer.from; rethrow it under atob's name).
inline std::string atob(const std::string& text) {
    try {
        return detail::base64Decode(text);
    } catch (const Thrown&) {
        detail::fail("atob: invalid base64 input");
    }
}
inline std::string btoa(const std::string& bytes) {
    return detail::base64Encode(bytes);
}

// The nominal `Buffer` byte sequence. Mutable, Node-style: the factories
// below copy their input into fresh storage, and `slice`/`subarray` view the
// SAME owner as the receiver, so writes through any alias (`buf[i] = v`,
// `fill`, `write`, the numeric writers) are visible through every other
// alias. Codegen never spells the constructor itself.
//
// A Buffer is a shared mutable owner plus an [offset, length) view. The
// handle itself copies by value (shared_ptr), but the pointee is mutable:
// holding the Buffer through a `const Buffer&` does not freeze the bytes,
// matching the other runtime handles. `Buffer.from(buffer)` is the explicit
// copying form; plain assignment aliases.
class Buffer {
public:
    Buffer() = default;
    explicit Buffer(std::string bytes)
        : Buffer(detail::BufferString(bytes.begin(), bytes.end())) {}
    explicit Buffer(detail::BufferString bytes)
        : owner_(std::allocate_shared<detail::BufferString>(
              ::cp3::runtime::RefPoolAllocator<detail::BufferString>{},
              std::move(bytes))),
          length_(owner_->size()) {}

    static Buffer copyNative(const void* data, std::size_t size) {
        if (size == 0) return {};
        if (data == nullptr) detail::fail("native byte result was null with a nonzero size");
        return Buffer(detail::BufferString(static_cast<const char*>(data), size));
    }

    std::string_view view() const noexcept {
        if (!owner_ || length_ == 0) return std::string_view();
        return std::string_view(owner_->data() + offset_, length_);
    }

    // A copy of the bytes. Kept for callers that need an owning std::string;
    // the crypto boundary uses `view` and never materializes one.
    std::string bytes() const { return std::string(view()); }
    // For generated native calls. Callers must keep this view alive and honor size().
    const char* nativeReadData() const noexcept { return data(); }
    char* nativeWritableData() const noexcept {
        return length_ == 0 ? nullptr : mutableData();
    }
    template <typename Size>
    Size nativeSize() const {
        if (length_ > static_cast<std::uint64_t>(std::numeric_limits<Size>::max())) {
            detail::fail("Buffer is too large for the native length argument");
        }
        return static_cast<Size>(length_);
    }

    // The exact std length width (`usize`/`size_t`, canonical `u64`); a
    // TypeScript project casts at the codegen read site.
    std::uint64_t size() const { return static_cast<std::uint64_t>(length_); }

private:
    friend Buffer slice(const Buffer&, double, double);
    friend Buffer slice(const Buffer&, std::int64_t, std::int64_t);
    Buffer(std::shared_ptr<detail::BufferString> owner, std::size_t offset,
           std::size_t length)
        : owner_(std::move(owner)), offset_(offset), length_(length) {}

    // The writable bytes of this view. A default Buffer has no owner; the
    // empty static string keeps `mutableData()` non-null in that case (every
    // mutating entry point range-checks against length_ == 0 first, and the
    // one-byte-on-empty writes below only ever store in range).
    char* mutableData() const noexcept {
        return owner_ ? owner_->data() + offset_ : emptySlot();
    }
    const char* data() const noexcept {
        return owner_ ? owner_->data() + offset_ : emptySlot();
    }
    static char* emptySlot() noexcept {
        static char slot = '\0';
        return &slot;
    }

public:
    // ---- index access (`buf[i]`) -------------------------------------------
    // Node: an out-of-range read is `undefined`, an out-of-range write is
    // silently ignored. cp3 has no per-read undefined here (the sema type is
    // `number`), so an out-of-range read yields NaN and a write stores
    // `(uint8)(int64)trunc(v)` in range only.
    double byteAt(double index) const {
        if (std::isnan(index)) return std::numeric_limits<double>::quiet_NaN();
        const double i = std::trunc(index);
        if (i < 0.0 || i >= static_cast<double>(length_)) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        return static_cast<double>(static_cast<unsigned char>(data()[static_cast<std::size_t>(i)]));
    }
    void setByte(double index, double value) const {
        if (std::isnan(index) || std::isnan(value)) return;
        const double i = std::trunc(index);
        if (i < 0.0 || i >= static_cast<double>(length_) || !owner_) return;
        // Every finite double outside the signed 64-bit range is already
        // a multiple of 256. Infinity also stores zero. Never cast either
        // to an integer outside the conversion's defined domain.
        const auto integer = value >= -0x1p63 && value < 0x1p63
            ? static_cast<std::int64_t>(value) : std::int64_t{0};
        mutableData()[static_cast<std::size_t>(i)] =
            static_cast<char>(static_cast<std::uint8_t>(integer));
    }

    // ---- views and comparisons ---------------------------------------------
    Buffer subarray(double start, double end) const {
        const double len = static_cast<double>(length_);
        const std::size_t from = detail::sliceBegin(start, len);
        const std::size_t to = detail::sliceEnd(end, len);
        if (to <= from) return Buffer();
        return Buffer(owner_, offset_ + from, to - from);
    }
    Buffer subarray(double start) const {
        return subarray(start, static_cast<double>(length_));
    }
    Buffer subarray() const { return *this; }

    bool equals(const Buffer& other) const { return view() == other.view(); }

    // Lexicographic byte order (Node `buf.compare`): the first differing
    // unsigned byte decides; a strict prefix is the smaller buffer.
    int compare(const Buffer& other) const {
        const std::string_view a = view();
        const std::string_view b = other.view();
        const std::size_t n = std::min(a.size(), b.size());
        for (std::size_t i = 0; i < n; ++i) {
            const auto x = static_cast<unsigned char>(a[i]);
            const auto y = static_cast<unsigned char>(b[i]);
            if (x != y) return x < y ? -1 : 1;
        }
        if (a.size() == b.size()) return 0;
        return a.size() < b.size() ? -1 : 1;
    }

    // ---- search -------------------------------------------------------------
    bool includes(double value, double byteOffset = 0) const {
        return indexOf(std::string(1, static_cast<char>(byteValueOf(value))), byteOffset) >= 0;
    }
    bool includes(const std::string& value, double byteOffset = 0,
                  const std::string& encoding = "utf8") const {
        return indexOf(value, byteOffset, encoding) >= 0;
    }
    bool includes(const Buffer& value, double byteOffset = 0) const {
        return indexOf(value, byteOffset) >= 0;
    }

    double indexOf(double value, double byteOffset = 0) const {
        return indexOf(std::string(1, static_cast<char>(byteValueOf(value))), byteOffset);
    }
    double indexOf(const std::string& value, double byteOffset = 0,
                   const std::string& encoding = "utf8") const {
        return indexOfBytes(detail::encodeStringToBytes(value, encoding), byteOffset, false);
    }
    double indexOf(const Buffer& value, double byteOffset = 0) const {
        return indexOfBytes(value.view(), byteOffset, false);
    }

    double lastIndexOf(double value,
                       double byteOffset = std::numeric_limits<double>::quiet_NaN()) const {
        return lastIndexOf(std::string(1, static_cast<char>(byteValueOf(value))), byteOffset);
    }
    double lastIndexOf(const std::string& value,
                       double byteOffset = std::numeric_limits<double>::quiet_NaN(),
                       const std::string& encoding = "utf8") const {
        return indexOfBytes(detail::encodeStringToBytes(value, encoding), byteOffset, true);
    }
    double lastIndexOf(const Buffer& value,
                       double byteOffset = std::numeric_limits<double>::quiet_NaN()) const {
        return indexOfBytes(value.view(), byteOffset, true);
    }

    // ---- mutation -----------------------------------------------------------
    const Buffer& fill(double value, double start = 0,
                 double end = std::numeric_limits<double>::quiet_NaN(),
                 const std::string& encoding = "utf8") const {
        (void)encoding;
        return fillBytes(std::string(1, static_cast<char>(byteValueOf(value))), start, end);
    }
    const Buffer& fill(const std::string& value, double start = 0,
                 double end = std::numeric_limits<double>::quiet_NaN(),
                 const std::string& encoding = "utf8") const {
        return fillBytes(detail::encodeStringToBytes(value, encoding), start, end);
    }
    const Buffer& fill(const Buffer& value, double start = 0,
                 double end = std::numeric_limits<double>::quiet_NaN(),
                 const std::string& encoding = "utf8") const {
        (void)encoding;
        return fillBytes(std::string(value.view()), start, end);
    }

    double copy(const Buffer& target, double targetStart = 0, double srcStart = 0,
                double srcEnd = std::numeric_limits<double>::quiet_NaN()) const {
        const double len = static_cast<double>(length_);
        const double tlen = static_cast<double>(target.length_);
        if (std::isnan(targetStart) || targetStart < 0.0 || targetStart > tlen) {
            detail::fail("Buffer.copy: targetStart out of range");
        }
        if (std::isnan(srcStart) || srcStart < 0.0 || srcStart > len) {
            detail::fail("Buffer.copy: sourceStart out of range");
        }
        double end = srcEnd;
        if (std::isnan(end)) end = len;
        else {
            end = std::trunc(end);
            if (end < 0.0) end = len + end;
        }
        end = std::min(std::max(end, 0.0), len);
        const std::size_t from = static_cast<std::size_t>(std::trunc(srcStart));
        const std::size_t to = end <= static_cast<double>(from)
            ? from : static_cast<std::size_t>(end);
        const std::size_t at = static_cast<std::size_t>(std::trunc(targetStart));
        std::size_t count = to - from;
        if (count > target.length_ - at) count = target.length_ - at;
        if (count == 0 || !target.owner_) return 0.0;
        // Views can overlap even when the two Buffer handles differ. Their
        // owners remain live, and copying never changes either allocation.
        std::memmove(target.mutableData() + at, data() + from, count);
        return static_cast<double>(count);
    }

    double write(const std::string& value, double offset = 0, double length = -1,
                 const std::string& encoding = "utf8") const {
        const std::string bytes = detail::encodeStringToBytes(value, encoding);
        const double len = static_cast<double>(length_);
        if (std::isnan(offset) || offset < 0.0 || offset > len) {
            detail::fail("Buffer.write: offset out of range");
        }
        const std::size_t at = static_cast<std::size_t>(std::trunc(offset));
        std::size_t room = length_ - at;
        if (length >= 0.0 && !std::isnan(length)) {
            room = std::min(room, static_cast<std::size_t>(std::trunc(length)));
        }
        const std::size_t count = std::min(room, bytes.size());
        if (count != 0) {
            if (!owner_) detail::fail("Buffer.write: offset out of range");
            std::memcpy(mutableData() + at, bytes.data(), count);
        }
        return static_cast<double>(count);
    }

    const Buffer& swap16() const { return swapGroups(2, "Buffer.swap16"); }
    const Buffer& swap32() const { return swapGroups(4, "Buffer.swap32"); }
    const Buffer& swap64() const { return swapGroups(8, "Buffer.swap64"); }

    // ---- rendering ----------------------------------------------------------
    std::string toHex() const { return detail::hexEncode(view()); }
    std::string toBase64() const { return detail::base64Encode(view()); }
    // Node `toBase64({ alphabet, omitPadding })` lowered by codegen.
    std::string toBase64With(bool urlAlphabet, bool omitPadding) const {
#if defined(CP3_BUFFER_SIMDUTF)
        if (length_ >= detail::kMinSimdBase64) {
            const auto options = urlAlphabet
                ? (omitPadding ? simdutf::base64_url : simdutf::base64_url_with_padding)
                : (omitPadding ? simdutf::base64_default_no_padding : simdutf::base64_default);
            return detail::encodeBase64Simd(view(), options);
        }
#endif
        std::string out = detail::base64Encode(view());
        if (urlAlphabet) {
            for (char& c : out) {
                if (c == '+') c = '-';
                else if (c == '/') c = '_';
            }
        }
        if (omitPadding) {
            while (!out.empty() && out.back() == '=') out.pop_back();
        }
        return out;
    }
    std::pair<std::string, std::vector<double>> toJSONData() const {
        std::vector<double> data;
        data.reserve(length_);
        for (char c : view()) data.push_back(static_cast<double>(static_cast<unsigned char>(c)));
        return {"Buffer", std::move(data)};
    }
    Array<double> values() const {
        std::vector<double> out;
        out.reserve(length_);
        for (char c : view()) out.push_back(static_cast<double>(static_cast<unsigned char>(c)));
        return makeArray<double>(std::move(out));
    }
    Array<double> keys() const {
        std::vector<double> out;
        out.reserve(length_);
        for (std::size_t i = 0; i < length_; ++i) out.push_back(static_cast<double>(i));
        return makeArray<double>(std::move(out));
    }
    Array<std::tuple<double, double>> entries() const {
        std::vector<std::tuple<double, double>> out;
        out.reserve(length_);
        for (std::size_t i = 0; i < length_; ++i) {
            out.emplace_back(static_cast<double>(i),
                             static_cast<double>(static_cast<unsigned char>(view()[i])));
        }
        return makeArray<std::tuple<double, double>>(std::move(out));
    }

    // ---- numeric writers (each returns the offset just past the write) ------
    double writeUInt8(double value, double offset = 0) const {
        const double v = detail::checkedInteger(value, 0, 255, "Buffer.writeUInt8");
        const std::size_t at = detail::checkedOffset(offset, 1, length_, "Buffer.writeUInt8");
        // Values above CHAR_MAX must first convert to an unsigned byte.
        mutableData()[at] = static_cast<char>(static_cast<std::uint8_t>(v));
        return static_cast<double>(at + 1);
    }
    double writeInt8(double value, double offset = 0) const {
        const double v = detail::checkedInteger(value, -128, 127, "Buffer.writeInt8");
        const std::size_t at = detail::checkedOffset(offset, 1, length_, "Buffer.writeInt8");
        mutableData()[at] = static_cast<char>(static_cast<std::int8_t>(v));
        return static_cast<double>(at + 1);
    }
    double writeUInt16LE(double value, double offset = 0) const { return writeU16(value, offset, true, "Buffer.writeUInt16LE"); }
    double writeUInt16BE(double value, double offset = 0) const { return writeU16(value, offset, false, "Buffer.writeUInt16BE"); }
    double writeInt16LE(double value, double offset = 0) const { return writeU16(static_cast<double>(static_cast<std::uint16_t>(static_cast<std::int16_t>(detail::checkedInteger(value, -32768, 32767, "Buffer.writeInt16LE")))), offset, true, "Buffer.writeInt16LE"); }
    double writeInt16BE(double value, double offset = 0) const { return writeU16(static_cast<double>(static_cast<std::uint16_t>(static_cast<std::int16_t>(detail::checkedInteger(value, -32768, 32767, "Buffer.writeInt16BE")))), offset, false, "Buffer.writeInt16BE"); }
    double writeUInt32LE(double value, double offset = 0) const { return writeU32(value, offset, true, "Buffer.writeUInt32LE"); }
    double writeUInt32BE(double value, double offset = 0) const { return writeU32(value, offset, false, "Buffer.writeUInt32BE"); }
    double writeInt32LE(double value, double offset = 0) const { return writeU32(static_cast<double>(static_cast<std::uint32_t>(static_cast<std::int32_t>(detail::checkedInteger(value, -2147483648.0, 2147483647.0, "Buffer.writeInt32LE")))), offset, true, "Buffer.writeInt32LE"); }
    double writeInt32BE(double value, double offset = 0) const { return writeU32(static_cast<double>(static_cast<std::uint32_t>(static_cast<std::int32_t>(detail::checkedInteger(value, -2147483648.0, 2147483647.0, "Buffer.writeInt32BE")))), offset, false, "Buffer.writeInt32BE"); }
    double writeFloatLE(double value, double offset = 0) const { return writeFloat(value, offset, true, "Buffer.writeFloatLE"); }
    double writeFloatBE(double value, double offset = 0) const { return writeFloat(value, offset, false, "Buffer.writeFloatBE"); }
    double writeDoubleLE(double value, double offset = 0) const { return writeDouble(value, offset, true, "Buffer.writeDoubleLE"); }
    double writeDoubleBE(double value, double offset = 0) const { return writeDouble(value, offset, false, "Buffer.writeDoubleBE"); }
    double writeBigInt64LE(std::int64_t value, double offset = 0) const { return writeU64(static_cast<std::uint64_t>(value), offset, true, "Buffer.writeBigInt64LE"); }
    double writeBigInt64BE(std::int64_t value, double offset = 0) const { return writeU64(static_cast<std::uint64_t>(value), offset, false, "Buffer.writeBigInt64BE"); }
    double writeBigUInt64LE(std::uint64_t value, double offset = 0) const { return writeU64(value, offset, true, "Buffer.writeBigUInt64LE"); }
    double writeBigUInt64BE(std::uint64_t value, double offset = 0) const { return writeU64(value, offset, false, "Buffer.writeBigUInt64BE"); }
    double writeUIntLE(double value, double offset, double byteLength) const {
        return writeUIntBytes(value, offset, byteLength, true, "Buffer.writeUIntLE");
    }
    double writeUIntBE(double value, double offset, double byteLength) const {
        return writeUIntBytes(value, offset, byteLength, false, "Buffer.writeUIntBE");
    }
    double writeIntLE(double value, double offset, double byteLength) const {
        return writeIntBytes(value, offset, byteLength, true, "Buffer.writeIntLE");
    }
    double writeIntBE(double value, double offset, double byteLength) const {
        return writeIntBytes(value, offset, byteLength, false, "Buffer.writeIntBE");
    }

    // ---- numeric readers -----------------------------------------------------
    template <class I>
        requires (std::is_integral_v<I> && sizeof(I) <= sizeof(std::size_t))
    double readUInt8(I offset) const {
        const auto at = static_cast<std::size_t>(offset);
        if (at >= length_) detail::fail("Buffer.readUInt8: offset out of range");
        return static_cast<double>(static_cast<unsigned char>(data()[at]));
    }
    double readUInt8(double offset = 0) const {
        const std::size_t at = detail::checkedOffset(offset, 1, length_, "Buffer.readUInt8");
        return static_cast<double>(static_cast<unsigned char>(data()[at]));
    }
    double readInt8(double offset = 0) const {
        const std::size_t at = detail::checkedOffset(offset, 1, length_, "Buffer.readInt8");
        return static_cast<double>(static_cast<std::int8_t>(data()[at]));
    }
    double readUInt16LE(double offset = 0) const { return static_cast<double>(readU16(offset, true, "Buffer.readUInt16LE")); }
    double readUInt16BE(double offset = 0) const { return static_cast<double>(readU16(offset, false, "Buffer.readUInt16BE")); }
    double readInt16LE(double offset = 0) const { return static_cast<double>(static_cast<std::int16_t>(readU16(offset, true, "Buffer.readInt16LE"))); }
    double readInt16BE(double offset = 0) const { return static_cast<double>(static_cast<std::int16_t>(readU16(offset, false, "Buffer.readInt16BE"))); }
    double readUInt32LE(double offset = 0) const { return static_cast<double>(readU32(offset, true, "Buffer.readUInt32LE")); }
    double readUInt32BE(double offset = 0) const { return static_cast<double>(readU32(offset, false, "Buffer.readUInt32BE")); }
    double readInt32LE(double offset = 0) const { return static_cast<double>(static_cast<std::int32_t>(readU32(offset, true, "Buffer.readInt32LE"))); }
    double readInt32BE(double offset = 0) const { return static_cast<double>(static_cast<std::int32_t>(readU32(offset, false, "Buffer.readInt32BE"))); }
    double readFloatLE(double offset = 0) const { return readFloat(offset, true, "Buffer.readFloatLE"); }
    double readFloatBE(double offset = 0) const { return readFloat(offset, false, "Buffer.readFloatBE"); }
    double readDoubleLE(double offset = 0) const { return readDouble(offset, true, "Buffer.readDoubleLE"); }
    double readDoubleBE(double offset = 0) const { return readDouble(offset, false, "Buffer.readDoubleBE"); }
    std::int64_t readBigInt64LE(double offset = 0) const { return static_cast<std::int64_t>(readU64(offset, true, "Buffer.readBigInt64LE")); }
    std::int64_t readBigInt64BE(double offset = 0) const { return static_cast<std::int64_t>(readU64(offset, false, "Buffer.readBigInt64BE")); }
    std::uint64_t readBigUInt64LE(double offset = 0) const { return readU64(offset, true, "Buffer.readBigUInt64LE"); }
    std::uint64_t readBigUInt64BE(double offset = 0) const { return readU64(offset, false, "Buffer.readBigUInt64BE"); }
    double readUIntLE(double offset, double byteLength) const {
        const std::size_t width = detail::checkedByteLength(byteLength, "Buffer.readUIntLE");
        const std::size_t at = detail::checkedOffset(offset, width, length_, "Buffer.readUIntLE");
        double v = 0.0;
        for (std::size_t i = 0; i < width; ++i) {
            v += std::ldexp(static_cast<double>(static_cast<unsigned char>(data()[at + i])),
                             static_cast<int>(8 * i));
        }
        return v;
    }
    double readUIntBE(double offset, double byteLength) const {
        const std::size_t width = detail::checkedByteLength(byteLength, "Buffer.readUIntBE");
        const std::size_t at = detail::checkedOffset(offset, width, length_, "Buffer.readUIntBE");
        double v = 0.0;
        for (std::size_t i = 0; i < width; ++i) {
            v = v * 256.0 + static_cast<double>(static_cast<unsigned char>(data()[at + i]));
        }
        return v;
    }
    double readIntLE(double offset, double byteLength) const {
        const double u = readUIntLE(offset, byteLength);
        const double sign = std::ldexp(1.0, static_cast<int>(8 * detail::checkedByteLength(byteLength, "Buffer.readIntLE")));
        return u >= sign / 2.0 ? u - sign : u;
    }
    double readIntBE(double offset, double byteLength) const {
        const double u = readUIntBE(offset, byteLength);
        const double sign = std::ldexp(1.0, static_cast<int>(8 * detail::checkedByteLength(byteLength, "Buffer.readIntBE")));
        return u >= sign / 2.0 ? u - sign : u;
    }

private:
    static std::uint8_t byteValueOf(double value) {
        if (std::isnan(value)) return 0;
        return static_cast<std::uint8_t>(static_cast<std::int64_t>(std::trunc(value)) & 0xff);
    }

    double indexOfBytes(std::string_view needleBytes, double byteOffset, bool reverse) const {
        const std::string_view hay = view();
        const std::size_t from = detail::searchStart(byteOffset, hay.size());
        if (needleBytes.empty()) {
            return static_cast<double>(reverse ? std::min(from, hay.size()) : from);
        }
        if (hay.size() < needleBytes.size()) return -1.0;
        if (!reverse) {
            if (from > hay.size() - needleBytes.size()) return -1.0;
#if defined(CP3_STRING_STRINGZILLA)
            // Match the string search cutoff. Single bytes already use memchr.
            if (needleBytes.size() >= 2 && hay.size() - from >= 256) {
                const char* hit = ::sz_find(hay.data() + from, hay.size() - from,
                                            needleBytes.data(), needleBytes.size());
                return hit ? static_cast<double>(hit - hay.data()) : -1.0;
            }
#endif
            const std::size_t pos = hay.find(needleBytes, from);
            return pos == std::string_view::npos ? -1.0 : static_cast<double>(pos);
        }
        // Node's lastIndexOf starts the backward search AT byteOffset: the
        // match may begin no later than byteOffset (default: the last byte).
        std::size_t limit = std::isnan(byteOffset)
            ? hay.size()
            : detail::searchStart(byteOffset, hay.size());
        if (limit > hay.size() - needleBytes.size()) limit = hay.size() - needleBytes.size();
#if defined(CP3_STRING_STRINGZILLA)
        // The offset bounds the start of a match. Include the remaining
        // needle bytes so a match starting exactly at limit still fits.
        const std::size_t window = limit + needleBytes.size();
        if (window >= 256) {
            const char* hit = needleBytes.size() == 1
                ? ::sz_rfind_byte(hay.data(), window, needleBytes.data())
                : ::sz_rfind(hay.data(), window, needleBytes.data(), needleBytes.size());
            return hit ? static_cast<double>(hit - hay.data()) : -1.0;
        }
#endif
        for (std::size_t pos = limit + 1; pos-- > 0;) {
            if (hay.compare(pos, needleBytes.size(), needleBytes) == 0) {
                return static_cast<double>(pos);
            }
        }
        return -1.0;
    }

    const Buffer& fillBytes(const std::string& pattern, double start, double end) const {
        if (pattern.empty()) detail::fail("Buffer.fill: value must not be empty");
        const double len = static_cast<double>(length_);
        double from = std::isnan(start) ? 0.0 : std::trunc(start);
        if (from < 0.0) from = std::max(0.0, len + from);
        if (from > len) from = len;
        double to = std::isnan(end) ? len : std::trunc(end);
        if (to < 0.0) to = std::max(0.0, len + to);
        if (to > len) to = len;
        if (to <= from) return *this;
        if (!owner_) detail::fail("Buffer.fill: offset out of range");
        char* bytes = mutableData();
        for (std::size_t i = static_cast<std::size_t>(from);
             i < static_cast<std::size_t>(to); ++i) {
            bytes[i] = pattern[(i - static_cast<std::size_t>(from)) % pattern.size()];
        }
        return *this;
    }

    const Buffer& swapGroups(std::size_t width, const char* what) const {
        if (length_ % width != 0) {
            detail::fail(std::string(what) + ": length must be a multiple of the group size");
        }
        if (!owner_) return *this;
        char* bytes = mutableData();
        for (std::size_t i = 0; i + width <= length_; i += width) {
            if (width == 2) {
                storeU16(bytes + i, bswap16(loadU16(bytes + i, hostIsLittle())), hostIsLittle());
            } else if (width == 4) {
                storeU32(bytes + i, bswap32(loadU32(bytes + i, hostIsLittle())), hostIsLittle());
            } else if (width == 8) {
                storeU64(bytes + i, bswap64(loadU64(bytes + i, hostIsLittle())), hostIsLittle());
            } else {
                for (std::size_t k = 0; k < width / 2; ++k) {
                    std::swap(bytes[i + k], bytes[i + width - 1 - k]);
                }
            }
        }
        return *this;
    }

    double writeU16(double value, double offset, bool little, const char* what) const {
        const double v = detail::checkedInteger(value, 0, 65535, what);
        const std::size_t at = detail::checkedOffset(offset, 2, length_, what);
        const auto u = static_cast<std::uint16_t>(v);
        storeU16(mutableData() + at, u, little);
        return static_cast<double>(at + 2);
    }
    double writeU32(double value, double offset, bool little, const char* what) const {
        const double v = detail::checkedInteger(value, 0, 4294967295.0, what);
        const std::size_t at = detail::checkedOffset(offset, 4, length_, what);
        const auto u = static_cast<std::uint32_t>(v);
        storeU32(mutableData() + at, u, little);
        return static_cast<double>(at + 4);
    }
    double writeU64(std::uint64_t u, double offset, bool little, const char* what) const {
        const std::size_t at = detail::checkedOffset(offset, 8, length_, what);
        storeU64(mutableData() + at, u, little);
        return static_cast<double>(at + 8);
    }
    double writeFloat(double value, double offset, bool little, const char* what) const {
        const std::size_t at = detail::checkedOffset(offset, 4, length_, what);
        const float f = static_cast<float>(value);
        std::uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof(bits));
        storeU32(mutableData() + at, bits, little);
        return static_cast<double>(at + 4);
    }
    double writeDouble(double value, double offset, bool little, const char* what) const {
        return writeU64(doubleBits(value), offset, little, what);
    }
    static std::uint64_t doubleBits(double value) {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }
    // Fixed-width endian loads/stores: one memcpy + a hardware bswap
    // when the requested order differs from host order (mirrors the
    // DataView dvLoad/dvStore pattern). Bit-identical to the previous
    // per-byte shift loops.
    static bool hostIsLittle() {
        return std::endian::native == std::endian::little;
    }
    static std::uint16_t bswap16(std::uint16_t v) {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202207L
        return std::byteswap(v);
#elif defined(_MSC_VER)
        return _byteswap_ushort(v);
#elif defined(__GNUC__) || defined(__clang__)
        return __builtin_bswap16(v);
#else
        return static_cast<std::uint16_t>(((v >> 8) & 0xffu) | ((v << 8) & 0xff00u));
#endif
    }
    static std::uint32_t bswap32(std::uint32_t v) {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202207L
        return std::byteswap(v);
#elif defined(_MSC_VER)
        return _byteswap_ulong(v);
#elif defined(__GNUC__) || defined(__clang__)
        return __builtin_bswap32(v);
#else
        return ((v & 0xffu) << 24) | ((v & 0xff00u) << 8) | ((v >> 8) & 0xff00u) |
               ((v >> 24) & 0xffu);
#endif
    }
    static std::uint64_t bswap64(std::uint64_t v) {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202207L
        return std::byteswap(v);
#elif defined(_MSC_VER)
        return _byteswap_uint64(v);
#elif defined(__GNUC__) || defined(__clang__)
        return __builtin_bswap64(v);
#else
        return ((v & 0xffull) << 56) | ((v & 0xff00ull) << 40) |
               ((v & 0xff0000ull) << 24) | ((v & 0xff000000ull) << 8) |
               ((v >> 8) & 0xff000000ull) | ((v >> 24) & 0xff0000ull) |
               ((v >> 40) & 0xff00ull) | ((v >> 56) & 0xffull);
#endif
    }
    static std::uint16_t loadU16(const char* p, bool little) {
        std::uint16_t v = 0;
        std::memcpy(&v, p, sizeof(v));
        return little == hostIsLittle() ? v : bswap16(v);
    }
    static std::uint32_t loadU32(const char* p, bool little) {
        std::uint32_t v = 0;
        std::memcpy(&v, p, sizeof(v));
        return little == hostIsLittle() ? v : bswap32(v);
    }
    static std::uint64_t loadU64(const char* p, bool little) {
        std::uint64_t v = 0;
        std::memcpy(&v, p, sizeof(v));
        return little == hostIsLittle() ? v : bswap64(v);
    }
    static void storeU16(char* p, std::uint16_t v, bool little) {
        if (little != hostIsLittle()) v = bswap16(v);
        std::memcpy(p, &v, sizeof(v));
    }
    static void storeU32(char* p, std::uint32_t v, bool little) {
        if (little != hostIsLittle()) v = bswap32(v);
        std::memcpy(p, &v, sizeof(v));
    }
    static void storeU64(char* p, std::uint64_t v, bool little) {
        if (little != hostIsLittle()) v = bswap64(v);
        std::memcpy(p, &v, sizeof(v));
    }
    double writeUIntBytes(double value, double offset, double byteLength, bool little,
                          const char* what) const {
        const std::size_t width = detail::checkedByteLength(byteLength, what);
        const double max = std::ldexp(1.0, static_cast<int>(8 * width)) - 1.0;
        const double v = detail::checkedInteger(value, 0, max, what);
        const std::size_t at = detail::checkedOffset(offset, width, length_, what);
        for (std::size_t k = 0; k < width; ++k) {
            const std::size_t idx = little ? k : (width - 1 - k);
            const double byte = std::fmod(std::ldexp(v, -static_cast<int>(8 * k)), 256.0);
            mutableData()[at + idx] = static_cast<char>(static_cast<std::uint8_t>(byte));
        }
        return static_cast<double>(at + width);
    }
    double writeIntBytes(double value, double offset, double byteLength, bool little,
                         const char* what) const {
        const std::size_t width = detail::checkedByteLength(byteLength, what);
        const double range = std::ldexp(1.0, static_cast<int>(8 * width));
        const double v = detail::checkedInteger(value, -range / 2.0, range / 2.0 - 1.0, what);
        const double u = v < 0.0 ? v + range : v;
        return writeUIntBytes(u, offset, byteLength, little, what);
    }

    std::uint16_t readU16(double offset, bool little, const char* what) const {
        const std::size_t at = detail::checkedOffset(offset, 2, length_, what);
        return loadU16(data() + at, little);
    }
    std::uint32_t readU32(double offset, bool little, const char* what) const {
        const std::size_t at = detail::checkedOffset(offset, 4, length_, what);
        return loadU32(data() + at, little);
    }
    std::uint64_t readU64(double offset, bool little, const char* what) const {
        const std::size_t at = detail::checkedOffset(offset, 8, length_, what);
        return loadU64(data() + at, little);
    }
    double readFloat(double offset, bool little, const char* what) const {
        const std::uint32_t bits = readU32(offset, little, what);
        float f = 0.0f;
        std::memcpy(&f, &bits, sizeof(f));
        return static_cast<double>(f);
    }
    double readDouble(double offset, bool little, const char* what) const {
        const std::uint64_t bits = readU64(offset, little, what);
        double d = 0.0;
        std::memcpy(&d, &bits, sizeof(d));
        return d;
    }

    std::shared_ptr<detail::BufferString> owner_;
    std::size_t offset_ = 0;
    std::size_t length_ = 0;
};

// Identify Buffer searches in generated code for native backend selection.
// Retain the receiver and its overloads for the duration of the member call.
inline const Buffer& searchBytes(const Buffer& bytes) { return bytes; }

namespace detail {

struct NativeBufferPins {
    struct Pin {
        Buffer owner;
        bool pending = true;
    };
    std::mutex mutex;
    std::map<std::pair<std::string_view, std::uintptr_t>, Pin> pins;
};

inline NativeBufferPins& nativeBufferPins() {
    // Abandoned registrations may outlive CP3's module globals. The process
    // reclaims their memory at exit unless the caller unregisters them first.
    static auto* pins = new NativeBufferPins;
    return *pins;
}

}  // namespace detail

template <class Call>
void withNativeBufferPin(std::string_view group, const Buffer& buffer, bool release, Call call) {
    const auto address = reinterpret_cast<std::uintptr_t>(buffer.nativeWritableData());
    if (address == 0) detail::fail("a retained native Buffer must not be empty");
    auto& registry = detail::nativeBufferPins();
    const auto key = std::pair{group, address};
    {
        const std::lock_guard lock(registry.mutex);
        if (release) {
            const auto found = registry.pins.find(key);
            if (found == registry.pins.end() || found->second.pending) {
                detail::fail("the Buffer has no active native registration in this group");
            }
            found->second.pending = true;
        } else if (!registry.pins.try_emplace(key, detail::NativeBufferPins::Pin{buffer}).second) {
            detail::fail("the Buffer already has a native registration in this group");
        }
    }
    const auto settle = [&](bool succeeded) {
        const std::lock_guard lock(registry.mutex);
        const auto found = registry.pins.find(key);
        if (release == succeeded) registry.pins.erase(found);
        else found->second.pending = false;
    };
    try {
        // A synchronous native callback can re-enter this binding.
        // Never hold the registry lock while executing native code.
        call();
    } catch (...) {
        settle(false);
        throw;
    }
    settle(true);
}

// =============================================================================
// Blob / File / BlobStream (the Web `Blob` family, in the buffer family)
// =============================================================================

// The handle `Blob.stream()` returns. DEVIATION (documented): delivery is
// SYNCHRONOUS — the first `on("data", cb)` registration immediately invokes
// `cb` once with the whole byte content as a Buffer, then any registered
// `on("end", cb)` handlers; an `on("end")` registered after delivery fires
// immediately too, and errors never occur. The fetch streaming workstream's
// unified body handle will replace this later; until then the chunking and
// backpressure of a real ReadableStream are not modelled.
class BlobStream {
    struct Impl {
        std::string bytes;
        std::vector<std::function<void(Buffer)>> dataHandlers;
        std::vector<std::function<void()>> endHandlers;
        std::vector<std::function<void(std::string)>> errorHandlers;
        bool delivered = false;
        bool cancelled = false;
    };

public:
    BlobStream() = default;
    explicit BlobStream(std::string bytes)
        : impl_(std::make_shared<Impl>()) {
        impl_->bytes = std::move(bytes);
    }

    void on(const std::string& event, std::function<void(Buffer)> handler) const {
        if (!impl_ || impl_->cancelled) return;
        if (event == "data") {
            if (impl_->delivered) return;
            impl_->delivered = true;
            const Buffer chunk(impl_->bytes);
            // Copy the handler lists: a handler may register more handlers
            // (the `end` registration-after-delivery path fires at once).
            const auto data = impl_->dataHandlers;
            const auto end = impl_->endHandlers;
            if (handler) handler(chunk);
            for (const auto& h : data) {
                if (h) h(chunk);
            }
            for (const auto& h : end) {
                if (h) h();
            }
        } else if (event == "error") {
            // Never errors: registration is accepted and never called.
            if (handler) {
                (void)handler;
            }
        }
    }
    void on(const std::string& event, std::function<void(std::string)> handler) const {
        if (!impl_ || impl_->cancelled) return;
        if (event == "error" && handler) impl_->errorHandlers.push_back(std::move(handler));
    }
    void on(const std::string& event, std::function<void()> handler) const {
        if (!impl_ || impl_->cancelled) return;
        if (event == "end") {
            if (impl_->delivered) {
                if (handler) handler();
                return;
            }
            if (handler) impl_->endHandlers.push_back(std::move(handler));
        } else if (event == "data") {
            // A payload-less data listener triggers delivery to itself.
            on(event, std::function<void(Buffer)>{});
            if (handler) handler();
        }
    }

    void cancel() const {
        if (impl_) impl_->cancelled = true;
    }

private:
    std::shared_ptr<Impl> impl_;
};

// An immutable byte container with a MIME-ish type (Web `Blob`). The type is
// lowercased ASCII at construction, per spec. Readers resolve immediately
// (the content is already in memory).
class Blob {
public:
    Blob() = default;
    Blob(std::string bytes, std::string type)
        : data_(std::move(bytes)), type_(detail::lowerAscii(std::move(type))) {}

    std::size_t size() const noexcept { return data_.size(); }
    const std::string& type() const noexcept { return type_; }
    const std::string& rawBytes() const noexcept { return data_; }

    Blob slice(double start = 0, double end = std::numeric_limits<double>::quiet_NaN(),
               const std::string& contentType = "") const {
        const double len = static_cast<double>(data_.size());
        const std::size_t from = detail::sliceBegin(start, len);
        const std::size_t to = detail::sliceEnd(end, len);
        if (to <= from) return Blob("", contentType);
        return Blob(data_.substr(from, to - from), contentType);
    }

    Promise<std::string> text() const { return Promise<std::string>::resolve(data_); }
    Promise<Buffer> arrayBuffer() const { return Promise<Buffer>::resolve(Buffer(data_)); }
    Promise<Buffer> bytes() const { return Promise<Buffer>::resolve(Buffer(data_)); }
    BlobStream stream() const { return BlobStream(data_); }

protected:
    std::string data_;
    std::string type_;
};

// A `Blob` with a name and a last-modified timestamp (ms since the epoch).
// `lastModified < 0` means "now" (the runtime stamps the construction time).
class File : public Blob {
public:
    File() = default;
    File(std::string bytes, std::string type, std::string name, double lastModified)
        : Blob(std::move(bytes), std::move(type)),
          name_(std::move(name)),
          lastModified_(lastModified < 0 ? BlobFileNow() : lastModified) {}

    const std::string& name() const noexcept { return name_; }
    double lastModified() const noexcept { return lastModified_; }

private:
    static double BlobFileNow() {
        return static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
    }
    std::string name_;
    double lastModified_ = 0.0;
};

/// The bytes one Blob-construction part contributes. One overload per part
/// kind codegen admits (string / Buffer / Blob — File converts to its Blob
/// base); anything else is a codegen type error, not a silent coercion.
inline std::string blobPartBytes(const std::string& part) { return part; }
inline std::string blobPartBytes(const Buffer& part) { return part.bytes(); }
inline std::string blobPartBytes(const Blob& part) { return part.rawBytes(); }

/// `Buffer.alloc(size)`: a zero-filled buffer of `size` bytes. The `double`
/// form is the TypeScript project's entry point (codegen passes the `number`
/// through so fractional/negative validation still fires); the exact-width
/// form takes the std length width (`usize`/`size_t`, canonical `u64`).
inline Buffer alloc(double size) {
    if (!(size >= 0.0) || size != std::floor(size) || size > detail::kMaxSize) {
        detail::fail("Buffer.alloc: size must be a non-negative integer");
    }
    return Buffer(detail::BufferString(static_cast<std::size_t>(size), '\0'));
}

inline Buffer alloc(std::uint64_t size) {
    if (size > static_cast<std::uint64_t>(detail::kMaxSize)) {
        detail::fail("Buffer.alloc: size must be a non-negative integer");
    }
    return Buffer(
        detail::BufferString(static_cast<std::size_t>(size), '\0'));
}

/// `Buffer.allocUnsafe(size)`: Node leaves the bytes uninitialised; this
/// runtime zero-fills instead (a deterministic deviation — leaked recycled
/// heap bytes must never reach cp3 code). Validation matches `alloc`.
inline Buffer allocUnsafe(double size) {
    if (!(size >= 0.0) || size != std::floor(size) || size > detail::kMaxSize) {
        detail::fail("Buffer.allocUnsafe: size must be a non-negative integer");
    }
    return Buffer(detail::BufferString(static_cast<std::size_t>(size), '\0'));
}
inline Buffer allocUnsafe(std::uint64_t size) { return alloc(size); }

/// `Buffer.from(input)`: the UTF-8 bytes of `input` (the default encoding).
inline Buffer from(const std::string& input) {
    return Buffer(detail::BufferString(input.data(), input.size()));
}

/// The temporary moves into the constructor; that constructor copies its
/// bytes once into storage with the Buffer payload allocator.
inline Buffer from(std::string&& input) { return Buffer(std::move(input)); }

/// `Buffer.from(buffer)`: a COPY — later mutations of either buffer do not
/// affect the other (the explicit-copy counterpart of aliasing assignment).
inline Buffer from(const Buffer& input) {
    return Buffer(detail::BufferString(input.view()));
}

namespace detail {

// Read either native vector storage or the CP3 array directly. No user code
// runs during the conversion, and the result still owns an independent copy.
template <class Numbers>
Buffer fromNumberRange(const Numbers& input) {
    BufferString out;
    out.reserve(input.size());
    for (double v : input) {
        const auto b = std::isnan(v)
            ? std::uint8_t{0}
            : static_cast<std::uint8_t>(static_cast<std::int64_t>(std::trunc(v)) & 0xff);
        out.push_back(static_cast<char>(b));
    }
    return Buffer(std::move(out));
}

}  // namespace detail

/// `Buffer.from(bytes)`: one byte per array element,
/// `(uint8)(int64)trunc(v)` (Node's `& 0xFF` coercion).
inline Buffer from(const std::vector<double>& input) {
    return detail::fromNumberRange(input);
}

/// `Buffer.from(array)` where the array is a cp3 `Array<number>` handle.
inline Buffer from(const Array<double>& input) {
    if (!input) return Buffer();
    return detail::fromNumberRange(*input);
}

/// `Buffer.from(blob)`: a copy of the blob's bytes (File converts to Blob).
inline Buffer from(const Blob& input) { return from(input.rawBytes()); }

namespace detail {

/// A fresh Buffer owning a copy of `count` bytes at `data` (the shared tail
/// of the ArrayBuffer / typed-array / DataView `from` forms below).
inline Buffer fromCopiedBytes(const std::uint8_t* data, std::size_t count) {
    if (count == 0 || data == nullptr) return Buffer();
    BufferString out;
#if defined(__cpp_lib_string_resize_and_overwrite)
    out.resize_and_overwrite(count, [&](char* dst, std::size_t n) {
        std::memcpy(dst, data, n);
        return n;
    });
#else
    out.assign(count, '\0');
    std::memcpy(out.data(), data, count);
#endif
    return Buffer(std::move(out));
}

}  // namespace detail

/// `Buffer.from(arrayBuffer[, byteOffset[, length]])`: a COPY of the whole
/// buffer, or of the sub-range starting at `byteOffset` (truncated, NaN
/// reads as 0, negatives count from the end, out-of-range clamps — the
/// house `slice`/`subarray` conventions above) with at most `length` bytes
/// (a negative or overflowing length clamps to the remaining range; an
/// omitted length runs to the end). The templates are duck-typed over the
/// JS-compat family's `Ref<ArrayBuffer>` / `Ref<SharedArrayBuffer>` handles
/// (cp3/array_buffer.hpp), so this header never includes that family;
/// codegen instantiates them at the call site.
template <class ArrayBufferT>
Buffer fromArrayBuffer(const Ref<ArrayBufferT>& input) {
    if (!input) return Buffer();
    return detail::fromCopiedBytes(input->data(), input->byteLength());
}

template <class ArrayBufferT>
Buffer fromArrayBuffer(const Ref<ArrayBufferT>& input, double byteOffset) {
    if (!input) return Buffer();
    const std::size_t total = input->byteLength();
    const std::size_t from =
        detail::sliceBegin(byteOffset, static_cast<double>(total));
    return detail::fromCopiedBytes(input->data() + from, total - from);
}

template <class ArrayBufferT>
Buffer fromArrayBuffer(const Ref<ArrayBufferT>& input, double byteOffset,
                       double length) {
    if (!input) return Buffer();
    const std::size_t total = input->byteLength();
    const std::size_t from =
        detail::sliceBegin(byteOffset, static_cast<double>(total));
    const std::size_t remaining = total - from;
    double count = std::isnan(length) ? 0.0 : std::trunc(length);
    if (count < 0.0) count = 0.0;
    if (count > static_cast<double>(remaining)) {
        count = static_cast<double>(remaining);
    }
    return detail::fromCopiedBytes(input->data() + from,
                                   static_cast<std::size_t>(count));
}

/// `Buffer.from(typedArray)`: a COPY of the view's stored bytes — element
/// size × element count starting at the view's `byteOffset` in its backing
/// buffer (one template for every tag; later writes through the view or
/// its buffer do not reach the Buffer). Duck-typed over
/// `Ref<TypedArrayData<Tag>>` (cp3/typed_array.hpp), instantiated by
/// codegen at the call site.
template <class View>
Buffer fromTypedArray(const View& input) {
    if (!input || !input->buffer) return Buffer();
    return detail::fromCopiedBytes(input->buffer->data() + input->byteOffset,
                                   input->byteLength());
}

/// `Buffer.from(dataView)`: a COPY of the viewed byte range
/// (`byteOffset` .. `byteOffset + byteLength`). Duck-typed over
/// `Ref<DataView>` (cp3/data_view.hpp), instantiated by codegen.
template <class View>
Buffer fromDataView(const View& input) {
    if (!input) return Buffer();
    return detail::fromCopiedBytes(input->rawData, input->byteLength);
}

/// `Buffer.from(input, encoding)`: decode/encode under the Node encoding set
/// (`utf8`, `base64`, `base64url`, `hex`, `ascii`, `latin1`/`binary`,
/// `utf16le`/`ucs2`). `base64url` is the RFC 4648 §5 unpadded variant;
/// `base64Url` is accepted as an alias spelling.
inline Buffer from(const std::string& input, const std::string& encoding) {
    if (encoding == "utf8" || encoding == "utf-8") return from(input);
    if (encoding == "hex") return Buffer(detail::hexDecode<detail::BufferString>(input));
    if (encoding == "base64" || encoding == "base64url" || encoding == "base64Url") {
        auto bytes = encoding == "base64"
            ? detail::base64Decode<detail::BufferString>(input)
            : detail::base64UrlDecode<detail::BufferString>(input);
        // Wrapped input can contain arbitrarily much whitespace. Avoid
        // pinning a large decode reservation behind a tiny returned view.
        if (bytes.capacity() > bytes.size() &&
            bytes.capacity() > detail::BufferString{}.capacity())
            return Buffer(detail::BufferString(bytes.data(), bytes.size()));
        return Buffer(std::move(bytes));
    }
    return Buffer(detail::encodeStringToBytes(input, encoding));
}

/// `buf.toString()`: the buffer's bytes as a UTF-8 string.
inline std::string toString(const Buffer& value) { return value.bytes(); }

/// `buf.toString(encoding)`: the Node encoding set (see `from`).
inline std::string toString(const Buffer& value, const std::string& encoding) {
    return detail::decodeBytesToString(value.view(), encoding);
}

/// `Buffer.concat(list[, totalLength])`: a fresh buffer holding the parts in
/// order. A `totalLength` below the summed length truncates; one above
/// zero-pads the tail (both are Node's documented behaviours).
inline Buffer concat(const Array<Buffer>& list) {
    detail::BufferString out;
    if (!list) return Buffer(std::move(out));
    std::size_t total = 0;
    for (const Buffer& part : *list) {
        if (part.view().size() > out.max_size() - total) {
            throw std::length_error("Buffer concatenation is too large");
        }
        total += part.view().size();
    }
    auto fill = [&list](char* dst) {
        std::size_t offset = 0;
        for (const Buffer& part : *list) {
            const std::string_view bytes = part.view();
            if (!bytes.empty()) std::memcpy(dst + offset, bytes.data(), bytes.size());
            offset += bytes.size();
        }
    };
#if defined(__cpp_lib_string_resize_and_overwrite)
    out.resize_and_overwrite(total, [&](char* dst, std::size_t n) {
        fill(dst);
        return n;
    });
#else
    out.resize(total);
    fill(out.data());
#endif
    return Buffer(std::move(out));
}

inline Buffer concat(const Array<Buffer>& list, double totalLength) {
    if (std::isnan(totalLength) || totalLength < 0.0 ||
        totalLength != std::floor(totalLength) || totalLength > detail::kMaxSize) {
        detail::fail("Buffer.concat: totalLength must be a non-negative integer");
    }
    detail::BufferString out;
    out.assign(static_cast<std::size_t>(totalLength), '\0');
    if (!list) return Buffer(std::move(out));
    std::size_t offset = 0;
    for (const Buffer& part : *list) {
        if (offset >= out.size()) break;
        const std::string_view bytes = part.view();
        const std::size_t count = std::min(bytes.size(), out.size() - offset);
        if (count != 0) std::memcpy(out.data() + offset, bytes.data(), count);
        offset += count;
    }
    return Buffer(std::move(out));
}

inline Buffer concat(const std::vector<Buffer>& list) {
    return concat(makeArray<Buffer>(list));
}

/// `Buffer.byteLength(string[, encoding])` / `Buffer.byteLength(buffer)`:
/// the exact `usize`-width length (`u64` at this layer).
inline std::uint64_t byteLength(const Buffer& value) { return value.size(); }
inline std::uint64_t byteLength(const std::string& value) {
    return static_cast<std::uint64_t>(value.size());
}
inline std::uint64_t byteLength(const std::string& value, const std::string& encoding) {
    return static_cast<std::uint64_t>(detail::encodeStringToBytes(value, encoding).size());
}

/// `Buffer.isEncoding(encoding)`: true for the supported encoding names.
inline bool isEncoding(const std::string& encoding) {
    return detail::isEncodingName(encoding);
}

/// `Buffer.isBuffer(value)`: codegen dispatches on the expression's static
/// type, so the generic form is the false answer and the Buffer overload
/// (selected for a Buffer-typed argument) the true one.
template <class T>
bool isBuffer(const T&) { return false; }
inline bool isBuffer(const Buffer&) { return true; }

/// `Buffer.compare(a, b)`: lexicographic byte order (see `Buffer::compare`).
inline int compare(const Buffer& a, const Buffer& b) { return a.compare(b); }

/// `buf[i]` reads for codegen (NaN out of range; see `Buffer::byteAt`).
inline double byteAt(const Buffer& value, double index) { return value.byteAt(index); }

// Integral-index form (mirrors `strings::byteAt<I>`): a signed negative or
// beyond-the-end index is NaN, as in the double form (`Buffer::byteAt`
// above) -- no string-style negative wraparound, and no panic.
template <class I>
    requires (std::is_integral_v<I> && !std::is_same_v<I, bool>)
inline double byteAt(const Buffer& v, I index) {
    if constexpr (std::is_signed_v<I>) {
        if (index < 0) return std::numeric_limits<double>::quiet_NaN();
    }
    if (static_cast<std::make_unsigned_t<I>>(index) >= v.size()) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return static_cast<double>(
        static_cast<unsigned char>(v.nativeReadData()[static_cast<std::size_t>(index)]));
}

/// `buf[i] = v` writes for codegen; returns the assigned value.
inline double bufferIndexWrite(const Buffer& value, double index, double assigned) {
    value.setByte(index, assigned);
    return assigned;
}

// A byte read is a number, even when its subscript is a native integer.
// Keep the integer bounds check and let the ordinary number store handle
// values outside the byte range, including non-finite values.
template <class I>
    requires (std::is_integral_v<I> && !std::is_same_v<I, bool>)
inline double bufferIndexWrite(const Buffer& v, I index, double assigned) {
    if constexpr (std::is_signed_v<I>) {
        if (index < 0) return assigned;
    }
    if (static_cast<std::make_unsigned_t<I>>(index) >= v.view().size()) return assigned;
    if (assigned >= 0.0 && assigned < 256.0) {
        v.nativeWritableData()[static_cast<std::size_t>(index)] =
            static_cast<char>(static_cast<std::uint8_t>(assigned));
    } else {
        v.setByte(static_cast<double>(index), assigned);
    }
    return assigned;
}

// Both-integral form: stores the low byte in range (ignored out of range,
// as `Buffer::setByte`) and returns the assigned value verbatim, not the
// stored byte -- matching the double form above.
template <class I, class V>
    requires (std::is_integral_v<I> && !std::is_same_v<I, bool> &&
              std::is_integral_v<V> && !std::is_same_v<V, bool>)
inline double bufferIndexWrite(const Buffer& v, I index, V value) {
    if constexpr (std::is_signed_v<I>) {
        if (index < 0) return static_cast<double>(value);
    }
    if (static_cast<std::make_unsigned_t<I>>(index) < v.size()) {
        v.nativeWritableData()[static_cast<std::size_t>(index)] =
            static_cast<char>(static_cast<std::uint8_t>(value));
    }
    return static_cast<double>(value);
}

namespace detail {

inline std::size_t concatSize(const Buffer& value) {
    return value.view().size();
}
inline std::size_t concatSize(const std::string& value) { return value.size(); }
inline std::size_t concatSize(const char* value) {
    return value ? std::strlen(value) : 0;
}

inline std::size_t concatSizeChecked(std::size_t total, std::size_t part,
                                    std::size_t maxSize) {
    if (part > maxSize - total) {
        throw std::length_error("Buffer concatenation is too large");
    }
    return total + part;
}

inline void concatCopy(char* dst, std::size_t& offset,
                       const Buffer& value) {
    const std::string_view bytes = value.view();
    if (!bytes.empty()) std::memcpy(dst + offset, bytes.data(), bytes.size());
    offset += bytes.size();
}
inline void concatCopy(char* dst, std::size_t& offset,
                       const std::string& value) {
    if (!value.empty()) std::memcpy(dst + offset, value.data(), value.size());
    offset += value.size();
}
inline void concatCopy(char* dst, std::size_t& offset,
                       const char* value) {
    const std::size_t size = value ? std::strlen(value) : 0;
    if (size != 0) std::memcpy(dst + offset, value, size);
    offset += size;
}

}  // namespace detail

/// Build one Buffer from string/Buffer parts without a `toString` round trip.
/// `Buffer.from(a + b.toString() + c.toString())` lowers here; the result is
/// byte-identical to concatenating the strings and calling `from`.
template <class... Parts>
Buffer fromConcat(const Parts&... parts) {
    detail::BufferString out;
    std::size_t size = 0;
    ((size = detail::concatSizeChecked(size, detail::concatSize(parts),
                                       out.max_size())), ...);
#if defined(__cpp_lib_string_resize_and_overwrite)
    out.resize_and_overwrite(size, [&](char* dst, std::size_t n) {
        std::size_t offset = 0;
        (detail::concatCopy(dst, offset, parts), ...);
        return n;
    });
#else
    out.resize(size);
    std::size_t offset = 0;
    (detail::concatCopy(out.data(), offset, parts), ...);
#endif
    return Buffer(std::move(out));
}

/// `buf.slice(start, end)`: the bytes in [start, end) (JS semantics). The
/// result is a MUTABLE view of the same owner (Node semantics): writes
/// through the slice are visible in the receiver and vice versa.
/// `Buffer.from(buffer)` is the copying alternative.
///
/// The `double` form is the TypeScript project's entry point (fractional
/// indices truncate, NaN means the default); the exact-width form takes the
/// std signed-index width (`isize`/`ptrdiff_t`, canonical `i64`), where
/// negatives count from the end and out-of-range indices clamp, as in JS.
inline Buffer slice(const Buffer& value, double start, double end) {
    const double len = static_cast<double>(value.size());
    const std::size_t from = detail::sliceBegin(start, len);
    const std::size_t to = detail::sliceEnd(end, len);
    if (to <= from) return Buffer();
    return Buffer(value.owner_, value.offset_ + from, to - from);
}

inline Buffer slice(const Buffer& value, std::int64_t start, std::int64_t end) {
    const std::int64_t len = static_cast<std::int64_t>(value.size());
    auto rel = [len](std::int64_t v) {
        if (v < 0) v += len;
        if (v < 0) return std::size_t(0);
        if (v > len) return static_cast<std::size_t>(len);
        return static_cast<std::size_t>(v);
    };
    const std::size_t from = rel(start);
    const std::size_t to = rel(end);
    if (to <= from) return Buffer();
    return Buffer(value.owner_, value.offset_ + from, to - from);
}

/// `buf.slice(start)`: the bytes from `start` to the end.
inline Buffer slice(const Buffer& value, double start) {
    return slice(value, start, static_cast<double>(value.size()));
}

inline Buffer slice(const Buffer& value, std::int64_t start) {
    return slice(value, start, static_cast<std::int64_t>(value.size()));
}

/// `buf.length`: the exact std length width (`usize`/`size_t`, canonical
/// `u64`); codegen casts this to the cp3 `number` only in a TypeScript
/// project.
inline std::uint64_t size(const Buffer& value) { return value.size(); }

/// The bytes as a non-owning view, for std families that consume a Buffer
/// without needing an owning copy (crypto digests).
inline std::string_view view(const Buffer& value) { return value.view(); }

/// The bytes as an owning copy, for callers that need a `std::string`.
inline std::string bytes(const Buffer& value) { return value.bytes(); }

/// `console.log(buf)`: Node's `<Buffer 68 65 6c 6c 6f>` rendering.
inline std::string inspect(const Buffer& value) {
    static const char kDigits[] = "0123456789abcdef";
    const std::string_view data = value.view();
    std::string out = "<Buffer ";
    for (std::size_t i = 0; i < data.size(); ++i) {
        if (i != 0) out += " ";
        const unsigned char b = static_cast<unsigned char>(data[i]);
        out.push_back(kDigits[b >> 4]);
        out.push_back(kDigits[b & 0x0f]);
    }
    out += ">";
    return out;
}

/// Byte-content equality (mutable storage, value comparison).
inline bool operator==(const Buffer& a, const Buffer& b) {
    return a.view() == b.view();
}

inline bool operator!=(const Buffer& a, const Buffer& b) { return !(a == b); }

}  // namespace cp3::runtime::buffer
