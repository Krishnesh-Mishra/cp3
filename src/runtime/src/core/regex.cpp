// =============================================================================
// src/runtime/src/core/regex.cpp - native regex values (PCRE2-backed).
//
// OWNERSHIP: runtime module. Implements cp3/core/regex.hpp. This is the only
// file in the tree that includes pcre2.h; the vendored build it is compiled
// against is pinned in vendor/third_party/MANIFEST.md ("Verified consumer flags"):
// PCRE2 10.49, static 8-bit library. The PCRE2_STATIC and
// PCRE2_CODE_UNIT_WIDTH=8 the header needs come from src/runtime/CMakeLists.txt.
//
// JS parity: see the contract block in cp3/core/regex.hpp. The g/y match state
// (lastIndex) lives in the shared engine, so copies of one Regex value observe
// each other's state exactly like copies of a JS RegExp object.
// =============================================================================
#include "cp3/core/regex.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// Do not include pcre2.h from any other TU: these definitions live in CMake.
#include <pcre2.h>

#include "cp3/core/error.hpp"  // kFailureExitCode

namespace cp3::runtime::regex {

namespace {

// The canonical `.flags` rendering: JS order, one letter per flag the literal
// carried (duplicates are impossible: the lexer already rejected them).
std::string canonicalFlags(const std::string& flags) {
    std::string out;
    for (const char letter : {'d', 'g', 'i', 'm', 's', 'u', 'v', 'y'}) {
        if (flags.find(letter) != std::string::npos) out.push_back(letter);
    }
    return out;
}

}  // namespace

// The immutable compiled pattern, refcounted so several Engines can share
// one pcre2_compile result (Regex::clone, and compile() cache hits; see
// acquireCompiledPattern below). The code object is never mutated after
// compilation -- JIT compilation always runs on a per-Engine copy (see
// matchCode) -- so sharing it changes no match result; the code is freed
// when the last Engine holding it dies. Defined here so PCRE2 types never
// reach cp3/core/regex.hpp (the engine stays behind the pimpl).
struct CompiledPattern {
    pcre2_code* code = nullptr;

    explicit CompiledPattern(pcre2_code* compiled) : code(compiled) {}
    CompiledPattern(const CompiledPattern&) = delete;
    CompiledPattern& operator=(const CompiledPattern&) = delete;

    ~CompiledPattern() {
        if (code != nullptr) pcre2_code_free(code);
    }
};

// The compiled pattern plus the g/y state.
struct Engine {
    std::shared_ptr<CompiledPattern> compiled;
    std::atomic<pcre2_code*> jitCode{nullptr};
    std::atomic<unsigned> matchCount{0};
    std::uint32_t captures = 0;  // number of capture groups (excluding $0)
    bool global = false;         // `g`: stateful left-to-right iteration
    bool sticky = false;         // `y`: every attempt anchored at lastIndex
    std::size_t lastIndex = 0;   // byte offset, like the JS property
    std::string pattern;
    std::string flags;

