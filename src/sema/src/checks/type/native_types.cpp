// =============================================================================
// src/sema/src/checks/type/native_types.cpp - the native type-system rules
// (spec 03 / v0.3.0).
//
// The shared name table and the C++ spelling live in src/common
// (cp3/native_types.hpp); this unit owns the sema policy:
//   * the removed `r_'`/`c_'`/`ts_'` prefixes always report the v0.3.0
//     migration error (contract §1.3);
//   * the nullish-union rule for a native value type;
//   * native-mode arithmetic: no implicit numeric conversions at all
//     (contract §3.3) - a mixed native/number or native/native operation is
//     CP3411 naming both types and suggesting `parseTo<T>(x)`.
// =============================================================================
#include "detail/analyzer.h"
#include "detail/docs.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

namespace {

// The CP3411 message a native-mode implicit conversion gets (contract §3.3):
// it names both types and points at the one explicit conversion form.
std::string mixedNativeMessage(const Type& l, const Type& r,
                               const char* what) {
    const NativeTypeInfo* a = nativeById(l.name);
    const NativeTypeInfo* b = nativeById(r.name);
    std::string out = std::string("type mismatch: ") + what;
    if (a != nullptr && b != nullptr && a->cls == NativeClass::Integer &&
        b->cls == NativeClass::Integer && a->isSigned != b->isSigned) {
        // signed/unsigned mixing: name the signedness (mixed-signedness test
        // pins "cannot mix signed").
        const Type& signedT = a->isSigned ? l : r;
        const Type& unsignedT = a->isSigned ? r : l;
        out += " signed '" + pretty(signedT) + "' with unsigned '" +
               pretty(unsignedT) + "'";
    } else {
        out += " on '" + pretty(l) + "' and '" + pretty(r) + "'";
    }
    out += ": numeric conversions are explicit; convert "
           "explicitly with parseTo<T>(x)";
    return out;
}

const std::vector<std::string>& mixedNativeHints() {
    static const std::vector<std::string> kHints = {
        "convert one operand explicitly with parseTo<T>(x), e.g. "
        "parseTo(x, i32) or parseTo(x, f64)"};
    return kHints;
}

// Plain Levenshtein distance (categories are ASCII), for CP3424's
// did-you-mean suggestion at edit distance <= 2.
std::size_t perfEditDistance(const std::string& a, const std::string& b) {
    std::vector<std::size_t> prev(b.size() + 1);
    std::vector<std::size_t> cur(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) prev[j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i) {
        cur[0] = i;
        for (std::size_t j = 1; j <= b.size(); ++j) {
            const std::size_t cost = a[i - 1] == b[j - 1] ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
        }
        prev.swap(cur);
    }
    return prev[b.size()];
}

const char* closestPerfCategory(const std::string& bad) {
    const char* best = nullptr;
    std::size_t bestDistance = 3;  // only <= 2 suggests
    for (const char* candidate :
         {kPerfCostCategoryUnion, kPerfCostCategoryArray}) {
        const std::size_t distance = perfEditDistance(bad, candidate);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = candidate;
        }
    }
    return best;
}

std::string unknownPerfCategoryMessage(const std::string& bad) {
    std::string out = "unknown allowPerfCost category \"" + bad +
                      "\"; valid categories are \"" +
                      kPerfCostCategoryUnion + "\", \"" +
                      kPerfCostCategoryArray + "\"";
    if (const char* suggestion = closestPerfCategory(bad)) {
        out += "; did you mean \"" + std::string(suggestion) + "\"?";
    }
    return out;
}

// The C++ spelling two union parts are compared by for the duplicate-
// representation check: the native widths table for Native parts, the
// canonical spellings for the f64/bool/string families (literals spell
// their base). Everything else (classes included) has no entry and is
// skipped.
std::optional<std::string> perfCppSpelling(const Type& t) {
    switch (t.kind) {
        case TypeKind::F64: return std::string("double");
        case TypeKind::Boolean: return std::string("bool");
        case TypeKind::String: return std::string("std::string");
        case TypeKind::Native: {
            const NativeTypeInfo* info = nativeById(t.name);
            if (info == nullptr) return std::nullopt;
            return info->cpp;
        }
        case TypeKind::Literal:
            switch (t.literalBase) {
                case TypeKind::F64: return std::string("double");
                case TypeKind::Boolean: return std::string("bool");
                case TypeKind::String: return std::string("std::string");
                default: return std::nullopt;
            }
        default:
            return std::nullopt;
    }
}

