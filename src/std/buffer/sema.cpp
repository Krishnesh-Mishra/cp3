// =============================================================================
// src/std/data/sema.cpp - `std/data` `Buffer`/`Blob`/`File` surface typing.
//
// OWNERSHIP: the std/data family (src/std/data/**). One per-module check
// unit; the core checkers consult it through the same hooks the typed-array
// family uses: `memberOfProbe` (member_check.cpp) for `buf.<prop>` /
// `blob.<prop>`, `inferCall` (call_check.cpp) for the `Buffer.from`/`alloc`
// statics and the instance methods, `checkAssignToTarget` (ops_check.cpp)
// for writes to `buf.length` and the Blob/File read-only fields,
// `resolveNamedType` (type_check.cpp) for the `Buffer`/`Blob`/`File`
// annotations, and `inferNew` (expr_check.cpp) for `new Blob(...)` /
// `new File(...)`.
//
// `Buffer` is MUTABLE and Node-shaped (shared storage: `slice`/`subarray`
// alias the receiver). The pinned surface is the Node parity set:
//   Buffer.from(input: string | Buffer | number[] | Blob, encoding?)
//   Buffer.from(arrayBuffer, byteOffset?, length?) / Buffer.from(typedArray
//   | DataView) — copies of the viewed bytes (Node parity)
//   Buffer.alloc(size) / Buffer.allocUnsafe(size)
//   Buffer.concat(list: Buffer[], totalLength?) / Buffer.byteLength(...)
//   Buffer.isBuffer(x) / Buffer.isEncoding(enc) / Buffer.compare(a, b)
//   buf.toString(encoding?) / buf.slice(start, end?) / buf.subarray(...)
//   buf.fill / buf.copy / buf.write / buf.swap16/32/64
//   buf.read*/write* numeric family, buf.includes/indexOf/lastIndexOf
//   buf.equals/compare/toHex/toBase64/toJSON, buf.values/keys/entries
//   buf.length, buf[i] (read/write)
//   new Blob(parts, options?) / new File(parts, name, options?)
//   blob.size / blob.type / blob.slice / blob.text / blob.arrayBuffer /
//   blob.bytes / blob.stream; file.name / file.lastModified
//
// Encodings (Node set): "utf8"/"utf-8" (default), "base64", "base64url"
// (alias "base64Url"), "hex", "ascii", "latin1"/"binary" and
// "utf16le"/"ucs2". A literal in any other encoding is a compile-time error
// (CP3401); a non-literal encoding is validated by the runtime header.
//
// `Buffer`, `Blob` and `File` are nominal `TypeKind::Class` types. Their
// value bindings come from `import { Buffer, Blob, File } from "std/data"`;
// the annotations resolve only while that ambient binding is in scope.
// `BlobStream` (the `blob.stream()` return) is a nominal class too, reached
// only through inference — it is not an importable name.
// =============================================================================
#include "detail/analyzer.h"

#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/std_integer.hpp"

