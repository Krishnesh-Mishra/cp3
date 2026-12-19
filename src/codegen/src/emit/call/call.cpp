// =============================================================================
// src/codegen/src/emit/call.cpp - call lowering side tables (STYLE.md §8).
//
// The call dispatcher and its argument lowering live in emit/call_args.cpp;
// this unit keeps the lowering pieces that only a call needs but that do not
// share the CallBuilder state:
//
//   console.<member>(...)     -> the std/console family's lowering unit
//                                (src/std/console/codegen.cpp, D72)
//   new EventEmitter() / e.on/once/off/emit(...)  -> the builtin's lowering
//                                (cp3/async/emitter.hpp, D74)
//
// A callee with no callable lowering reports a type error rather than
// emitting a call to an undeclared C++ name.
// =============================================================================
#include "detail/generator/generator.h"

#include <optional>
#include <string>
#include <vector>

#include "detail/expr/listener.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

using namespace detail;

namespace {

// The value shapes `EventValue` can carry (cp3/async/emitter.hpp): the
// primitive values plus the two nullish ones.
bool eventValueShape(Shape s) {
    return s == Shape::Number || s == Shape::String || s == Shape::Bool ||
           s == Shape::Undefined || s == Shape::Null;
}

// True when a native integer type's every value fits `EventValue`'s exact
// int64 kind: signed widths up to 64 bits, unsigned widths up to 32. Wider
// native integers (u64, i128, u128, usize) stay unsupported, exactly as
// before, rather than wrapping silently into int64.
bool eventInt64Payload(const CppInfo& ec) {
    if (ec.shape != Shape::Native || !isNativeInteger(ec.type)) return false;
    const NativeTypeInfo* row = nativeById(ec.type.name);
    if (row == nullptr) return false;
    return row->isSigned ? row->bits <= 64 : row->bits <= 32;
}

// One parameter at `index` of a function-typed listener (the return slot is
// the last part, so the payload type is the part at `index`). A trailing
// array parameter is the rest indicator (`...args: any[]`): positions beyond
// the prefix are checked against the element type.
Type payloadTypeOfListener(const Type& fn, std::size_t index) {
    if (fn.kind != TypeKind::Function) return Type::unknown();
    const std::size_t count = fn.parts.size() > 0 ? fn.parts.size() - 1 : 0;
    if (count == 0) return Type::unknown();
    const bool rest = fn.parts[count - 1].kind == TypeKind::Array;
    if (rest) {
        if (index < count - 1) return fn.parts[index];
        const Type& array = fn.parts[count - 1];
        return !array.parts.empty() ? array.parts.front() : Type::unknown();
    }
    if (index >= count) return Type::unknown();
    return fn.parts[index];
}

// The contextual payload type of one payload position on a typed bus, from
// the Events map (a named member wins; a dynamic name falls back to the index
// signature). Empty when the bus is untyped / the map shape is unknown.
Type emitPayloadContext(const Type& recv, const Expr* nameArg, std::size_t index) {
    if (!detail::isEventEmitterType(recv) || recv.parts.empty())
        return Type::unknown();
    const Type& map = recv.parts[0];
    if (map.kind != TypeKind::Object) return Type::unknown();
    const ObjectModel* om = objectModelOf(map);
    if (om == nullptr || !om->isInterface) return Type::unknown();
    const Type* fn = nullptr;
    if (nameArg && nameArg->kind == NodeKind::StringLiteral) {
        const auto& sl = static_cast<const StringLiteral&>(*nameArg);
        if (const ObjectFieldModel* f = findObjectField(*om, sl.value)) {
            fn = &f->type;
        } else if (om->hasIndex) {
            fn = &om->indexType;
        }
    } else if (om->hasIndex) {
        fn = &om->indexType;
    }
    if (fn == nullptr) return Type::unknown();
    return payloadTypeOfListener(*fn, index);
}

// The interface model for a payload type, or nullptr when the type is not an
// interface object (interfaces travel boxed in their generated wrapper).
const ObjectModel* ifacePayloadModel(const Type& t) {
    if (t.kind != TypeKind::Object) return nullptr;
    const ObjectModel* om = objectModelOf(t);
    return (om != nullptr && om->isInterface) ? om : nullptr;
}

// True when every value of native integer `source` is representable in
// native integer `target` (the range-subset test behind the parseTo
// static_cast peephole): signed -> signed needs source bits <= target bits,
// unsigned -> signed needs source bits < target bits (the sign bit), and a
// signed source never fits an unsigned target.
bool nativeIntegerSubset(const Type& source, const Type& target) {
    if (!isNativeInteger(source) || !isNativeInteger(target)) return false;
    const NativeTypeInfo* src = nativeById(source.name);
    const NativeTypeInfo* tgt = nativeById(target.name);
    if (src == nullptr || tgt == nullptr) return false;
    if (tgt->isSigned) {
        return src->isSigned ? src->bits <= tgt->bits : src->bits < tgt->bits;
    }
    return !src->isSigned && src->bits <= tgt->bits;
}

}  // namespace

// `atob(text)` / `btoa(text)`: base64 <-> byte text (stdlib §03). The
// helpers live in the buffer family header; one string argument, exactly
// like the parse globals.
std::string Generator::emitBase64Builtin(const CallExpr& c,
                                          const std::string& name) {
    if (c.arguments.size() == 1 && c.arguments.front() &&
        c.arguments.front()->kind != NodeKind::SpreadElement) {
        needsBuffer_ = true;
        return "::cp3::runtime::buffer::" + name +
               "(::cp3::runtime::toString(" + expr(*c.arguments.front()) + "))";
    }
    reportCodegenError(c, diagcode::kArityMismatch,
                       name + "() takes exactly one argument (the text to "
                       "convert)");
    return "0.0";
}

// `structuredClone(value)`: the runtime deep copy (`cp3::runtime::clone`,
// the worker boundary primitive). One argument, any type.
std::string Generator::emitCloneBuiltin(const CallExpr& c) {
    if (c.arguments.empty() || !c.arguments.front() ||
        c.arguments.front()->kind == NodeKind::SpreadElement) {
        reportCodegenError(c, diagcode::kArityMismatch,
                           "structuredClone() takes exactly one argument");
        return "0.0";
    }
    return "::cp3::runtime::clone(" + expr(*c.arguments.front()) + ")";
}