    Engine() = default;
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    ~Engine() {
        if (auto* optimized = jitCode.load(std::memory_order_relaxed)) pcre2_code_free(optimized);
        // `compiled` is released by member destruction below: the shared
        // code survives as long as any Engine (clone/cache holder) needs it.
    }
};

namespace {

// One match attempt's outcome, offsets only: whether it matched, the byte
// range of the whole match, and -- only when the caller asked for them --
// one (begin, finish) pair per group ([$0, $1, ...]) copied from the ovector
// (PCRE2_UNSET for a group that did not participate). No capture strings are
// materialized here: callers consuming only matched/begin/end (`test`,
// `search`, `replaceScan`, the whole-match scans) pass wantGroups=false and
// allocate nothing; materialization happens only on the exec/split and
// non-global match paths that return the captures (see spanText below).
struct MatchOffsets {
    bool matched = false;
    std::size_t begin = 0;
    std::size_t end = 0;
    std::vector<std::pair<PCRE2_SIZE, PCRE2_SIZE>> groups;
};

// The capture string for one ovector pair: "" for a group that did not
// participate (JS `undefined`; the empty string is the cp3 spelling).
std::string spanText(const std::string& subject,
                     const std::pair<PCRE2_SIZE, PCRE2_SIZE>& span) {
    if (span.first == PCRE2_UNSET || span.second == PCRE2_UNSET) {
        return std::string();
    }
    return subject.substr(static_cast<std::size_t>(span.first),
                          static_cast<std::size_t>(span.second - span.first));
}

// All capture strings ([$0, $1, ...]) for a successful attempt that recorded
// its groups; empty when it did not match.
std::vector<std::string> materializeGroups(
        const std::string& subject, const MatchOffsets& found) {
    std::vector<std::string> values;
    values.reserve(found.groups.size());
    for (const auto& span : found.groups) {
        values.push_back(spanText(subject, span));
    }
    return values;
}

// Per-thread cache of pcre2 match_data, keyed by capture count.
// pcre2_match_data_create_from_pattern sizes the ovector for the pattern's
// capture count, so a match_data created for one pattern serves any pattern
// with the same count, and pcre2_match rewrites the ovector on every attempt
// (we never read it after rc < 0), so it is reusable across attempts. It is
// thread_local -- never shared across threads, since the ovector is scratch
// space -- and freed wholesale when the thread exits. Reuse cannot be
// reentered: no user code runs inside pcre2_match here (null contexts, no
// callouts), so an attempt never nests inside another on the same thread.
struct MatchDataCache {
    std::unordered_map<std::uint32_t, pcre2_match_data*> byCaptures;

