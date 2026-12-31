// =============================================================================
// src/std/string/codegen.cpp - `string` method + literal-array
// lowering.
//
// The implemented `string` method surface (cp3/std/string.hpp) plus the literal
// array element set `["a", "b"].includes(x)`, which lowers to an equality
// chain; other array forms are handled by the array family.
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "detail/generator/cpp_writer.h"
#include "detail/generator/type_map.h"

namespace cp3 {

using namespace detail;

namespace {

// The `string` method surface implemented this wave (cp3/std/string.hpp): `at`
// counts code points from the end for negative indexes (D99); `charAt` keeps
// JS charAt semantics. `matchAll` has its own case below (it needs the regexp
// include, like `split`).
struct StringMethod {
    const char* js;  // the cp3 method name
    const char* fn;  // the runtime spelling
};
constexpr StringMethod kStringMethods[] = {
    {"charAt", "charAt"},       {"at", "at"},
    {"charCodeAt", "charCodeAt"}, {"codePointAt", "codePointAt"},
    {"startsWith", "startsWith"}, {"endsWith", "endsWith"},
    {"includes", "includes"},   {"repeat", "repeat"},
    {"padStart", "padStart"},   {"padEnd", "padEnd"},
    {"toUpperCase", "toUpperCase"}, {"toLowerCase", "toLowerCase"},
    {"trim", "trim"},           {"trimStart", "trimStart"},
    {"trimEnd", "trimEnd"},     {"indexOf", "indexOf"},
    {"lastIndexOf", "lastIndexOf"}, {"slice", "slice"},
    {"substring", "substring"}, {"replace", "replace"},
    {"replaceAll", "replaceAll"}, {"concat", "concat"},
    {"substr", "substr"},         {"isWellFormed", "isWellFormed"},
    {"toWellFormed", "toWellFormed"},
};

const char* stringRuntimeFn(const std::string& method) {
    for (const StringMethod& entry : kStringMethods) {
        if (method == entry.js) return entry.fn;
    }
    return nullptr;
}

// String loop-snapshot dispatch mirror (emit/control/control.cpp plans,
// generator_state.h `activeStringSnapshots_`): the receiver key is its root
// sema binding plus the member path to it, and a site matches only when its
// index is a plain `counter ± const` over the snapshot's counter binding.
// Every other shape keeps the checked `strings::charCodeAt` (NaN/D99
// semantics bit-for-bit), including the gated form's false branch.
std::optional<std::int64_t> stringSnapConstInt(const Expr* e) {
    if (!e) return std::nullopt;
    double value = 0.0;
    if (e->kind == NodeKind::NumberLiteral) {
        value = static_cast<const NumberLiteral&>(*e).value;
    } else if (e->kind == NodeKind::UnaryExpr) {
        const auto& unary = static_cast<const UnaryExpr&>(*e);
        if (unary.op != UnaryOp::Negate || !unary.operand ||
            unary.operand->kind != NodeKind::NumberLiteral) {
            return std::nullopt;
        }
        value = -static_cast<const NumberLiteral&>(*unary.operand).value;
    } else {
        return std::nullopt;
    }
    if (!std::isfinite(value) || std::trunc(value) != value ||
        value < -1000000000.0 || value > 1000000000.0) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(value);
}

std::optional<std::pair<std::int64_t, const Expr*>> stringSnapPlainDecompose(
    const Expr* e, const SemaResult& sema, std::uint32_t counterBinding) {
    if (!e) return std::nullopt;
    if (e->kind == NodeKind::Identifier) {
        const auto binding = sema.resolvedBindings.find(e->nodeId);
        if (binding != sema.resolvedBindings.end() &&
            binding->second == counterBinding) {
            return std::pair<std::int64_t, const Expr*>{0, e};
        }
        return std::nullopt;
    }
    if (e->kind != NodeKind::BinaryExpr) return std::nullopt;
    const auto& binary = static_cast<const BinaryExpr&>(*e);
    if (binary.op == BinaryOp::Add) {
        if (const auto left =
                stringSnapPlainDecompose(binary.left.get(), sema, counterBinding)) {
            if (const auto k = stringSnapConstInt(binary.right.get())) {
                return std::pair<std::int64_t, const Expr*>{left->first + *k,
                                                            left->second};
            }
        }
        if (const auto right = stringSnapPlainDecompose(binary.right.get(),
                                                         sema, counterBinding)) {
            if (const auto k = stringSnapConstInt(binary.left.get())) {
                return std::pair<std::int64_t, const Expr*>{right->first + *k,
                                                            right->second};
            }
        }
        return std::nullopt;
    }
    if (binary.op == BinaryOp::Subtract) {
        if (const auto left =
                stringSnapPlainDecompose(binary.left.get(), sema, counterBinding)) {
            if (const auto k = stringSnapConstInt(binary.right.get())) {
                return std::pair<std::int64_t, const Expr*>{left->first - *k,
                                                            left->second};
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> stringSnapshotKeyOf(const SemaResult& sema,
                                               const Expr& receiver) {
    std::vector<std::string> path;
    const Expr* current = &receiver;
    while (current != nullptr && current->kind == NodeKind::MemberExpr) {
        const auto& member = static_cast<const MemberExpr&>(*current);
        if (member.optional || !member.object) return std::nullopt;
        path.push_back(member.property);
        current = member.object.get();
    }
    if (current == nullptr || current->kind != NodeKind::Identifier) {
        return std::nullopt;
    }
    const auto binding = sema.resolvedBindings.find(current->nodeId);
    if (binding == sema.resolvedBindings.end()) return std::nullopt;
    std::string key = std::to_string(binding->second);
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
        key += ".";
        key += *it;
    }
    return key;
}

}  // namespace

std::string Generator::emitStringStaticCall(const CallExpr& c,
                                            const MemberExpr& m) {
    if (m.property == "fromCharCode" || m.property == "fromCodePoint") {
        needsString_ = true;
        std::string list;
        for (const std::string& arg : emitPlainArgs(c)) {
            if (!list.empty()) list += ", ";
            list += "static_cast<double>(" + arg + ")";
        }
        return "::cp3::runtime::strings::" +
               std::string(m.property == "fromCharCode" ? "fromCharCode"
                                                         : "fromCodePoint") +
               "({" + list + "})";
    }
    if (m.property == "raw") {
        if (c.arguments.empty() || !c.arguments.front()) return std::string();
        const Expr* first = c.arguments.front().get();
        if (first->kind == NodeKind::SpreadElement) return std::string();
        needsString_ = true;
        if (c.arguments.size() == 1) {
            // `String.raw(chunk)` is the identity on one chunk; the
            // `Array<string>` form joins the quasis (see strings::raw).
            return "::cp3::runtime::strings::raw(" + expr(*first) + ")";
        }
        // `String.raw(parts, sub0, ...)`: the substitutions convert the way
        // template interpolation does (`tsCall`).
        std::string list;
        for (std::size_t i = 1; i < c.arguments.size(); ++i) {
            const Expr* sub = c.arguments[i].get();
            if (!sub || sub->kind == NodeKind::SpreadElement) {
                return std::string();
            }
            if (!list.empty()) list += ", ";
            list += tsCall(*sub);
        }
        return "::cp3::runtime::strings::raw(" + expr(*first) + ", {" + list +
               "})";
    }
    return std::string();
}

bool Generator::isKnownAsciiString(const Expr& e) const {
    if (e.kind == NodeKind::StringLiteral) {
        const auto& value = static_cast<const StringLiteral&>(e).value;
        return std::all_of(value.begin(), value.end(),
                           [](unsigned char ch) { return ch < 0x80; });
    }
    if (e.kind == NodeKind::Identifier) {
        const auto binding = sema_.resolvedBindings.find(e.nodeId);
        return binding != sema_.resolvedBindings.end() &&
               asciiStringBindings_.count(binding->second) != 0;
    }
    if (e.kind != NodeKind::CallExpr) return false;
    const auto& call = static_cast<const CallExpr&>(e);
    if (call.optional || !call.callee ||
        call.callee->kind != NodeKind::MemberExpr ||
        call.arguments.size() != 1 || !call.arguments.front() ||
        call.arguments.front()->kind == NodeKind::SpreadElement) {
        return false;
    }
    const auto& method = static_cast<const MemberExpr&>(*call.callee);
    return !method.optional && method.property == "repeat" && method.object &&
           method.object->kind == NodeKind::StringLiteral &&
           isKnownAsciiString(*method.object);
}

std::string Generator::emitBorrowedStringRange(const Expr& e) {
    if (e.kind != NodeKind::CallExpr) return {};
    const auto& call = static_cast<const CallExpr&>(e);
    if (call.optional || !call.callee || call.callee->kind != NodeKind::MemberExpr) {
        return {};
    }
    const auto& method = static_cast<const MemberExpr&>(*call.callee);
    if (method.optional || !method.object ||
        (method.property != "slice" && method.property != "substring") ||
        info(*method.object).shape != Shape::String) {
        return {};
    }
    return emitStringMethodCall(call, method, true);
}

std::string Generator::emitStringMethodCall(const CallExpr& c, const MemberExpr& m,
                                            bool borrowSlice) {
    // Literal array element set: `["a", "b"].includes(x)` lowers to an equality
    // chain. Any other form on an array receiver is left to the array family
    // (src/language/arrays/codegen_methods.cpp) - never fall through to the string
    // method table.
    if (m.object && m.object->kind == NodeKind::ArrayLiteral) {
        if (m.property != "includes" || c.arguments.size() != 1) {
            return std::string();
        }
        const auto& array = static_cast<const ArrayLiteral&>(*m.object);
        Expr* arg = c.arguments.front().get();
        if (!arg || arg->kind == NodeKind::SpreadElement) return std::string();
        std::string list;
        for (const auto& elementPtr : array.elements) {
            const Expr* element = elementPtr.get();
            if (!element || element->kind == NodeKind::SpreadElement) {
                return std::string();
            }
            if (info(*element).shape != Shape::String) return std::string();
            if (!list.empty()) list += ", ";
            list += expr(*element);
        }
        needsString_ = true;
        return "::cp3::runtime::strings::oneOf(" + expr(*arg) + ", {" + list + "})";
    }
    // A proven string loop snapshot (control.cpp): the raw data pointer
    // read, gated on the entry flag. A false gate (or any non-matching
    // shape) keeps the checked `strings::charCodeAt` bit-for-bit.
    if (!borrowSlice && m.property == "charCodeAt" && !c.optional &&
        !m.optional && m.object && c.arguments.size() == 1 &&
        c.arguments.front() &&
        c.arguments.front()->kind != NodeKind::SpreadElement) {
        if (const auto key = stringSnapshotKeyOf(sema_, *m.object)) {
            const auto snap = activeStringSnapshots_.find(*key);
            if (snap != activeStringSnapshots_.end()) {
                const Expr* indexExpr = c.arguments.front().get();
                if (const auto decomposed = stringSnapPlainDecompose(
                        indexExpr, sema_, snap->second.counterBinding);
                    decomposed && decomposed->first >= snap->second.minOffset &&
                    decomposed->first <= snap->second.maxOffset) {
                    std::string counterPart = expr(*decomposed->second);
                    if (decomposed->first > 0) {
                        counterPart += " + " + std::to_string(decomposed->first);
                    } else if (decomposed->first < 0) {
                        counterPart += " - " + std::to_string(-decomposed->first);
                    }
                    const std::string raw =
                        "static_cast<double>(static_cast<unsigned char>(" +
                        snap->second.data +
                        "[static_cast<std::size_t>(" + counterPart + ")]))";
                    if (snap->second.gate.empty() || snap->second.versioned) return raw;
                    needsString_ = true;
                    return "(" + snap->second.gate + " ? " + raw +
                           " : ::cp3::runtime::strings::charCodeAt(" +
                           expr(*m.object) + ", " + expr(*indexExpr) + "))";
                }
            }
        }
    }
    const char* fn = stringRuntimeFn(m.property);
    if (m.property == "matchAll") {
        // `s.matchAll(regexp)`: a GLOBAL regexp (the runtime fatally rejects
        // a non-global one, as JS does); the eager `Array<Array<string>>`.
        if (c.arguments.size() != 1 || !c.arguments.front()) {
            return std::string();
        }
        const Type regexp = effectiveType(*c.arguments.front());
        if (regexp.kind != TypeKind::Class || regexp.name != "RegExp") {
            return std::string();
        }
        needsString_ = true;
        needsRegex_ = true;
        return "::cp3::runtime::strings::matchAll(" + expr(*m.object) + ", " +
               expr(*c.arguments.front()) + ")";
    }
    if (m.property == "replace" || m.property == "replaceAll") {
        // `s.replace(regexp, replacement)` (JS special-case vs the string
        // overload): the runtime Regex does its own scan. Replacement is a
        // literal (no `$`-substitution; the string form behaves the same).
        if (c.arguments.size() != 2 || !c.arguments[0] || !c.arguments[1]) {
            return std::string();
        }
        const Type search = effectiveType(*c.arguments[0]);
        if (search.kind == TypeKind::Class && search.name == "RegExp") {
            needsRegex_ = true;
            return "(" + expr(*c.arguments[0]) + ")." + m.property + "(" +
                   expr(*m.object) + ", " + expr(*c.arguments[1]) + ")";
        }
        // fall through: a string search key uses the string runtime helper.
    }
    if (!fn && m.property == "split") {
        // `s.split(sep)`: a string separator splits through the string runtime
        // (the array extras' `makeArray` wraps the pieces;
        // src/language/arrays/codegen_methods.cpp lowers the methods it feeds into);
        // a RegExp separator lowers onto the D48 engine's JS scan
        // (cp3/core/regex.hpp, Regex::split).
        if (c.arguments.size() != 1 || !c.arguments.front()) {
            return std::string();
        }
        const Type sep = effectiveType(*c.arguments.front());
        if (sep.kind == TypeKind::Class && sep.name == "RegExp") {
            needsRegex_ = true;
            return "(" + expr(*c.arguments.front()) + ").split(" +
                   expr(*m.object) + ")";
        }
        needsString_ = true;
        needsTypedArray_ = true;
        return "::cp3::runtime::makeArray<std::string>(" +
               std::string("::cp3::runtime::strings::split(") +
               expr(*m.object) + ", " + expr(*c.arguments.front()) + "))";
    }
    if (m.property == "toLocaleUpperCase" || m.property == "toLocaleLowerCase") {
        // `s.toLocaleUpperCase(locale?)`: CP3 has no locale data, so the
        // optional locale argument is accepted and IGNORED (not even
        // evaluated) and the mapping is the ASCII-only one
        // `toUpperCase`/`toLowerCase` already implement.
        if (c.arguments.size() > 1) return std::string();
        needsString_ = true;
        return "::cp3::runtime::strings::" +
               std::string(m.property == "toLocaleUpperCase" ? "toUpperCase"
                                                              : "toLowerCase") +
               "(" + expr(*m.object) + ")";
    }
    if (m.property == "search" || m.property == "match") {
        // `s.search(regexp)` / `s.match(regexp)`: dispatched onto the
        // Regex value like the RegExp branches of `replace`/`split`
        // (`search` -> first-match code-point index or -1; `match` ->
        // the string-side whole-matches-or-null shape). A non-RegExp
        // argument is rejected by sema; bail here like `matchAll`.
        if (c.arguments.size() != 1 || !c.arguments.front()) {
            return std::string();
        }
        const Type regexp = effectiveType(*c.arguments.front());
        if (regexp.kind != TypeKind::Class || regexp.name != "RegExp") {
            return std::string();
        }
        needsRegex_ = true;
        return "(" + expr(*c.arguments.front()) + ")." +
               std::string(m.property == "search" ? "search" : "matchString") +
               "(" + expr(*m.object) + ")";
    }
    // `s.append(CONST.charAt(i))` on a plain (non-cell) identifier
    // receiver: when CONST is a compile-time ASCII string (a literal or
    // a top-level const collected in constStringLiterals_), byte index
    // equals code-point index, so an in-range append is a direct
    // push_back of the literal byte -- no code-point scan, no substr
    // temporary. The index is evaluated exactly once; every other shape
    // (non-ASCII, unknown source, cell receiver, runtime out-of-range)
    // keeps the generic charAt append bit-for-bit via the fallback.
    if (m.property == "append" && !c.optional && !m.optional &&
        c.arguments.size() == 1 && c.arguments.front() &&
        c.arguments.front()->kind != NodeKind::SpreadElement && m.object &&
        m.object->kind == NodeKind::Identifier) {
        const Expr* arg = c.arguments.front().get();
        const auto& recvId = static_cast<const Identifier&>(*m.object);
        const auto recvBinding = lookup(recvId.name);
        if (arg->kind == NodeKind::CallExpr && recvBinding &&
            !recvBinding->cell) {
            const auto& inner = static_cast<const CallExpr&>(*arg);
            if (!inner.optional && inner.callee &&
                inner.callee->kind == NodeKind::MemberExpr &&
                inner.arguments.size() == 1 && inner.arguments.front() &&
                inner.arguments.front()->kind !=
                    NodeKind::SpreadElement) {
                const auto& cm =
                    static_cast<const MemberExpr&>(*inner.callee);
                if (!cm.optional && cm.property == "charAt" && cm.object) {
                    std::string literal;
                    bool known = false;
                    if (cm.object->kind == NodeKind::StringLiteral) {
                        literal = static_cast<const StringLiteral&>(*cm.object)
                                      .value;
                        known = true;
                        for (const unsigned char ch : literal) {
                            if (ch >= 0x80) known = false;
                        }
                    } else if (cm.object->kind == NodeKind::Identifier) {
                        const auto& srcId =
                            static_cast<const Identifier&>(*cm.object);
                        if (const auto b = sema_.resolvedBindings.find(
                                srcId.nodeId);
                            b != sema_.resolvedBindings.end()) {
                            if (auto it = constStringLiterals_.find(b->second);
                                it != constStringLiterals_.end()) {
                                literal = it->second;
                                known = true;
                            }
                        }
                    }
                    if (known) {
                        needsString_ = true;
                        const std::string recv = expr(*m.object);
                        const std::string src = expr(*cm.object);
                        const std::string idx =
                            expr(*inner.arguments.front());
                        return "([&]() -> std::string& { const auto cp3_idx = (" +
                               idx + "); if (cp3_idx >= 0 && cp3_idx < " +
                               std::to_string(literal.size()) + ") " + recv +
                               ".push_back(" + cppStringLiteral(literal) +
                               "[static_cast<std::size_t>(cp3_idx)]); else " +
                               recv +
                               ".append(::cp3::runtime::strings::charAt(" +
                               src + ", cp3_idx)); return " + recv +
                               "; }())";
                    }
                }
            }
        }
        return std::string();  // fall through to the generic append call
    }
    if (!fn) return std::string();
    needsString_ = true;
    std::vector<std::string> args;
    args.reserve(c.arguments.size() + 1);
    std::string receiver;
    // An evaluated needle can change or invalidate the slice's backing string.
    // A literal has no such effects, and the search finishes in this expression.
    // The same proof covers a numeric literal position for
    // `indexOf`/`lastIndexOf` (their second argument, which sema accepts as
    // an optional code-point position) and a numeric literal index for the
    // scalar reads `charCodeAt`/`codePointAt`: both evaluate to a constant,
    // so no user code runs between the borrowed view's creation and the
    // read, and the result is a consumed scalar, never a stored view. A
    // non-literal position keeps the owning receiver below, where the
    // runtime's from-offset overloads take the position directly.
    //
    // The proof extends to PLAIN READS in the other operands: a literal, or
    // an identifier with a recorded binding. Reading such an identifier
    // emits only a name, a cell `get()`, or an optional/variant unwrap --
    // runtime accessors with no user callbacks and no writes to any other
    // binding -- so it cannot invalidate the borrowed owner whenever C++
    // sequences it. (An identifier with no recorded binding -- a linked
    // import, a function name -- keeps the owning form, fail-closed.)
    // Two shapes use it, each consuming every view inside this one call:
    //  - a `slice`/`substring` RECEIVER whose needle/index/position operand
    //    is a plain read: a literal operand keeps the original proof
    //    (effectful slice indices are fine -- they run before the view
    //    forms); a non-literal plain operand additionally requires the
    //    receiver range itself plain (plain owner, plain indices), so no
    //    user code runs anywhere in the expression.
    //  - a `slice`/`substring` NEEDLE argument to a search/predicate: the
    //    receiver must be a plain read or a plain borrowed range and the
    //    needle's owner/indices plain, because receiver and needle views
    //    form in indeterminately sequenced argument evaluations -- every
    //    one of them is user-code-free, so none can interpose a write
    //    between a view's formation and its consumption by the `*View`
    //    callee. Anything else keeps the owning call, which materializes
    //    the slice exactly as before.
    const auto plainIdent = [&](const Expr& e) {
        return e.kind == NodeKind::Identifier &&
               lookup(static_cast<const Identifier&>(e).name).has_value();
    };
    const auto plainNumber = [&](const Expr& e) -> bool {
        if (e.kind == NodeKind::NumberLiteral) return true;
        if (plainIdent(e)) {
            const Shape shape = info(e).shape;
            return shape == Shape::Number || shape == Shape::Native;
        }
        if (e.kind != NodeKind::UnaryExpr) return false;
        const auto& u = static_cast<const UnaryExpr&>(e);
        if (!u.operand ||
            (u.op != UnaryOp::Negate && u.op != UnaryOp::Plus)) {
            return false;
        }
        if (u.operand->kind == NodeKind::NumberLiteral) return true;
        if (!plainIdent(*u.operand)) return false;
        const Shape shape = info(*u.operand).shape;
        return shape == Shape::Number || shape == Shape::Native;
    };
    const auto plainStringArg = [&](const Expr& e) {
        return e.kind == NodeKind::StringLiteral ||
               (plainIdent(e) && info(e).shape == Shape::String);
    };
    // A `slice`/`substring` range whose owner and indices are all plain
    // reads (literals or bound identifiers): forming its view runs no user
    // code, so it may be sequenced against any other plain operand.
    const auto plainBorrowedRange = [&](const Expr& e) -> bool {
        if (e.kind != NodeKind::CallExpr) return false;
        const auto& call = static_cast<const CallExpr&>(e);
        if (call.optional || !call.callee ||
            call.callee->kind != NodeKind::MemberExpr) {
            return false;
        }
        const auto& method = static_cast<const MemberExpr&>(*call.callee);
        if (method.optional || !method.object ||
            (method.property != "slice" && method.property != "substring") ||
            info(*method.object).shape != Shape::String) {
            return false;
        }
        const Expr& owner = *method.object;
        if (owner.kind != NodeKind::StringLiteral && !plainIdent(owner)) {
            return false;
        }
        for (const auto& argPtr : call.arguments) {
            if (!argPtr || argPtr->kind == NodeKind::SpreadElement ||
                !plainNumber(*argPtr)) {
                return false;
            }
        }
        return true;
    };
    const bool searchMethod =
        m.property == "startsWith" || m.property == "endsWith" ||
        m.property == "includes" || m.property == "indexOf" ||
        m.property == "lastIndexOf";
    const bool literalNumberPosition =
        c.arguments.size() == 2 && c.arguments[1] &&
        c.arguments[1]->kind == NodeKind::NumberLiteral &&
        (m.property == "indexOf" || m.property == "lastIndexOf");
    const bool literalStringNeedle =
        (c.arguments.size() == 1 || literalNumberPosition) &&
        c.arguments.front() &&
        c.arguments.front()->kind == NodeKind::StringLiteral &&
        (m.property == "startsWith" || m.property == "endsWith" ||
         m.property == "includes" || m.property == "indexOf" ||
         m.property == "lastIndexOf");
    const bool literalNumberIndex =
        c.arguments.size() == 1 && c.arguments.front() &&
        c.arguments.front()->kind == NodeKind::NumberLiteral &&
        (m.property == "charCodeAt" || m.property == "codePointAt");
    const bool plainNumberPosition =
        c.arguments.size() == 2 && c.arguments[1] &&
        plainNumber(*c.arguments[1]) &&
        (m.property == "indexOf" || m.property == "lastIndexOf");
    const bool plainStringNeedle =
        searchMethod && (c.arguments.size() == 1 || plainNumberPosition) &&
        c.arguments.front() && plainStringArg(*c.arguments.front());
    const bool plainNumberIndex =
        c.arguments.size() == 1 && c.arguments.front() &&
        plainNumber(*c.arguments.front()) &&
        (m.property == "charCodeAt" || m.property == "codePointAt");
    std::string borrowedReceiverText;
    if (!borrowSlice && !c.optional && !m.optional && m.object &&
        (plainStringNeedle || plainNumberIndex) &&
        (literalStringNeedle || literalNumberIndex ||
         plainBorrowedRange(*m.object))) {
        borrowedReceiverText = emitBorrowedStringRange(*m.object);
    }
    const bool borrowedReceiver = !borrowedReceiverText.empty();
    // A plain borrowed range as the needle/search argument (see above).
    const bool receiverPlain =
        m.object && (m.object->kind == NodeKind::StringLiteral ||
                     plainIdent(*m.object) || plainBorrowedRange(*m.object));
    std::string borrowedNeedleText;
    if (!borrowSlice && !c.optional && !m.optional && searchMethod &&
        receiverPlain && !c.arguments.empty() && c.arguments.front() &&
        plainBorrowedRange(*c.arguments.front()) &&
        (c.arguments.size() == 1 || plainNumberPosition)) {
        borrowedNeedleText = emitBorrowedStringRange(*c.arguments.front());
    }
    const bool borrowedNeedle = !borrowedNeedleText.empty();
    if (borrowedReceiver) {
        receiver = borrowedReceiverText;
    } else if (borrowedNeedle && m.object->kind == NodeKind::CallExpr) {
        // The receiver is a plain borrowed range (the `receiverPlain`
        // gate above): emit its view text instead of the owning slice.
        receiver = emitBorrowedStringRange(*m.object);
    } else {
        receiver = expr(*m.object);
    }
    args.push_back(std::move(receiver));
    if (borrowedNeedle) {
        args.push_back(std::move(borrowedNeedleText));
        if (plainNumberPosition) args.push_back(expr(*c.arguments[1]));
    } else if (borrowedReceiver) {
        if (plainStringNeedle &&
            c.arguments.front()->kind == NodeKind::StringLiteral) {
            const auto& needle =
                static_cast<const StringLiteral&>(*c.arguments.front());
            args.push_back(cppStringLiteral(needle.value));
        } else {
            args.push_back(expr(*c.arguments.front()));
        }
        if (plainNumberPosition) args.push_back(expr(*c.arguments[1]));
    } else {
        for (std::string& arg : emitPlainArgs(c)) args.push_back(std::move(arg));
    }
    std::string runtimeFn =
        borrowSlice || borrowedReceiver || borrowedNeedle
            ? std::string(fn) + "View"
            : fn;
    // A byte range of an ASCII string is still ASCII. Only the receiver
    // needs this proof, since the reported index is relative to it.
    if (!c.optional && !m.optional && m.object && c.arguments.size() == 1 &&
        (m.property == "indexOf" || m.property == "lastIndexOf") &&
        (plainStringNeedle || borrowedNeedle)) {
        const Expr* owner = m.object.get();
        if (borrowedReceiver) {
            const auto& range = static_cast<const CallExpr&>(*owner);
            owner = static_cast<const MemberExpr&>(*range.callee).object.get();
        }
        if (isKnownAsciiString(*owner)) {
            runtimeFn = "detail::" + m.property + "Ascii";
        }
    }
    // Chained-slice lane: a borrowed `slice`/`substring` on a receiver that
    // is itself a borrowed string view (its binding is in
    // `stringRefDecls_`) spells the FromView runtime helper, which
    // normalizes against the view's own size. The receiver text is
    // unchanged; every other borrowed shape keeps sliceView/substringView.
    if ((runtimeFn == "sliceView" || runtimeFn == "substringView") &&
        m.object && m.object->kind == NodeKind::Identifier) {
        const auto binding = sema_.resolvedBindings.find(m.object->nodeId);
        if (binding != sema_.resolvedBindings.end() &&
            stringRefDecls_.count(binding->second) != 0) {
            runtimeFn += "FromView";
        }
    }
    const std::string call = "::cp3::runtime::strings::" + runtimeFn +
                             "(" + joinStrings(args, ", ") + ")";
    // `indexOf`/`lastIndexOf` return the exact std signed-index width
    // (`isize`/`ptrdiff_t`); a TypeScript project keeps `number`, so the
    // read widens there. Index/count parameters keep the runtime's `double`
    // JS semantics (truncate/NaN/negative), so no cast is emitted for them
    // (a Rust/C++ argument converts at the call).
    if ((m.property == "indexOf" || m.property == "lastIndexOf") &&
        false) {
        return "static_cast<double>(" + call + ")";
    }
    return call;
}

}  // namespace cp3