// Splices nested Union parts (and a Nullable's inner type plus both
// nullish flavors) into the flat non-nullish part list.
void flattenPerfParts(const Type& t, std::vector<Type>& nonNullish,
                      bool& hasNull, bool& hasUndefined) {
    if (t.kind == TypeKind::Union) {
        for (const Type& part : t.parts) {
            flattenPerfParts(part, nonNullish, hasNull, hasUndefined);
        }
        return;
    }
    if (t.kind == TypeKind::Nullable) {
        for (const Type& part : t.parts) {
            flattenPerfParts(part, nonNullish, hasNull, hasUndefined);
        }
        hasNull = true;
        hasUndefined = true;
        return;
    }
    if (t.isNull()) {
        hasNull = true;
        return;
    }
    if (t.isUndefined()) {
        hasUndefined = true;
        return;
    }
    nonNullish.push_back(t);
}

std::optional<std::pair<Type, Type>> perfDuplicatePair(
    const std::vector<Type>& nonNullish, std::string& spellingOut) {
    for (std::size_t i = 0; i < nonNullish.size(); ++i) {
        const std::optional<std::string> a = perfCppSpelling(nonNullish[i]);
        if (!a) continue;
        for (std::size_t j = i + 1; j < nonNullish.size(); ++j) {
            const std::optional<std::string> b =
                perfCppSpelling(nonNullish[j]);
            if (b && *a == *b) {
                spellingOut = *a;
                return std::pair<Type, Type>{nonNullish[i], nonNullish[j]};
            }
        }
    }
    return std::nullopt;
}

}  // namespace

Type Analyzer::resolvePrefixedType(PrefixedType& pt) {
    // v0.3.0 contract §1.3: the type-name prefixes are removed. The node is
    // still built by the parser so the diagnostic can quote the exact
    // spelling; resolution always fails with the migration text.
    report(diagcode::kUnknownType, pt.span,
           resolveNativeTypeName(pt.prefix, pt.name).error);
    return Type::unknown();
}

Analyzer::PerfHeteroInfo Analyzer::perfHeteroInfoFor(const Type& t) const {
    PerfHeteroInfo info;
    flattenPerfParts(t, info.nonNullish, info.hasNull, info.hasUndefined);
    info.grandfathered = perfIsGrandfathered(t, info);
    return info;
}

bool Analyzer::perfIsGrandfathered(const Type& original,
                                   const PerfHeteroInfo& info) const {
    // Not concrete yet: a union mentioning a type parameter creates
    // nothing at its definition (generics are gated where instantiated),
    // and a union mentioning unknown/error/ambient parts already carries
    // its own diagnostic - neither cascades a perf error.
    std::function<bool(const Type&)> mentionsTypeParam;
    mentionsTypeParam = [&mentionsTypeParam](const Type& t) {
        if (t.kind == TypeKind::TypeParam) return true;
        for (const Type& part : t.parts) {
            if (mentionsTypeParam(part)) return true;
        }
        return false;
    };
    for (const Type& part : info.nonNullish) {
        if (part.isUnknown() || part.isError() || isAmbientType(part) ||
            mentionsTypeParam(part)) {
            return true;
        }
    }
    // Exemption (i): a tagged native-import return permutation (the
    // pre-Slice-A rule), judged on the union's own parts.
    if (original.isUnion() &&
        std::all_of(original.parts.begin(), original.parts.end(),
                    isNativeTaggedUnionMember)) {
        for (const auto& [alias, module] : nativeAliases_) {
            (void)alias;
            const auto taggedResult = [&](const NativeFunction& function) {
                const auto& fields = function.returnType.parts;
                return !function.unionOutput.empty() &&
                       std::is_permutation(original.parts.begin(),
                                           original.parts.end(),
                                           fields.begin(), fields.end());
            };
            if (std::any_of(module->functions.begin(), module->functions.end(),
                            taggedResult)) {
                return true;
            }
        }
    }
    // Exemption (ii): the shapes the existing classify arms already spell
    // (the f64/string/bool value family): every non-nullish part in those
    // families, at most one nullish flavor, and either at least two
    // distinct families (arm (b)/(d)) or all-literal members of one base
    // family (arm (b)'s literal-union collapse, e.g. `"a" | "b"`).
    if (info.hasNull && info.hasUndefined) return false;
    std::set<std::string> families;
    bool allLiteralSameBase = !info.nonNullish.empty();
    TypeKind literalBase = TypeKind::Unknown;
    for (const Type& part : info.nonNullish) {
        switch (part.kind) {
            case TypeKind::F64:
                families.insert("f64");
                allLiteralSameBase = false;
                break;
            case TypeKind::String:
                families.insert("string");
                allLiteralSameBase = false;
                break;
            case TypeKind::Boolean:
                families.insert("bool");
                allLiteralSameBase = false;
                break;
            case TypeKind::Literal:
                if (part.literalBase == TypeKind::F64) families.insert("f64");
                else if (part.literalBase == TypeKind::String)
                    families.insert("string");
                else if (part.literalBase == TypeKind::Boolean)
                    families.insert("bool");
                else return false;
                if (literalBase == TypeKind::Unknown) {
                    literalBase = part.literalBase;
                } else if (literalBase != part.literalBase) {
                    allLiteralSameBase = false;
                }
                break;
            default:
                return false;
        }
    }
    return families.size() >= 2 || allLiteralSameBase;
}