// `parseTo(value, Type)` / `parseTo<Type>(value)`: the bidirectional scalar
// converter (ROADMAP). The target decides the coercion; a native source is
// cast to double first so the runtime overload set is unambiguous. A string
// target formats natively instead: the integral `toString` overload prints
// 64-bit values exactly, while a literal boolean source is folded to its
// value (sema already proved it is exactly `true` or `false`).
std::string Generator::emitParseToBuiltin(const CallExpr& c) {
    if (c.arguments.empty() || !c.arguments.front() ||
        c.arguments.front()->kind == NodeKind::SpreadElement) {
        reportCodegenError(c, diagcode::kArityMismatch,
                           "parseTo expects a value and a target type");
        return "0.0";
    }
    const Expr& arg = *c.arguments.front();
    const Type target = effectiveType(c);
    const auto saved = expected_;
    if ((isNativeInteger(target) || target == Type::native("f128")) && arg.kind == NodeKind::NumberLiteral) expected_ = target;
    const std::string value = expr(arg);
    expected_ = saved;
    if ((isNativeInteger(target) || target == Type::native("f128")) && arg.kind == NodeKind::NumberLiteral) return value;
    CppInfo tc = classify(target);
    if (!tc.representable) {
        reportTypeError(c, "type mismatch: parseTo's target type is not "
                           "supported");
        return "0.0";
    }
    const Type source = effectiveType(arg).literalBaseType();
    if (target == Type::native("f128")) {
        if (source.isString()) return "::cp3::runtime::parseF128(" + value + ")";
        return "::cp3::runtime::widenF128(" + value + ")";
    }
    if (source == Type::native("f128")) {
        if (target.isString()) return "::cp3::runtime::toString(" + value + ")";
        if (target.isBoolean()) return "cp3_truthy(" + value + ")";
        return "::cp3::runtime::narrowF128<" + tc.cpp + ">(" + value + ")";
    }
    // A numeric-ish source is cast to `double` before the runtime `toNumber`/
    // `toBoolean` overload set sees it (an 8/16/32/64-bit integer would be
    // ambiguous between the `double` and `bool` overloads otherwise). A
    // string/nullish source keeps its spelling (each has its own overload).
    const bool passThrough =
        source.kind == TypeKind::String || source.kind == TypeKind::Undefined ||
        source.kind == TypeKind::Null;
    const std::string asDouble =
        passThrough ? value : "static_cast<double>(" + value + ")";
    // v0.3.0 §3.6: never lose information silently.
    //   * a string source into a native numeric target goes through the exact
    //     text parsers (SyntaxError on bad text, RangeError on out-of-range or
    //     an inexact fraction -> integer);
    //   * a native integer source into a native integer target is narrowed
    //     exactly (integer -> integer, no `double` round-trip);
    //   * everything else keeps the double-based narrowing.
    if (target.kind == TypeKind::Native) {
        if (source.kind == TypeKind::String) {
            const NativeTypeInfo* row = nativeById(target.name);
            if (row != nullptr && row->cls == NativeClass::Integer) {
                return "::cp3::runtime::checked::integerFromText<" + tc.cpp +
                       ">(" + value + ", \"" + target.name + "\")";
            }
            return "::cp3::runtime::checked::floatingFromText<" + tc.cpp +
                   ">(" + value + ", \"" + target.name + "\")";
        }
        if (isNativeInteger(source)) {
            // Preserve the original integer until the conversion. A plain
            // static_cast is exact (checked::narrow would never throw)
            // when the source range is a subset of the target range, when
            // every source integer is exact in an f32 target (its 24-bit
            // mantissa), or when the argument is `expr % K` for a positive
            // literal K that fits both the source and the target (the
            // remainder magnitude is < K, and a negative remainder cannot
            // reach an unsigned target). Everything else stays checked.
            bool exact = nativeIntegerSubset(source, target);
            const NativeTypeInfo* srcRow = nativeById(source.name);
            const NativeTypeInfo* tgtRow = nativeById(target.name);
            if (!exact && srcRow != nullptr && tgtRow != nullptr &&
                tgtRow->cls == NativeClass::Float) {
                const int magnitudeBits =
                    srcRow->isSigned ? srcRow->bits - 1 : srcRow->bits;
                exact = magnitudeBits <= 24;
            }
            if (!exact && tgtRow != nullptr &&
                tgtRow->cls == NativeClass::Integer &&
                arg.kind == NodeKind::BinaryExpr) {
                const auto& bin = static_cast<const BinaryExpr&>(arg);
                if (bin.op == BinaryOp::Modulo && bin.left && bin.right) {
                    if (const auto k = integralLiteralValue(
                            *bin.right, &sema_, &numericConstBindings_);
                        k && *k > 0 &&
                        nativeCanRepresentLiteral(
                            target, static_cast<double>(*k)) &&
                        nativeCanRepresentLiteral(
                            source, static_cast<double>(*k))) {
                        const Type dividend =
                            effectiveType(*bin.left).literalBaseType();
                        const NativeTypeInfo* divRow =
                            isNativeInteger(dividend)
                                ? nativeById(dividend.name)
                                : nullptr;
                        exact = divRow != nullptr &&
                                (tgtRow->isSigned || !divRow->isSigned);
                    }
                }
            }
            if (exact) {
                return "static_cast<" + tc.cpp + ">(" + value + ")";
            }
            return "::cp3::runtime::checked::narrow<" + tc.cpp + ">(" + value +
                   ", \"" + target.name + "\")";
        }
        if (source.kind == TypeKind::F64 &&
            isNativeInteger(target) && arg.kind == NodeKind::IndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(arg);
            if (!index.optional && index.object &&
                effectiveType(*index.object).literalBaseType().kind == TypeKind::String) {
                // A string index presents a number, but it is always an exact
                // byte. Check the target range using integer conversion.
                return "::cp3::runtime::checked::narrow<" + tc.cpp +
                       ">(static_cast<std::uint8_t>(" + value + "), \"" + target.name + "\")";
            }
        }
        if (source.kind == TypeKind::F64 &&
            isNativeInteger(target) && arg.kind == NodeKind::BinaryExpr) {
            // `parseTo<N>(s[i] & MASK)` / `parseTo<N>(MASK & s[i])`: the
            // masked twin of the plain string-index arm above. The index
            // read presents a byte as a number (`byteAt` widened to
            // double) and traps out of range inside that read, so the
            // masked value is the byte's low bits: ToInt32 is the
            // identity on a byte in [0,255] and on a mask in [0, 2^31),
            // hence the integer `(byte & MASK)` is bit-for-bit the
            // generic double `band`. The byte text is the generic index
            // emission reused exactly once, so the trap stays inside it,
            // before the cast, as in the plain arm. The mask comes only
            // from `integralLiteralValue` (the Modulo arms' const
            // handling), the receiver is a plain identifier, and an
            // enum-typed index is excluded (its emission can report);
            // every other shape keeps the generic emission below.
            const auto& bin = static_cast<const BinaryExpr&>(arg);
            if (bin.op == BinaryOp::BitAnd && bin.left && bin.right) {
                const Expr* indexNode = nullptr;
                const Expr* maskNode = nullptr;
                if (bin.left->kind == NodeKind::IndexExpr &&
                    integralLiteralValue(*bin.right, &sema_,
                                         &numericConstBindings_)) {
                    indexNode = bin.left.get();
                    maskNode = bin.right.get();
                } else if (bin.right->kind == NodeKind::IndexExpr &&
                           integralLiteralValue(*bin.left, &sema_,
                                                &numericConstBindings_)) {
                    indexNode = bin.right.get();
                    maskNode = bin.left.get();
                }
                const auto mask =
                    maskNode ? integralLiteralValue(*maskNode, &sema_,
                                                    &numericConstBindings_)
                             : std::nullopt;
                if (indexNode && mask && *mask >= 0 &&
                    *mask < (std::int64_t{1} << 31)) {
                    const auto& index =
                        static_cast<const IndexExpr&>(*indexNode);
                    if (!index.optional && index.object && index.index &&
                        index.object->kind == NodeKind::Identifier &&
                        effectiveType(*index.object)
                                .literalBaseType()
                                .kind == TypeKind::String &&
                        info(*index.index).shape != Shape::Enum) {
                        const std::string byteText = expr(*indexNode);
                        const std::string masked =
                            "static_cast<std::uint8_t>(" + byteText + ") & " +
                            std::to_string(*mask);
                        const NativeTypeInfo* tgtRow =
                            nativeById(target.name);
                        const bool byteFitsTarget =
                            tgtRow != nullptr &&
                            tgtRow->cls == NativeClass::Integer &&
                            (tgtRow->isSigned ? tgtRow->bits > 8
                                              : tgtRow->bits >= 8);
                        if (byteFitsTarget) {
                            return "static_cast<" + tc.cpp + ">(" + masked +
                                   ")";
                        }
                        return "::cp3::runtime::checked::narrow<" + tc.cpp +
                               ">(" + masked + ", \"" + target.name + "\")";
                    }
                }
            }
        }
        if (source.kind == TypeKind::F64 &&
            isNativeInteger(target) && arg.kind == NodeKind::CallExpr) {
            // `parseTo<N>(s.charCodeAt(k))` on a plain identifier receiver
            // and index (a plain identifier, or one builtin unsigned
            // `parseTo` layer over it - see below): in-range reads are the
            // exact byte (double of a byte is exact, narrow still
            // range-checks the target), and
            // every out-of-range index (negative, fractional-negative,
            // NaN, past end) keeps the checked charCodeAt result bit-for-
            // bit through the fallback arm (NaN narrows to the same
            // RangeError). Restricting both operands to identifiers is
            // what makes the repeated emission side-effect-free. When
            // N's range covers every byte (every native integer except
            // i8, whose 127 max must keep trapping on bytes above it),
            // the in-range arm casts the byte directly and only the
            // out-of-range arm keeps the checked narrow.
            const auto& call = static_cast<const CallExpr&>(arg);
            if (!call.optional && call.callee &&
                call.callee->kind == NodeKind::MemberExpr &&
                call.arguments.size() == 1 && call.arguments.front() &&
                call.arguments.front()->kind != NodeKind::SpreadElement) {
                const auto& method =
                    static_cast<const MemberExpr&>(*call.callee);
                // The index is a plain identifier, or that identifier under
                // one builtin `parseTo<U>(counter)` layer with U an unsigned
                // native integer of at most 64 bits (u8/u16/u32/u64/usize).
                // The wrapper is transparent only through its converted
                // text: `idx` below is the generic emission of the whole
                // index expression, so the guard and the subscript test
                // and use the converted value exactly as the generic path
                // converts it - a negative signed or fractional `number`
                // counter traps in the guard's first conversion, bit-for-
                // bit the generic inner conversion, rather than wrapping
                // or truncating through a bare-counter guard. The builtin
                // test is the dispatch's own, in its strictest spelling
                // (the one the other peepholes use): identifier callee
                // named `parseTo`, not optional, angle-bracket form only,
                // and no user function, value or import binding shadowing
                // the name. Exactly one layer: a nested wrapper, a keyword-
                // form `parseTo`, or any other compound index (a sum, a
                // call) keeps the generic emission. The counter itself
                // must be a plain identifier of `number` or native-integer
                // type, never an enum: its repeated reading stays pure.
                const Expr* const indexArg = call.arguments.front().get();
                bool wrappedIndex = false;
                if (indexArg->kind == NodeKind::CallExpr) {
                    const auto& inner =
                        static_cast<const CallExpr&>(*indexArg);
                    const Expr* counter =
                        inner.arguments.size() == 1
                            ? inner.arguments.front().get()
                            : nullptr;
                    const Type innerTarget = effectiveType(inner);
                    const NativeTypeInfo* innerRow =
                        isNativeInteger(innerTarget)
                            ? nativeById(innerTarget.name)
                            : nullptr;
                    const Type counterType =
                        counter ? effectiveType(*counter).literalBaseType()
                                : Type::unknown();
                    wrappedIndex =
                        !inner.optional && inner.callee &&
                        inner.callee->kind == NodeKind::Identifier &&
                        static_cast<const Identifier&>(*inner.callee).name ==
                            "parseTo" &&
                        inner.typeArgs.size() == 1 &&
                        inner.typeArgs.front() &&
                        inner.arguments.size() == 1 && counter &&
                        counter->kind == NodeKind::Identifier &&
                        info(*counter).shape != Shape::Enum &&
                        !hasValueBinding("parseTo") &&
                        functions_.find("parseTo") == functions_.end() &&
                        importBindings_.find("parseTo") ==
                            importBindings_.end() &&
                        innerRow != nullptr &&
                        innerRow->cls == NativeClass::Integer &&
                        !innerRow->isSigned && innerRow->bits <= 64 &&
                        (counterType.kind == TypeKind::F64 ||
                         isNativeInteger(counterType));
                }
                if (!method.optional && method.property == "charCodeAt" &&
                    method.object &&
                    method.object->kind == NodeKind::Identifier &&
                    (indexArg->kind == NodeKind::Identifier ||
                     wrappedIndex) &&
                    effectiveType(*method.object)
                            .literalBaseType()
                            .kind == TypeKind::String) {
                    const std::string recv = expr(*method.object);
                    const std::string idx = expr(*indexArg);
                    // A wrapped index is already the unsigned conversion,
                    // so its `>= 0` half would be tautological; a plain
                    // identifier keeps the existing guard text unchanged.
                    const std::string guard =
                        wrappedIndex
                            ? idx + " < (" + recv + ").size()"
                            : idx + " >= 0 && " + idx + " < (" + recv +
                                  ").size()";
                    // [0,255] fits exactly when the unsigned max reaches
                    // 255 (bits >= 8) or the signed max does (bits > 8);
                    // every native integer target except i8 qualifies.
                    const NativeTypeInfo* tgtRow = nativeById(target.name);
                    const bool byteFitsTarget =
                        tgtRow != nullptr &&
                        tgtRow->cls == NativeClass::Integer &&
                        (tgtRow->isSigned ? tgtRow->bits > 8
                                          : tgtRow->bits >= 8);
                    if (byteFitsTarget) {
                        return "((" + guard + ") ? static_cast<" + tc.cpp +
                               ">(static_cast<unsigned char>((" + recv +
                               ")[static_cast<std::size_t>(" + idx +
                               ")])) : ::cp3::runtime::checked::narrow<" +
                               tc.cpp + ">(::cp3::runtime::toNumber(" + value +
                               "), \"" + target.name + "\"))";
                    }
                    return "::cp3::runtime::checked::narrow<" + tc.cpp +
                           ">((" + guard + ") ? static_cast<double>(" +
                           "static_cast<unsigned char>((" + recv +
                           ")[static_cast<std::size_t>(" + idx +
                           ")])) : ::cp3::runtime::toNumber(" + value +
                           "), \"" +
                           target.name + "\")";
                }
            }
        }
        // An explicit conversion is range-checked: narrowing a computed value
        // throws instead of truncating. Widening passes through unchanged.
        return "::cp3::runtime::checked::narrow<" + tc.cpp +
               ">(::cp3::runtime::toNumber(" + asDouble + "), \"" +
               target.name + "\")";
    }
    if (target.kind == TypeKind::Boolean) {
        if (source.kind == TypeKind::String) {
            // parseTo parses the boolean text, so "false" is false (plain
            // Boolean("false") is true; parseTo is not truthiness).
            if (arg.kind == NodeKind::StringLiteral) {
                return static_cast<const StringLiteral&>(arg).value == "true"
                           ? "true"
                           : "false";
            }
            return "(" + value + " == \"true\")";
        }
        return "::cp3::runtime::toBoolean(" + asDouble + ")";
    }
    if (target.kind == TypeKind::String) {
        return "::cp3::runtime::toString(" + value + ")";
    }
    if (source.kind == TypeKind::String) {
        return "::cp3::runtime::checked::floatingFromText<double>(" + value +
               ", \"f64\")";
    }
    if (isNativeInteger(source)) {
        // An integer whose magnitude needs at most 53 bits is exact in an
        // f64, so the checked narrowing can never throw (every <=32-bit
        // source qualifies; 64-bit sources do not in general). The same
        // holds for `expr % K` with a positive literal K that fits the
        // source: the remainder magnitude is < K <= 2^53.
        const NativeTypeInfo* srcRow = nativeById(source.name);
        bool exact =
            srcRow != nullptr &&
            (srcRow->isSigned ? srcRow->bits - 1 : srcRow->bits) <= 53;
        if (!exact && arg.kind == NodeKind::BinaryExpr) {
            const auto& bin = static_cast<const BinaryExpr&>(arg);
            if (bin.op == BinaryOp::Modulo && bin.right) {
                if (const auto k = integralLiteralValue(
                        *bin.right, &sema_, &numericConstBindings_);
                    k && *k > 0 &&
                    nativeCanRepresentLiteral(source,
                                              static_cast<double>(*k))) {
                    exact = true;
                }
            }
        }
        if (exact) {
            return "static_cast<double>(" + value + ")";
        }
        return "::cp3::runtime::checked::narrow<double>(" + value + ", \"f64\")";
    }
    return "::cp3::runtime::toNumber(" + asDouble + ")";
}