    ~MatchDataCache() {
        for (auto& entry : byCaptures) {
            if (entry.second != nullptr) pcre2_match_data_free(entry.second);
        }
    }
};

pcre2_match_data* matchDataFor(std::uint32_t captures, pcre2_code* code) {
    thread_local MatchDataCache cache;
    const auto it = cache.byCaptures.find(captures);
    if (it != cache.byCaptures.end() && it->second != nullptr &&
        pcre2_get_ovector_count(it->second) >= captures + 1) {
        return it->second;
    }
    if (it != cache.byCaptures.end() && it->second != nullptr) {
        // Undersized for this capture count (not expected from
        // create_from_pattern): drop it and recreate below.
        pcre2_match_data_free(it->second);
    }
    pcre2_match_data* data =
        pcre2_match_data_create_from_pattern(code, nullptr);
    cache.byCaptures[captures] = data;
    return data;
}

pcre2_code* matchCode(Engine& engine) {
    if (auto* optimized = engine.jitCode.load(std::memory_order_acquire)) return optimized;

    // Keep cold and one-use patterns on the interpreter. Compile a copy so
    // simultaneous readers can finish matching with the immutable original.
    // matchCount/jitCode are per-Engine even when the compiled pattern is
    // shared (clone/cache), so every Engine reaches JIT on exactly the same
    // schedule as a freshly compiled one did.
    constexpr unsigned kJitAfter = 32;
    if (engine.matchCount.load(std::memory_order_relaxed) >= kJitAfter ||
        engine.matchCount.fetch_add(1, std::memory_order_relaxed) != kJitAfter - 1) {
        return engine.compiled->code;
    }
    auto* optimized = pcre2_code_copy(engine.compiled->code);
    if (!optimized) return engine.compiled->code;
    if (pcre2_jit_compile(optimized, PCRE2_JIT_COMPLETE) != 0) {
        pcre2_code_free(optimized);
        return engine.compiled->code;
    }
    engine.jitCode.store(optimized, std::memory_order_release);
    return optimized;
}

// One match attempt at an explicit byte offset, with no g/y state involved
// (`Regex::split` scans through this). `wantGroups` selects copying the
// per-group ovector pairs into the result; offsets-only callers pass false.
MatchOffsets attemptFrom(Engine& engine, const std::string& subject,
                         std::size_t start, bool wantGroups) {
    MatchOffsets result;
    if (start > subject.size()) return result;
    if (engine.compiled == nullptr || engine.compiled->code == nullptr) {
        return result;
    }
    pcre2_code* code = engine.compiled->code;
    pcre2_match_data* data = matchDataFor(engine.captures, code);
    const auto* input = reinterpret_cast<PCRE2_SPTR>(subject.data());
    int rc = pcre2_match(
        matchCode(engine), input,
        static_cast<PCRE2_SIZE>(subject.size()), static_cast<PCRE2_SIZE>(start),
        0, data, nullptr);
    if (rc == PCRE2_ERROR_JIT_STACKLIMIT) {
        // Retry on the interpreter with the same match_data, exactly as
        // before: pcre2_match rewrites the ovector from scratch and reads
        // nothing back from the failed JIT attempt, so a reused match_data
        // starts the retry clean.
        rc = pcre2_match(
            code, input,
            static_cast<PCRE2_SIZE>(subject.size()),
            static_cast<PCRE2_SIZE>(start), 0, data, nullptr);
    }
    if (rc < 0) {
        // PCRE2_ERROR_NOMATCH (or a bad subject offset): JS "no match".
        return result;
    }
    // The cached match_data's ovector is sized for every capture group, so
    // ovector[2*g .. 2*g+1] is PCRE2_UNSET for a group that did not
    // participate (see spanText for the spelling of that case).
    const PCRE2_SIZE* ovector = pcre2_get_ovector_pointer(data);
    result.matched = true;
    result.begin = static_cast<std::size_t>(ovector[0]);
    result.end = static_cast<std::size_t>(ovector[1]);
    if (wantGroups) {
        result.groups.reserve(engine.captures + 1);
        for (std::uint32_t group = 0; group <= engine.captures; ++group) {
            result.groups.emplace_back(ovector[2 * group],
                                       ovector[2 * group + 1]);
        }
    }
    return result;
}

// One match attempt through the public g/y state. Honors it exactly like
// `RegExp.prototype.exec`: a stateful regex starts at `lastIndex`, advances it
// to the end of the match on success, and resets it to 0 on failure. A plain
// regex always starts at 0 and leaves the state untouched.
//
// The engine is mutable state shared through a `shared_ptr`: a `const Regex`
// still advances it, exactly like `const Ref<T>` elsewhere in the runtime ABI.
MatchOffsets attempt(Engine& engine, const std::string& subject,
                     bool wantGroups) {
    const bool stateful = engine.global || engine.sticky;
    const std::size_t start = stateful ? engine.lastIndex : 0;
    const MatchOffsets result =
        attemptFrom(engine, subject, start, wantGroups);
    if (stateful) engine.lastIndex = result.matched ? result.end : 0;
    return result;
}

// The group count PCRE2 compiled for `code`.
std::uint32_t captureCountOf(const pcre2_code* code) {
    std::uint32_t count = 0;
    pcre2_pattern_info(code, PCRE2_INFO_CAPTURECOUNT, &count);
    return count;
}

// The compiled pattern for (pattern, flags), shared process-wide. Every
// `/pattern/flags` literal evaluation calls Regex::compile, and matchAll
// used to clone by recompiling; both now hit this cache after the first
// compile of a given pattern. The key is the canonical flags plus '\0' plus
// the pattern (canonical flags contain no NUL, so the split stays
// unambiguous for arbitrary pattern bytes); the compile options derive
// solely from the canonical flag set, so a hit is the code a fresh
// pcre2_compile would have produced. Sharing is invisible to callers: each
// Regex::compile/clone still builds a fresh Engine with its own lastIndex,
// matchCount and JIT copy, so fresh values stay independent and reach JIT
// on the same schedule as before. Entries are retained for the process
// lifetime (destroyed with the map at exit) -- bounded in practice by the
// distinct patterns the program compiles (source literals, matchAll clones
// of existing values, route patterns). A rejected pattern exits exactly as
// the uncached compile did and never enters the cache.
std::shared_ptr<CompiledPattern> acquireCompiledPattern(
        const std::string& pattern, const std::string& flags,
        std::uint32_t options) {
    std::string key = canonicalFlags(flags);
    key.push_back('\0');
    key += pattern;

    static std::mutex mutex;
    static std::unordered_map<std::string, std::shared_ptr<CompiledPattern>>
        cache;
    {
        std::lock_guard<std::mutex> lock(mutex);
        const auto it = cache.find(key);
        if (it != cache.end()) return it->second;
    }

    int errorCode = 0;
    PCRE2_SIZE errorOffset = 0;
    pcre2_code* code = pcre2_compile(
        reinterpret_cast<PCRE2_SPTR>(pattern.data()),
        static_cast<PCRE2_SIZE>(pattern.size()), options, &errorCode,
        &errorOffset, nullptr);
    if (code == nullptr) {
        // JS throws a SyntaxError when the literal is evaluated; M1 has no
        // Error value to throw, so this is a fatal runtime error (the
        // documented shape of a runtime failure, cp3/core/error.hpp).
        PCRE2_UCHAR message[256];
        pcre2_get_error_message(errorCode, message, sizeof(message));
        std::fprintf(stderr,
                     "cp3: error: invalid regular expression /%s/%s: %s\n",
                     pattern.c_str(), flags.c_str(),
                     reinterpret_cast<const char*>(message));
        std::fflush(stderr);
        std::exit(kFailureExitCode);
    }

    auto holder = std::make_shared<CompiledPattern>(code);
    std::lock_guard<std::mutex> lock(mutex);
    // A racing compile may have won; its holder is the shared one and the
    // duplicate above is freed as `holder` goes out of scope.
    return cache.emplace(key, holder).first->second;
}

}  // namespace

Regex Regex::compile(const std::string& pattern, const std::string& flags) {
    auto engine = std::make_shared<Engine>();
    engine->pattern = pattern;
    engine->global = flags.find('g') != std::string::npos;
    engine->sticky = flags.find('y') != std::string::npos;

    std::uint32_t options = 0;
    if (flags.find('i') != std::string::npos) options |= PCRE2_CASELESS;
    if (flags.find('m') != std::string::npos) options |= PCRE2_MULTILINE;
    if (flags.find('s') != std::string::npos) options |= PCRE2_DOTALL;
    // `u`/`v`: UTF-8 mode only, WITHOUT PCRE2_UCP, so `\w`/`\d` stay ASCII
    // like JS (PCRE2's UCP classes would match more than the spec does).
    if (flags.find('u') != std::string::npos ||
        flags.find('v') != std::string::npos) {
        options |= PCRE2_UTF;
    }
    // `y`: every attempt is anchored at its start offset (JS sticky).
    if (engine->sticky) options |= PCRE2_ANCHORED;

    // The compiled pattern may be shared with other Engines (cache hit);
    // this Engine's own state starts fresh either way.
    engine->compiled = acquireCompiledPattern(pattern, flags, options);
    engine->captures = captureCountOf(engine->compiled->code);
    engine->flags = canonicalFlags(flags);

    Regex value;
    value.engine_ = std::move(engine);
    return value;
}

Regex Regex::clone() const {
    Regex value;
    if (engine_ == nullptr) return value;
    auto engine = std::make_shared<Engine>();
    engine->compiled = engine_->compiled;
    engine->captures = engine_->captures;
    engine->global = engine_->global;
    engine->sticky = engine_->sticky;
    engine->pattern = engine_->pattern;
    engine->flags = engine_->flags;
    // lastIndex/matchCount/jitCode deliberately start fresh, exactly as a
    // recompile via compile(source(), flags()) would leave them.
    value.engine_ = std::move(engine);
    return value;
}

bool Regex::test(const std::string& subject) const {
    if (engine_ == nullptr) return false;
    return attempt(*engine_, subject, false).matched;
}

Array<std::string> Regex::exec(const std::string& subject) const {
    if (engine_ == nullptr) return makeArray<std::string>();
    return makeArray<std::string>(
        materializeGroups(subject, attempt(*engine_, subject, true)));
}

namespace {

template <typename Visit>
void scanGlobalMatches(Engine& engine, const std::string& subject, Visit visit) {
    // Global: every whole match (groups excluded), iterated from 0 like
    // String.prototype.match, and lastIndex is left at 0 afterwards. An empty
    // match advances one byte (JS's AdvanceStringIndex), so always progress.
    // Only whole matches are consumed here, so groups are never recorded.
    engine.lastIndex = 0;
    while (engine.lastIndex <= subject.size()) {
        const std::size_t start = engine.lastIndex;
        const MatchOffsets found = attempt(engine, subject, false);
        if (!found.matched) break;
        visit(found);
        if (found.end > start) continue;
        if (start >= subject.size()) break;
        engine.lastIndex = start + 1;
    }
    engine.lastIndex = 0;
}

}  // namespace

Array<std::string> Regex::match(const std::string& subject) const {
    if (!engine_ || !engine_->global) return exec(subject);
    std::vector<std::string> out;
    scanGlobalMatches(*engine_, subject, [&](const MatchOffsets& found) {
        out.push_back(subject.substr(found.begin, found.end - found.begin));
    });
    return makeArray<std::string>(std::move(out));
}

std::size_t Regex::execLength(const std::string& subject) const {
    if (!engine_ || !attempt(*engine_, subject, false).matched) return 0;
    // Even an unmatched optional group occupies a slot in exec's result.
    return std::size_t{1} + engine_->captures;
}

namespace {

// Shift-And for counting fixed-width byte alternatives. One bit per
// position, with a fresh start bit for each alternative. Equal widths
// guarantee that the first ending match is also the first starting one.
// PCRE2 still compiles and validates the original pattern.
std::optional<std::size_t> fixedAlternativeCount(const Engine& engine,
                                                 const std::string& subject) {
    const auto& pattern = engine.pattern;
    if (subject.size() < 4096 || engine.flags != "g" || pattern.size() > 256 ||
        pattern.find('|') == std::string::npos) return std::nullopt;

    // PCRE2 already skips sparse candidates and single starting bytes
    // efficiently. Check its bitmap before setting up any per-byte masks.
    // This sample only selects the algorithm, never the matching result.
    PCRE2_SPTR bitmap = nullptr;
    if (pcre2_pattern_info(engine.compiled->code, PCRE2_INFO_FIRSTBITMAP, &bitmap) != 0 ||
        !bitmap) return std::nullopt;
    unsigned candidates = 0;
    // A prefix can be unrepresentative in a multi-record subject. Sample
    // a short contiguous span in each quarter, without scanning all bytes.
    constexpr unsigned minCandidates = 16;  // At least a quarter of 64 sampled bytes.
    for (std::size_t region = 0; region < 4 && candidates < minCandidates; ++region) {
        const auto offset = region * (subject.size() / 4);
        for (std::size_t i = 0; i < 16; ++i) {
            const auto c = static_cast<unsigned char>(subject[offset + i]);
            candidates += (bitmap[c >> 3] >> (c & 7)) & 1;
        }
    }
    if (candidates < minCandidates) return std::nullopt;

    const auto literal = [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_' || c == ' ';
    };
    std::array<std::uint64_t, 256> accept{};
    std::uint64_t starts = 0, ends = 0, bit = 1;
    std::size_t width = 0, length = 0;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const auto c = static_cast<unsigned char>(pattern[i]);
        if (c == '|') {
            if (!length || (width && width != length)) return std::nullopt;
            width = length;
            length = 0;
            continue;
        }
        if (!bit) return std::nullopt;
        if (!length) starts |= bit;
        if (literal(c)) {
            accept[c] |= bit;
        } else if (c == '[') {
            const auto first = ++i;
            for (; i < pattern.size() && pattern[i] != ']'; ++i) {
                const auto member = static_cast<unsigned char>(pattern[i]);
                if (!literal(member)) return std::nullopt;
                accept[member] |= bit;
            }
            if (i == first || i == pattern.size()) return std::nullopt;
        } else {
            return std::nullopt;
        }
        ++length;
        if (i + 1 == pattern.size() || pattern[i + 1] == '|') ends |= bit;
        bit <<= 1;
    }
    if (!width || width != length) return std::nullopt;

