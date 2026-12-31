// =============================================================================
// src/std/data/codegen.cpp - `std/data` `Buffer`/`Blob`/`File` lowering.
//
// OWNERSHIP: the std/data family (src/std/data/**). One per-module lowering
// unit; the core dispatch rows already exist (emit/std/common.cpp's
// emitBuiltinCall / emitBuiltinMember, expr.cpp's emitNewExprValue and
// type_map.cpp's classify), so the rest of codegen needs only the mirrored
// one-line hooks.
//
// Every documented form lowers onto the header-only runtime surface in
// cp3/std/data.hpp (namespace cp3::runtime::buffer):
//   Buffer.from(input[, enc]) -> buffer::from(input[, enc]) (string forms keep
//                                the fused-concat fast path)
//   Buffer.from(arrayBuffer[, off[, len]])
//                                -> buffer::fromArrayBuffer(...) (a copy)
//   Buffer.from(typedArray)/Buffer.from(dataView)
//                                -> buffer::fromTypedArray/fromDataView (a copy
//                                of the viewed bytes; templated, per-tag free)
//   Buffer.alloc[KUnsafe](size) -> buffer::alloc[KUnsafe](size)
//   Buffer.concat(list[, n]) / byteLength / isBuffer / isEncoding / compare
//                             -> buffer::<same name>(...)
//   buf.toString([enc])       -> buffer::toString(buf[, enc])
//   buf.slice(start[, end])   -> buffer::slice(buf, start[, end])
//   buf.subarray(start[, end]) -> buffer::slice(buf, int64 bounds) in a native
//                                project (identical clamping, no double
//                                round trip); the member form otherwise
//   buf.<method>(...)         -> (buf).<method>(...) for the Node instance
//                                surface (runtime names match Node's), except
//   buf.toJSON()              -> the { type, data } shape aggregate
//   buf.toBase64(options)     -> (buf).toBase64With(url, omitPadding)
//   buf.length                -> buffer::size(buf)
//   new Blob(parts, opts?)    -> Blob(assembledBytes, type)
//   new File(parts, name, opts?) -> File(assembledBytes, type, name, lastMod)
//   blob.stream().on(ev, cb)  -> (handle).on(ev, listener)
// A member outside the documented table reports CP3305 at the use site. The
// C++ spellings are `::cp3::runtime::buffer::Buffer` / `::Blob` / `::File` /
// `::BlobStream`; `needsBuffer_` makes buildSource add the include (and the
// cp3_ts/cp3_truthy overloads for Buffer).
// =============================================================================
#include "detail/generator/generator.h"

#include <string>
#include <vector>

#include "detail/int/builtin_tables.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/family.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

namespace detail {

// The family's C++ mapping (see type_map.h): the nominal `Buffer` class type
// keeps its dedicated shape; `Blob`/`File`/`BlobStream` are plain value
// types (the TextEncoder precedent). Every other type is left for
// `classify`'s own arms.
bool classifyByteBuffer(const Type& t, CppInfo& info) {
    if (t.kind != TypeKind::Class) return false;
    if (t.name == "Buffer") {
        info.shape = Shape::Buffer;
        info.representable = true;
        info.cpp = "::cp3::runtime::buffer::Buffer";
        return true;
    }
    if (t.name == "Blob" || t.name == "File" || t.name == "BlobStream") {
        info.shape = Shape::Unknown;
        info.representable = true;
        info.cpp = "::cp3::runtime::buffer::" + t.name;
        return true;
    }
    return false;
}

}  // namespace detail

using namespace detail;

namespace {

// The codegen-side twins of the sema predicates (codegen cannot include
// sema's private headers).
bool isBufferType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "Buffer";
}
bool isBlobType(const Type& t) {
    return t.kind == TypeKind::Class && (t.name == "Blob" || t.name == "File");
}
bool isBlobStreamType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "BlobStream";
}

bool isStringType(const Type& t) {
    return t.kind == TypeKind::String ||
           (t.isLiteral() && t.literalBase == TypeKind::String);
}