std::string Generator::emitCoercionBuiltin(const CallExpr& c, const std::string& name) {
    const Expr* arg = c.arguments.empty() ? nullptr : c.arguments.front().get();
    if (name != "Boolean") {
        if (!arg) return "false";
        const char* predicate = name == "isNaN" ? "isNaN" : "isFiniteNumber";
        return "::cp3::runtime::" + std::string(predicate) + "(" +
               expr(*arg) + ")";
    }
    if (arg == nullptr) {
        return "false";
    }
    if (arg->kind == NodeKind::SpreadElement) {
        const auto& spread = static_cast<const SpreadElement&>(*arg);
        if (!spread.argument) {
            return "false";
        }
        if (info(*spread.argument).shape != Shape::Array) {
            reportUnsupported(*arg, diagcode::kTypeMismatch,
                              "type mismatch: a spread argument must be an array");
            return "0.0";
        }
        const std::string src = expr(*spread.argument);
        return "[&]{ const auto& cp3_spread = " + src +
               "; return !cp3_spread->empty() && "
               "::cp3::runtime::toBoolean(cp3_spread->at(0)); }()";
    }
    std::string value = expr(*arg);
    if (info(*arg).shape == Shape::Native) {
        value = "static_cast<double>(" + value + ")";
    }
    return "::cp3::runtime::toBoolean(" + value + ")";
}

