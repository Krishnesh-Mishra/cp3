// =============================================================================
// src/cli/src/native/bindgen_types.cpp - C++ type -> cp3 type mapping.
//
// OWNERSHIP: cli module (native-install). Part of the binder (bindgen.hpp).
//
// Beta one keeps the map deliberately small: arithmetic C++ types are cp3
// `number`, `bool` is `boolean`, `std::string`/`const char*` is `string`,
// bound classes/enums keep their identity, and a const arithmetic pointer is
// only legal as the first half of a pointer+length parameter pair.
// =============================================================================
#include <algorithm>
#include <string>

#include "native/bindgen/bindgen_internal.hpp"

namespace cp3::cli::native {

namespace {

bool isConstSpelling(const std::string& spelling) {
    return spelling.find("const") != std::string::npos;
}

bool isArithmeticKind(CXTypeKind kind) {
    switch (kind) {
        case CXType_Bool:
        case CXType_Char_S:
        case CXType_Char_U:
        case CXType_SChar:
        case CXType_UChar:
        case CXType_Short:
        case CXType_UShort:
        case CXType_Int:
        case CXType_UInt:
        case CXType_Long:
        case CXType_ULong:
        case CXType_LongLong:
        case CXType_ULongLong:
        case CXType_Int128:
        case CXType_UInt128:
        case CXType_Float:
        case CXType_Double:
        case CXType_LongDouble:
        case CXType_Float128:
            return true;
        default:
            return false;
    }
}

// The v0.3.0 C type table (contract §4). Returns the cp3 type for a C/C++
// arithmetic scalar and records the exact C++ spelling. `long`/`unsigned long`
// follow the target triple recorded in the binding (LP64 unix = 8 bytes,
// LLP64 Windows = 4 bytes); plain `char` follows the target's signedness.
bool nativeArithmeticType(CXTypeKind kind, bool longIs64, Type& out,
                          std::string& cppOut) {
    switch (kind) {
        case CXType_Char_S: out = Type::native("i8"); cppOut = "char"; return true;
        case CXType_Char_U: out = Type::native("u8"); cppOut = "char"; return true;
        case CXType_SChar:  out = Type::native("i8"); cppOut = "signed char"; return true;
        case CXType_UChar:  out = Type::native("u8"); cppOut = "unsigned char"; return true;
        case CXType_Short:  out = Type::native("i16"); cppOut = "short"; return true;
        case CXType_UShort: out = Type::native("u16"); cppOut = "unsigned short"; return true;
        case CXType_Int:    out = Type::native("i32"); cppOut = "int"; return true;
        case CXType_UInt:   out = Type::native("u32"); cppOut = "unsigned int"; return true;
        case CXType_Long:   out = Type::native(longIs64 ? "i64" : "i32"); cppOut = "long"; return true;
        case CXType_ULong:  out = Type::native(longIs64 ? "u64" : "u32"); cppOut = "unsigned long"; return true;
        case CXType_LongLong:    out = Type::native("i64"); cppOut = "long long"; return true;
        case CXType_ULongLong:   out = Type::native("u64"); cppOut = "unsigned long long"; return true;
        case CXType_Int128: out = Type::native("i128"); cppOut = "__int128"; return true;
        case CXType_UInt128: out = Type::native("u128"); cppOut = "unsigned __int128"; return true;
        case CXType_Float:  out = Type::native("f32"); cppOut = "float"; return true;
        case CXType_Double: out = Type::f64(); cppOut = "double"; return true;
        case CXType_LongDouble: out = Type::native("f128"); cppOut = "long double"; return true;
        case CXType_Float128: out = Type::native("f128"); cppOut = "__float128"; return true;
        default: return false;  // long double, int128, wchar_t, ... unmapped
    }
}

}  // namespace

bool Binder::isStdString(CXType type) const {
    const std::string spelling = typeSpelling(type);
    const auto start = spelling.starts_with("const ") ? 6u : 0u;
    const auto name = std::string_view(spelling).substr(start);
    return name == "std::string" || name == "std::string &" || name == "std::string&" ||
           name.starts_with("std::basic_string<char") || name.starts_with("basic_string<char") ||
           name.starts_with("std::__cxx11::basic_string<char") || name.starts_with("std::__1::basic_string<char");
}

bool Binder::isIntegral(CXType type) const {
    const CXTypeKind kind = lib_.clang_getCanonicalType(type).kind;
    switch (kind) {
        case CXType_Char_S:
        case CXType_Char_U:
        case CXType_SChar:
        case CXType_UChar:
        case CXType_Short:
        case CXType_UShort:
        case CXType_Int:
        case CXType_UInt:
        case CXType_Long:
        case CXType_ULong:
        case CXType_LongLong:
        case CXType_ULongLong:
        case CXType_Int128:
        case CXType_UInt128:
            return true;
        default:
            return false;
    }
}

MappedType Binder::mapType(CXType type, bool parameter) const {
    MappedType mapped;
    if (type.kind == CXType_Invalid) {
        mapped.reason = "invalid type";
        return mapped;
    }
    const std::string name = typeSpelling(type);
    if (name == "size_t" || name == "std::size_t" ||
        name == "ptrdiff_t" || name == "std::ptrdiff_t") {
        const bool size = name.ends_with("size_t");
        mapped.ok = true;
        mapped.type = Type::native(size ? "usize" : "isize");
        mapped.cppType = size ? "std::size_t" : "std::ptrdiff_t";
        return mapped;
    }
    if (isStdString(type)) {
        mapped.ok = true;
        mapped.type = Type::string();
        mapped.kind = parameter ? NativeParamKind::CStr : NativeParamKind::Value;
        mapped.returnsCStr = false;
        mapped.cppType = parameter ? "const std::string&" : "std::string";
        return mapped;
    }
    auto sequence = lib_.clang_getCanonicalType(type);
    if (sequence.kind == CXType_LValueReference) {
        sequence = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(sequence));
        if (!lib_.clang_isConstQualifiedType(sequence)) sequence = CXType{};
    }
    if (sequence.kind == CXType_Record) {
        const auto spelling = typeSpelling(sequence);
        const auto bare = std::string_view(spelling).substr(spelling.starts_with("const ") ? 6u : 0u);
        const bool shared = bare.starts_with("std::shared_ptr<");
        const bool unique = bare.starts_with("std::unique_ptr<");
        if (shared || (unique && !parameter && type.kind != CXType_LValueReference)) {
            const auto pointee = lib_.clang_getCanonicalType(lib_.clang_Type_getTemplateArgumentAsType(sequence, 0));
            if (pointee.kind == CXType_Record && !lib_.clang_isConstQualifiedType(pointee)) {
                mapped = mapRecord(pointee);
                if (mapped.ok) {
                    mapped.kind = NativeParamKind::CppSharedPointer;
                    mapped.returnsSmartPointer = !parameter;
                    mapped.cppType = std::string(bare);
                    return mapped;
                }
            }
        }
        if (bare.starts_with("std::vector<") || bare.starts_with("std::array<")) {
            const auto element = mapType(lib_.clang_Type_getTemplateArgumentAsType(sequence, 0), false);
            if (element.ok && (element.type.isNative() || element.type.isNumber() ||
                              element.type.isString()) && !element.returnsCStr) {
                mapped.ok = true;
                mapped.type = Type::array(element.type);
                mapped.kind = NativeParamKind::CppSequence;
                mapped.cppType = std::string(bare);
                return mapped;
            }
        }
    }
    if (type.kind >= CXType_FirstBuiltin && type.kind <= CXType_LastBuiltin) {
        return mapBuiltin(type);
    }
    switch (type.kind) {
        case CXType_Pointer:
            return mapPointer(type, parameter);
        case CXType_LValueReference:
        case CXType_RValueReference:
            return mapReference(type, parameter);
        case CXType_Record:
        case CXType_Enum:
            return mapRecord(type);
        case CXType_Typedef:
        case CXType_Elaborated:
        case CXType_Attributed:
        case CXType_Unexposed: {
            const CXType canonical = lib_.clang_getCanonicalType(type);
            if (canonical.kind == type.kind) {
                mapped.reason = "unmapped type '" + typeSpelling(type) + "'";
                return mapped;
            }
            return mapType(canonical, parameter);
        }
        case CXType_ConstantArray:
        case CXType_IncompleteArray:
        case CXType_VariableArray: {
            if (!parameter) break;
            const auto element = lib_.clang_getArrayElementType(type);
            const auto canonical = lib_.clang_getCanonicalType(element);
            if (lib_.clang_isVolatileQualifiedType(canonical)) break;
            const auto item = mapType(element, false);
            if (!item.ok) break;
            const bool readOnly = lib_.clang_isConstQualifiedType(canonical);
            if (canonical.kind == CXType_Record) {
                const auto cpp = qualifiedName(lib_.clang_getTypeDeclaration(canonical));
                const auto found = classIndex_.find(cpp);
                if (found == classIndex_.end() || !classes_[found->second].arrayElement) break;
                mapped.kind = NativeParamKind::RecordArray;
                mapped.cppType = (readOnly ? "const ::" : "::") + cpp + "*";
            } else if (isNativeHandleType(item.type) || (readOnly && isNativePointerType(item.type))) {
                mapped.kind = NativeParamKind::HandleArray;
            } else if (item.returnsCStr && readOnly) {
                mapped.kind = NativeParamKind::StringArray;
            } else if (item.type.isNative() || item.type.isNumber() || isNativeEnumType(item.type)) {
                mapped.kind = NativeParamKind::NumberArray;
            } else {
                break;
            }
            const bool byte = canonical.kind == CXType_Char_S || canonical.kind == CXType_Char_U ||
                              canonical.kind == CXType_SChar || canonical.kind == CXType_UChar;
            mapped.ok = true;
            mapped.arrayParameter = true;
            const auto length = lib_.clang_getArraySize(type);
            if (length > 0) mapped.arrayLength = static_cast<std::size_t>(length);
            if (byte) mapped.kind = readOnly ? NativeParamKind::ByteBuffer : NativeParamKind::MutableByteBuffer;
            mapped.type = byte ? Type::named(TypeKind::Class, "Buffer") : Type::array(item.type);
            if (mapped.cppType.empty()) mapped.cppType = typeSpelling(element) + "*";
            // Clang spells const-qualified typedefs faithfully.
            mapped.cppPointer = mapped.cppType;
            return mapped;
        }
        case CXType_FunctionProto:
        case CXType_FunctionNoProto:
            mapped.reason = "function pointer types are not supported";
            return mapped;
        default:
            mapped.reason = "type '" + typeSpelling(type) +
                            "' is outside the beta-one native map";
            return mapped;
    }
    mapped.reason = "unsupported native C array element type or non-parameter array";
    return mapped;
}

