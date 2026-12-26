// =============================================================================
// cp3/std/text.hpp - `std/text` `TextEncoder` / `TextDecoder` backing surface.
//
// OWNERSHIP: the std/text family (src/std/text/**). Additive to the
// generated-code ABI (D14): everything is `inline`, header-only, and mirrors
// the STDLIB docs `TextEncoder` / `TextDecoder` surface one-to-one. The
// only compiled dependency is simdutf (vendor/third_party/simdutf): the generated
// program links `libsimdutf.a` for `windows-x64` via the `std/text` native
// row (src/std/text/native.hpp), which also adds its include root. When
// `simdutf.h` is not on the include path the header still compiles and the
// hand-written decode loop below is the sole path.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   import { TextEncoder, TextDecoder } from "std/text";
//   new TextEncoder()              -> ::cp3::runtime::text::TextEncoder()
//   new TextEncoder(encoding)      -> ::cp3::runtime::text::TextEncoder(enc)
//   new TextDecoder()              -> ::cp3::runtime::text::TextDecoder()
//   new TextDecoder(encoding)      -> ::cp3::runtime::text::TextDecoder(enc)
//   enc.encode(text)               -> (enc).encode(text)   (Uint8Array)
//   dec.decode(bytes)              -> (dec).decode(bytes)  (string)
//   enc.encoding / dec.encoding    -> (enc).encoding()     ("utf-8")
//
// The C++ spellings are plain value classes in namespace
// `cp3::runtime::text` (the std/date value-type pattern, not a `Ref` handle):
// both are stateless apart from the validated encoding label.
//
// -----------------------------------------------------------------------------
// SEMANTICS (pinned by tests/areas/errors/cases/stdlib/text)
// -----------------------------------------------------------------------------
//   * Only UTF-8 exists. The encoding label is normalized (ASCII whitespace
//     trimmed, lowercased) and `"utf-8"` / `"utf8"` are accepted; any other
//     label is a catchable cp3 error from the constructor, never a silent
//     fallback to UTF-8. A string-literal label outside the set is rejected
//     at compile time by sema (CP3401, the std/data D47 pattern); a label
//     known only at runtime is validated here instead.
//   * A cp3 string is already a UTF-8 byte string, so `encode` copies the
//     bytes verbatim into a fresh `Uint8Array`: no transcoding, no
//     normalization, no BOM is added.
//   * `decode` validates the byte stream with the simdutf fast path
//     (`simdutf::validate_utf8`, vendored in vendor/third_party/simdutf and linked
//     for `windows-x64` by this module's native row) and returns a valid
//     stream verbatim. A stream simdutf rejects locates its first error
//     (`validate_utf8_with_errors`), copies the valid prefix in bulk, and
//     lets the hand-written decoder below finish the remainder (a build
//     without `simdutf.h` runs that decoder over the whole stream); the
//     hand-written decoder replaces each invalid maximal subpart with
//     U+FFFD (the WHATWG/Unicode substitution rule), including a
//     truncated sequence at the end of
//     input and an encoded surrogate or an out-of-range code point. A
//     leading UTF-8 BOM is stripped before either path runs, matching
//     `TextDecoder`'s default.
//   * `decode` is total: it never throws on malformed bytes. The only
//     catchable error this module raises is the unsupported-encoding error.
//
// The `Uint8Array` is the JS-compat family type
// `::cp3::runtime::TypedArray<::cp3::runtime::Uint8Tag>` (cp3/typed_array.hpp,
// src/language/typed-arrays/sema.cpp). The native row bundles that include tree
// alongside this one, exactly as std/fs bundles std/data for its `Buffer`
// chunk (src/std/fs/native.hpp).
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "cp3/core/error.hpp"
#include "cp3/typed_array.hpp"

// simdutf fast path for `decode` validation. The `std/text` native row
// (src/std/text/native.hpp) adds `vendor/third_party/simdutf/include` and, for
// `windows-x64`, links `libsimdutf.a`; programs importing `std/text` get it
// automatically. `__has_include` keeps this header self-contained when the
// row's include root is absent: the hand-written loop in `decodeUtf8` is
// then the only validator (slower, same results). CP3_TEXT_HAS_SIMDUTF is
// a consumer-visible signal for diagnostics only.
#if defined(__has_include) && __has_include(<simdutf.h>)
#include <simdutf.h>
#define CP3_TEXT_HAS_SIMDUTF 1
#endif

