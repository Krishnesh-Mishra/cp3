// =============================================================================
// src/std/string/codegen.cpp - `string` method + literal-array
// lowering.
//
// The implemented `string` method surface (cp3/std/string.hpp) plus the literal
// array element set `["a", "b"].includes(x)`, which lowers to an equality
// chain; other array forms are handled by the array family.
// =============================================================================
#include "detail/generator/generator.h"

#include <string>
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
    if (!borrowSlice && !c.optional && !m.optional &&
        (literalStringNeedle || literalNumberIndex)) {
        receiver = emitBorrowedStringRange(*m.object);
    }
    const bool borrowedReceiver = !receiver.empty();
    if (!borrowedReceiver) receiver = expr(*m.object);
    args.push_back(std::move(receiver));
    if (borrowedReceiver) {
        if (literalStringNeedle) {
            const auto& needle =
                static_cast<const StringLiteral&>(*c.arguments.front());
            args.push_back(cppStringLiteral(needle.value));
            if (literalNumberPosition) {
                args.push_back(expr(*c.arguments[1]));
            }
        } else {
            args.push_back(expr(*c.arguments.front()));
        }
    } else {
        for (std::string& arg : emitPlainArgs(c)) args.push_back(std::move(arg));
    }
    const std::string runtimeFn =
        borrowSlice || borrowedReceiver ? std::string(fn) + "View" : fn;
    const std::string call = "::cp3::runtime::strings::" + runtimeFn +
                             "(" + joinStrings(args, ", ") + ")";
    // `indexOf`/`lastIndexOf` return the exact std signed-index width
    // (`isize`/`ptrdiff_t`); a TypeScript project keeps `number`, so the
    // read widens there. Index/count parameters keep the runtime's `double`
    // JS semantics (truncate/NaN/negative), so no cast is emitted for them
    // (a Rust/C++ argument converts at the call).
    if ((m.property == "indexOf" || m.property == "lastIndexOf") &&
        options_.typeSystem == TypeSystem::TypeScript) {
        return "static_cast<double>(" + call + ")";
    }
    return call;
}

}  // namespace cp3