MappedType Binder::mapPointer(CXType type, bool parameter) const {
    MappedType mapped;
    const std::string spelling = typeSpelling(type);
    const CXType pointee = lib_.clang_getPointeeType(type);
    if (isStdString(pointee)) {
        mapped.reason = "pointer to std::string is not supported; pass the string";
        return mapped;
    }
    const CXType canonical = lib_.clang_getCanonicalType(pointee);
    const bool readOnly = lib_.clang_isConstQualifiedType(canonical) != 0;
    if (canonical.kind == CXType_FunctionProto) {
        mapped = mapCallback(type);
        if (mapped.ok) {
            // C can return storage with a lifetime a CP3 closure cannot
            // promise. These callbacks can only be forwarded from C.
            const auto& result = mapped.type.parts.back();
            if (!parameter || result.isString() || isNativePointerType(result) ||
                isNativeFunctionPointerType(result)) {
                if (!parameter) mapped.kind = NativeParamKind::Value;
                mapped.cppType = spelling;
                mapped.type.name = kNativeFunctionPointerTypePrefix +
                    typeSpelling(lib_.clang_getCanonicalType(type));
                if (mapped.type.parts.back().isUndefined()) mapped.type.parts.back() = Type::voidType();
            }
            return mapped;
        }
        mapped.reason = "unsupported native function pointer signature";
        return mapped;
    }
    if (parameter && canonical.kind == CXType_Pointer && readOnly &&
        !lib_.clang_isVolatileQualifiedType(canonical)) {
        const auto character = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(canonical));
        if ((character.kind == CXType_Char_S || character.kind == CXType_Char_U) &&
            lib_.clang_isConstQualifiedType(character) &&
            !lib_.clang_isVolatileQualifiedType(character)) {
            mapped.ok = true;
            mapped.kind = NativeParamKind::StringArray;
            mapped.type = Type::array(Type::string());
            mapped.cppType = spelling;
            return mapped;
        }
        const auto pointer = mapPointer(canonical, false);
        if (pointer.ok && isNativeHandleType(pointer.type)) {
            mapped.ok = true;
            mapped.kind = NativeParamKind::HandleArray;
            mapped.type = Type::array(pointer.type);
            mapped.cppType = spelling;
            return mapped;
        }
    }
    if (canonical.kind == CXType_Void) {
        mapped.ok = true;
        mapped.type = nativeHandleType(module_.id, readOnly ? "void const" : "void");
        mapped.cppType = spelling;
        return mapped;
    }
    // Preserve the distinction between the CRT's FILE typedef and its
    // platform-specific private record tag.
    const auto pointeeName = typeSpelling(pointee);
    const auto hasName = [&](std::string_view name) {
        return pointeeName == name || pointeeName == std::string("const ") + std::string(name);
    };
    if (!lib_.clang_isVolatileQualifiedType(canonical) &&
        (hasName("FILE") || hasName("std::FILE") || hasName("::FILE"))) {
        mapped.ok = true;
        mapped.type = parameter ? Type::named(TypeKind::Object, "$fs:FileHandle")
                                : nativeHandleType(module_.id, readOnly ? "FILE const" : "FILE");
        mapped.kind = parameter ? NativeParamKind::FileHandle : NativeParamKind::Value;
        mapped.cppType = spelling;
        return mapped;
    }
    const bool wideChar = canonical.kind == CXType_WChar || hasName("wchar_t");
    if (wideChar && readOnly && !lib_.clang_isVolatileQualifiedType(canonical)) {
        mapped.ok = true;
        mapped.type = Type::string();
        mapped.kind = NativeParamKind::WideCStr;
        mapped.returnsWideCStr = !parameter;
        mapped.cppType = spelling;
        mapped.cppPointer = spelling;
        return mapped;
    }
    if (wideChar && !lib_.clang_isVolatileQualifiedType(canonical)) {
        const auto width = lib_.clang_Type_getSizeOf(canonical);
        if (width == 2 || width == 4) {
            mapped.ok = true;
            mapped.type = nativePointerType(Type::native(width == 2 ? "u16" : "u32"), "wchar_t", false);
            mapped.cppType = spelling;
            return mapped;
        }
    }
    if (canonical.kind == CXType_Bool && !lib_.clang_isVolatileQualifiedType(canonical)) {
        mapped.ok = true;
        mapped.type = nativePointerType(Type::boolean(), readOnly ? "bool const" : "bool", false);
        mapped.cppType = spelling;
        return mapped;
    }
    if (canonical.kind == CXType_Enum && !lib_.clang_isVolatileQualifiedType(canonical)) {
        const auto element = mapRecord(canonical);
        if (element.ok) {
            mapped.ok = true;
            mapped.type = nativePointerType(element.type, element.cppType + (readOnly ? " const" : ""), false);
            mapped.cppType = spelling;
            return mapped;
        }
    }
    // A plain `const char*` is a string. `signed char` / `unsigned char`
    // (and the `int8_t` / `uint8_t` typedefs) are byte buffers when they are
    // followed by a length parameter.
    const bool plainChar =
        canonical.kind == CXType_Char_S || canonical.kind == CXType_Char_U;
    if (plainChar && readOnly) {
        mapped.ok = true;
        mapped.type = Type::string();
        mapped.kind = NativeParamKind::CStr;
        mapped.returnsCStr = !parameter;
        mapped.cppType = "const char*";
        mapped.cppPointer = spelling;
        return mapped;
    }
    if (canonical.kind == CXType_Record) {
        const CXCursor decl = lib_.clang_getTypeDeclaration(canonical);
        const std::string cpp = qualifiedName(decl);
        const auto found = classIndex_.find(cpp);
        const auto kind = lib_.clang_getCursorKind(decl);
        if (found != classIndex_.end() && !classes_[found->second].rejected &&
            (kind == CXCursor_StructDecl || kind == CXCursor_UnionDecl || kind == CXCursor_ClassDecl)) {
            const auto& model = classes_[found->second].model;
            mapped.ok = true;
            mapped.cppType = spelling;
            if (parameter && model.plainRecord) {
                mapped.type = nativeRecordType(module_.id, cpp);
                mapped.kind = NativeParamKind::RecordPointer;
                mapped.cppPointer = cpp + (readOnly ? " const" : "");
            } else {
                mapped.type = nativeHandleType(module_.id, cpp + (readOnly ? " const" : ""));
            }
            return mapped;
        }
    }
    if (canonical.kind == CXType_Pointer && !lib_.clang_isVolatileQualifiedType(canonical)) {
        const auto element = mapPointer(canonical, false);
        if (element.ok && element.returnsCStr) {
            mapped.ok = true;
            mapped.type = nativePointerType(Type::string(), readOnly ? "const char* const" : "const char*", false);
            mapped.cppType = spelling;
            return mapped;
        }
        if (element.ok && isNativeFunctionPointerType(element.type)) {
            // A pointer to a function slot is storage supplied by C. Keep
            // its ABI separate from a CP3 closure passed as a callback.
            mapped.ok = true;
            auto cpp = typeSpelling(canonical);
            if (readOnly && cpp.ends_with("*const")) cpp.insert(cpp.size() - 5, " ");
            mapped.type = nativePointerType(element.type, cpp, false);
            mapped.cppType = spelling;
            return mapped;
        }
        if (element.ok && (isNativeHandleType(element.type) || isNativePointerType(element.type))) {
            mapped.ok = true;
            std::string cpp = typeSpelling(canonical);
            if (readOnly && !cpp.ends_with(" const") && cpp.ends_with("const")) {
                cpp.insert(cpp.size() - 5, " ");
            }
            mapped.type = nativePointerType(element.type, cpp, false);
            mapped.cppType = spelling;
            return mapped;
        }
    }
    if (!isArithmeticKind(canonical.kind)) {
        mapped.reason = "class/struct pointer type '" + spelling +
                        "' needs ownership metadata that beta one does not have";
        return mapped;
    }
    const bool byte = plainChar || canonical.kind == CXType_SChar ||
                      canonical.kind == CXType_UChar;
    const bool writableInt32 = !readOnly && canonical.kind == CXType_Int &&
                               lib_.clang_Type_getSizeOf(canonical) == 4;
    // v0.3.0 §4: the element type of a `const T*` + length pair follows the C
    // type table (T is now a native scalar, not always `number`).
    Type elemType = Type::f64();
    std::string elemCpp;
    const bool mappedElem =
        nativeArithmeticType(canonical.kind, lib_.clang_Type_getSizeOf(canonical) == 8,
                             elemType, elemCpp);
    if (!mappedElem || lib_.clang_isVolatileQualifiedType(canonical)) {
        mapped.reason = "unsupported arithmetic pointer type '" + spelling + "'";
        return mapped;
    }
    if (!parameter) {
        mapped.ok = true;
        mapped.type = nativePointerType(elemType, elemCpp + (readOnly ? " const" : ""), false);
        mapped.cppType = spelling;
        return mapped;
    }
    mapped.ok = true;
    mapped.rawPointer = true;
    mapped.type = elemType;
    mapped.kind = byte ? (readOnly ? NativeParamKind::ByteBuffer
                                  : NativeParamKind::MutableByteBuffer)
                       : writableInt32 ? NativeParamKind::MutableInt32Array
                                       : NativeParamKind::NumberArray;
    mapped.cppType = spelling;
    mapped.cppPointer = spelling;
    return mapped;
}