namespace cp3::runtime::text {

/// The cp3 `Uint8Array` value type (the JS-compat typed-array family).
using Uint8Array = ::cp3::runtime::TypedArray<::cp3::runtime::Uint8Tag>;

namespace detail {

/// A catchable cp3 error value (docs/language-spec/07): the generated
/// `catch (e)` binds the boxed message this carries.
[[noreturn]] inline void fail(const std::string& message) {
    throw Thrown::make(message);
}

/// The one supported encoding, as the `encoding` property reports it.
inline constexpr const char* kEncoding = "utf-8";

/// Normalize an encoding label (trim ASCII whitespace, lowercase) and return
/// the canonical `"utf-8"`, or throw a catchable cp3 error. `what` names the
/// constructor for the message (`TextEncoder` / `TextDecoder`).
inline std::string checkedEncoding(const std::string& encoding,
                                   const char* what) {
    // Canonical labels (the overwhelmingly common construction) skip the
    // normalize loop entirely; the result is identical by definition.
    if (encoding == "utf-8" || encoding == "utf8") return kEncoding;
    std::string label;
    label.reserve(encoding.size());
    for (char c : encoding) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' ||
            c == '\v') {
            continue;
        }
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        label.push_back(c);
    }
    if (label == "utf-8" || label == "utf8") return kEncoding;
    fail(std::string(what) + ": unsupported encoding \"" + encoding +
         "\" (only \"utf-8\")");
}

/// The UTF-8 bytes of U+FFFD, the replacement for each invalid maximal
/// subpart.
inline constexpr char kReplacement[] = "\xEF\xBF\xBD";

/// A conservative sequence boundary at or before simdutf's
/// `validate_utf8_with_errors` error position `pos`, never before `lo`.
/// The reported position may land anywhere within the erroneous
/// sequence — on its lead byte, on a bad continuation, or just past a
/// truncated tail — so a bulk copy of the validated prefix must stop
/// early enough that no erroneous byte is included, and the scalar loop
/// re-decodes from there. Scanning back over continuation bytes (at
/// most 4, reaching the lead of a 4-byte sequence ending at `pos`) to
/// the first lead byte guarantees this: bytes before that lead are the
/// validated prefix. The rewind may also step over one preceding valid
/// sequence; the scalar loop then simply re-decodes it verbatim, which
/// is output-identical. An ASCII byte before `pos` is a complete
/// sequence, so `pos` itself is already a boundary there.
inline std::size_t sequenceStart(const std::uint8_t* data, std::size_t lo,
                                 std::size_t pos) {
    for (std::size_t k = 1; k <= 4 && k <= pos - lo; ++k) {
        const std::uint8_t b = data[pos - k];
        if (b < 0x80) break;
        if (b < 0xC0) continue;  // continuation: keep looking for its lead
        return pos - k;
    }
    return pos;
}

/// UTF-8 validation + decode. When the simdutf fast path is available, a
/// stream `simdutf::validate_utf8` accepts is returned verbatim (a cp3
/// string is already UTF-8, so no transcoding is needed). A rejected
/// stream copies its valid prefix in bulk (located with
/// `validate_utf8_with_errors`) and the hand-written loop below finishes
/// the remainder: valid sequences pass through verbatim (flushed in bulk
/// runs, not per sequence) and each invalid maximal subpart is replaced
/// by U+FFFD. The second-byte ranges exclude overlong forms (E0/F0),
/// surrogates (ED) and code points above U+10FFFF (F4); a leading BOM is
/// stripped before either path runs.
inline std::string decodeUtf8(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr || size == 0) return std::string();
    std::size_t i = 0;
    if (size >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) {
        i = 3;
    }
    // `size - i == 0` (BOM-only input) returns empty without calling into
    // simdutf on a zero-length span.
    if (size <= i) return std::string();
    std::string out;