    std::uint64_t active = 0;
    std::size_t count = 0;
    for (unsigned char c : subject) {
        active = ((active << 1) | starts) & accept[c];
        if ((active & ends) != 0) {
            ++count;
            active = 0;  // Global matches do not overlap.
        }
    }
    return count;
}

}  // namespace

std::size_t Regex::matchLength(const std::string& subject) const {
    if (!engine_ || !engine_->global) return execLength(subject);
    if (auto count = fixedAlternativeCount(*engine_, subject)) {
        engine_->lastIndex = 0;
        return *count;
    }
    std::size_t count = 0;
    scanGlobalMatches(*engine_, subject, [&](const MatchOffsets&) { ++count; });
    return count;
}

// `s.search(r)`: JS String.prototype.search clones the regexp, sets its
// lastIndex to 0 and execs the clone - so the `g` flag does not matter,
// the shared g/y state is neither read nor written, and a sticky regex
// is anchored at 0 (PCRE2_ANCHORED was compiled in for `y`). The PCRE2
// begin offset is a UTF-8 byte offset; convert it to the code-point unit
// `strings::indexOf` reports, so `s.search(/x/)` and `s.indexOf("x")`
// agree on multi-byte text.
double Regex::search(const std::string& subject) const {
    if (engine_ == nullptr) return -1.0;
    const MatchOffsets found = attemptFrom(*engine_, subject, 0, false);
    if (!found.matched) return -1.0;
    std::size_t index = 0;
    for (std::size_t i = 0; i < found.begin; ++i) {
        if ((static_cast<unsigned char>(subject[i]) & 0xC0u) != 0x80u) {
            ++index;
        }
    }
    return static_cast<double>(index);
}