namespace cp3 {

// =============================================================================
// The family tables (shared with the core hooks)
// =============================================================================
Type byteBufferType() { return Type::named(TypeKind::Class, "Buffer"); }
Type byteBlobType() { return Type::named(TypeKind::Class, "Blob"); }
Type byteFileType() { return Type::named(TypeKind::Class, "File"); }
Type byteBlobStreamType() { return Type::named(TypeKind::Class, "BlobStream"); }

bool isByteBufferClass(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "Buffer";
}
bool isByteBlobClass(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "Blob";
}
bool isByteFileClass(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "File";
}
bool isByteBlobStreamClass(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "BlobStream";
}
bool isByteDataClass(const Type& t) {
    return isByteBlobClass(t) || isByteFileClass(t) || isByteBlobStreamClass(t);
}

bool isByteBufferTypeName(const std::string& name) { return name == "Buffer"; }
bool isByteBlobTypeName(const std::string& name) {
    return name == "Blob" || name == "File";
}

bool isByteBufferReadOnlyProp(const Type& ot, const std::string& prop) {
    if (isByteBufferClass(ot)) return prop == "length";
    if (isByteBlobClass(ot) || isByteFileClass(ot)) {
        return prop == "size" || prop == "type" || prop == "name" ||
               prop == "lastModified";
    }
    return false;
}

namespace {

// A literal size argument: a number literal, or a negated number literal.
// `NaN`/`Infinity` are identifiers, so they never take this path (the runtime
// rejects them with a catchable error, like crypto.randomBytes).
bool literalNumberValue(const Expr& e, double& out) {
    if (e.kind == NodeKind::NumberLiteral) {
        out = static_cast<const NumberLiteral&>(e).value;
        return true;
    }
    if (e.kind == NodeKind::UnaryExpr) {
        const auto& u = static_cast<const UnaryExpr&>(e);
        if (u.op == UnaryOp::Negate && u.operand &&
            u.operand->kind == NodeKind::NumberLiteral) {
            out = -static_cast<const NumberLiteral&>(*u.operand).value;
            return true;
        }
    }
    return false;
}

bool isBufferEncodingName(const std::string& enc) {
    return enc == "utf8" || enc == "utf-8" || enc == "ascii" ||
           enc == "latin1" || enc == "binary" || enc == "base64" ||
           enc == "base64url" || enc == "base64Url" || enc == "hex" ||
           enc == "utf16le" || enc == "ucs2" || enc == "utf-16le";
}

// One Blob-construction part type: string | Buffer | Blob | File (unions of
// those, and permissive types, pass; typed arrays / number[] parts are a
// documented deviation and report here).
bool blobPartTypeOk(const Type& t) {
    if (t.isUnknown() || t.isError() || isAmbientType(t)) return true;
    if (isStringish(t)) return true;
    if (isByteBufferClass(t) || isByteBlobClass(t) || isByteFileClass(t)) return true;
    if (t.isUnion() || t.isNullable()) {
        for (const Type& p : t.parts) {
            if (p.isNullish()) continue;
            if (!blobPartTypeOk(p)) return false;
        }
        return true;
    }
    return false;
}

}  // namespace

// -----------------------------------------------------------------------------
// Encodings
// -----------------------------------------------------------------------------

bool Analyzer::checkByteBufferEncoding(const Expr* arg) {
    if (arg == nullptr || arg->kind != NodeKind::StringLiteral) return true;
    const std::string& enc = static_cast<const StringLiteral&>(*arg).value;
    if (isBufferEncodingName(enc)) return true;
    report(diagcode::kTypeMismatch, arg->span,
           "type mismatch: encoding \"" + enc +
               "\" is not supported (only \"utf8\", \"utf-8\", \"ascii\", "
               "\"latin1\", \"binary\", \"base64\", \"base64url\", \"hex\", "
               "\"utf16le\" and \"ucs2\")");
    return false;
}

// -----------------------------------------------------------------------------
// Members (member_check.cpp consults `byteBufferMember`)
// -----------------------------------------------------------------------------

// The Blob/File member table shared by both receivers (`isFile` adds the two
// File-only fields). Returns ambient for a miss (codegen reports CP3305 at
// the use site, the Buffer precedent).
Type Analyzer::byteBufferMember(const Type& recv, const std::string& prop) {
    const Type lenW = stdIntegerType(StdIntegerKind::Length, options_.typeSystem);
    const Type idxW =
        stdIntegerType(StdIntegerKind::SignedIndex, options_.typeSystem);
    const Type num = Type::number();
    const Type buf = byteBufferType();
    const Type blob = byteBlobType();
    const Type needle = Type::unionOf({num, Type::string(), buf});

    if (isByteDataClass(recv)) {
        const bool isFile = isByteFileClass(recv);
        if (isByteBlobStreamClass(recv)) {
            if (prop == "on") {
                return Type::function({Type::string(), Type::unknown()}, recv);
            }
            if (prop == "cancel") return Type::function({}, Type::voidType());
            return ambient();
        }
        if (prop == "size") return lenW;
        if (prop == "type") return Type::string();
        if (isFile && prop == "name") return Type::string();
        if (isFile && prop == "lastModified") return num;
        if (prop == "slice") {
            return withOptionalTail2(Type::function(
                {idxW, idxW, Type::string()}, blob));
        }
        if (prop == "text") {
            return Type::function({}, promiseOf(Type::string()));
        }
        if (prop == "arrayBuffer" || prop == "bytes") {
            return Type::function({}, promiseOf(buf));
        }
        if (prop == "stream") {
            return Type::function({}, byteBlobStreamType());
        }
        (void)isFile;
        return ambient();
    }

    // Width pattern: `length` is the std length width; offsets are signed
    // relative indices (JS counts negatives from the end).
    if (prop == "length") return lenW;
    if (prop == "toString") {
        return withOptionalTail(Type::function({Type::string()}, Type::string()));
    }
    if (prop == "slice") {
        return withOptionalTail(Type::function({idxW, idxW}, recv));
    }
    if (prop == "subarray") {
        return withOptionalTail2(Type::function({idxW, idxW}, recv));
    }
    if (prop == "equals" || prop == "compare") {
        return Type::function({buf}, prop == "equals" ? Type::boolean() : num);
    }
    if (prop == "includes") {
        return withOptionalTail2(Type::function({needle, idxW, Type::string()},
                                                Type::boolean()));
    }
    if (prop == "indexOf" || prop == "lastIndexOf") {
        return withOptionalTail2(
            Type::function({needle, idxW, Type::string()}, num));
    }
    if (prop == "fill") {
        return withOptionalTail2(
            Type::function({needle, idxW, idxW, Type::string()}, recv));
    }
    if (prop == "copy") {
        return withOptionalTail2(
            Type::function({buf, idxW, idxW, idxW}, num));
    }
    if (prop == "write") {
        return withOptionalTail2(
            Type::function({Type::string(), idxW, lenW, Type::string()}, num));
    }
    if (prop == "swap16" || prop == "swap32" || prop == "swap64") {
        return Type::function({}, recv);
    }
    if (prop == "toJSON") {
        return Type::function({}, makeObjectType(
            {{"type", Type::string(), false},
             {"data", Type::array(num), false}},
            false, false, {}));
    }
    if (prop == "toHex" || prop == "toBase64") {
        if (prop == "toHex") return Type::function({}, Type::string());
        const Type opts = makeObjectType(
            {{"alphabet", Type::string(), true},
             {"omitPadding", Type::boolean(), true}},
            false, false, {});
        return withOptionalTail(Type::function({opts}, Type::string()));
    }
    if (prop == "values" || prop == "keys") {
        return Type::function({}, Type::array(num));
    }
    if (prop == "entries") {
        const Type entry = makeObjectType({}, false, true, {num, num});
        return Type::function({}, Type::array(entry));
    }
    // Numeric read/write family (see tryInferBufferCall for the call sigs).
    const bool isWrite = prop.rfind("write", 0) == 0;
    const bool isRead = prop.rfind("read", 0) == 0;
    if (isWrite) {
        Type value = num;
        if (prop == "writeBigInt64LE" || prop == "writeBigInt64BE") {
            value = stdIntegerType(StdIntegerKind::Timestamp, options_.typeSystem);
        } else if (prop == "writeBigUInt64LE" || prop == "writeBigUInt64BE") {
            value = stdIntegerType(StdIntegerKind::FileSize, options_.typeSystem);
        }
        if (prop == "writeUIntLE" || prop == "writeUIntBE" ||
            prop == "writeIntLE" || prop == "writeIntBE") {
            return Type::function({value, idxW, lenW}, num);
        }
        return withOptionalTail(Type::function({value, idxW}, num));
    }
    if (isRead) {
        Type ret = num;
        if (prop == "readUInt8") {
            ret = stdIntegerType(StdIntegerKind::ByteValue, options_.typeSystem);
        } else if (prop == "readBigInt64LE" || prop == "readBigInt64BE") {
            ret = stdIntegerType(StdIntegerKind::Timestamp, options_.typeSystem);
        } else if (prop == "readBigUInt64LE" || prop == "readBigUInt64BE") {
            ret = stdIntegerType(StdIntegerKind::FileSize, options_.typeSystem);
        }
        if (prop == "readUIntLE" || prop == "readUIntBE" ||
            prop == "readIntLE" || prop == "readIntBE") {
            return Type::function({idxW, lenW}, ret);
        }
        return withOptionalTail(Type::function({idxW}, ret));
    }
    // A member outside the documented surface stays ambient here (the member
    // probe has no span to report against); codegen reports CP3305 at the use
    // site, so an unknown Buffer member is not lowered as an ambient value.
    return ambient();
}

// -----------------------------------------------------------------------------
// Statics (call_check.cpp consults `tryInferBufferCall`)
// -----------------------------------------------------------------------------

// The `Buffer.*` statics on the std/data ambient binding (a user value that
// shadows `Buffer` is not the module).
bool Analyzer::tryInferBufferStaticCall(CallExpr& call, MemberExpr& m, Type& out) {
    static const char* kStatics[] = {"from",   "alloc",  "allocUnsafe", "concat",
                                     "byteLength", "isBuffer", "isEncoding", "compare"};
    bool known = false;
    for (const char* s : kStatics) {
        if (m.property == s) known = true;
    }
    if (!known) return false;
    if (!m.object || m.object->kind != NodeKind::Identifier) return false;
    auto& id = static_cast<Identifier&>(*m.object);
    if (!isByteBufferTypeName(id.name)) return false;
    Binding b;
    if (!lookup(id.name, b) || !b.isAmbient) return false;
    setType(id, b.type);

    const Type lenW = stdIntegerType(StdIntegerKind::Length, options_.typeSystem);
    const Type num = Type::number();
    const Type buf = byteBufferType();

    auto arity = [&](std::size_t lo, std::size_t hi) {
        if (call.arguments.size() < lo || call.arguments.size() > hi) {
            report(diagcode::kArityMismatch, call.span,
                   "arity mismatch: Buffer." + m.property + " takes " +
                       (lo == hi ? std::to_string(lo)
                                 : std::to_string(lo) + " or " + std::to_string(hi)) +
                       " argument(s), got " +
                       std::to_string(call.arguments.size()));
            return false;
        }
        return true;
    };

    if (m.property == "alloc" || m.property == "allocUnsafe") {
        FuncSig sig;
        sig.name = "Buffer." + m.property;
        sig.ret = buf;
        sig.params = {lenW};
        sig.optional = {false};
        checkArgs(sig, call);
        double size = 0.0;
        if (!call.arguments.empty() && call.arguments.front() &&
            literalNumberValue(*call.arguments.front(), size) && size < 0.0) {
            report(diagcode::kTypeMismatch, call.span,
                   "Buffer." + m.property + " size must be a non-negative integer");
            out = withType(call, Type::error());
            return true;
        }
        out = withType(call, buf);
        return true;
    }
    if (m.property == "from") {
        inferArgs(call);
        if (!arity(1, 3)) {
            out = withType(call, Type::error());
            return true;
        }
        const Type first = call.arguments.front() ? typeOfExpr(*call.arguments.front())
                                                  : Type::unknown();
        // `Buffer.from(arrayBuffer[, byteOffset[, length]])`: a copy of the
        // (sub-)range; the numeric tail is checked as numbers (the runtime
        // clamps like `slice`/`subarray`).
        if (isBufferClass(first)) {
            for (std::size_t i = 1; i < call.arguments.size(); ++i) {
                if (call.arguments[i]) {
                    checkAssign(typeOfExpr(*call.arguments[i]), num,
                                call.arguments[i]->span, false);
                }
            }
            out = withType(call, buf);
            return true;
        }
        // `Buffer.from(typedArray)` / `Buffer.from(dataView)`: the viewed
        // bytes, with no offset/length tail (Node's shape).
        if (isTypedArrayClass(first) || isDataViewClass(first)) {
            if (!arity(1, 1)) {
                out = withType(call, Type::error());
                return true;
            }
            out = withType(call, buf);
            return true;
        }
        if (!arity(1, 2)) {
            out = withType(call, Type::error());
            return true;
        }
        bool ok = isStringish(first) || isByteBufferClass(first) ||
                  isByteBlobClass(first) || isByteFileClass(first) ||
                  first.isUnknown() || first.isError() || isAmbientType(first);
        if (first.kind == TypeKind::Array) {
            const Type elem = elemOf(first);
            ok = elem.isUnknown() || elem.kind == TypeKind::Number ||
                 isAmbientType(elem) || elem.isError();
        }
        if (!ok) {
            report(diagcode::kTypeMismatch, call.span,
                   "type mismatch: Buffer.from expects a string, a Buffer, a "
                   "number[], a Blob, an ArrayBuffer, a typed array or a "
                   "DataView; got '" + pretty(first) + "'");
            out = withType(call, Type::error());
            return true;
        }
        if (call.arguments.size() == 2) {
            if (!isStringish(first)) {
                report(diagcode::kTypeMismatch, call.span,
                       "type mismatch: Buffer.from's encoding argument only "
                       "applies to a string input");
                out = withType(call, Type::error());
                return true;
            }
            if (!checkByteBufferEncoding(call.arguments[1].get())) {
                out = withType(call, Type::error());
                return true;
            }
        }
        out = withType(call, buf);
        return true;
    }
    if (m.property == "concat") {
        // `Buffer.concat([], n?)`: an empty literal has no element type to
        // infer on its own, so it is typed contextually as `Buffer[]` here
        // (inferring it bare would report CP3401 inside the literal).
        if (!call.arguments.empty() && call.arguments.front() &&
            call.arguments.front()->kind == NodeKind::ArrayLiteral &&
            static_cast<const ArrayLiteral&>(*call.arguments.front())
                .elements.empty()) {
            withType(*call.arguments.front(), Type::array(buf));
            for (std::size_t i = 1; i < call.arguments.size(); ++i) {
                if (call.arguments[i]) inferExpr(*call.arguments[i]);
            }
            if (!arity(1, 2)) {
                out = withType(call, Type::error());
                return true;
            }
            out = withType(call, buf);
            return true;
        }
        FuncSig sig;
        sig.name = "Buffer.concat";
        sig.ret = buf;
        sig.params = {Type::array(buf), num};
        sig.optional = {false, true};
        checkArgs(sig, call);
        out = withType(call, buf);
        return true;
    }
    if (m.property == "byteLength") {
        inferArgs(call);
        if (!arity(1, 2)) {
            out = withType(call, Type::error());
            return true;
        }
        const Type first = call.arguments.front() ? typeOfExpr(*call.arguments.front())
                                                  : Type::unknown();
        const bool ok = isStringish(first) || isByteBufferClass(first) ||
                        first.isUnknown() || first.isError() || isAmbientType(first);
        if (!ok) {
            report(diagcode::kTypeMismatch, call.span,
                   "type mismatch: Buffer.byteLength expects a string or a "
                   "Buffer; got '" +
                       pretty(first) + "'");
            out = withType(call, Type::error());
            return true;
        }
        if (call.arguments.size() == 2 &&
            !checkByteBufferEncoding(call.arguments[1].get())) {
            out = withType(call, Type::error());
            return true;
        }
        out = withType(call, lenW);
        return true;
    }
    if (m.property == "isBuffer") {
        inferArgs(call);
        if (!arity(1, 1)) {
            out = withType(call, Type::error());
            return true;
        }
        out = withType(call, Type::boolean());
        return true;
    }
    if (m.property == "isEncoding") {
        FuncSig sig;
        sig.name = "Buffer.isEncoding";
        sig.ret = Type::boolean();
        sig.params = {Type::string()};
        sig.optional = {false};
        checkArgs(sig, call);
        out = withType(call, Type::boolean());
        return true;
    }
    // compare(a, b)
    FuncSig sig;
    sig.name = "Buffer.compare";
    sig.ret = num;
    sig.params = {buf, buf};
    sig.optional = {false, false};
    checkArgs(sig, call);
    out = withType(call, num);
    return true;
}

// -----------------------------------------------------------------------------
// Instance calls (call_check.cpp consults `tryInferBufferCall`)
// -----------------------------------------------------------------------------

bool Analyzer::tryInferBufferCall(CallExpr& call, MemberExpr& m, Type& out) {
    if (tryInferBufferStaticCall(call, m, out)) return true;
    if (!m.object) return false;
    const Type recv = typeOfExpr(*m.object);

    const Type lenW = stdIntegerType(StdIntegerKind::Length, options_.typeSystem);
    const Type idxW =
        stdIntegerType(StdIntegerKind::SignedIndex, options_.typeSystem);
    const Type num = Type::number();
    const Type buf = byteBufferType();

    // --- BlobStream: `on(event, listener)` / `cancel()` ----------------------
    if (isByteBlobStreamClass(recv)) {
        if (m.property == "on") {
            FuncSig sig;
            sig.name = "BlobStream.on";
            sig.params = {Type::string(), Type::unknown()};
            sig.optional = {false, false};
            sig.ret = recv;
            checkArgs(sig, call);
            out = withType(call, recv);
            return true;
        }
        if (m.property == "cancel") {
            FuncSig sig;
            sig.name = "BlobStream.cancel";
            sig.params = {};
            sig.optional = {};
            sig.ret = Type::voidType();
            checkArgs(sig, call);
            out = withType(call, Type::voidType());
            return true;
        }
        return false;
    }

    // --- Blob / File ----------------------------------------------------------
    if (isByteBlobClass(recv) || isByteFileClass(recv)) {
        FuncSig sig;
        sig.name = "Blob." + m.property;
        if (m.property == "slice") {
            sig.params = {idxW, idxW, Type::string()};
            sig.optional = {true, true, true};
            sig.ret = byteBlobType();
        } else if (m.property == "text") {
            sig.ret = promiseOf(Type::string());
        } else if (m.property == "arrayBuffer" || m.property == "bytes") {
            sig.ret = promiseOf(buf);
        } else if (m.property == "stream") {
            sig.ret = byteBlobStreamType();
        } else {
            return false;
        }
        checkArgs(sig, call);
        out = withType(call, sig.ret);
        return true;
    }

    if (!isByteBufferClass(recv)) return false;

    const Type needle = Type::unionOf({num, Type::string(), buf});
    FuncSig sig;
    sig.name = "Buffer." + m.property;
    const std::string& p = m.property;
    if (p == "toString") {
        sig.params = {Type::string()};
        sig.optional = {true};
        sig.ret = Type::string();
    } else if (p == "slice") {
        sig.params = {idxW, idxW};
        sig.optional = {false, true};
        sig.ret = recv;
    } else if (p == "subarray") {
        sig.params = {idxW, idxW};
        sig.optional = {true, true};
        sig.ret = recv;
    } else if (p == "equals") {
        sig.params = {buf};
        sig.optional = {false};
        sig.ret = Type::boolean();
    } else if (p == "compare") {
        sig.params = {buf};
        sig.optional = {false};
        sig.ret = num;
    } else if (p == "includes") {
        sig.params = {needle, idxW, Type::string()};
        sig.optional = {false, true, true};
        sig.ret = Type::boolean();
    } else if (p == "indexOf" || p == "lastIndexOf") {
        sig.params = {needle, idxW, Type::string()};
        sig.optional = {false, true, true};
        sig.ret = num;
    } else if (p == "fill") {
        sig.params = {needle, idxW, idxW, Type::string()};
        sig.optional = {false, true, true, true};
        sig.ret = recv;
    } else if (p == "copy") {
        sig.params = {buf, idxW, idxW, idxW};
        sig.optional = {false, true, true, true};
        sig.ret = num;
    } else if (p == "write") {
        sig.params = {Type::string(), idxW, lenW, Type::string()};
        sig.optional = {false, true, true, true};
        sig.ret = num;
    } else if (p == "swap16" || p == "swap32" || p == "swap64") {
        sig.ret = recv;
    } else if (p == "toJSON") {
        sig.ret = makeObjectType({{"type", Type::string(), false},
                                  {"data", Type::array(num), false}},
                                 false, false, {});
    } else if (p == "toHex") {
        sig.ret = Type::string();
    } else if (p == "toBase64") {
        const Type opts = makeObjectType(
            {{"alphabet", Type::string(), true},
             {"omitPadding", Type::boolean(), true}},
            false, false, {});
        sig.params = {opts};
        sig.optional = {true};
        sig.ret = Type::string();
    } else if (p == "values" || p == "keys") {
        sig.ret = Type::array(num);
    } else if (p == "entries") {
        sig.ret = Type::array(makeObjectType({}, false, true, {num, num}));
    } else if (p.rfind("write", 0) == 0 && p != "write") {
        Type value = num;
        if (p == "writeBigInt64LE" || p == "writeBigInt64BE") {
            value = stdIntegerType(StdIntegerKind::Timestamp, options_.typeSystem);
        } else if (p == "writeBigUInt64LE" || p == "writeBigUInt64BE") {
            value = stdIntegerType(StdIntegerKind::FileSize, options_.typeSystem);
        }
        if (p == "writeUIntLE" || p == "writeUIntBE" || p == "writeIntLE" ||
            p == "writeIntBE") {
            sig.params = {value, idxW, lenW};
            sig.optional = {false, false, false};
        } else {
            sig.params = {value, idxW};
            sig.optional = {false, true};
        }
        sig.ret = num;
    } else if (p.rfind("read", 0) == 0) {
        Type ret = num;
        if (p == "readUInt8") {
            ret = stdIntegerType(StdIntegerKind::ByteValue, options_.typeSystem);
        } else if (p == "readBigInt64LE" || p == "readBigInt64BE") {
            ret = stdIntegerType(StdIntegerKind::Timestamp, options_.typeSystem);
        } else if (p == "readBigUInt64LE" || p == "readBigUInt64BE") {
            ret = stdIntegerType(StdIntegerKind::FileSize, options_.typeSystem);
        }
        if (p == "readUIntLE" || p == "readUIntBE" || p == "readIntLE" ||
            p == "readIntBE") {
            sig.params = {idxW, lenW};
            sig.optional = {false, false};
        } else {
            sig.params = {idxW};
            sig.optional = {true};
        }
        sig.ret = ret;
    } else {
        return false;
    }
    checkArgs(sig, call);
    // Encoding literals on the string-taking methods (CP3401, like toString).
    const Expr* encArg = nullptr;
    if (p == "toString" && !call.arguments.empty()) {
        encArg = call.arguments.front().get();
    }
    if (p == "write" && call.arguments.size() >= 4) {
        encArg = call.arguments[3].get();
    }
    if (p == "fill" && call.arguments.size() >= 4) {
        encArg = call.arguments[3].get();
    }
    if ((p == "includes" || p == "indexOf" || p == "lastIndexOf") &&
        call.arguments.size() >= 3) {
        encArg = call.arguments[2].get();
    }
    if (encArg && !checkByteBufferEncoding(encArg)) {
        out = withType(call, Type::error());
        return true;
    }
    out = withType(call, sig.ret);
    return true;
}

// -----------------------------------------------------------------------------
// Construction: `new Blob(parts, options?)` / `new File(parts, name, options?)`
// -----------------------------------------------------------------------------

Type Analyzer::inferDataConstruct(const std::string& name, ExprList& args,
                                  const SourceSpan& span) {
    if (name != "Blob" && name != "File") return Type::unknown();
    const bool isFile = name == "File";
    std::vector<Type> types;
    types.reserve(args.size());
    for (auto& a : args) types.push_back(a ? inferExpr(*a) : Type::unknown());

    const std::size_t lo = isFile ? 2 : 1;
    const std::size_t hi = isFile ? 3 : 2;
    if (args.size() < lo || args.size() > hi) {
        report(diagcode::kArityMismatch, span,
               "arity mismatch: " + name + "'s constructor takes " +
                   (lo == hi ? std::to_string(lo)
                             : std::to_string(lo) + " or " + std::to_string(hi)) +
                   " argument(s), got " + std::to_string(args.size()));
        return Type::error();
    }
    // Parts: an array whose elements are string | Buffer | Blob | File. A
    // literal's element types were inferred above; a variable array's
    // element type decides. Typed-array / number[] parts are a documented
    // deviation (reported here, not silently coerced).
    const Type& parts = types.front();
    bool partsOk = false;
    if (parts.kind == TypeKind::Array) {
        partsOk = blobPartTypeOk(elemOf(parts));
        // An empty literal has element `unknown` and passes permissively.
    } else if (args.front() && args.front()->kind == NodeKind::ArrayLiteral) {
        const auto& lit = static_cast<const ArrayLiteral&>(*args.front());
        partsOk = true;
        for (const auto& elem : lit.elements) {
            if (elem && elem->kind != NodeKind::SpreadElement &&
                !blobPartTypeOk(typeOfExpr(*elem))) {
                partsOk = false;
            }
        }
    }
    if (!partsOk) {
        report(diagcode::kTypeMismatch, args.front()->span,
               "type mismatch: " + name + " parts must be string, Buffer, "
               "Blob or File elements; got '" +
                   pretty(parts) + "'");
        return Type::error();
    }
    if (isFile) {
        const Type& nm = types[1];
        if (!isStringish(nm) && !nm.isUnknown() && !nm.isError() &&
            !isAmbientType(nm)) {
            report(diagcode::kTypeMismatch, args[1]->span,
                   "type mismatch: File's name must be a string; got '" +
                       pretty(nm) + "'");
            return Type::error();
        }
    }
    // Options (when present): validate the documented fields' types when the
    // shape is known; anything else stays permissive (the runtime reads the
    // fields codegen extracts).
    const ExprList::size_type optIndex = isFile ? 2 : 1;
    if (args.size() > optIndex && args[optIndex]) {
        const Type& opt = types[optIndex];
        if (opt.kind == TypeKind::Object) {
            Shape* sh = shapeOf(opt);
            if (sh) {
                if (const Field* f = findField(sh, "type")) {
                    if (!isStringish(f->type) && !f->type.isUnknown() &&
                        !isAmbientType(f->type)) {
                        report(diagcode::kTypeMismatch, args[optIndex]->span,
                               "type mismatch: the Blob options' type must be "
                               "a string");
                        return Type::error();
                    }
                }
                if (isFile) {
                    if (const Field* f = findField(sh, "lastModified")) {
                        if (!f->type.isUnknown() && !isAmbientType(f->type) &&
                            f->type.kind != TypeKind::Number &&
                            f->type.kind != TypeKind::Native) {
                            report(diagcode::kTypeMismatch, args[optIndex]->span,
                                   "type mismatch: the File options' "
                                   "lastModified must be a number");
                            return Type::error();
                        }
                    }
                }
            }
        }
    }
    return isFile ? byteFileType() : byteBlobType();
}

}  // namespace cp3