// `String(value)`: the scalar conversion global (DECISIONS D46). JS
// semantics (spec §03): no argument converts `undefined`, the extra
// arguments are ignored, and a spread contributes its elements as arguments -
// so only the first one is converted.
std::string Generator::emitStringBuiltin(const CallExpr& c) {
    const Expr* arg = c.arguments.empty() ? nullptr : c.arguments.front().get();
    if (arg == nullptr) {
        return "::cp3::runtime::toString(::cp3::runtime::undefined)";
    }
    if (arg->kind != NodeKind::SpreadElement) {
        return "::cp3::runtime::toString(" + expr(*arg) + ")";
    }
    const auto& spread = static_cast<const SpreadElement&>(*arg);
    if (!spread.argument) {
        return "::cp3::runtime::toString(::cp3::runtime::undefined)";
    }
    if (info(*spread.argument).shape != Shape::Array) {
        reportUnsupported(*arg, diagcode::kTypeMismatch,
                          "type mismatch: a spread argument must be an array");
        return "0.0";
    }
    // `String(...xs)` == `String(xs[0])`, and `String()` when the spread is
    // empty.
    const std::string src = expr(*spread.argument);
    return "[&]{ const auto& cp3_spread = " + src +
           "; if (cp3_spread->empty()) return "
           "::cp3::runtime::toString(::cp3::runtime::undefined); return "
           "::cp3::runtime::toString(cp3_spread->at(0)); }()";
}

