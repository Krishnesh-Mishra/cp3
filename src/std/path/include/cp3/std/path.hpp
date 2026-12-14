// =============================================================================
// cp3/std/path.hpp - `path` (std/path) backing: Node-style path utilities.
//
// OWNERSHIP: the std/path family (src/std/path/**). Additive to the generated-code
// ABI (D14): all functions are `inline`, header-only.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   `path.<fn>(args)` -> `::cp3::runtime::path::<fn>(args)`; `path.sep` lowers
//   to `std::string(::cp3::runtime::path::kSep)`.
//
// -----------------------------------------------------------------------------
// SEMANTICS
// -----------------------------------------------------------------------------
//   * Both `/` and `\` are separators on Windows (Node win32 behavior); on
//     POSIX only `/`.
//   * `basename` strips a trailing `ext` only when the base is longer than the
//     extension (Node: basename(".txt", ".txt") == ".txt").
//   * `extname("archive.tar.gz") == ".gz"`; a leading dot never starts an
//     extension (Node).
//   * `isAbsolute("/foo")` is true on Windows too (Node win32 accepts a
//     root-relative slash).
//   * `normalize`/`resolve` are a faithful-enough approximation for the pinned
//     corpus (join/compile-only cases); drive-relative Windows forms ("C:foo")
//     are treated as ordinary segments.
// =============================================================================
#pragma once

#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace cp3::runtime::path {

#if defined(_WIN32)
inline constexpr const char* kSep = "\\";
#else
inline constexpr const char* kSep = "/";
#endif

