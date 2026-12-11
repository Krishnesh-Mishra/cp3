// =============================================================================
// src/sema/src/checks/regex_check.cpp - core regex literal typing (D48).
//
// OWNERSHIP: sema module. The regex literal `/pattern/flags` is core language
// (no import): expr_check.cpp types a RegExpLiteral as `regexLiteralType()`
// and member_check.cpp routes a RegExp receiver's members here. Pattern and
// flag validity belong to the LEXER (CP3107, src/lexer/src/regexp.cpp); sema
// trusts what was lexed.
//
// The surface is CLOSED like Date: a member outside the table is CP3305 with
// the implemented names as candidates instead of the permissive ambient
// fallthrough. The table drives member typing and the candidate list at once,
// so the two can never drift apart.
//
// The documented surface (D48, mirrored by cp3/core/regex.hpp):
//   test(subject: string): boolean;
//   match(subject: string): string[];
//   exec(subject: string): string[];
//   source: string; flags: string;
// =============================================================================
#include "detail/analyzer.h"

#include <optional>
#include <string>
#include <vector>

#include "detail/std_tables.hpp"

namespace cp3 {

namespace {

Type regexValue() { return Type::named(TypeKind::Class, "RegExp"); }

Type stringToBoolean() {
    return Type::function({Type::string()}, Type::boolean());
}

Type stringToStrings() {
    return Type::function({Type::string()}, Type::array(Type::string()));
}

// `.source` / `.flags` are plain string PROPERTIES in JS (reading them yields
// a string; there is nothing to call). Codegen lowers the property read to
// the runtime's accessor call, so the type here stays `string`.
Type stringValue() { return Type::string(); }

const MemberRow kRegexInstanceRows[] = {
    {"test", stringToBoolean, "test(subject: string): boolean",
     "True when the pattern matches somewhere in `subject`."},
    {"match", stringToStrings, "match(subject: string): string[]",
     "Returns every match of the pattern in `subject`."},
    {"exec", stringToStrings, "exec(subject: string): string[]",
     "Runs the pattern against `subject` and returns the match it found."},
    {"source", stringValue, "source: string",
     "The source text of the pattern."},
    {"flags", stringValue, "flags: string",
     "The flags of the pattern (`g`, `i`, `m`, `s`, `u`, `y`)."},
};

}  // namespace

// A regex literal's type: the nominal class "RegExp" (codegen maps it to
// cp3/core/regex.hpp's cp3::runtime::regex::Regex).
Type regexLiteralType() { return regexValue(); }

// The receiver is part of the signature for symmetry with the other families;
// the RegExp surface does not depend on it.
std::optional<Type> Analyzer::regexInstanceMember(const Type& recv,
                                                  const std::string& prop) {
    (void)recv;
    return lookupMember(kRegexInstanceRows, prop);
}

// The closed-surface probe member_check.cpp calls for a RegExp receiver: a
// miss is CP3305 with the implemented names as candidates instead of the
// permissive ambient fallthrough marker-typed receivers use.
Type Analyzer::memberOfRegex(const Type& recv, const std::string& prop,
                             const SourceSpan& span) {
    if (auto t = regexInstanceMember(recv, prop)) return *t;
    reportMemberMiss("RegExp", prop, span, regexInstanceMemberNames());
    return Type::unknown();
}

// =============================================================================
// Compile-time literal classification (v0.4.0, "Compile-time regex" sema half)
//
// A conservative structural scan of the literal pattern. It proves only
// *shape* facts a later emit phase can rely on: a form of LiteralOnly has
// no metacharacters outside escapes that decode to one literal character,
// so the pattern is exactly `literalText`; a form of Simple passed the
// balance/target checks below with no backreferences, lookahead or named
// groups; everything else is Complex (or Invalid when the scan could not
// even balance it). The scan is silent by design: it never reports, so a
// pattern the runtime would reject today is still rejected by the same
// runtime path, with the same behaviour, at run time.
// =============================================================================
namespace {

bool isDec(char c) { return c >= '0' && c <= '9'; }

bool isAlnumAscii(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
           (c >= 'A' && c <= 'Z');
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// True when s[pos..] starts a well-formed `{n}` / `{n,}` / `{n,m}`.
bool braceQuantifier(const std::string& s, std::size_t pos, std::size_t& endPos) {
    std::size_t i = pos + 1;  // past '{'
    if (i >= s.size() || !isDec(s[i])) return false;
    while (i < s.size() && isDec(s[i])) ++i;
    if (i < s.size() && s[i] == ',') {
        ++i;
        while (i < s.size() && isDec(s[i])) ++i;
    }
    if (i >= s.size() || s[i] != '}') return false;
    endPos = i + 1;
    return true;
}

RegexLiteralInfo classifyRegexLiteral(const RegExpLiteral& re) {
    RegexLiteralInfo info;
    info.pattern = re.pattern;
    info.flags = re.flags;
    const std::string& p = re.pattern;

    bool invalid = false;
    bool complex = false;
    bool literalOnly = true;
    bool inClass = false;
    bool classCaret = false;
    std::size_t classItems = 0;
    int depth = 0;
    bool lastAtom = false;  // a quantifier may legally follow

    for (char f : re.flags) {
        bool ok = true;
        bool* slot = nullptr;
        switch (f) {
            case 'g': slot = &info.global; break;
            case 'i': slot = &info.ignoreCase; break;
            case 'm': slot = &info.multiline; break;
            case 's': slot = &info.dotAll; break;
            case 'u': slot = &info.unicode; break;
            case 'y': slot = &info.sticky; break;
            case 'd': case 'v': break;  // accepted, no scalar needed downstream yet
            default: ok = false; break;
        }
        if (slot != nullptr) {
            if (*slot) ok = false;  // duplicate flag (lexer diagnoses; stay silent)
            *slot = true;
        }
        if (!ok) invalid = true;
    }

    const auto literalChar = [&](char c) {
        if (literalOnly && !inClass) info.literalText += c;
    };

    for (std::size_t i = 0; i < p.size();) {
        const char c = p[i];
        if (c == '\\') {
            if (i + 1 >= p.size()) { invalid = true; break; }
            const char e = p[i + 1];
            std::size_t consumed = 2;
            if (e == 'd' || e == 'D' || e == 'w' || e == 'W' || e == 's' ||
                e == 'S') {
                literalOnly = false;
                lastAtom = true;
            } else if (e == 'b' || e == 'B') {
                if (inClass && e == 'b') {
                    lastAtom = true;  // backspace in a class is a literal atom
                } else {
                    literalOnly = false;
                    lastAtom = false;  // zero-width assertion
                }
            } else if (e == 'n' || e == 'r' || e == 't' || e == 'f' ||
                       e == 'v') {
                const char decoded = e == 'n' ? '\n' : e == 'r' ? '\r'
                                     : e == 't' ? '\t' : e == 'f' ? '\f' : '\v';
                if (!inClass) literalChar(decoded);
                lastAtom = true;
            } else if (e >= '1' && e <= '9') {
                complex = true;  // backreference
                literalOnly = false;
                lastAtom = true;
            } else if (e == '0') {
                complex = true;
                literalOnly = false;
                lastAtom = true;
            } else if (e == 'x' || e == 'u' || e == 'c') {
                const std::size_t need = e == 'x' ? 2 : e == 'u' ? 4 : 1;
                if (e == 'u' && i + 2 < p.size() && p[i + 2] == '{') {
                    complex = true;
                    const std::size_t close = p.find('}', i + 3);
                    if (close == std::string::npos) { invalid = true; break; }
                    consumed = close - i + 1;
                    literalOnly = false;
                } else if (i + 1 + need < p.size() + 0 && i + 2 + need - 1 < p.size()) {
                    int value = 0;
                    bool hex = true;
                    for (std::size_t k = 0; k < need; ++k) {
                        const int h = e == 'c' ? 1 : hexValue(p[i + 2 + k]);
                        if (e == 'c') {
                            const char lc = p[i + 2];
                            hex = (lc >= 'A' && lc <= 'Z') || (lc >= 'a' && lc <= 'z');
                            value = (lc & 0x1f);
                            break;
                        }
                        if (h < 0) { hex = false; break; }
                        value = value * 16 + h;
                    }
                    if (hex) {
                        if (!inClass) literalChar(static_cast<char>(value));
                    } else {
                        complex = true;
                        literalOnly = false;
                    }
                    consumed = 2 + need;
                } else {
                    complex = true;
                    literalOnly = false;
                    consumed = 2;
                }
                lastAtom = true;
            } else if (e == 'k' || e == 'p' || e == 'P') {
                complex = true;  // named backreference / unicode property
                literalOnly = false;
                lastAtom = true;
                if (i + 2 < p.size() && p[i + 2] == '<') {
                    const std::size_t close = p.find('>', i + 3);
                    if (close != std::string::npos) consumed = close - i + 1;
                } else if (i + 2 < p.size() && p[i + 2] == '{') {
                    const std::size_t close = p.find('}', i + 3);
                    if (close != std::string::npos) consumed = close - i + 1;
                }
            } else if (!isAlnumAscii(e)) {
                if (!inClass) literalChar(e);
                lastAtom = true;
            } else {
                // An identity escape whose meaning is engine-defined.
                complex = true;
                literalOnly = false;
                lastAtom = true;
            }
            if (inClass) ++classItems;
            i += consumed;
            continue;
        }
        if (inClass) {
            if (c == '^' && classItems == 0 && !classCaret) {
                classCaret = true;
                ++i;
                continue;
            }
            if (c == ']' && (classItems > 0 || classCaret)) {
                inClass = false;
                lastAtom = true;
                ++i;
                continue;
            }
            if (c == '[') complex = true;  // nested class (v-mode engines)
            ++classItems;
            lastAtom = true;
            ++i;
            continue;
        }
        switch (c) {
            case '[':
                literalOnly = false;
                inClass = true;
                classCaret = false;
                classItems = 0;
                lastAtom = false;
                ++i;
                break;
            case '(':
                literalOnly = false;
                ++depth;
                lastAtom = false;
                if (i + 1 < p.size() && p[i + 1] == '?') {
                    if (i + 2 < p.size() && p[i + 2] == ':') {
                        i += 3;
                    } else if (i + 2 < p.size() &&
                               (p[i + 2] == '=' || p[i + 2] == '!')) {
                        complex = true;  // lookahead
                        i += 3;
                    } else if (i + 2 < p.size() && p[i + 2] == '<' &&
                               i + 3 < p.size() &&
                               (p[i + 3] == '=' || p[i + 3] == '!')) {
                        complex = true;  // lookbehind
                        i += 4;
                    } else if (i + 2 < p.size() && p[i + 2] == '<') {
                        complex = true;  // named group
                        const std::size_t close = p.find('>', i + 3);
                        i = close == std::string::npos ? p.size() : close + 1;
                    } else {
                        complex = true;
                        ++i;
                    }
                } else {
                    ++i;
                }
                break;
            case ')':
                literalOnly = false;
                if (depth == 0) invalid = true;
                else --depth;
                lastAtom = true;
                ++i;
                break;
            case '*': case '+': case '?':
                literalOnly = false;
                if (!lastAtom) invalid = true;
                lastAtom = false;
                ++i;
                if (i < p.size() && p[i] == '?') ++i;  // lazy marker
                else if (i < p.size() && p[i] == '+') complex = true;  // possessive
                break;
            case '{': {
                std::size_t endPos = 0;
                if (braceQuantifier(p, i, endPos)) {
                    literalOnly = false;
                    if (!lastAtom) invalid = true;
                    lastAtom = false;
                    i = endPos;
                    if (i < p.size() && p[i] == '?') ++i;
                } else {
                    literalChar(c);
                    lastAtom = true;
                    ++i;
                }
                break;
            }
            case '.':
                literalOnly = false;
                lastAtom = true;
                ++i;
                break;
            case '^': case '$':
                literalOnly = false;
                lastAtom = false;
                ++i;
                break;
            case '|':
                literalOnly = false;
                lastAtom = false;
                ++i;
                break;
            default:
                literalChar(c);
                lastAtom = true;
                ++i;
                break;
        }
        if (invalid && depth == 0 && !inClass) {
            // Keep scanning is pointless once the form is known invalid;
            // the published form below reports Invalid either way.
            break;
        }
    }
    if (inClass || depth != 0) invalid = true;

    if (invalid) {
        info.form = RegexLiteralInfo::Form::Invalid;
        info.literalText.clear();
    } else if (literalOnly) {
        info.form = RegexLiteralInfo::Form::LiteralOnly;
    } else if (complex) {
        info.form = RegexLiteralInfo::Form::Complex;
    } else {
        info.form = RegexLiteralInfo::Form::Simple;
    }
    return info;
}

}  // namespace

void Analyzer::publishRegexLiteral(RegExpLiteral& re) {
    if (re.nodeId == 0) return;
    out_.regexLiterals[re.nodeId] = classifyRegexLiteral(re);
}

// A RegExp value's nominal type (TypeKind::Class, name "RegExp").
bool isRegexClass(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "RegExp";
}

std::vector<std::string> regexInstanceMemberNames() {
    return memberNames(kRegexInstanceRows);
}

}  // namespace cp3