bool Generator::isConsoleMember(const CallExpr& c) const {
    if (c.callee->kind != NodeKind::MemberExpr) return false;
    const auto& m = static_cast<const MemberExpr&>(*c.callee);
    if (!m.object || m.object->kind != NodeKind::Identifier) return false;
    if (static_cast<const Identifier&>(*m.object).name != "console") return false;
    // A user binding named `console` shadows the standard module: the call
    // belongs to that object, not to the std/console family.
    if (hasValueBinding("console")) return false;
    // The std/console family needs its import: without it the module's ABI is
    // not part of the program (the sema rejects the un-imported name with
    // CP3301 and the exact import statement).
    return consoleImported_;
}

// -----------------------------------------------------------------------------
// The builtin EventEmitter (D74): construction, listener values, method calls
// -----------------------------------------------------------------------------

std::string Generator::emitEventEmitterNew(const NewExpr& n) {
    if (!n.callee || n.callee->kind != NodeKind::Identifier) return std::string();
    if (static_cast<const Identifier&>(*n.callee).name != "EventEmitter") {
        return std::string();
    }
    needsEventEmitter_ = true;
    if (!n.arguments.empty()) {
        // The builtin has no constructor parameters (spec 14): an argument is
        // a program error, not a missing feature.
        reportCodegenError(n, diagcode::kArityMismatch,
                           "arity mismatch: EventEmitter's constructor takes no "
                           "arguments, got " +
                               std::to_string(n.arguments.size()));
    }
    // v0.2.4 typed buses: the Events map's declared members and its index
    // signature travel with the constructor, so the runtime can split events
    // into the declared tier (their own listeners only) and the dynamic tier
    // (onAny listeners) - and so `isValidEventName` means something. A map
    // the codegen model cannot see (an inline object type literal, a generic
    // map descriptor) compiles to the default bus, everything dynamic.
    const Type recv = effectiveType(n);
    const ObjectModel* om =
        (detail::isEventEmitterType(recv) && !recv.parts.empty() &&
         recv.parts[0].kind == TypeKind::Object)
            ? objectModelOf(recv.parts[0])
            : nullptr;
    if (om != nullptr && om->isInterface) {
        std::string keys;
        for (const ObjectFieldModel& f : om->fields) {
            if (!keys.empty()) keys += ", ";
            keys += cppStringLiteral(f.name);
        }
        std::string out = "::cp3::runtime::makeRef<::cp3::runtime::EventEmitter>(";
        out += "std::vector<std::string>{";
        out += keys;
        out += "}, ";
        out += om->hasIndex ? "true" : "false";
        out += ")";
        return out;
    }
    return "::cp3::runtime::makeRef<::cp3::runtime::EventEmitter>()";
}

// A listener value is boxed into a `Listener` (cp3/async/emitter.hpp), so
// every copy of the value shares one identity - what makes `off("go", h)`
// remove the earlier `on("go", h)` for the same local. An inline arrow is a
// fresh box per evaluation, so two inline arrows never match (JS function
// identity). The lowering itself lives in detail/listener.h.
std::string Generator::emitListenerValue(const Expr& e) {
    return detail::ListenerBuilder::value(*this, e);
}