// `s.match(r)`: the String.prototype.match lowering (see the header for
// the CP3 adaptation). No match is a null Array handle (cp3 `null`),
// never the empty array `RegExp.prototype.match` returns.
std::optional<Array<std::string>> Regex::matchString(const std::string& subject) const {
    if (engine_ == nullptr) return std::nullopt;
    if (!engine_->global) {
        // One RegExpExec (a sticky regex still reads/updates lastIndex),
        // reduced to the whole match only: no groups, no index.
        const MatchOffsets found = attempt(*engine_, subject, false);
        if (!found.matched) return std::nullopt;
        return makeArray<std::string>(std::vector<std::string>{
            subject.substr(found.begin, found.end - found.begin)});
    }
    // Global: a fresh left-to-right scan from 0 (the g/y state is left
    // at 0, like String.prototype.match); an empty match advances one
    // byte so the scan always progresses.
    std::vector<std::string> out;
    for (std::size_t pos = 0; pos <= subject.size();) {
        const MatchOffsets found = attemptFrom(*engine_, subject, pos, false);
        if (!found.matched) break;
        out.push_back(subject.substr(found.begin, found.end - found.begin));
        pos = found.end == pos ? pos + 1 : found.end;
    }
    if (out.empty()) return std::nullopt;
    return makeArray<std::string>(std::move(out));
}

