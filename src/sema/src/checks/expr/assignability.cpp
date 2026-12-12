// =============================================================================
// src/sema/src/checks/assignability.cpp - assignability + object-diff diagnostics.
//
// Owns `wouldAccept` (the structural assignability predicate, which layers the
// private shape model on top of the frozen `isAssignable`), the object-shape
// helper `objectAccepts`, the `checkAssign` entry point that reports
// kTypeMismatch / kUnknownType, and `emitObjectDiff` (kMissingProperty /
// kTypeMismatch / kExcessProperty).
// =============================================================================
#include "detail/analyzer.h"

#include <algorithm>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

bool Analyzer::wouldAccept(const Type& from, const Type& to, bool freshLiteral) {
    if (from.isError() || to.isError()) return true;
    // Ambient values (imports, builtins, `new`, out-of-scope constructs we
    // model permissively) and unresolved generic type parameters are not
    // concrete, so treating them like `unknown` keeps M1 honest without
    // emitting spurious cascades.
    if (isAmbientType(from) || from.kind == TypeKind::TypeParam) return true;
    if (from.isUnknown()) {
        return to.isUnknown() || isAmbientType(to) || to.isVoid() ||
               to.kind == TypeKind::TypeParam;
    }
    if (to.isUnknown() || isAmbientType(to) || to.isVoid() ||
        to.kind == TypeKind::TypeParam) {
        return true;
    }
    // v0.3.0 §3.3: native mode has no implicit numeric conversions. A native
    // value flows only into its own type; an integral literal still adopts the
    // declared native target by range. A native value never flows into `number`
    // (f64) or out of it - `parseTo<T>(x)` is the one explicit form. A
    // union/nullable target is handled by the union branch below (its parts
    // get the same rule).
    if (!to.isUnion() && !to.isNullable() &&
        (isNativeType(from) || isNativeType(to))) {
        if (from.isLiteral() && from.literalBase == TypeKind::Number &&
            isNativeType(to)) {
            return nativeCanRepresentLiteral(to, from);
        }
        if (isNativeType(from) && isNativeType(to)) {
            return from.name == to.name;
        }
        return false;
    }
    // A number-backed enum is an integer under the hood: assignable to
    // `number` (spec 04 / TS parity). A string-backed enum has no numeric
    // reading and stays unassignable to `number`, and `number` does not flow
    // back into any enum implicitly (CP3401).
    if (from.kind == TypeKind::Enum && to.kind == TypeKind::Number) {
        const auto found = enums_.find(from.name);
        return found != enums_.end() && !found->second.stringBacked;
    }
    if (isAssignable(from, to)) return true;
    if (from.isUnion() && to.isUnion() &&
        std::all_of(from.parts.begin(), from.parts.end(), isNativeTaggedUnionMember) &&
        std::is_permutation(from.parts.begin(), from.parts.end(), to.parts.begin(), to.parts.end())) {
        return true;
    }
    // User classes (spec 15): structural conformance to an
    // interface/object shape, literal-to-class, and derived-to-base.
    if (from.kind == TypeKind::Class && to.kind == TypeKind::Object) {
        if (const ClassInfo* ci = findClass(from.name)) {
            return classConformsToShape(*ci, to);
        }
    }
    if (from.kind == TypeKind::Object && to.kind == TypeKind::Class) {
        if (const ClassInfo* ci = findClass(to.name)) {
            // A class with a constructor is made with `new`; an object literal
            // is not one of its instances. cp3 follows TypeScript here (the
            // spec owner's ruling), so the literal never conforms.
            if (ci->hasCtor) return false;
            return literalConformsToClass(from, *ci, freshLiteral);
        }
    }
    if (from.kind == TypeKind::Class && to.kind == TypeKind::Class &&
        !to.name.empty()) {
        if (const ClassInfo* ci = findClass(from.name)) {
            return classIsOrDerivesFrom(*ci, to.name);
        }
    }
    if (from.kind == TypeKind::Array && to.kind == TypeKind::Array) {
        return wouldAccept(elemOf(from), elemOf(to), false);
    }
    if (isTupleType(to) && from.kind == TypeKind::Array) {
        return false;  // needs the AST; handled by checkArrayLiteral
    }
    if (isTupleType(from) && to.kind == TypeKind::Array) {
        Shape* sh = shapeOf(from);
        if (sh && !sh->tupleElems.empty()) {
            return wouldAccept(Type::unionOf(sh->tupleElems), elemOf(to), false);
        }
        return false;
    }
    if (from.kind == TypeKind::Object && to.kind == TypeKind::Object) {
        return objectAccepts(from, to, freshLiteral);
    }
    if (to.isUnion() || to.isNullable()) {
        for (const Type& m : to.parts) {
            if (wouldAccept(from, m, freshLiteral)) return true;
        }
        return false;
    }
    if (from.isUnion()) {
        for (const Type& m : from.parts) {
            if (!wouldAccept(m, to, false)) return false;
        }
        return true;
    }
    if (from.isNullable()) {
        if (!hasNullish(to)) return false;
        for (const Type& m : from.parts) {
            if (!wouldAccept(m, to, false)) return false;
        }
        return true;
    }
    if (from.kind == TypeKind::Function && to.kind == TypeKind::Function) {
        return true;  // structural function compatibility is deferred
    }
    if (from.kind == TypeKind::Array && isTupleType(to)) return false;
    return false;
}