std::string Generator::emitEventEmitterCall(const CallExpr& c,
                                             const MemberExpr& m) {
    needsEventEmitter_ = true;
    const std::string recv = "(" + expr(*m.object) + ")";
    if (m.property == "onAny" || m.property == "offAny") {
        // v0.2.4: the wildcard channel. `onAny` fires only for events outside
        // the map's declared member set (the runtime carries the keys and
        // routes emissions); a member-only map legal on nothing — report.
        if (c.arguments.size() != 1 || !c.arguments[0] ||
            c.arguments[0]->kind == NodeKind::SpreadElement) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: EventEmitter." + m.property +
                    " takes exactly 1 argument (the handler)");
            return "0.0";
        }
        const Type rt0 = effectiveType(*m.object);
        if (detail::isEventEmitterType(rt0) && !rt0.parts.empty() &&
            rt0.parts[0].kind == TypeKind::Object) {
            if (const ObjectModel* om = objectModelOf(rt0.parts[0]);
                om != nullptr && om->isInterface && !om->hasIndex) {
                reportTypeError(c, "type mismatch: `onAny` hears only "
                                   "dynamic events; the Events map has no "
                                   "index signature, so all its events are "
                                   "named");
                return "0.0";
            }
        }
        return recv + "->" + m.property + "(" +
               emitListenerValue(*c.arguments[0]) + ")";
    }
    if (m.property == "isValidEventName") {
        if (c.arguments.size() != 1 || !c.arguments[0] ||
            c.arguments[0]->kind == NodeKind::SpreadElement) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "arity mismatch: EventEmitter.isValidEventName "
                               "takes exactly 1 argument (the event name)");
            return "0.0";
        }
        return recv + "->isValidEventName(" + expr(*c.arguments[0]) + ")";
    }
    if (m.property == "on" || m.property == "once" || m.property == "off") {
        if (c.arguments.size() != 2 || !c.arguments[0] || !c.arguments[1] ||
            c.arguments[0]->kind == NodeKind::SpreadElement ||
            c.arguments[1]->kind == NodeKind::SpreadElement) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: EventEmitter." + m.property +
                    "() takes exactly 2 arguments (event, listener)");
            return "0.0";
        }
        return recv + "->" + m.property + "(" + expr(*c.arguments[0]) + ", " +
               emitListenerValue(*c.arguments[1]) + ")";
    }
    if (m.property == "emit") {
        // `emit(event, ...values)`: the values reach the listeners as erased
        // `EventValue`s (the runtime carries a list of them, not one). A
        // spread contributes its elements at its source position.
        if (c.arguments.empty() || !c.arguments.front()) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: EventEmitter.emit() takes an event name");
            return "0.0";
        }
        bool hasSpread = false;
        for (const auto& argPtr : c.arguments) {
            const Expr* arg = argPtr.get();
            if (arg && arg->kind == NodeKind::SpreadElement) hasSpread = true;
        }
        const Type rt0 = effectiveType(*m.object);
        const bool typed = rt0.kind == TypeKind::Class && !rt0.parts.empty() &&
                           detail::isEventEmitterType(rt0);
        const Expr* eventName =
            (c.arguments.size() == 0 || !c.arguments.front())
                ? nullptr
                : c.arguments.front().get();
        // Push one direct payload argument onto a `cp3_vals` vector (or return
        // it inline for the small-payload fast path). A typed bus's object
        // payloads travel as handles; everything else must be a primitive
        // the erased `EventValue` carries.
        const auto payloadOf = [&](const Expr& arg, std::size_t index) -> std::string {
            // The declared payload decides the box (v0.2.4 typed buses): an
            // interface payload travels boxed in its generated wrapper so the
            // listener can rebuild a wrapper value out of the erased handle.
            const Type context = emitPayloadContext(rt0, eventName, index);
            const ObjectModel* wm = ifacePayloadModel(context);
            if (wm == nullptr) wm = ifacePayloadModel(effectiveType(arg));
            if (wm != nullptr)
                return "::cp3::runtime::EventValue(std::static_pointer_cast<void>(std::make_shared<" +
                       wm->wrapper + ">(" + expr(arg) + ")))";
            const CppInfo ec = classify(effectiveType(arg));
            if (eventValueShape(ec.shape))
                return "::cp3::runtime::EventValue(" + expr(arg) + ")";
            // A native integer payload travels in the exact int64 kind; the
            // cast is spelled out so overload resolution never has to rank
            // an implicit integer conversion against `double`/`bool`.
            if (eventInt64Payload(ec))
                return "::cp3::runtime::EventValue(static_cast<std::int64_t>(" +
                       expr(arg) + "))";
            return "::cp3::runtime::EventValue(std::static_pointer_cast<void>(" +
                   expr(arg) + "))";
        };
        const auto checkPayload = [&](const Expr& arg, bool typed) -> bool {
            const CppInfo ec = classify(effectiveType(arg));
            const bool okPayload = eventValueShape(ec.shape) ||
                                   eventInt64Payload(ec) ||
                                   (typed && ec.representable &&
                                    (ec.shape == Shape::ClassRef ||
                                     ec.shape == Shape::Object));
            if (okPayload) return true;
            reportTypeError(arg, typed ? "type mismatch: an emitted value is "
                                        "not a well-formed payload for this "
                                        "bus"
                                      : "type mismatch: an emitted value must be a "
                                        "primitive value (null, number, boolean, "
                                        "string or undefined); an object payload "
                                        "needs an EventEmitter<Events> typed bus");
            return false;
        };
        if (hasSpread) {
            std::string event;
            const Expr* head = c.arguments.front().get();
            if (head->kind == NodeKind::SpreadElement) {
                // `emit(...args)`: the first element names the event.
                const auto& spread = static_cast<const SpreadElement&>(*head);
                if (!spread.argument) {
                    reportCodegenError(
                        c, diagcode::kArityMismatch,
                        "arity mismatch: EventEmitter.emit() takes an event "
                        "name");
                    return "0.0";
                }
                event = spreadFirstText(spread, "std::string");
                if (event.empty()) {
                    reportTypeError(
                        *head,
                        "type mismatch: the event name must be a string");
                    return "0.0";
                }
            } else {
                event = expr(*head);
            }
            std::string values =
                "std::vector<::cp3::runtime::EventValue> cp3_vals;";
            for (std::size_t i = 1; i < c.arguments.size(); ++i) {
                const Expr* arg = c.arguments[i].get();
                if (!arg) continue;
                if (arg->kind == NodeKind::SpreadElement) {
                    const auto& spread =
                        static_cast<const SpreadElement&>(*arg);
                    if (!spread.argument) continue;
                    const Type at = effectiveType(*spread.argument);
                    const CppInfo ec =
                        at.kind == TypeKind::Array && !at.parts.empty()
                            ? classify(at.parts.front())
                            : CppInfo{};
                    if (!ec.representable ||
                        !(eventValueShape(ec.shape) || eventInt64Payload(ec) ||
                          (typed && (ec.shape == Shape::ClassRef ||
                                     ec.shape == Shape::Object)))) {
                        reportTypeError(
                            *arg,
                            "type mismatch: an emitted value must be a "
                            "primitive value (null, number, boolean, string "
                            "or undefined); an object payload needs an "
                            "EventEmitter<Events> typed bus");
                        return "0.0";
                    }
                    if (eventValueShape(ec.shape)) {
                        values += " { const auto& cp3_s = " +
                                  expr(*spread.argument) +
                                  "; for (const auto& cp3_e : *cp3_s) "
                                  "cp3_vals.push_back("
                                  "::cp3::runtime::EventValue(cp3_e)); }";
                        continue;
                    }
                    if (eventInt64Payload(ec)) {
                        values += " { const auto& cp3_s = " +
                                  expr(*spread.argument) +
                                  "; for (const auto& cp3_e : *cp3_s) "
                                  "cp3_vals.push_back("
                                  "::cp3::runtime::EventValue("
                                  "static_cast<std::int64_t>(cp3_e))); }";
                        continue;
                    }
                    // An interface payload travels boxed in its wrapper
                    // (the direct-argument rule above).
                    const Type spreadCtx = emitPayloadContext(rt0, eventName, i - 1);
                    const Type spreadElem = at.kind == TypeKind::Array && !at.parts.empty()
                                                ? at.parts.front()
                                                : Type::unknown();
                    const ObjectModel* wm = ifacePayloadModel(spreadCtx);
                    if (wm == nullptr) wm = ifacePayloadModel(spreadElem);
                    if (wm != nullptr) {
                        values += " { const auto& cp3_s = " +
                                  expr(*spread.argument) +
                                  "; for (const auto& cp3_e : *cp3_s) "
                                  "cp3_vals.push_back("
                                  "::cp3::runtime::EventValue(std::"
                                  "static_pointer_cast<void>(std::make_shared<" +
                                  wm->wrapper + ">(cp3_e)))); }";
                        continue;
                    }
                    values += " { const auto& cp3_s = " +
                              expr(*spread.argument) +
                              "; for (const auto& cp3_e : *cp3_s) "
                              "cp3_vals.push_back("
                              "::cp3::runtime::EventValue(std::"
                              "static_pointer_cast<void>(cp3_e))); }";
                    continue;
                }
                values += " cp3_vals.push_back(" + payloadOf(*arg, i - 1) + ");";
            }
            return "[&]{ " + values + " return " + recv + "->emit(" + event +
                   ", cp3_vals); }()";
        }
        // The direct arguments need the same check the spread path already
        // applies (and, on a typed bus, the less strict check used for it).
        for (std::size_t i = 1; i < c.arguments.size(); ++i) {
            const Expr* arg = c.arguments[i].get();
            if (!arg) continue;
            if (!checkPayload(*arg, typed)) return "0.0";
        }
        std::string text = recv + "->emit(" + expr(*c.arguments.front());
        std::vector<std::string> values;
        for (std::size_t i = 1; i < c.arguments.size(); ++i) {
            values.push_back(payloadOf(*c.arguments[i], i - 1));
        }
        if (values.size() == 1) {
            text += ", " + values.front();
        } else if (values.size() == 2 || values.size() == 3) {
            for (const std::string& value : values) text += ", " + value;
        } else if (values.size() > 3) {
            text += ", std::vector<::cp3::runtime::EventValue>{";
            for (const std::string& value : values) text += value + ", ";
            text += "}";
        }
        return text + ")";
    }
    reportCodegenError(c, diagcode::kTypeMismatch,
                       "type mismatch: EventEmitter has no method '" +
                           m.property + "'");
    return "0.0";
}