namespace detail {

inline bool isSepChar(char c) {
#if defined(_WIN32)
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

inline char sepChar() { return kSep[0]; }

inline bool isDriveLetter(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

}  // namespace detail

// --- queries -------------------------------------------------------------------

inline bool isAbsolute(const std::string& p) {
    if (p.empty()) return false;
    if (detail::isSepChar(p[0])) return true;
#if defined(_WIN32)
    if (p.size() >= 2 && detail::isDriveLetter(p[0]) && p[1] == ':') return true;
#endif
    return false;
}

// --- components ------------------------------------------------------------------

inline std::string basename(const std::string& p, const std::string& ext = "") {
    std::size_t end = p.size();
    while (end > 0 && detail::isSepChar(p[end - 1])) --end;
    if (end == 0) return std::string();
    std::size_t start = end;
    while (start > 0 && !detail::isSepChar(p[start - 1])) --start;
    std::string base = p.substr(start, end - start);
    if (!ext.empty() && base.size() > ext.size() &&
        base.compare(base.size() - ext.size(), ext.size(), ext) == 0) {
        base.resize(base.size() - ext.size());
    }
    return base;
}

inline std::string dirname(const std::string& p) {
    std::size_t end = p.size();
    while (end > 0 && detail::isSepChar(p[end - 1])) --end;
    std::size_t pos = end;
    while (pos > 0 && !detail::isSepChar(p[pos - 1])) --pos;
    if (pos == 0) return std::string(".");
    std::size_t cut = pos;
    while (cut > 1 && detail::isSepChar(p[cut - 1])) --cut;
    return p.substr(0, cut);
}

inline std::string extname(const std::string& p) {
    std::size_t end = p.size();
    while (end > 0 && detail::isSepChar(p[end - 1])) --end;
    if (end == 0) return std::string();
    std::size_t start = end;
    while (start > 0 && !detail::isSepChar(p[start - 1])) --start;
    const std::size_t len = end - start;
    if (len == 1 && p[start] == '.') return std::string();
    if (len == 2 && p[start] == '.' && p[start + 1] == '.') return std::string();
    for (std::size_t i = end; i > start + 1;) {
        --i;
        if (p[i] == '.') return p.substr(i, end - i);
    }
    return std::string();
}

// --- normalization -----------------------------------------------------------------

inline std::string normalize(const std::string& p) {
    if (p.empty()) return std::string(".");
    std::size_t at = 0;
#if defined(_WIN32)
    if (p.size() >= 2 && detail::isDriveLetter(p[0]) && p[1] == ':') {
        at = 2;
    }
#endif
    const std::size_t preLen = at;
    const bool rooted = at < p.size() && detail::isSepChar(p[at]);

    // Fast path: `p` is already in slow-path output form, so return it
    // unchanged. The conditions mirror the slow path exactly: a drive
    // prefix is always followed by a separator in the output; separators
    // are single `sepChar`s (Windows: no '/' anywhere); no trailing
    // separator (a lone rooted separator excepted); no "." segments;
    // ".." only as a leading run of an unrooted, prefix-less path (the
    // only case the stack algorithm keeps them verbatim).
    bool fast = preLen == 0 || rooted;
#if defined(_WIN32)
    if (fast && p.find('/') != std::string::npos) fast = false;
#endif
    if (fast) {
        std::size_t i = at;
        if (rooted) {
            if (at + 1 < p.size() && detail::isSepChar(p[at + 1])) fast = false;
            i = at + 1;
        }
        bool leadingDotDot = !rooted && preLen == 0;
        while (fast && i < p.size()) {
            const std::size_t segStart = i;
            while (i < p.size() && !detail::isSepChar(p[i])) ++i;
            const std::size_t segLen = i - segStart;
            if (segLen == 0) { fast = false; break; }
            const std::string_view seg(p.data() + segStart, segLen);
            if (seg == ".") { fast = false; break; }
            if (seg == "..") {
                if (!leadingDotDot) { fast = false; break; }
            } else {
                leadingDotDot = false;
            }
            if (i < p.size()) {
                if (i + 1 == p.size()) { fast = false; break; }
                ++i;
            }
        }
    }
    if (fast) return p;

    // Slow path: stack of segment views into `p` (small inline array,
    // vector spillover past 16), replicating the original algorithm.
    constexpr std::size_t kInlineSegs = 16;
    std::string_view smallStack[kInlineSegs];
    std::vector<std::string_view> bigStack;
    std::size_t stackSize = 0;
    auto stackAt = [&](std::size_t idx) -> std::string_view {
        return bigStack.empty() ? smallStack[idx] : bigStack[idx];
    };
    auto stackPush = [&](std::string_view seg) {
        if (!bigStack.empty()) {
            bigStack.push_back(seg);
        } else if (stackSize < kInlineSegs) {
            smallStack[stackSize] = seg;
        } else {
            bigStack.assign(smallStack, smallStack + kInlineSegs);
            bigStack.push_back(seg);
        }
        ++stackSize;
    };
    auto stackPop = [&]() {
        if (!bigStack.empty()) bigStack.pop_back();
        --stackSize;
    };

    std::size_t i = at;
    while (i < p.size()) {
        while (i < p.size() && detail::isSepChar(p[i])) ++i;
        if (i >= p.size()) break;
        const std::size_t segStart = i;
        while (i < p.size() && !detail::isSepChar(p[i])) ++i;
        const std::string_view seg(p.data() + segStart, i - segStart);
        if (seg == ".") continue;
        if (seg == "..") {
            if (stackSize > 0 && stackAt(stackSize - 1) != "..") {
                stackPop();
            } else if (!rooted && preLen == 0) {
                stackPush(seg);
            }
            continue;
        }
        stackPush(seg);
    }

    std::string out;
    out.reserve(p.size());
    out.append(std::string_view(p.data(), preLen));
    if (rooted || preLen != 0) out.push_back(detail::sepChar());
    for (std::size_t k = 0; k < stackSize; ++k) {
        if (k != 0) out.push_back(detail::sepChar());
        out.append(stackAt(k));
    }
    if (out.empty()) return std::string(".");
    return out;
}

// --- composition -------------------------------------------------------------------

inline std::string joinParts(std::initializer_list<std::string_view> parts) {
    std::size_t total = 0;
    std::size_t count = 0;
    for (const std::string_view part : parts) {
        if (!part.empty()) {
            total += part.size();
            ++count;
        }
    }
    if (count == 0) return std::string(".");
    std::string joined;
    joined.reserve(total + count - 1);
    bool first = true;
    for (const std::string_view part : parts) {
        if (part.empty()) continue;
        if (!first) joined.push_back(detail::sepChar());
        joined.append(part);
        first = false;
    }
    return normalize(joined);
}

inline std::string resolveParts(std::initializer_list<std::string> parts) {
    std::string out;
    for (const std::string& part : parts) {
        if (part.empty()) continue;
        if (isAbsolute(part)) {
            out = part;
        } else if (out.empty()) {
            out = part;
        } else {
            out = joinParts({out, part});
        }
    }
    std::error_code ec;
    const std::string cwd = std::filesystem::current_path(ec).string();
    if (out.empty()) {
        out = ec ? std::string(".") : cwd;
    } else if (!isAbsolute(out) && !ec) {
        out = joinParts({cwd, out});
    }
    return normalize(out);
}

// `path.join(...)`: variadic, arguments converted to strings at the call site
// (the emitter always produces std::string expressions).
template <class... Parts>
inline std::string join(const Parts&... parts) {
    return joinParts({std::string_view(parts)...});
}

template <class... Parts>
inline std::string resolve(const Parts&... parts) {
    return resolveParts({std::string(parts)...});
}

}  // namespace cp3::runtime::path
