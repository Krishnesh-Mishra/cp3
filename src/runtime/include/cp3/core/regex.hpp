// =============================================================================
// cp3/core/regex.hpp - native regex literals (core language, no import).
//
// OWNERSHIP: runtime module. This header is part of the generated-code ABI.
//
// DECISIONS D48: `/pattern/flags` is core language; the documented surface is
// `.test(s)`, `.match(s)`, `.exec(s)` plus the `.source` / `.flags` reads, and
// the string-side `s.split(r)` lowering (`Regex::split`).
// The engine is PCRE2 (docs/cli-tooling/03 - chosen for JS feature parity:
// lookarounds, backreferences; not std::regex, not RE2), vendored as a pinned
// static archive (vendor/third_party/pcre2, MANIFEST "Verified consumer flags"). The
// engine itself stays behind a pimpl so generated code (and this header) never
// includes pcre2.h; only src/runtime/src/core/regex.cpp does.
//
// -----------------------------------------------------------------------------
// JS-PARITY CONTRACT (the shape the corpus pins; deviations are deliberate and
// recorded in the wave report)
// -----------------------------------------------------------------------------
//   * `.test(s)` -> boolean; `.match(s)` / `.exec(s)` -> `string[]`.
//   * A no-match result is the EMPTY array, not JS `null`: M1 cannot spell
//     `string[] | null` (classifyNullishUnion covers primitives only), and the
//     brief prefers a pinned honest shape over an unpinnable union.
//   * Single-match results are [full, group1, ...]; a group that did not
//     participate is `""` (JS uses `undefined`; `undefined` is not an element
//     of `string[]`).
//   * With `g`, `.match(s)` returns all whole matches (no groups), like JS
//     String.prototype.match; without `g` it returns one [full, ...groups].
//   * `g` / `y` regexes carry `lastIndex` state exactly like JS RegExp objects:
//     `.test`/`.exec` advance it on a match and reset it on a failure; a fresh
//     literal evaluates to a fresh object (shared on assignment, like JS).
//     The value is NOT exposed as a `.lastIndex` property in M1 (reading and
//     writing it are not part of the documented D48 surface).
//   * Offsets are UTF-8 BYTE offsets, not UTF-16 code units (cp3 strings are
//     byte strings, D63). ASCII behavior is identical to JS; non-ASCII `.` /
//     offset behavior is a documented deviation, unpinned by the corpus.
//   * String-side `.search(s)` / `.matchString(s)` (below) are the
//     `String.prototype.search` / `String.prototype.match` lowerings: the
//     first knows no `g`/`lastIndex`; the second returns CP3 `null`
//     (a null `Array` handle) on no match, with no groups/`index`.
//   * Flags: `i` -> caseless, `m` -> multiline, `s` -> dotall, `u`/`v` -> UTF
//     (v treated as u), `g` -> stateful iteration, `y` -> anchored at
//     lastIndex, `d` -> accepted and ignored (no indices are exposed here).
//     `.flags` renders the canonical JS order `dgimsuvy`.
// =============================================================================
#pragma once

#include <memory>
#include <string>

#include "cp3/core/value.hpp"  // Array<E> (the string[] result spelling)

namespace cp3::runtime::regex {

// The compiled-pattern handle. Defined in regex.cpp; PCRE2 types never cross
// this header.
struct Engine;

// A cp3 regex value. Copyable and const-functor-like: copies share one engine
// (JS reference semantics), and the `g`/`y` match state lives in the engine,
// so a `const` binding can still advance its lastIndex through the handle
// (exactly like a `const Ref<T>` in the rest of the runtime ABI).
class Regex {
public:
    Regex() = default;
    Regex(const Regex&) = default;
    Regex& operator=(const Regex&) = default;
    Regex(Regex&&) noexcept = default;
    Regex& operator=(Regex&&) noexcept = default;

    // The lowering of a `/pattern/flags` literal. A pattern PCRE2 rejects
    // terminates the program with a clear message (JS raises SyntaxError when
    // the literal is evaluated; M1 has no CompileError value to throw).
    static Regex compile(const std::string& pattern, const std::string& flags);