bool Analyzer::configAllowsPerfCost(const std::string& category) const {
    return std::find(options_.allowPerfCost.begin(),
                     options_.allowPerfCost.end(),
                     category) != options_.allowPerfCost.end();
}

void Analyzer::reportUnknownPerfDirectives(const SourceFile& file) {
    for (const PerfCostDirective& directive :
         scanAllowPerfCostDirectives(file)) {
        if (isPerfCostCategory(directive.category)) continue;
        const std::string key = file.path + "|" +
                                std::to_string(directive.line) + "|" +
                                directive.category;
        if (!perfUnknownReported_.insert(key).second) continue;
        SourceSpan span;
        span.file = &file;
        std::uint32_t offset = 0;
        if (directive.line >= 1 &&
            directive.line - 1 < file.lineStarts.size()) {
            offset = file.lineStarts[directive.line - 1];
        }
        span.begin = SourcePos{offset, directive.line, 1};
        span.end = span.begin;
        report(diagcode::kPerfCostUnknownCategory, span,
               unknownPerfCategoryMessage(directive.category));
    }
}

bool Analyzer::perfDirectiveSatisfies(const SourceSpan& span,
                                      const std::string& category) {
    if (!span.valid() || span.file == nullptr) return false;
    reportUnknownPerfDirectives(*span.file);
    if (span.begin.line < 2) return false;
    const std::uint32_t wanted = span.begin.line - 1;
    for (const PerfCostDirective& directive :
         scanAllowPerfCostDirectives(*span.file)) {
        if (directive.line == wanted && directive.category == category) {
            return true;
        }
    }
    return false;
}