// -----------------------------------------------------------------------------
// The listener lowering (detail/listener.h)
// -----------------------------------------------------------------------------

namespace detail {

namespace {

// The runtime hands a listener at most this many values (the listener's
// parameter count is the callable's arity).
constexpr std::size_t kMaxListenerParams = 8;

// One listener parameter: the erased value's name, the C++ text the callable
// receives it as, and whether the declared type asks for a conversion.
struct ParamValue {
    std::string name;
    std::string arg;
    bool typed = false;
};

// The parameter's value: the erased `EventValue` when the declared type is
// not a primitive (the erased value carries a primitive only), else the
// converted value. False when the declared type has no conversion at all.
bool paramValue(const Type& paramType, std::size_t index, ParamValue& out) {
    out.name = "cp3_arg" + std::to_string(index);
    const CppInfo ci = classify(paramType);
    if (!ci.representable || ci.shape == Shape::Void) {
        out.arg = out.name;
        return true;
    }
    if (ci.shape == Shape::String) {
        out.typed = true;
        out.arg = out.name + ".toString()";
        return true;
    }
    if (ci.shape == Shape::Number) {
        out.typed = true;
        out.arg = out.name + ".toNumber()";
        return true;
    }
    if (ci.shape == Shape::Bool) {
        out.typed = true;
        out.arg = out.name + ".truthy()";
        return true;
    }
    // A native integer parameter reads the exact int64 kind (a `number`
    // payload converts through `toInt64()`'s saturating `toNumber` path).
    if (eventInt64Payload(ci)) {
        out.typed = true;
        out.arg = "static_cast<" + ci.cpp + ">(" + out.name + ".toInt64())";
        return true;
    }
    // An object payload: the bus carries the handle directly (typed buses
    // only); the listener holds it as the declared handle type. An interface
    // travels boxed in its generated wrapper: dereference the cast handle and
    // copy out a wrapper value (the declared parameter's spelling).
    if (ci.shape == Shape::ClassRef || ci.shape == Shape::Object) {
        if (ci.shape == Shape::Object) {
            if (const ObjectModel* om = objectModelOf(paramType);
                om != nullptr && om->isInterface) {
                out.typed = true;
                out.arg = "*" + out.name + ".objectCast<" + om->wrapper + ">()";
                return true;
            }
        }
        std::string inner = ci.cpp;
        const std::size_t lt = inner.find("<");
        if (lt != std::string::npos) {
            inner = inner.substr(lt + 1);
            if (!inner.empty() && inner.back() == '>') inner.pop_back();
        }
        out.typed = true;
        out.arg = out.name + ".objectCast<" + inner + ">()";
        return true;
    }
    return false;
}

// The box call: with the identity when the boxed value has an address (the
// same value boxed twice is the same listener), without one otherwise.
std::string boxText(const std::string& callable, const std::string& id) {
    if (id.empty()) return "::cp3::runtime::Listener::box(" + callable + ")";
    return "::cp3::runtime::Listener::boxIdentified(" + callable + ", " + id +
           ")";
}

// The adapter around a listener callable: the erased values arrive as the
// parameters and the call passes them on (converted where the declared type
// asks for it). The captured callable is `mutable` (the arrow's own lambda
// is), so the adapter is too.
std::string adapterText(const std::string& callable,
                         const std::vector<ParamValue>& params) {
    std::string list;
    std::string call;
    for (const ParamValue& param : params) {
        if (!list.empty()) list += ", ";
        list += "const ::cp3::runtime::EventValue& " + param.name;
        if (!call.empty()) call += ", ";
        call += param.arg;
    }
    return "[cp3_l = " + callable + "](" + list + ") mutable { cp3_l(" + call +
           "); }";
}

}  // namespace

std::vector<Type> ListenerBuilder::paramTypes(Generator& g,
                                               const ArrowFunction& a) {
    // The resolution mirrors emit/arrow.cpp's own: the annotation wins, then
    // sema's parameter type, then the type the context expects.
    std::optional<Type> expectedFn;
    if (g.expected_ && g.expected_->kind == TypeKind::Function) {
        expectedFn = *g.expected_;
    }
    const auto fnIt = g.sema_.functions.find(a.nodeId);
    std::vector<Type> out;
    out.reserve(a.params.size());
    for (std::size_t i = 0; i < a.params.size(); ++i) {
        const Parameter* p = a.params[i].get();
        if (!p) {
            out.push_back(Type::unknown());
            continue;
        }
        std::optional<Type> type;
        if (p->type) {
            if (auto t = g.typeOfNode(*p->type)) type = t;
        }
        if (!type && fnIt != g.sema_.functions.end() &&
            i < fnIt->second.paramTypes.size()) {
            type = fnIt->second.paramTypes[i];
        }
        if (!type && expectedFn && expectedFn->kind == TypeKind::Function &&
            i + 1 < expectedFn->parts.size()) {
            type = expectedFn->parts[i];
        }
        out.push_back(type ? *type : Type::unknown());
    }
    return out;
}

std::string ListenerBuilder::arrow(Generator& g, const ArrowFunction& a) {
    const std::vector<Type> params = paramTypes(g, a);
    if (params.size() > kMaxListenerParams) {
        g.reportCodegenError(a, diagcode::kTypeMismatch,
                             "a listener takes at most 8 values");
        return std::string();
    }
    std::vector<ParamValue> values;
    bool typed = false;
    for (std::size_t i = 0; i < params.size(); ++i) {
        ParamValue value;
        if (!paramValue(params[i], i, value)) {
            g.reportTypeError(
                a,
                "type mismatch: a listener parameter must be a primitive "
                "value (number, string, boolean, null or undefined)");
            return std::string();
        }
        typed = typed || value.typed;
        values.push_back(value);
    }
    g.needsEventEmitter_ = true;
    const std::string lambda = g.emitArrow(a, {}, /*byValue=*/true);
    if (lambda.empty()) {
        g.reportTypeError(
            a, "type mismatch: this function value cannot be used as a "
               "listener");
        return std::string();
    }
    if (!typed) {
        // The lambda takes the emitted values as they are.
        return "::cp3::runtime::Listener::box(" + lambda + ")";
    }
    return "::cp3::runtime::Listener::box(" + adapterText(lambda, values) + ")";
}

std::string ListenerBuilder::named(Generator& g, const Expr& e) {
    const std::string& name = static_cast<const Identifier&>(e).name;
    const auto it = g.functionDecls_.find(name);
    const FunctionDeclaration* decl =
        it != g.functionDecls_.end() ? it->second : nullptr;
    if (decl == nullptr) {
        g.reportTypeError(
            e, "type mismatch: this function cannot be used as a listener "
               "value");
        return std::string();
    }
    if (!decl->typeParams.empty()) {
        g.reportTypeError(
            e,
            "type mismatch: a generic function cannot be used as a listener "
            "value");
        return std::string();
    }
    if (decl->params.size() > kMaxListenerParams) {
        g.reportCodegenError(e, diagcode::kTypeMismatch,
                             "a listener takes at most 8 values");
        return std::string();
    }
    const std::string fn = g.moduleRef(name);
    std::vector<ParamValue> values;
    bool typed = false;
    for (std::size_t i = 0; i < decl->params.size(); ++i) {
        const Parameter* p = decl->params[i].get();
        if (!p) {
            g.reportTypeError(
                e, "type mismatch: a listener parameter has no type");
            return std::string();
        }
        const std::optional<Type> type = g.parameterType(*p, *decl, i);
        if (!type) {
            g.reportTypeError(
                e, "type mismatch: a listener parameter has no type");
            return std::string();
        }
        ParamValue value;
        if (!paramValue(*type, i, value)) {
            g.reportTypeError(
                e,
                "type mismatch: a listener parameter must be a primitive "
                "value (number, string, boolean, null or undefined)");
            return std::string();
        }
        typed = typed || value.typed;
        values.push_back(value);
    }
    g.needsEventEmitter_ = true;
    // The box carries the function's address: every box of it is the same
    // listener, so `off(event, handler)` removes the one `on` registered.
    const std::string id = "reinterpret_cast<const void*>(&" + fn + ")";
    return boxText(typed ? adapterText(fn, values) : fn, id);
}

std::string ListenerBuilder::functionValue(Generator& g, const Expr& e,
                                             const Type& fnType) {
    if (fnType.parts.size() > kMaxListenerParams) {
        g.reportCodegenError(e, diagcode::kTypeMismatch,
                             "a listener takes at most 8 values");
        return std::string();
    }
    std::vector<ParamValue> values;
    bool typed = false;
    for (std::size_t i = 0; i + 1 < fnType.parts.size(); ++i) {
        ParamValue value;
        if (!paramValue(fnType.parts[i], i, value)) {
            g.reportTypeError(
                e,
                "type mismatch: a listener parameter must be a primitive "
                "value (number, string, boolean, null or undefined)");
            return std::string();
        }
        typed = typed || value.typed;
        values.push_back(value);
    }
    g.needsEventEmitter_ = true;
    const std::string value = g.expr(e);
    // The box carries the value's address: every box of it is the same
    // listener, so `off(event, h)` removes the one `on` registered. A value
    // with no address (a call's result) is boxed without one: it is a fresh
    // listener every time, as it is in JS.
    const std::string id = e.kind == NodeKind::Identifier
                                ? "reinterpret_cast<const void*>(&" + value + ")"
                                : std::string();
    return boxText(typed ? adapterText(value, values) : value, id);
}

std::string ListenerBuilder::value(Generator& g, const Expr& e) {
    // An inline arrow: the lambda is the boxed callable. A failure inside the
    // arrow lowering has already reported the precise parameter error.
    if (e.kind == NodeKind::ArrowFunction) {
        const std::string boxed =
            arrow(g, static_cast<const ArrowFunction&>(e));
        if (!boxed.empty()) return boxed;
        return "::cp3::runtime::Listener()";
    }
    // A named function declaration: the C++ function is the boxed callable.
    if (e.kind == NodeKind::Identifier &&
        g.functions_.count(static_cast<const Identifier&>(e).name) != 0) {
        const std::string boxed = named(g, e);
        if (!boxed.empty()) return boxed;
        return "::cp3::runtime::Listener()";
    }
    // A function-typed value that is already a box: the same identity.
    const CppInfo ci = g.info(e);
    if (ci.representable && ci.shape == Shape::Listener) {
        g.needsEventEmitter_ = true;
        return g.expr(e);
    }
    // A function value with a typed signature (a `std::function`): box it.
    if (ci.representable && ci.shape == Shape::Function) {
        const std::string boxed = functionValue(g, e, ci.type);
        if (!boxed.empty()) return boxed;
        return "::cp3::runtime::Listener()";
    }
    g.reportTypeError(
        e, "type mismatch: this value is not callable as a listener");
    return "::cp3::runtime::Listener()";
}

}  // namespace detail

}  // namespace cp3