// `s.split(r)`: the spec's separator algorithm, run as a fresh left-to-right
// scan (g/y state untouched). `piece` is the start of the substring not yet
// emitted; an empty match at that exact byte advances one byte with nothing
// emitted (the spec's AdvanceStringIndex), which is what makes "ab".split(/(?:)/)
// ["a", "b"] and not ["", "a", "b"].
Array<std::string> Regex::split(const std::string& subject) const {
    std::vector<std::string> out;
    if (engine_ == nullptr) {
        out.push_back(subject);
        return makeArray<std::string>(std::move(out));
    }
    // The spec's empty-subject early return: "" splits to [] when the pattern
    // matches at 0, and to [""] when it does not.
    if (subject.empty()) {
        if (!attemptFrom(*engine_, subject, 0, false).matched) {
            out.push_back(std::string());
        }
        return makeArray<std::string>(std::move(out));
    }
    std::size_t piece = 0;
    std::size_t pos = 0;
    while (pos < subject.size()) {
        const MatchOffsets found = attemptFrom(*engine_, subject, pos, true);
        if (!found.matched) {
            // An unanchored search exhausts every later position, so a
            // non-sticky pattern is done; a sticky one (PCRE2_ANCHORED) still
            // has to try the next byte, exactly like the spec's per-position
            // sticky clone.
            if (engine_->sticky) {
                ++pos;
                continue;
            }
            break;
        }
        if (found.end == piece) {
            // The spec's AdvanceStringIndex: a match that would emit an empty
            // piece at the pending offset advances instead (this is what keeps
            // "ab".split(/(?:)/) ["a", "b"]).
            ++pos;
            continue;
        }
        out.push_back(subject.substr(piece, found.begin - piece));
        // JS inserts every capture group into the result; a group that did not
        // participate is "" here (the M1 spelling of undefined).
        for (std::size_t group = 1; group < found.groups.size(); ++group) {
            out.push_back(spanText(subject, found.groups[group]));
        }
        piece = found.end;
        pos = found.end;
    }
    out.push_back(subject.substr(piece));
    return makeArray<std::string>(std::move(out));
}