// The field value of an object literal under a literal key, or nullptr.
const Expr* literalField(const ObjectLiteral& lit, const char* name) {
    for (const auto& prop : lit.properties) {
        if (!prop || !prop->key || prop->computed || !prop->value) continue;
        std::string key;
        if (prop->key->kind == NodeKind::Identifier) {
            key = static_cast<const Identifier&>(*prop->key).name;
        } else if (prop->key->kind == NodeKind::StringLiteral) {
            key = static_cast<const StringLiteral&>(*prop->key).value;
        }
        if (key == name) return prop->value.get();
    }
    return nullptr;
}

}  // namespace

// `Buffer.from(...)` / `Buffer.alloc(...)` and the rest of the statics on the
// std/data ambient binding (the same recognizer the other std namespaces use).
std::string Generator::emitByteBufferStaticCall(const CallExpr& c,
                                                const MemberExpr& m) {
    if (!isNamespaceObject(m.object.get(), "Buffer")) return std::string();
    // A local value named `Buffer` shadows the module: its members are not the
    // std/data statics.
    if (hasValueBinding("Buffer")) return std::string();
    static const char* kStatics[] = {"from",   "alloc",  "allocUnsafe", "concat",
                                     "byteLength", "isBuffer", "isEncoding", "compare"};
    bool known = false;
    for (const char* s : kStatics) {
        if (m.property == s) known = true;
    }
    if (!known) {
        reportCodegenError(c, diagcode::kMemberNotFound,
                           "Buffer has no static method '" + m.property + "'");
        return "0.0";
    }
    needsBuffer_ = true;
    // `Buffer.from(a + b.toString() + c.toString())`: build the byte sequence
    // directly from the parts. The Buffer operands are appended as views, so
    // the 64 KiB copies the toString round trip would make disappear.
    if (m.property == "from" && c.arguments.size() == 1 &&
        c.arguments.front() &&
        c.arguments.front()->kind != NodeKind::SpreadElement &&
        info(*c.arguments.front()).shape == Shape::String) {
        std::vector<const Expr*> parts;
        auto collect = [&](auto&& self, const Expr& e) -> void {
            if (e.kind == NodeKind::BinaryExpr) {
                const auto& b = static_cast<const BinaryExpr&>(e);
                if (b.op == BinaryOp::Add && b.left && b.right &&
                    info(*b.left).shape == Shape::String &&
                    info(*b.right).shape == Shape::String) {
                    self(self, *b.left);
                    self(self, *b.right);
                    return;
                }
            }
            parts.push_back(&e);
        };
        collect(collect, *c.arguments.front());
        if (parts.size() >= 2) {
            // `buf.toString()` with the default (or literal "utf8") encoding
            // is exactly the buffer's bytes; append those bytes directly. Any
            // other encoding stays on the normal toString path.
            auto bufferReceiver = [&](const Expr& e) -> const Expr* {
                if (e.kind != NodeKind::CallExpr) return nullptr;
                const auto& call = static_cast<const CallExpr&>(e);
                if (!call.callee ||
                    call.callee->kind != NodeKind::MemberExpr) {
                    return nullptr;
                }
                const auto& member =
                    static_cast<const MemberExpr&>(*call.callee);
                if (member.property != "toString" || !member.object) {
                    return nullptr;
                }
                if (info(*member.object).shape != Shape::Buffer) return nullptr;
                if (call.arguments.empty()) return member.object.get();
                if (call.arguments.size() != 1 || !call.arguments.front()) {
                    return nullptr;
                }
                const Expr& arg = *call.arguments.front();
                if (arg.kind != NodeKind::StringLiteral) return nullptr;
                return static_cast<const StringLiteral&>(arg).value == "utf8"
                           ? member.object.get()
                           : nullptr;
            };
            std::string call = "::cp3::runtime::buffer::fromConcat(";
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (i != 0) call += ", ";
                if (const Expr* buffer = bufferReceiver(*parts[i])) {
                    call += expr(*buffer);
                } else {
                    call += expr(*parts[i]);
                }
            }
            return call + ")";
        }
    }
    // `Buffer.alloc(size)` / `allocUnsafe(size)`: `size` is the std length
    // width. A Rust/C++ project's argument is already `u64` (cast so a widened
    // literal picks the exact overload); a TypeScript project's `number`
    // passes through to the `double` overload, keeping validation.
    if ((m.property == "alloc" || m.property == "allocUnsafe") &&
        c.arguments.size() == 1) {
        return "::cp3::runtime::buffer::" + m.property +
               "(static_cast<std::uint64_t>(" +
               joinStrings(emitPlainArgs(c), ", ") + "))";
    }
    // `Buffer.concat([...], n?)` with a literal list: spell the element type
    // (an empty literal has no elements to deduce it from).
    if (m.property == "concat" && !c.arguments.empty() &&
        c.arguments.front() &&
        c.arguments.front()->kind == NodeKind::ArrayLiteral) {
        const auto& lit =
            static_cast<const ArrayLiteral&>(*c.arguments.front());
        bool hasSpread = false;
        for (const auto& e : lit.elements) {
            if (e && e->kind == NodeKind::SpreadElement) hasSpread = true;
        }
        if (!hasSpread) {
            std::string call =
                "::cp3::runtime::buffer::concat(::cp3::runtime::makeArray<"
                "::cp3::runtime::buffer::Buffer>({";
            for (std::size_t i = 0; i < lit.elements.size(); ++i) {
                if (i != 0) call += ", ";
                call += lit.elements[i] ? expr(*lit.elements[i]) : "0.0";
            }
            call += "})";
            for (std::size_t i = 1; i < c.arguments.size(); ++i) {
                call += ", " + (c.arguments[i] ? expr(*c.arguments[i]) : "0.0");
            }
            return call + ")";
        }
    }
    // `Buffer.from(arrayBuffer[, off[, len]])` and the typed-array /
    // DataView forms copy the foreign bytes: they lower onto the templated
    // runtime helpers (duck-typed over the typed-array family's handles, so
    // buffer.hpp never includes that family). The operand's own expression
    // already carries the typed-array include; set the flag again so a bare
    // parameter/temporary operand cannot lose it.
    if (m.property == "from" && !c.arguments.empty() && c.arguments.front() &&
        c.arguments.front()->kind != NodeKind::SpreadElement) {
        const Type firstType = effectiveType(*c.arguments.front());
        const bool isArrayBuffer =
            firstType.kind == TypeKind::Class &&
            (firstType.name == "ArrayBuffer" ||
             firstType.name == "SharedArrayBuffer");
        const bool isTyped =
            firstType.kind == TypeKind::Class &&
            familyTag(firstType.name) != nullptr;
        const bool isView = firstType.kind == TypeKind::Class &&
                            firstType.name == "DataView";
        if (isArrayBuffer || isTyped || isView) {
            needsTypedArray_ = true;
            if (isTyped || isView) {
                if (c.arguments.size() != 1) {
                    reportCodegenError(
                        c, diagcode::kArityMismatch,
                        "arity mismatch: Buffer.from takes one argument for "
                        "a typed-array/DataView input");
                    return "0.0";
                }
                return "::cp3::runtime::buffer::" +
                       std::string(isTyped ? "fromTypedArray("
                                           : "fromDataView(") +
                       expr(*c.arguments.front()) + ")";
            }
            if (c.arguments.size() > 3) {
                reportCodegenError(c, diagcode::kArityMismatch,
                                   "arity mismatch: Buffer.from takes one to "
                                   "three arguments for an ArrayBuffer input");
                return "0.0";
            }
            return "::cp3::runtime::buffer::fromArrayBuffer(" +
                   joinStrings(emitPlainArgs(c), ", ") + ")";
        }
    }
    // Every other static is a verbatim runtime call: the `from` overloads
    // (string / Buffer copy / Array<double> / Blob) and the
    // concat/byteLength/isBuffer/isEncoding/compare helpers all dispatch on
    // the argument types the emitter already produced.
    return "::cp3::runtime::buffer::" + m.property + "(" +
           joinStrings(emitPlainArgs(c), ", ") + ")";
}