bool Analyzer::objectAccepts(const Type& from, const Type& to, bool fresh) {
    Shape* fromShape = shapeOf(from);
    Shape* toShape = shapeOf(to);
    if (!toShape) return true;
    if (toShape->open) return true;
    if (!fromShape) return false;
    if (fromShape->open) return true;
    // The target has an index signature: any string key is accepted there, so
    // excess-property checks for the source are unconstrained; every source
    // field (and the source's own index signature) must accept the target's
    // index value type. Members the target names explicitly keep the member
    // rule (source members are looked up by name first).
    if (toShape->hasIndex) {
        for (const Field& ff : fromShape->fields) {
            if (!wouldAccept(ff.type, toShape->indexType, false)) return false;
        }
        if (fromShape->hasIndex &&
            !wouldAccept(fromShape->indexType, toShape->indexType, false)) {
            return false;
        }
        for (const Field& tf : toShape->fields) {
            const Field* ff = findField(fromShape, tf.name);
            if (ff && !wouldAccept(ff->type, tf.type, false)) return false;
        }
        return true;
    }
    // The source has an index signature: required members of `to` may also be
    // satisfied through the source's index value type.
    for (const Field& tf : toShape->fields) {
        const Field* ff = findField(fromShape, tf.name);
        if (!ff) {
            if (fromShape->hasIndex) {
                if (!wouldAccept(fromShape->indexType, tf.type, false)) {
                    return false;
                }
                continue;
            }
            if (tf.optional) continue;
            return false;
        }
        if (!wouldAccept(ff->type, tf.type, false)) return false;
    }
    if (fresh) {
        for (const Field& ff : fromShape->fields) {
            if (!findField(toShape, ff.name) && !toShape->hasIndex) return false;
        }
    }
    return true;
}

void Analyzer::checkAssign(const Type& from, const Type& to,
                           const SourceSpan& span, bool freshLiteral) {
    if (wouldAccept(from, to, freshLiteral)) return;
    if (from.isDecimalString() && to.isNumber()) {
        reportSuggestive(diagcode::kTypeMismatch, span,
            "type mismatch: " + describe(from) + " preserves the exact native integer. "
            "Use parseInt(value, 10) if a number is needed and precision loss is acceptable.",
            {"keep the value as a string to preserve all digits"});
        return;
    }
    if (from.isUnknown() && !to.isUnknown() && !isAmbientType(to) &&
        !to.isVoid()) {
        report(diagcode::kUnknownType, span,
               "value of type 'unknown' is not assignable to '" + pretty(to) +
                   "' without a type check");
        return;
    }
    if (to.kind == TypeKind::Object && !isAmbientType(to) &&
        from.kind == TypeKind::Object) {
        if (emitObjectDiff(from, to, span, freshLiteral)) return;
    }
    if (from.kind == TypeKind::Object && to.kind == TypeKind::Class &&
        !to.name.empty()) {
        const ClassInfo* ci = findClass(to.name);
        if (ci != nullptr && ci->hasCtor) {
            // A class with a constructor is made with `new`. TypeScript
            // rejects an object literal for such a class, and so does cp3.
            report(diagcode::kTypeMismatch, span,
                   "type mismatch: an object literal is not assignable to type '" +
                       pretty(to) +
                       "': a class with a constructor must be created with `new " +
                       to.name + "(...)`");
            return;
        }
    }
    if (emitClassAssignDiff(from, to, span, freshLiteral)) return;
    if (isTupleType(to) && from.kind == TypeKind::Array) {
        report(diagcode::kTypeMismatch, span,
               "type mismatch: array literal does not match tuple type '" +
                   pretty(to) + "'");
        return;
    }
    // A failed conversion between native numeric types is worth naming the
    // exact rule (v0.3.0 §3.3): native mode has no implicit numeric
    // conversions, so the fix is always an explicit `parseTo<T>(x)`. A
    // union/nullable target is handled by the union assignability above.
    if (!to.isUnion() && !to.isNullable() &&
        (isNativeType(from) || isNativeType(to))) {
        const bool scalarFrom =
            isNativeType(from) || from.kind == TypeKind::Number ||
            (from.isLiteral() && from.literalBase == TypeKind::Number);
        const bool scalarTo = isNativeType(to) || to.kind == TypeKind::Number;
        if (scalarFrom && scalarTo) {
            reportSuggestive(
                diagcode::kMixedTypeArithmetic, span,
                "type mismatch: native mode has no implicit numeric conversion "
                "from '" +
                    pretty(from) + "' to '" + pretty(to) +
                    "'; convert explicitly with parseTo<T>(x)",
                {"convert the value explicitly with parseTo<T>(x), e.g. "
                 "parseTo(x, i32) or parseTo(x, f64)"});
            return;
        }
    }
    report(diagcode::kTypeMismatch, span,
           "type mismatch: cannot assign '" + pretty(from) + "' to '" +
               pretty(to) + "'");
}

bool Analyzer::emitObjectDiff(const Type& from, const Type& to,
                              const SourceSpan& span, bool fresh) {
    Shape* fromShape = shapeOf(from);
    Shape* toShape = shapeOf(to);
    if (!fromShape || !toShape) return false;
    for (const Field& tf : toShape->fields) {
        const Field* ff = findField(fromShape, tf.name);
        if (!ff) {
            if (tf.optional) continue;
            report(diagcode::kMissingProperty, span,
                   "missing required property '" + tf.name +
                       "' in object literal");
            return true;
        }
        if (!wouldAccept(ff->type, tf.type, false)) {
            report(diagcode::kTypeMismatch, span,
                   "type mismatch: property '" + tf.name + "' has type '" +
                       pretty(ff->type) + "' but '" + pretty(tf.type) +
                       "' is required");
            return true;
        }
    }
    if (fresh) {
        for (const Field& ff : fromShape->fields) {
            if (!findField(toShape, ff.name)) {
                report(diagcode::kExcessProperty, span,
                       "excess property '" + ff.name +
                           "' is not part of the target type");
                return true;
            }
        }
    }
    return false;
}

}  // namespace cp3