MappedType Binder::mapCallback(CXType pointer) const {
    const CXType signature = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(pointer));
    if (signature.kind != CXType_FunctionProto || lib_.clang_isFunctionTypeVariadic(signature)) {
        return {};
    }
    const auto convention = lib_.clang_getFunctionTypeCallingConv(signature);
    if (convention != CXCallingConv_C && convention != CXCallingConv_Default) return {};
    const auto scalar = [](const MappedType& type) {
        return type.ok && (type.type.isNative() || type.type.isNumber() ||
                           type.type.kind == TypeKind::Boolean || isNativeEnumType(type.type));
    };
    const auto result = mapType(lib_.clang_getResultType(signature), false);
    if (result.returnsReference || result.returnsWideCStr) return {};
    if (!scalar(result) && !(result.ok && (result.type.isVoid() || isNativeHandleType(result.type) ||
        result.type.isString() || isNativePointerType(result.type) || isNativeFunctionPointerType(result.type)))) return {};
    const int count = lib_.clang_getNumArgTypes(signature);
    std::vector<Type> params;
    for (int i = 0; i < count; ++i) {
        const auto param = mapType(lib_.clang_getArgType(signature, i), false);
        if (param.returnsReference || param.returnsWideCStr) return {};
        if (!scalar(param) && !(param.ok && (isNativeHandleType(param.type) || param.type.isString() ||
            isNativePointerType(param.type) || isNativeFunctionPointerType(param.type)))) return {};
        params.push_back(param.type);
    }
    MappedType out;
    out.ok = true;
    out.type = Type::function(std::move(params), result.type.isVoid() ? Type::undefined() : result.type);
    out.kind = NativeParamKind::Callback;
    out.cppPointer = typeSpelling(pointer);
    return out;
}