// `buf.<method>(...)` on a Buffer receiver, `blob.<reader>()` /
// `blob.slice(...)` / `blob.stream()` on a Blob/File receiver, and
// `stream.on(...)` / `stream.cancel()` on a BlobStream receiver. The
// receiver is the first runtime argument for the legacy toString/slice free
// functions; every other method lowers to the plain member call.
std::string Generator::emitByteBufferMethodCall(const CallExpr& c,
                                                const MemberExpr& m) {
    if (!m.object) return std::string();
    const Type recvType = effectiveType(*m.object);
    const bool isBuf = isBufferType(recvType);
    const bool isBlob = isBlobType(recvType);
    const bool isStream = isBlobStreamType(recvType);
    if (!isBuf && !isBlob && !isStream) return std::string();
    needsBuffer_ = true;

    // --- BlobStream ---------------------------------------------------------
    if (isStream) {
        if (m.property == "cancel" && c.arguments.empty()) {
            return "(" + expr(*m.object) + ").cancel()";
        }
        if (m.property != "on") {
            reportCodegenError(c, diagcode::kMemberNotFound,
                               "BlobStream has no method '" + m.property + "'");
            return "0.0";
        }
        if (c.arguments.size() != 2 || !c.arguments[0] || !c.arguments[1]) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "arity mismatch: BlobStream.on(event, listener) "
                               "takes two arguments");
            return "0.0";
        }
        const Expr& first = *c.arguments[0];
        const Expr& listener = *c.arguments[1];
        if (first.kind != NodeKind::StringLiteral) {
            reportTypeError(first, "the BlobStream event name must be a string "
                                   "literal (\"data\", \"end\" or \"error\"): "
                                   "the listener's payload type depends on it");
            return "0.0";
        }
        const std::string event =
            static_cast<const StringLiteral&>(first).value;
        Type payload = Type::unknown();
        if (event == "data") payload = Type::named(TypeKind::Class, "Buffer");
        else if (event == "error") payload = Type::string();
        else if (event != "end") {
            reportTypeError(c, "type mismatch: BlobStream event '" + event +
                                   "' is not one of 'data', 'end' or 'error'");
            return "0.0";
        }
        needsEventLoop_ = true;
        const std::string head = "(" + expr(*m.object) + ").on(" + expr(first) + ", ";
        if (listener.kind != NodeKind::ArrowFunction) {
            return head + expr(listener) + ")";
        }
        const auto& arrow = static_cast<const ArrowFunction&>(listener);
        std::vector<std::string> context;
        if (!payload.isUnknown()) context = {classify(payload).cpp};
        // Type the lambda's parameter for the body emission (the fs stream
        // precedent): sema keeps the listener permissive, so `chunk` needs
        // this declaration to lower through std/data.
        pushScope();
        const Parameter* param =
            arrow.params.empty() ? nullptr : arrow.params.front().get();
        if (param && param->name && param->name->kind == NodeKind::Identifier &&
            !payload.isUnknown()) {
            declare(static_cast<const Identifier&>(*param->name).name, payload);
        }
        const std::string lambda = emitArrow(arrow, context);
        popScope();
        return head + lambda + ")";
    }

    // A fresh UTF-8 Buffer consumed only by a literal byte encoder has no
    // observable identity. The existing encoders read a view synchronously,
    // so even a temporary string stays alive for the entire call. Keep the
    // fromConcat path for additions and never bypass a user-defined Buffer.
    if (isBuf && m.property == "toString" && !m.optional &&
        c.arguments.size() == 1 && c.arguments[0] &&
        c.arguments[0]->kind == NodeKind::StringLiteral &&
        m.object->kind == NodeKind::CallExpr) {
        const auto& from = static_cast<const CallExpr&>(*m.object);
        if (from.callee && from.callee->kind == NodeKind::MemberExpr &&
            from.arguments.size() == 1 && from.arguments[0]) {
            const auto& method = static_cast<const MemberExpr&>(*from.callee);
            const Expr& input = *from.arguments[0];
            if (method.property == "from" && !method.optional &&
                isNamespaceObject(method.object.get(), "Buffer") &&
                !hasValueBinding("Buffer") && input.kind != NodeKind::SpreadElement &&
                input.kind != NodeKind::BinaryExpr && info(input).shape == Shape::String) {
                const auto& enc = static_cast<const StringLiteral&>(*c.arguments[0]).value;
                const char* codec = nullptr;
                if (enc == "base64") codec = "base64Encode";
                if (enc == "base64url" || enc == "base64Url") codec = "base64UrlEncode";
                if (enc == "hex") codec = "hexEncode";
                if (codec) {
                    return std::string("::cp3::runtime::buffer::detail::") +
                           codec + "(" + expr(input) + ")";
                }
            }
        }
    }
    const std::string recv = expr(*m.object);

    // --- Blob / File ----------------------------------------------------------
    if (isBlob) {
        if (m.property == "slice") {
            return "(" + recv + ").slice(" +
                   joinStrings(emitPlainArgs(c), ", ") + ")";
        }
        if (m.property == "text" || m.property == "arrayBuffer" ||
            m.property == "bytes" || m.property == "stream") {
            if (!c.arguments.empty()) {
                reportCodegenError(c, diagcode::kArityMismatch,
                                   "arity mismatch: Blob." + m.property +
                                       " takes no arguments");
                return "0.0";
            }
            needsEventLoop_ = true;
            return "(" + recv + ")." + m.property + "()";
        }
        reportCodegenError(c, diagcode::kMemberNotFound,
                           "Blob has no method '" + m.property + "'");
        return "0.0";
    }

    // --- Buffer ----------------------------------------------------------------
    // `buf.toJSON()`: the { type: string, data: number[] } shape aggregate.
    if (m.property == "toJSON") {
        if (!c.arguments.empty()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "arity mismatch: Buffer.toJSON takes no arguments");
            return "0.0";
        }
        const Type ret = effectiveType(c);
        std::string structName;
        std::vector<ObjectField> fields;
        if (!objectShapeOf(ret, structName, fields)) {
            reportTypeError(c, "Buffer.toJSON's return shape has no C++ spelling");
            return "0.0";
        }
        // Aggregate in the shape's field order (`type` first, then `data`).
        std::string inits;
        for (const ObjectField& f : fields) {
            if (!inits.empty()) inits += ", ";
            inits += f.name == "data"
                         ? "::cp3::runtime::makeArray<double>(cp3_json.second)"
                         : "cp3_json.first";
        }
        return "[&]{ const auto cp3_json = (" + recv + ").toJSONData(); return "
               "::cp3::runtime::makeRef<" +
               structName + ">(" + structName + "{" + inits + "}); }()";
    }
    // `buf.toBase64(options?)`: parse the literal options object.
    if (m.property == "toBase64") {
        if (c.arguments.empty()) {
            return "(" + recv + ").toBase64()";
        }
        if (c.arguments.size() != 1 || !c.arguments.front()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "arity mismatch: Buffer.toBase64 takes at most "
                               "one argument (options)");
            return "0.0";
        }
        const Expr& opt = *c.arguments.front();
        if (opt.kind != NodeKind::ObjectLiteral) {
            reportTypeError(opt, "Buffer.toBase64 options must be an object "
                                 "literal (a documented deviation)");
            return "0.0";
        }
        const auto& lit = static_cast<const ObjectLiteral&>(opt);
        bool url = false;
        bool omit = false;
        if (const Expr* alphabet = literalField(lit, "alphabet")) {
            if (alphabet->kind != NodeKind::StringLiteral) {
                reportTypeError(*alphabet, "Buffer.toBase64's alphabet must be "
                                           "a literal (a documented deviation)");
                return "0.0";
            }
            const std::string& value =
                static_cast<const StringLiteral&>(*alphabet).value;
            if (value == "base64url") url = true;
            else if (value != "base64") {
                reportTypeError(*alphabet, "type mismatch: Buffer.toBase64's "
                                           "alphabet must be \"base64\" or "
                                           "\"base64url\"");
                return "0.0";
            }
        }
        if (const Expr* omitPadding = literalField(lit, "omitPadding")) {
            if (omitPadding->kind != NodeKind::BoolLiteral) {
                reportTypeError(*omitPadding, "Buffer.toBase64's omitPadding "
                                              "must be a literal (a documented "
                                              "deviation)");
                return "0.0";
            }
            omit = static_cast<const BoolLiteral&>(*omitPadding).value;
        }
        return "(" + recv + ").toBase64With(" + (url ? "true" : "false") + ", " +
               (omit ? "true" : "false") + ")";
    }

    // The verbatim path below is only honest for the documented surface; an
    // unknown name is the closed-surface miss (sema reports it too, but a
    // verbatim member call would surface as a C++ error instead).
    {
        static const char* kBufferMethods[] = {
            "toString", "slice", "subarray", "equals", "compare", "includes",
            "indexOf", "lastIndexOf", "fill", "copy", "write", "swap16",
            "swap32", "swap64", "toHex", "values", "keys", "entries",
            "readUInt8", "readInt8", "readUInt16LE", "readUInt16BE",
            "readInt16LE", "readInt16BE", "readUInt32LE", "readUInt32BE",
            "readInt32LE", "readInt32BE", "readFloatLE", "readFloatBE",
            "readDoubleLE", "readDoubleBE", "readBigInt64LE", "readBigInt64BE",
            "readBigUInt64LE", "readBigUInt64BE", "readUIntLE", "readUIntBE",
            "readIntLE", "readIntBE", "writeUInt8", "writeInt8",
            "writeUInt16LE", "writeUInt16BE", "writeInt16LE", "writeInt16BE",
            "writeUInt32LE", "writeUInt32BE", "writeInt32LE", "writeInt32BE",
            "writeFloatLE", "writeFloatBE", "writeDoubleLE", "writeDoubleBE",
            "writeBigInt64LE", "writeBigInt64BE", "writeBigUInt64LE",
            "writeBigUInt64BE", "writeUIntLE", "writeUIntBE", "writeIntLE",
            "writeIntBE"};
        bool knownMethod = false;
        for (const char* name : kBufferMethods) {
            if (m.property == name) knownMethod = true;
        }
        if (!knownMethod) {
            reportCodegenError(c, diagcode::kMemberNotFound,
                               "Buffer has no method '" + m.property + "'");
            return "0.0";
        }
    }
    const std::vector<std::string> args = emitPlainArgs(c);
    if (m.property == "toString" || m.property == "slice") {
        const std::size_t maxArgs = m.property == "toString" ? 1 : 2;
        if (args.size() > maxArgs) {
            // Sema reports the arity before codegen; keep the use site honest
            // if the lowering is ever reached without it.
            reportCodegenError(c, diagcode::kArityMismatch,
                               "arity mismatch: Buffer." + m.property +
                                   " takes at most " + std::to_string(maxArgs) +
                                   " argument(s)");
            return "0.0";
        }
        std::string call =
            "::cp3::runtime::buffer::" + m.property + "(" + recv;
        for (const std::string& arg : args) {
            call += ", ";
            // `slice` bounds are the std signed-index width: cast in a
            // Rust/C++ project so the exact overload is picked; a TypeScript
            // project's `number` keeps the `double` overload (trunc/NaN JS
            // semantics).
            if (m.property == "slice") {
                call += "static_cast<std::int64_t>(" + arg + ")";
            } else {
                call += arg;
            }
        }
        return call + ")";
    }
    // `subarray` bounds take the same signed-index cast as `slice`, but the
    // cast targets the exact-width free `slice` overload: `Buffer` has no
    // int64 `subarray` overload, so the member spelling round-tripped the
    // already-cast int64 bounds into the `double` member and re-ran the
    // double `sliceBegin`/`sliceEnd` trunc/clamp (with the int64 -> double
    // conversions) per view. The int64 `slice` overload clamps identically
    // (negatives count from the end, out-of-range clamps, an empty range is
    // a default Buffer) for every value the existing cast can produce, so
    // no observable case changes. Zero-arg `subarray()` keeps the member
    // form below, which returns *this.
    if (m.property == "subarray" &&
        args.size() >= 1 && args.size() <= 2) {
        std::string call = "::cp3::runtime::buffer::slice((" + recv + ")";
        for (std::size_t i = 0; i < args.size(); ++i) {
            call += ", static_cast<std::int64_t>(" + args[i] + ")";
        }
        return call + ")";
    }
    if (m.property == "indexOf" || m.property == "lastIndexOf" || m.property == "includes") {
        return "::cp3::runtime::buffer::searchBytes(" + recv + ")." + m.property +
               "(" + joinStrings(args, ", ") + ")";
    }
    // Every other Node instance method lowers verbatim: the runtime member
    // names match Node's (`readUInt8`, `writeFloatLE`, `fill`, ...), the
    // receiver expression is evaluated once, and the runtime returns the
    // value sema published (including `*this` for the mutators).
    return "(" + recv + ")." + m.property + "(" +
           joinStrings(args, ", ") + ")";
}