#if defined(CP3_TEXT_HAS_SIMDUTF)
    // Fast path: simdutf scans in SIMD blocks and rejects exactly the
    // streams the scalar loop would otherwise per-byte walk. Valid input
    // returns with a single allocation + memcpy; simdutf offers no
    // UTF-8-to-UTF-8 copy API, so validate-then-copy (two streaming
    // passes) is inherent here. The output is deliberately NOT reserved
    // before this check: reserving first allocates `size` bytes, frees
    // them unused here, and allocates again for the returned string.
    if (simdutf::validate_utf8(reinterpret_cast<const char*>(data + i),
                               size - i)) {
        return std::string(reinterpret_cast<const char*>(data + i), size - i);
    }
    // Invalid input: locate the first error so the valid prefix before it
    // is copied in bulk instead of re-walked. The error position may land
    // inside the erroneous sequence, so rewind it to that sequence's lead
    // byte (see sequenceStart); the scalar loop re-decodes that one
    // maximal subpart, keeping it the single replacement implementation.
    out.reserve(size - i);
    {
        const simdutf::result res = simdutf::validate_utf8_with_errors(
            reinterpret_cast<const char*>(data + i), size - i);
        std::size_t errPos = i + res.count;
        if (errPos > size) errPos = size;
        const std::size_t validEnd = sequenceStart(data, i, errPos);
        out.append(reinterpret_cast<const char*>(data + i), validEnd - i);
        i = validEnd;
    }
#else
    out.reserve(size - i);
#endif
    // Scalar remainder (the sole path without simdutf): [runStart, i) is
    // a validated run not yet copied. It is flushed with one bulk append
    // when an invalid maximal subpart is hit (and once at the end), so a
    // valid stretch costs one memcpy however many sequences it contains.
    // The replacement logic itself (lead ranges, continuation checks,
    // maximal-subpart consumption) is unchanged.
    std::size_t runStart = i;
#if defined(CP3_TEXT_HAS_SIMDUTF)
    // Scalar progress since the last simdutf scan (measured from the
    // first-error position above). After 4 KiB of scalar scanning the
    // remainder is worth re-validating in bulk; the gate also bounds the
    // cost on error-dense input to at most one failed scan per 4 KiB.
    std::size_t lastValidatePos = i;
#endif
    while (i < size) {
#if defined(CP3_TEXT_HAS_SIMDUTF)
        if (i - lastValidatePos >= 4096 && size - i >= 4096) {
            const simdutf::result res = simdutf::validate_utf8_with_errors(
                reinterpret_cast<const char*>(data + i), size - i);
            if (res.error == simdutf::SUCCESS) {
                if (size > runStart) {
                    out.append(reinterpret_cast<const char*>(data + runStart),
                               size - runStart);
                }
                // Mark the run flushed so the final flush below does not
                // append the same suffix a second time.
                runStart = size;
                i = size;
                break;
            }
            std::size_t errPos = i + res.count;
            if (errPos > size) errPos = size;
            const std::size_t validEnd = sequenceStart(data, i, errPos);
            if (validEnd > runStart) {
                out.append(reinterpret_cast<const char*>(data + runStart),
                           validEnd - runStart);
            }
            i = validEnd;
            runStart = i;
            // Measure scalar progress from the error position, not from
            // the (bulk-copied) valid prefix, so error-dense input cannot
            // re-trigger a scan per error. Fall through: the scalar step
            // below decodes the erroneous sequence at i (>= 1 byte).
            lastValidatePos = i;
            if (i >= size) break;  // error at EOF: nothing left to decode
        }
#endif
        const std::uint8_t lead = data[i];
        if (lead < 0x80) {
            // ASCII run: advance over the whole run without copying.
            // Word-at-a-time SWAR scan (a byte >= 0x80 has its high bit
            // set; the all-ASCII test is endian-independent) with a
            // scalar tail. The 8-byte load is via memcpy and only when
            // 8 bytes remain, so it never reads past the input.
            std::size_t runEnd = i + 1;
            while (size - runEnd >= 8) {
                std::uint64_t word;
                std::memcpy(&word, data + runEnd, 8);
                if ((word & 0x8080808080808080ULL) != 0) break;
                runEnd += 8;
            }
            while (runEnd < size && data[runEnd] < 0x80) ++runEnd;
            i = runEnd;
            continue;
        }
        std::size_t length = 0;
        std::uint8_t lo = 0x80;
        std::uint8_t hi = 0xBF;
        if (lead >= 0xC2 && lead <= 0xDF) {
            length = 2;
        } else if (lead == 0xE0) {
            length = 3;
            lo = 0xA0;
        } else if (lead >= 0xE1 && lead <= 0xEC) {
            length = 3;
        } else if (lead == 0xED) {
            length = 3;
            hi = 0x9F;
        } else if (lead == 0xEE || lead == 0xEF) {
            length = 3;
        } else if (lead == 0xF0) {
            length = 4;
            lo = 0x90;
        } else if (lead >= 0xF1 && lead <= 0xF3) {
            length = 4;
        } else if (lead == 0xF4) {
            length = 4;
            hi = 0x8F;
        } else {
            // 0x80..0xC1 and 0xF5..0xFF can never start a sequence.
            if (i > runStart) {
                out.append(reinterpret_cast<const char*>(data + runStart),
                           i - runStart);
            }
            out.append(kReplacement, sizeof(kReplacement) - 1);
            ++i;
            runStart = i;
            continue;
        }
        // Validate the continuation bytes; `consumed` counts the maximal
        // subpart the error covers (the lead byte plus the well-formed
        // continuations before the failure, or the whole truncated tail).
        std::size_t consumed = 1;
        bool valid = true;
        for (std::size_t k = 1; k < length; ++k) {
            if (i + k >= size) {
                valid = false;
                break;
            }
            const std::uint8_t byte = data[i + k];
            const std::uint8_t byteLo = k == 1 ? lo : 0x80;
            const std::uint8_t byteHi = k == 1 ? hi : 0xBF;
            if (byte < byteLo || byte > byteHi) {
                valid = false;
                break;
            }
            ++consumed;
        }
        if (valid) {
            i += length;
        } else {
            if (i > runStart) {
                out.append(reinterpret_cast<const char*>(data + runStart),
                           i - runStart);
            }
            out.append(kReplacement, sizeof(kReplacement) - 1);
            i += consumed;
            runStart = i;
        }
    }
    if (i > runStart) {
        out.append(reinterpret_cast<const char*>(data + runStart),
                   i - runStart);
    }
    return out;
}

}  // namespace detail