// The `replace`/`replaceAll(r)` scan, mirroring `split`'s left-to-right
// walk: an empty match advances one byte (never re-replaces), the g/y state
// is untouched, and the replacement text is spliced in literally. A fresh
// scan from 0 matches the `split()` precedent; `stopAfterFirst` implements
// `replace`'s one-shot behavior for non-global regexes; `requireGlobal` is
// `replaceAll`'s JS `TypeError` for non-global regexes (cp3 fatally reports
// it, like matchAll).
std::string replaceScan(const std::string& subject,
                        Engine& engine,
                        const std::string& replacement,
                        bool stopAfterFirst,
                        bool requireGlobal) {
    if (engine.compiled == nullptr || engine.compiled->code == nullptr) {
        return subject;
    }
    if (requireGlobal && !engine.global) {
        std::fputs("cp3c: String.prototype.replaceAll requires a global "
                   "regular expression\n", stderr);
        std::fflush(stderr);
        std::exit(1);
    }
    const bool single = stopAfterFirst && !engine.global;
    std::string out;
    // Capacity hint only: the output is at least the untouched subject
    // minus matched spans plus replacements, so reserving the subject size
    // avoids the early growth steps without changing the result.
    out.reserve(subject.size());
    std::size_t piece = 0;
    for (std::size_t pos = 0; pos <= subject.size();) {
        const MatchOffsets found = attemptFrom(engine, subject, pos, false);
        if (!found.matched) {
            if (engine.sticky) {
                ++pos;
                continue;
            }
            break;
        }
        out.append(subject, piece, found.begin - piece);
        out.append(replacement);
        piece = found.end;
        if (single) break;
        // An empty match must advance one byte so the same zero-width match
        // cannot be replaced forever (JS's AdvanceStringIndex).
        pos = found.end == pos ? pos + 1 : found.end;
    }
    out.append(subject, piece, std::string::npos);
    return out;
}

std::string Regex::replace(const std::string& subject,
                           const std::string& replacement) const {
    if (engine_ == nullptr) return subject;
    return replaceScan(subject, *engine_, replacement, true, false);
}

std::string Regex::replaceAll(const std::string& subject,
                              const std::string& replacement) const {
    if (engine_ == nullptr) return subject;
    return replaceScan(subject, *engine_, replacement, false, true);
}

std::string Regex::source() const {
    return engine_ == nullptr ? std::string() : engine_->pattern;
}

std::string Regex::flags() const {
    return engine_ == nullptr ? std::string() : engine_->flags;
}

}  // namespace cp3::runtime::regex