// `buf.length`, `blob.size`/`blob.type`, `file.name`/`file.lastModified`: the
// property reads. A method read as a value stays with the ordinary function
// path (""), any other name is a closed-surface miss.
std::string Generator::emitByteBufferMember(const MemberExpr& m) {
    if (!m.object) return std::string();
    const Type recvType = effectiveType(*m.object);
    const bool isBuf = isBufferType(recvType);
    const bool isBlob = isBlobType(recvType);
    const bool isStream = isBlobStreamType(recvType);
    if (!isBuf && !isBlob && !isStream) return std::string();
    needsBuffer_ = true;

    auto methodValue = [](const std::string& prop) {
        static const char* kMethods[] = {
            "toString", "slice", "subarray", "equals", "compare", "includes",
            "indexOf", "lastIndexOf", "fill", "copy", "write", "swap16",
            "swap32", "swap64", "toJSON", "toHex", "toBase64", "values",
            "keys", "entries", "readUInt8", "readInt8", "readUInt16LE",
            "readUInt16BE", "readInt16LE", "readInt16BE", "readUInt32LE",
            "readUInt32BE", "readInt32LE", "readInt32BE", "readFloatLE",
            "readFloatBE", "readDoubleLE", "readDoubleBE", "readBigInt64LE",
            "readBigInt64BE", "readBigUInt64LE", "readBigUInt64BE",
            "readUIntLE", "readUIntBE", "readIntLE", "readIntBE",
            "writeUInt8", "writeInt8", "writeUInt16LE", "writeUInt16BE",
            "writeInt16LE", "writeInt16BE", "writeUInt32LE", "writeUInt32BE",
            "writeInt32LE", "writeInt32BE", "writeFloatLE", "writeFloatBE",
            "writeDoubleLE", "writeDoubleBE", "writeBigInt64LE",
            "writeBigInt64BE", "writeBigUInt64LE", "writeBigUInt64BE",
            "writeUIntLE", "writeUIntBE", "writeIntLE", "writeIntBE",
            "text", "arrayBuffer", "bytes", "stream", "on", "cancel"};
        for (const char* name : kMethods) {
            if (prop == name) return true;
        }
        return false;
    };

    if (isBlob) {
        const bool isFile = recvType.name == "File";
        const std::string recv = expr(*m.object);
        if (m.property == "size") {
            const std::string read = "(" + recv + ").size()";
            return read;
        }
        if (m.property == "type") return "(" + recv + ").type()";
        if (isFile && m.property == "name") return "(" + recv + ").name()";
        if (isFile && m.property == "lastModified") {
            return "(" + recv + ").lastModified()";
        }
        if (methodValue(m.property)) return std::string();
        reportCodegenError(m, diagcode::kMemberNotFound,
                           std::string(isFile ? "File" : "Blob") +
                               " has no member '" + m.property + "'");
        return "0.0";
    }
    if (isStream) {
        if (methodValue(m.property)) return std::string();
        reportCodegenError(m, diagcode::kMemberNotFound,
                           "BlobStream has no member '" + m.property + "'");
        return "0.0";
    }
    if (m.property != "length") {
        if (methodValue(m.property)) return std::string();
        reportCodegenError(m, diagcode::kMemberNotFound,
                           "Buffer has no member '" + m.property + "'");
        return "0.0";
    }
    const std::string read =
        "::cp3::runtime::buffer::size(" + expr(*m.object) + ")";
    return read;
}