MappedType Binder::mapReference(CXType type, bool parameter) const {
    MappedType mapped;
    const std::string spelling = typeSpelling(type);
    const CXType pointee = lib_.clang_getPointeeType(type);
    if (!isStdString(pointee)) {
        const auto target = lib_.clang_getCanonicalType(pointee);
        if (parameter && type.kind == CXType_LValueReference && target.kind == CXType_Record &&
            !lib_.clang_isVolatileQualifiedType(target)) {
            mapped = mapRecord(target);
            if (mapped.ok) mapped.kind = NativeParamKind::CppReference;
            return mapped;
        }
        if (!parameter && type.kind == CXType_LValueReference && target.kind == CXType_Record &&
            !lib_.clang_isVolatileQualifiedType(target)) {
            const auto cpp = qualifiedName(lib_.clang_getTypeDeclaration(target));
            const auto found = classIndex_.find(cpp);
            if (found != classIndex_.end() && !classes_[found->second].rejected) {
                mapped.ok = true;
                mapped.returnsReference = true;
                mapped.type = nativeHandleType(module_.id, cpp + (lib_.clang_isConstQualifiedType(target) ? " const" : ""));
                mapped.cppType = spelling;
                return mapped;
            }
        }
        mapped.reason = "reference type '" + spelling +
                        "' has no supported native lifetime";
        return mapped;
    }
    if (!isConstSpelling(spelling)) {
        mapped.reason = "non-const reference type '" + spelling +
                        "' is not supported";
        return mapped;
    }
    mapped.ok = true;
    mapped.type = Type::string();
    mapped.kind = NativeParamKind::CStr;
    mapped.cppType = "const std::string&";
    return mapped;
}