    // A fresh RegExp value with the same source/flags and compiled pattern
    // but independent g/y state (`lastIndex` starts at 0) -- exactly the
    // value `compile(source(), flags())` would produce, except the immutable
    // compiled pattern is shared with this value instead of recompiled.
    // This is the clone `String.prototype.matchAll` scans on, so the
    // original's `lastIndex` is undisturbed. A default-constructed value
    // clones to a default-constructed value.
    Regex clone() const;

    // The documented D48 instance surface.
    bool test(const std::string& subject) const;
    Array<std::string> match(const std::string& subject) const;
    Array<std::string> exec(const std::string& subject) const;
    // Direct result-length reads still consume the same matches and g/y state.
    std::size_t matchLength(const std::string& subject) const;
    std::size_t execLength(const std::string& subject) const;

    // `s.replace(r)` / `s.replaceAll(r)`: a fresh left-to-right scan like
    // `split()`; the g flag decides replace-vs-replaceAll for `replace`, and
    // `replaceAll` requires it (JS `TypeError` otherwise; cp3 terminates with
    // the same guidance as matchAll). Replacement text is LITERAL (no
    // `$`-substitution — matching the string-search form). The g/y state is
    // neither read nor written.
    std::string replace(const std::string& subject,
                        const std::string& replacement) const;
    std::string replaceAll(const std::string& subject,
                           const std::string& replacement) const;

    // `s.split(r)`, the string-side lowering of a regex separator (the
    // day-2 docs example and the stdlib/string_split_regex corpus case): the
    // substrings between matches, with every participating capture group
    // inserted (a group that did not participate is "", the M1 spelling of
    // undefined). A subject with no match yields [subject]; an empty match
    // advances one byte; the g/y state is neither read nor written.
    Array<std::string> split(const std::string& subject) const;

    // `s.search(r)`: the code-point index of the first match, or -1.
    // The unit matches `strings::indexOf` (code points, not UTF-8 bytes
    // and not JS UTF-16 units); the PCRE2 byte offset is converted here.
    // Like JS, the `g` flag is ignored and no `lastIndex` state is read
    // or written: the scan always starts at 0 (a sticky `y` regex stays
    // anchored at 0, as compiled). The result is a plain `double` (the
    // sema return type is `number`, the `charCodeAt` precedent).
    double search(const std::string& subject) const;

    // `s.match(r)`: the String.prototype.match shape, CP3-adapted -
    // a global regex yields every whole match, a non-global one yields
    // `[wholeMatch]`, and no match yields `null`, spelled `std::nullopt`
    // (the `string[] | null` union's storage is `std::optional<Array<...>>`,
    // so a null Array handle inside an engaged optional would not compare
    // equal to `null`).
    // DIVERGENCE from JS (documented): a non-global result carries no
    // capture groups and no `index`/`groups` properties - CP3 arrays
    // have nowhere to put them. (The reversed `RegExp.prototype.match`
    // above keeps its own [full, group1, ...] shape.) A sticky `y`
    // non-global regex honors `lastIndex` like one RegExpExec; a global
    // scan always runs fresh from 0 and leaves `lastIndex` at 0.
    std::optional<Array<std::string>> matchString(const std::string& subject) const;

    // `.source` / `.flags`: the literal text as written and its canonical
    // flag order. Both are `""` on a default-constructed value.
    std::string source() const;
    std::string flags() const;

private:
    std::shared_ptr<Engine> engine_;
};

// Printing: `console.log(r)` / `${r}` reach the generated helper's `cp3_ts`
// overload set through ADL; JS renders a regex value as `/pattern/flags`.
inline std::string cp3_ts(const Regex& r) {
    return "/" + r.source() + "/" + r.flags();
}

// Truthiness: every regex value is an object, and objects are truthy in JS.
inline bool cp3_truthy(const Regex&) { return true; }

}  // namespace cp3::runtime::regex