// =============================================================================
// TextEncoder
// =============================================================================
/// `new TextEncoder()` / `new TextEncoder(encoding)`. Stateless apart from
/// the validated encoding label; `encode` copies the cp3 string's UTF-8
/// bytes into a fresh `Uint8Array`.
class TextEncoder {
public:
    explicit TextEncoder(std::string encoding = "utf-8")
        : encoding_(detail::checkedEncoding(encoding, "TextEncoder")) {}

    /// The UTF-8 bytes of `text` as a fresh `Uint8Array` (the byte view is
    /// exactly the string's bytes, so `decode(encode(s)) == s`).
    Uint8Array encode(const std::string& text) const {
        // Uninitialized buffer (no zero-fill pass): a cp3 string is
        // already UTF-8 bytes, so encode is a verbatim copy with no
        // transcoding and no replacement path -- the single `memcpy`
        // below writes every byte of the `text.size()`-byte buffer
        // before the view is returned, and an allocation failure
        // discards it unexposed. The view is composed directly
        // (element size 1, so byte length == element count) rather
        // than via `makeTypedArraySized`, which zero-fills.
        auto buffer =
            ::cp3::runtime::makeArrayBufferUninitialized(text.size());
        if (!text.empty()) {
            std::memcpy(buffer->data(), text.data(), text.size());
        }
        return ::cp3::runtime::makeRef<
            ::cp3::runtime::TypedArrayData<::cp3::runtime::Uint8Tag>>(
            buffer, 0, text.size());
    }

    /// The canonical encoding label: always `"utf-8"`.
    std::string encoding() const { return encoding_; }

private:
    std::string encoding_;
};

// =============================================================================
// TextDecoder
// =============================================================================
/// `new TextDecoder()` / `new TextDecoder(encoding)`. `decode` validates the
/// bytes as UTF-8 — simdutf fast path when linked, hand-written fallback
/// otherwise — replacing each invalid maximal subpart with U+FFFD.
class TextDecoder {
public:
    explicit TextDecoder(std::string encoding = "utf-8")
        : encoding_(detail::checkedEncoding(encoding, "TextDecoder")) {}

    /// The text in `bytes`, decoded as UTF-8 with U+FFFD replacement (a
    /// leading BOM is stripped). Never throws on malformed bytes.
    std::string decode(const Uint8Array& bytes) const {
        if (bytes->length == 0) return std::string();
        const std::uint8_t* data =
            bytes->buffer->data() + bytes->byteOffset;
        return detail::decodeUtf8(data, bytes->length);
    }

    /// The canonical encoding label: always `"utf-8"`.
    std::string encoding() const { return encoding_; }

private:
    std::string encoding_;
};

}  // namespace cp3::runtime::text