MappedType Binder::mapRecord(CXType type) const {
    MappedType mapped;
    const std::string spelling = typeSpelling(type);
    const CXCursor decl = lib_.clang_getTypeDeclaration(lib_.clang_getCanonicalType(type));
    if (lib_.clang_Cursor_isNull(decl)) {
        mapped.reason = "type '" + spelling + "' has no declaration";
        return mapped;
    }
    const std::string cpp = qualifiedName(decl);
    for (const ClassDecl& candidate : classes_) {
        if (candidate.model.cppQualified != cpp) continue;
        if (candidate.rejected) {
            mapped.reason = "type '" + spelling +
                            "' was rejected (see the binding's rejected list)";
            return mapped;
        }
        if (!candidate.model.plainRecord && !candidate.canOwn) {
            mapped.reason = "type '" + spelling + "' is incomplete or has an inaccessible destructor";
            return mapped;
        }
        mapped.ok = true;
        mapped.type = candidate.model.plainRecord ? nativeRecordType(module_.id, cpp)
                                                  : nativeClassType(module_.id, cpp);
        mapped.cppType = "::" + cpp;
        return mapped;
    }
    for (const EnumDecl& candidate : enums_) {
        if (candidate.model.cppQualified != cpp) continue;
        mapped.ok = true;
        mapped.type = nativeEnumType(module_.id, cpp);
        mapped.cppType = "::" + cpp;
        return mapped;
    }
    mapped.reason = "type '" + spelling +
                    "' is outside the beta-one native map (beta one supports "
                    "simple classes, enums and primitives)";
    return mapped;
}