void Analyzer::emitPerfCostError(const Type& shownType,
                                 const SourceSpan& span,
                                 const std::string& category,
                                 const PerfHeteroInfo& info) {
    const bool isArray = category == kPerfCostCategoryArray;
    const char* code = isArray ? diagcode::kPerfCostArray
                               : diagcode::kPerfCostUnion;
    // One acknowledgment failure per line+category: a generic expansion
    // re-deriving the same union at the same declaration must not repeat.
    {
        const std::string key =
            std::string(code) + "|" +
            (span.file ? span.file->path : std::string("<none>")) + "|" +
            std::to_string(span.begin.line) + "|" + category;
        if (!perfErrorReported_.insert(key).second) return;
    }
    const std::string directiveLine =
        "// @allowPerfCost(\"" + category + "\")";
    std::string message =
        std::string(isArray
                        ? "heterogeneous array requires explicit "
                          "performance acknowledgement"
                        : "heterogeneous union requires explicit "
                          "performance acknowledgement") +
        " for '" + pretty(shownType) +
        "': a homogeneous alternative is recommended first - use a single "
        "payload kind instead of this " +
        (isArray ? std::string("heterogeneous array")
                 : std::string("heterogeneous union")) +
        ";";
    if (info.hasNull || info.hasUndefined) {
        message += " if only absence was intended, a nullable homogeneous "
                   "alternative (T | undefined or T | null) needs no "
                   "acknowledgement;";
    }
    message += " otherwise add this line immediately above the "
               "declaration: " +
               directiveLine;
    // Structured quick fix alongside the prose suggestion: insert the
    // directive at column 1 of the declaration's own line (compiler
    // coordinates are 1-based). The inserted line takes that line and the
    // declaration moves one line down, landing the directive immediately
    // above it - exactly where perfDirectiveSatisfies looks. Inserting at
    // the previous line's start instead would park the untouched previous
    // line between the directive and the declaration, and the error would
    // survive its own quick fix.
    std::optional<DiagnosticEdit> edit;
    if (span.begin.line >= 1) {
        edit = DiagnosticEdit{span.begin.line, 1, span.begin.line, 1,
                              directiveLine + "\n"};
    }
    reportSuggestive(code, span, std::move(message), {directiveLine},
                     std::move(edit));
}

void Analyzer::emitPerfDuplicateError(const Type& first, const Type& second,
                                      const std::string& spelling,
                                      const SourceSpan& span) {
    report(diagcode::kPerfCostUnion, span,
           "heterogeneous union requires explicit performance "
           "acknowledgement: '" +
               pretty(first) + "' and '" + pretty(second) +
               "' have the same C++ representation '" + spelling +
               "'; a homogeneous alternative is recommended first - keep "
               "only one of them, or convert at the boundary");
}

void Analyzer::emitPerfBothNullishError(const Type& shownType,
                                        const SourceSpan& span) {
    report(diagcode::kPerfCostUnion, span,
           "heterogeneous union requires explicit performance "
           "acknowledgement: '" +
               pretty(shownType) +
               "' contains both null and undefined, which is unsupported "
               "even when acknowledged; a homogeneous nullable alternative "
               "is recommended first - model one absence flavor per union "
               "(T | null or T | undefined)");
}

void Analyzer::rejectNativeUnion(Type& result, const SourceSpan& span) {
    // Slice A gate, called only for a direct UnionType annotation node
    // (resolveUnionType): synthesized unions are never gated here.
    // Codegen lowers a nullish option over one native value type
    // (`u32 | undefined` -> std::optional, `T?` -> Maybe) with no
    // acknowledgement (nonNullish < 2 passes untouched).
    if (!result.isUnion()) return;
    const PerfHeteroInfo info = perfHeteroInfoFor(result);
    if (info.nonNullish.size() < 2) return;
    if (info.grandfathered) return;
    if (suppressPerfGate_) {
        // An imported body re-registered in this unit: its owning unit's
        // analysis already judged it under its own package config.
        result.perfAcked = true;
        return;
    }
    // Duplicate representation is an error even when acknowledged.
    {
        std::string spelling;
        if (const auto dup = perfDuplicatePair(info.nonNullish, spelling)) {
            emitPerfDuplicateError(dup->first, dup->second, spelling, span);
            return;
        }
    }
    // Both nullish flavors are unsupported in Slice A, even acknowledged.
    if (info.hasNull && info.hasUndefined) {
        emitPerfBothNullishError(result, span);
        return;
    }
    const std::string category =
        arrayTypeDepth_ > 0 ? kPerfCostCategoryArray
                            : kPerfCostCategoryUnion;
    if (configAllowsPerfCost(category) ||
        perfDirectiveSatisfies(span, category)) {
        result.perfAcked = true;
        return;
    }
    // Error recovery: still return the type, unacknowledged.
    emitPerfCostError(result, span, category, info);
}