// `new Blob(parts, options?)` / `new File(parts, name, options?)`: assemble
// the part bytes through `blobPartBytes` (a literal part list iterates its
// elements; a variable array iterates the handle), then read the options'
// `type` (and File's `lastModified`) out of a literal or a variable object.
std::string Generator::emitByteBufferNew(const NewExpr& n) {
    const Type t = effectiveType(n);
    if (!isBlobType(t)) return std::string();
    const bool isFile = t.name == "File";
    const std::size_t lo = isFile ? 2 : 1;
    const std::size_t hi = isFile ? 3 : 2;
    if (n.arguments.size() < lo || n.arguments.size() > hi) {
        reportCodegenError(n, diagcode::kArityMismatch,
                           "arity mismatch: " + t.name + "'s constructor takes " +
                               std::to_string(lo) +
                               (lo == hi ? "" : " or " + std::to_string(hi)) +
                               " argument(s), got " +
                               std::to_string(n.arguments.size()));
        return "0.0";
    }
    needsBuffer_ = true;

    // --- parts -> bytes -------------------------------------------------------
    std::string dataText;
    const Expr& partsArg = *n.arguments.front();
    if (partsArg.kind == NodeKind::ArrayLiteral) {
        const auto& lit = static_cast<const ArrayLiteral&>(partsArg);
        std::string body = "[&]{ std::string cp3_data;";
        for (const auto& elem : lit.elements) {
            if (!elem) continue;
            if (elem->kind == NodeKind::SpreadElement) {
                reportTypeError(*elem, t.name + " parts with a spread element "
                                         "are a documented deviation: spell "
                                         "the parts out");
                return "0.0";
            }
            const Type et = effectiveType(*elem);
            const bool ok = isStringType(et) || isBufferType(et) ||
                            isBlobType(et) || et.isUnknown() || et.isError() ||
                            info(*elem).shape == Shape::String ||
                            info(*elem).shape == Shape::Buffer;
            if (!ok) {
                reportCodegenError(*elem, diagcode::kTypeMismatch,
                                   "type mismatch: " + t.name + " parts must be "
                                   "string, Buffer, Blob or File (typed-array "
                                   "parts are a documented deviation)");
                return "0.0";
            }
            body += " cp3_data += ::cp3::runtime::buffer::blobPartBytes(" +
                    expr(*elem) + ");";
        }
        body += " return cp3_data; }()";
        dataText = body;
    } else {
        const Type parts = effectiveType(partsArg);
        const Type elem = parts.kind == TypeKind::Array ? arrayElemOf(parts)
                                                        : Type::unknown();
        const bool ok = isStringType(elem) || isBufferType(elem) ||
                        isBlobType(elem) || elem.isUnknown() || elem.isError();
        if (!ok) {
            reportCodegenError(partsArg, diagcode::kTypeMismatch,
                               "type mismatch: " + t.name + " parts must be a "
                               "string[], Buffer[], Blob[] or File[] (a "
                               "heterogeneous variable part list is a "
                               "documented deviation)");
            return "0.0";
        }
        dataText = "[&]{ std::string cp3_data; const auto cp3_parts = " +
                   expr(partsArg) +
                   "; if (cp3_parts) for (const auto& cp3_part : *cp3_parts) "
                   "cp3_data += ::cp3::runtime::buffer::blobPartBytes(cp3_part); "
                   "return cp3_data; }()";
    }

    // --- options ---------------------------------------------------------------
    auto fieldText = [&](const Expr* opt, const char* field,
                         const std::string& fallback) -> std::string {
        if (!opt) return fallback;
        if (opt->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*opt);
            if (const Expr* value = literalField(lit, field)) {
                return expr(*value);
            }
            return fallback;
        }
        const Type ot = effectiveType(*opt);
        const std::string access =
            classify(ot).shape == Shape::ClassRef ? "->" : ".";
        return "(" + expr(*opt) + ")" + access + mapIdent(field);
    };
    const Expr* options = nullptr;
    std::string typeText = "\"\"";
    std::string lastModifiedText = "-1.0";
    if (isFile) {
        const std::size_t optIndex = 2;
        if (n.arguments.size() > optIndex) options = n.arguments[optIndex].get();
        typeText = fieldText(options, "type", typeText);
        lastModifiedText = fieldText(options, "lastModified", lastModifiedText);
        return "::cp3::runtime::buffer::File(" + dataText + ", " + typeText +
               ", " + expr(*n.arguments[1]) + ", " + lastModifiedText + ")";
    }
    if (n.arguments.size() > 1) options = n.arguments[1].get();
    typeText = fieldText(options, "type", typeText);
    return "::cp3::runtime::buffer::Blob(" + dataText + ", " + typeText + ")";
}

}  // namespace cp3