MappedType Binder::mapField(CXCursor cursor, CXType parent, std::size_t& arrayLength) const {
    const auto field = lib_.clang_getCanonicalType(lib_.clang_getCursorType(cursor));
    MappedType mapped = mapType(field, false);
    if (field.kind == CXType_ConstantArray) {
        const auto count = lib_.clang_getArraySize(field);
        const auto element = lib_.clang_getCanonicalType(lib_.clang_getArrayElementType(field));
        const auto item = mapBuiltin(element);
        if (count <= 0 || !item.ok || item.type.isVoid() ||
            lib_.clang_isVolatileQualifiedType(element)) return mapped;
        mapped.ok = true;
        mapped.type = nativePointerType(item.type,
            item.cppType + (lib_.clang_isConstQualifiedType(element) ? " const" : ""), true);
        mapped.cppType = typeSpelling(field);
        arrayLength = static_cast<std::size_t>(count);
    }
    if (field.kind == CXType_IncompleteArray) {
        const auto element = lib_.clang_getCanonicalType(lib_.clang_getArrayElementType(field));
        const auto item = mapBuiltin(element);
        if (item.ok && !item.type.isVoid() &&
            !lib_.clang_isVolatileQualifiedType(element)) {
            mapped.ok = true;
            mapped.type = nativePointerType(item.type,
                item.cppType + (lib_.clang_isConstQualifiedType(element) ? " const" : ""), false);
            mapped.cppType = typeSpelling(field);
        }
    }
    if (arrayLength != 0 || isNativeRecordType(mapped.type)) {
        const auto alignment = lib_.clang_Type_getAlignOf(field);
        const auto offset = lib_.clang_Cursor_getOffsetOfField(cursor);
        if (alignment <= 0 || offset < 0 || offset % (alignment * 8) != 0 ||
            lib_.clang_Type_getAlignOf(parent) < alignment) {
            mapped.ok = false;
            mapped.reason = "embedded field cannot be borrowed at its native alignment";
        }
    }
    return mapped;
}