void Analyzer::requirePerfAckForExpandedType(Type& result,
                                             const SourceSpan& span,
                                             bool unwrapArrays,
                                             const std::string* aliasName) {
    Type* target = nullptr;
    Type* arrayRoot = nullptr;
    bool isArrayShape = false;
    if (result.kind == TypeKind::Array) {
        Type* cur = &result;
        while (cur->kind == TypeKind::Array && !cur->parts.empty()) {
            Type* elem = &cur->parts[0];
            if (elem->isUnion() || elem->isNullable()) {
                target = elem;
                arrayRoot = &result;
                isArrayShape = true;
                break;
            }
            if (!unwrapArrays) break;
            cur = elem;
        }
        if (target == nullptr) return;
    } else if (result.isUnion() || result.isNullable()) {
        target = &result;
        arrayRoot = &result;
        isArrayShape = arrayTypeDepth_ > 0;
    } else {
        return;
    }
    // Flatten a substituted union whose parts include a substituted
    // union/nullable member into one flat union (codegen's general-union
    // arm requires flat parts); the root acknowledgement marker is
    // preserved here and re-judged by the ack logic below.
    if (target->kind == TypeKind::Union) {
        const bool hasNested = std::any_of(
            target->parts.begin(), target->parts.end(), [](const Type& part) {
                return part.isUnion() || part.isNullable();
            });
        if (hasNested) {
            const bool rootAcked = target->perfAcked;
            std::vector<Type> flat;
            const std::function<void(const Type&)> collect =
                [&](const Type& part) {
                    if (part.kind == TypeKind::Union) {
                        for (const Type& inner : part.parts) collect(inner);
                        return;
                    }
                    if (part.kind == TypeKind::Nullable) {
                        for (const Type& inner : part.parts) collect(inner);
                        const auto addUnique = [&flat](const Type& value) {
                            if (std::find(flat.begin(), flat.end(), value) ==
                                flat.end()) {
                                flat.push_back(value);
                            }
                        };
                        addUnique(Type::nullType());
                        addUnique(Type::undefined());
                        return;
                    }
                    if (std::find(flat.begin(), flat.end(), part) ==
                        flat.end()) {
                        flat.push_back(part);
                    }
                };
            for (const Type& part : target->parts) collect(part);
            if (flat.size() == 1) {
                *target = flat.front();
            } else {
                Type flatType(TypeKind::Union);
                flatType.parts = std::move(flat);
                flatType.perfAcked = rootAcked;
                *target = std::move(flatType);
            }
        }
    }
    const std::string category =
        isArrayShape ? std::string(kPerfCostCategoryArray)
                     : std::string(kPerfCostCategoryUnion);
    const PerfHeteroInfo info = perfHeteroInfoFor(*target);
    if (info.nonNullish.size() < 2 || info.grandfathered) return;
    {
        std::string spelling;
        if (const auto dup = perfDuplicatePair(info.nonNullish, spelling)) {
            emitPerfDuplicateError(dup->first, dup->second, spelling, span);
            return;
        }
    }
    // A Nullable wrapper spells both flavors itself (Maybe<T>); the
    // both-flavors rejection is for a flat Union carrying both.
    if (info.hasNull && info.hasUndefined &&
        target->kind != TypeKind::Nullable) {
        emitPerfBothNullishError(*target, span);
        return;
    }
    bool satisfied = false;
    // A union acknowledgement never satisfies the array category, and an
    // element union's acknowledgement never satisfies an array wrapper:
    // only the array root's own marker (or config/directive/alias bit)
    // does.
    if (!isArrayShape && target->perfAcked) satisfied = true;
    if (isArrayShape && arrayRoot != nullptr && arrayRoot != target &&
        arrayRoot->perfAcked) {
        satisfied = true;
    }
    if (!satisfied && aliasName != nullptr) {
        const auto it = aliasPerf_.find(*aliasName);
        if (it != aliasPerf_.end()) {
            if (category == kPerfCostCategoryUnion && (it->second & 1)) {
                satisfied = true;
            }
            if (category == kPerfCostCategoryArray && (it->second & 2)) {
                satisfied = true;
            }
        }
    }
    if (!satisfied && configAllowsPerfCost(category)) satisfied = true;
    if (!satisfied && perfDirectiveSatisfies(span, category)) {
        satisfied = true;
    }
    if (satisfied) {
        target->perfAcked = true;
        if (arrayRoot != nullptr && arrayRoot != target) {
            arrayRoot->perfAcked = true;
        }
        return;
    }
    emitPerfCostError(result, span, category, info);
}