std::vector<Type> Binder::convertingObjectTypes(CXType type) const {
    const auto canonical = lib_.clang_getCanonicalType(type);
    auto target = canonical;
    if (canonical.kind == CXType_LValueReference) {
        target = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(canonical));
        if (!lib_.clang_isConstQualifiedType(target)) return {};
    }
    if (target.kind != CXType_Record) return {};
    const auto decl = lib_.clang_getTypeDeclaration(target);
    struct Conversions {
        const Binder& binder;
        std::string target;
        std::vector<Type> types;
    } conversions{*this, qualifiedName(decl), {}};
    lib_.clang_visitChildren(decl, [](CXCursor child, CXCursor, CXClientData data) {
        auto& result = *static_cast<Conversions*>(data);
        const auto& binder = result.binder;
        const auto& lib = binder.lib_;
        if (lib.clang_getCursorKind(child) != CXCursor_Constructor ||
            lib.clang_getCXXAccessSpecifier(child) != CX_CXXPublic ||
            !lib.clang_CXXConstructor_isConvertingConstructor(child) ||
            (lib.clang_CXXMethod_isDeleted && lib.clang_CXXMethod_isDeleted(child))) {
            return CXChildVisit_Continue;
        }
        const auto signature = lib.clang_getCursorType(child);
        if (lib.clang_getNumArgTypes(signature) != 1) return CXChildVisit_Continue;
        auto source = lib.clang_getCanonicalType(lib.clang_getArgType(signature, 0));
        if (source.kind == CXType_LValueReference) {
            source = lib.clang_getCanonicalType(lib.clang_getPointeeType(source));
        }
        if (source.kind != CXType_Record || lib.clang_isVolatileQualifiedType(source)) {
            return CXChildVisit_Continue;
        }
        if (binder.qualifiedName(lib.clang_getTypeDeclaration(source)) == result.target) {
            return CXChildVisit_Continue;
        }
        auto mapped = binder.mapRecord(source);
        if (mapped.ok && (isNativeClassType(mapped.type) || isNativeRecordType(mapped.type)) &&
            std::find(result.types.begin(), result.types.end(), mapped.type) == result.types.end()) {
            result.types.push_back(std::move(mapped.type));
        }
        return CXChildVisit_Continue;
    }, &conversions);
    return conversions.types;
}

MappedType Binder::mapBuiltin(CXType type) const {
    MappedType mapped;
    const CXType canonical = lib_.clang_getCanonicalType(type);
    if (canonical.kind == CXType_LongDouble && request_.longDoubleAsF64) {
        mapped.ok = true;
        mapped.type = Type::f64();
        mapped.cppType = "long double";
        return mapped;
    }
    const std::string spelling = typeSpelling(type);
    // v0.3.0 §4: `long`/`unsigned long` follow the binding's target triple.
    const bool longIs64 = lib_.clang_Type_getSizeOf(canonical) == 8;
    switch (canonical.kind) {
        case CXType_Void:
            mapped.ok = true;
            mapped.type = Type::voidType();
            mapped.cppType = "void";
            return mapped;
        case CXType_Bool:
            mapped.ok = true;
            mapped.type = Type::boolean();
            mapped.cppType = "bool";
            return mapped;
        default:
            break;
    }
    Type nativeType;
    std::string cpp;
    if (nativeArithmeticType(canonical.kind, longIs64, nativeType, cpp)) {
        mapped.ok = true;
        mapped.type = nativeType;
        mapped.cppType = cpp;
        return mapped;
    }
    // v0.3.0 §4: an unmapped C type (long double, int128, wchar_t, ...) is
    // recorded (the reason), not dropped; referencing it is a compile error.
    mapped.reason = "builtin type '" + spelling +
                    "' has no cp3 native mapping (the C type table covers "
                    "i8..i128/u8..u128/isize/usize/f32/f64/bool)";
    return mapped;
}

Type mappedTypeOf(const MappedType& mapped) {
    if (mapped.returnsCStr || mapped.returnsWideCStr) return Type::string();
    return mapped.type;
}

std::string cp3TypeText(const NativeModule& module, const Type& type) {
    if (isNativeCallbackSubscriptionType(type)) return "NativeCallbackSubscription";
    if (type.kind == TypeKind::Object && type.name == "$fs:FileHandle") return "FileHandle";
    switch (type.kind) {
        case TypeKind::F64: return "f64";
        case TypeKind::String: return "string";
        case TypeKind::Boolean: return "bool";
        case TypeKind::Native: return type.name;
        case TypeKind::Undefined:
        case TypeKind::Void: return "undefined";
        case TypeKind::Array: {
            const Type elem = type.parts.empty() ? Type::unknown() : type.parts.front();
            return cp3TypeText(module, elem) + "[]";
        }
        case TypeKind::Class: {
            if (isNativePointerType(type)) {
                return std::string(nativePointerBounded(type) ? "NativeArray<" : "NativePointer<") +
                       cp3TypeText(module, type.parts.front()) + ">";
            }
            if (isNativeClassType(type) || isNativeRecordType(type) || isNativeHandleType(type)) {
                const char* prefix = isNativeRecordType(type) ? kNativeRecordTypePrefix
                    : isNativeHandleType(type) ? kNativeHandleTypePrefix : kNativeClassTypePrefix;
                std::string cpp = nativeTypeCpp(type.name, prefix);
                if (cpp.ends_with(" const")) cpp.resize(cpp.size() - 6);
                if (isNativeHandleType(type) && cpp == "void") return "OpaquePointer";
                for (const NativeBoundClass& cls : module.classes) {
                    if (cls.cppQualified == cpp) return cls.name;
                }
                return cpp;
            }
            return type.name;
        }
        case TypeKind::Enum: {
            if (isNativeEnumType(type)) {
                const std::string cpp =
                    nativeTypeCpp(type.name, kNativeEnumTypePrefix);
                for (const NativeEnum& en : module.enums) {
                    if (en.cppQualified == cpp) return en.name;
                }
                return cpp;
            }
            return type.name;
        }
        case TypeKind::TypeParam: return type.name;
        case TypeKind::Union: {
            std::string out;
            for (const auto& part : type.parts) {
                if (!out.empty()) out += " | ";
                out += cp3TypeText(module, part);
            }
            return out;
        }
        case TypeKind::Function: {
            std::string out = "(";
            for (std::size_t i = 0; i + 1 < type.parts.size(); ++i) {
                if (i != 0) out += ", ";
                out += "arg" + std::to_string(i) + ": " + cp3TypeText(module, type.parts[i]);
            }
            return out + ") => " + cp3TypeText(module, type.parts.back());
        }
        case TypeKind::Unknown: return "unknown";
        default: return "unknown";
    }
}

}  // namespace cp3::cli::native