void Analyzer::checkAmbiguousNumericLiteral(const Type& literal,
                                             const Type& target,
                                             const SourceSpan& span) {
    if (!literal.isLiteral() || literal.literalBase != TypeKind::F64) return;
    if (!target.isUnion() && !target.isNullable()) return;
    // Integer spellings only: a float-spelling literal is never ambiguous
    // in Slice A (parseExactIntegerLiteral rejects '.'/exponent forms).
    bool integerSpelling = false;
    if (!literal.numberRaw.empty()) {
        bool negative = false;
        unsigned __int128 magnitude = 0;
        integerSpelling =
            parseExactIntegerLiteral(literal.numberRaw, negative, magnitude);
    } else {
        integerSpelling = std::isfinite(literal.numberValue) &&
                          std::floor(literal.numberValue) ==
                              literal.numberValue;
    }
    if (!integerSpelling) return;
    const PerfHeteroInfo info = perfHeteroInfoFor(target);
    if (info.nonNullish.size() < 2 || info.grandfathered) return;
    std::vector<std::string> fits;
    for (const Type& part : info.nonNullish) {
        if (isNativeInteger(part) && nativeCanRepresentLiteral(part, literal)) {
            fits.push_back(pretty(part));
        }
    }
    if (fits.size() < 2) return;
    std::string joined;
    for (std::size_t i = 0; i < fits.size(); ++i) {
        if (i != 0) joined += ", ";
        joined += fits[i];
    }
    report(diagcode::kMixedTypeArithmetic, span,
           "type mismatch: numeric literal '" +
               (literal.numberRaw.empty() ? pretty(literal)
                                          : literal.numberRaw) +
               "' is ambiguous for union '" + pretty(target) +
               "': it fits multiple native integer alternatives (" +
               joined +
               "); narrow the target to one alternative, or convert the "
               "literal explicitly");
}

std::optional<Type> Analyzer::evalNativeBinary(BinaryOp op, const Type& ln,
                                               const Type& rn,
                                               const SourceSpan& span) {
    if (!isNativeType(ln) && !isNativeType(rn)) return std::nullopt;
    const Type& native = isNativeType(ln) ? ln : rn;
    if (op == BinaryOp::Power) {
        report(diagcode::kInvalidOperandTypes, span,
               "the native type '" + pretty(native) +
                   "' has no '**' operator; convert it to f64 first");
        return Type::error();
    }
    if (op == BinaryOp::UnsignedShiftRight) {
        report(diagcode::kInvalidOperandTypes, span,
               "the native type '" + pretty(native) +
                   "' has no '>>>' operator; use '>>' or an f64 value");
        return Type::error();
    }
    // Comparisons and equality consume numeric operands and produce boolean;
    // only arithmetic/bitwise/shift feed the native result rule. A comparison
    // still refuses a mixed pair (contract §3.3 applies to every operator).
    const bool comparisonOp =
        op == BinaryOp::LessThan || op == BinaryOp::GreaterThan ||
        op == BinaryOp::LessThanEqual || op == BinaryOp::GreaterThanEqual ||
        op == BinaryOp::Equal || op == BinaryOp::NotEqual ||
        op == BinaryOp::StrictEqual || op == BinaryOp::StrictNotEqual ||
        op == BinaryOp::In;
    // v0.3.0 §3.3: no implicit numeric conversion anywhere. Two operands of
    // the same native type are fine; anything else is CP3411.
    if (isNativeType(ln) && isNativeType(rn)) {
        if (ln.name == rn.name) {
            if (comparisonOp) return std::nullopt;
            return ln;
        }
        reportSuggestive(diagcode::kMixedTypeArithmetic, span,
                         mixedNativeMessage(ln, rn, "cannot mix"),
                         mixedNativeHints());
        return Type::error();
    }
    // Exactly one native operand: the other is `number` (f64) or a number
    // literal that did not adopt the native type.
    reportSuggestive(diagcode::kMixedTypeArithmetic, span,
                     mixedNativeMessage(ln, rn, "cannot mix"),
                     mixedNativeHints());
    return Type::error();
}

}  // namespace cp3
