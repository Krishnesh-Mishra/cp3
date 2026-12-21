// =============================================================================
// src/common/src/native_bindings.cpp - native-model lookups and type names.
//
// OWNERSHIP: common module. Implements cp3/native_bindings.hpp.
// =============================================================================
#include "cp3/host/native_bindings.hpp"
#include <algorithm>
#include "cp3/host/native_types.hpp"

#include "cp3/core/ast.hpp"

namespace cp3 {

std::filesystem::path isolatedNativeRuntimePath(const NativeModule& module) {
    return std::filesystem::path(".cp3-native") / (module.id + "-" + module.isolatedRuntimeHash) /
           std::filesystem::path(module.isolatedRuntime).filename();
}

namespace {

bool startsWith(const std::string& text, const char* prefix) {
    const std::string p(prefix);
    return text.size() >= p.size() && text.compare(0, p.size(), p) == 0;
}

// The text after "<prefix><module>:", or "" when the shape does not match.
std::string cppPart(const std::string& name, const char* prefix) {
    if (!startsWith(name, prefix)) return {};
    const std::string p(prefix);
    const std::size_t sep = name.find(':', p.size());
    if (sep == std::string::npos) return {};
    return name.substr(sep + 1);
}

}  // namespace

const Expr* nativeAccessPath(const Expr& expression, std::vector<std::string>& path) {
    const Expr* root = &expression;
    while (root->kind == NodeKind::MemberExpr) {
        const auto& member = static_cast<const MemberExpr&>(*root);
        if (member.optional || !member.object) return nullptr;
        path.push_back(member.property);
        root = member.object.get();
    }
    std::reverse(path.begin(), path.end());
    return root->kind == NodeKind::Identifier ? root : nullptr;
}

const NativeHeaderScope* NativeScopeRef::scope() const {
    return module && index < module->headerScopes.size() ?
        &module->headerScopes[index] : nullptr;
}

NativeScopeRef NativeScopeRef::child(const std::string& name) const {
    const auto* current = scope();
    if (current) {
        for (const auto& edge : current->children) {
            if (edge.name == name && edge.target < module->headerScopes.size()) {
                return {module, edge.target};
            }
        }
    }
    return {};
}

bool nativeHeaderOnly(const NativeModule& module, const std::string& bindingName) {
    return std::binary_search(module.headerOnly.begin(), module.headerOnly.end(), bindingName);
}

std::size_t NativeFunction::requiredArgs() const {
    std::size_t required = params.size();
    while (required != 0 && params[required - 1].hasDefault) --required;
    return required;
}

const NativeFunction* NativeBoundClass::findMethod(
    const std::string& methodName) const {
    for (const NativeFunction& method : methods) {
        if (method.name == methodName) return &method;
    }
    return nullptr;
}

const NativeFunction* NativeBoundClass::findMethod(const std::string& name, bool isStatic) const {
    for (const auto& method : methods) {
        if (method.name == name && method.isStatic == isStatic) return &method;
    }
    return nullptr;
}

std::string nativeTypeCpp(const std::string& name, const char* prefix) {
    return cppPart(name, prefix);
}

Type nativeClassType(const std::string& id, const std::string& cppQualified) {
    return Type(TypeKind::Class, std::string(kNativeClassTypePrefix) + id + ":" +
                                     cppQualified);
}

Type nativeEnumType(const std::string& id, const std::string& cppQualified) {
    return Type(TypeKind::Enum, std::string(kNativeEnumTypePrefix) + id + ":" +
                                    cppQualified);
}

Type nativeRecordType(const std::string& id, const std::string& cpp) {
    return Type(TypeKind::Class, std::string(kNativeRecordTypePrefix) + id + ":" + cpp);
}

Type nativeHandleType(const std::string& id, const std::string& cpp) {
    return Type(TypeKind::Class, std::string(kNativeHandleTypePrefix) + id + ":" + cpp);
}

Type nativePointerType(Type element, const std::string& cpp, bool bounded) {
    Type type = Type::named(TypeKind::Class, std::string(kNativePointerTypePrefix) +
        (bounded ? "bounded:" : "unbounded:") + cpp);
    type.parts.push_back(std::move(element));
    return type;
}

bool isNativePointerType(const Type& type) {
    return type.kind == TypeKind::Class && startsWith(type.name, kNativePointerTypePrefix) &&
           type.parts.size() == 1;
}

bool nativePointerBounded(const Type& type) {
    return type.name.starts_with("$nativePointer:bounded:");
}

bool nativePointerReadOnly(const Type& type) {
    // C may replace a slot through its original pointer. CP3 cannot store
    // temporary text or a closure into memory of unknown lifetime.
    return type.name.ends_with(" const") || (isNativePointerType(type) &&
        (type.parts.front().isString() || isNativeFunctionPointerType(type.parts.front())));
}

Type boundedNativePointerType(const Type& type) {
    return nativePointerType(type.parts.front(), nativeTypeCpp(type.name, kNativePointerTypePrefix), true);
}

Type nativePointerCastType(const Type& type, Type element, const std::string& cpp) {
    const bool readOnly = isNativePointerType(type) ? nativePointerReadOnly(type) : type.name.ends_with(" const");
    return nativePointerType(std::move(element), cpp + (readOnly ? " const" : ""), false);
}

bool acceptsNativeArrayView(const NativeParam& param, const Type& actual) {
    if (param.kind == NativeParamKind::HandleArray && param.type.parts.size() == 1 &&
        actual.kind == TypeKind::Array && actual.parts.size() == 1 &&
        isNativePointerType(param.type.parts.front()) && isNativePointerType(actual.parts.front())) {
        const auto& target = param.type.parts.front();
        const auto& source = actual.parts.front();
        const auto expected = nativeTypeCpp(target.name, kNativePointerTypePrefix);
        const auto provided = nativeTypeCpp(source.name, kNativePointerTypePrefix);
        return target.parts == source.parts && (expected == provided || expected == provided + " const");
    }
    if (!isNativePointerType(actual)) return false;
    if (param.kind == NativeParamKind::StringArray &&
        actual.parts.front().isString() && nativePointerReadOnly(actual)) {
        return !param.arrayLength || nativePointerBounded(actual);
    }
    if (!nativePointerBounded(actual) && (!param.arrayParameter || param.arrayLength != 0)) return false;
    const auto& element = actual.parts.front();
    switch (param.kind) {
        case NativeParamKind::ByteBuffer:
        case NativeParamKind::MutableByteBuffer:
            return (element == Type::native("u8") || element == Type::native("i8")) &&
                   (param.kind == NativeParamKind::ByteBuffer || !nativePointerReadOnly(actual));
        case NativeParamKind::NumberArray:
        case NativeParamKind::MutableInt32Array:
            return param.type.parts.size() == 1 && param.type.parts.front() == element &&
                   (!nativePointerReadOnly(actual) ||
                    (param.kind == NativeParamKind::NumberArray && param.cppPointer.find("const") != std::string::npos));
        default: return false;
    }
}

bool isNativeRecordType(const Type& t) {
    return t.kind == TypeKind::Class && startsWith(t.name, kNativeRecordTypePrefix);
}

bool isNativeHandleType(const Type& t) {
    return t.kind == TypeKind::Class && startsWith(t.name, kNativeHandleTypePrefix);
}

bool isNativeVariadicArgument(const Type& type) {
    const Type value = type.literalBaseType();
    return value.isNative() || value.isNumber() || value.isString() ||
           value.kind == TypeKind::Boolean || value.kind == TypeKind::Null ||
           isNativeHandleType(value) || isNativeEnumType(value);
}

bool isNativePointerArgument(const Type& type) {
    // A numeric literal by itself does not specify the ABI width of its slot.
    return type.isNative() || (type.isNumber() && !type.isLiteral()) ||
           type.literalBaseType().kind == TypeKind::Boolean ||
           isNativeHandleType(type) || isNativePointerType(type) || isNativeEnumType(type);
}

std::string nativeTypeModule(const Type& t) {
    if (!isNativeRecordType(t) && !isNativeHandleType(t) && !isNativeClassType(t)) return {};
    const std::size_t begin = t.name.find(':') + 1;
    return t.name.substr(begin, t.name.find(':', begin) - begin);
}

const NativeFunction* findNativeClassMethod(const NativeModule& module, const Type& receiver,
                                           const std::string& name) {
    if ((!isNativeClassType(receiver) && !isNativeHandleType(receiver)) || nativeTypeModule(receiver) != module.id) return nullptr;
    auto cpp = nativeTypeCpp(receiver.name, isNativeHandleType(receiver) ? kNativeHandleTypePrefix : kNativeClassTypePrefix);
    const bool readOnly = cpp.ends_with(" const");
    if (readOnly) cpp.resize(cpp.size() - 6);
    for (const auto& cls : module.classes) {
        if (cls.cppQualified != cpp) continue;
        const auto* method = cls.findMethod(name, false);
        if (method && (!readOnly || method->isConst ||
            std::any_of(method->overloads.begin(), method->overloads.end(), [](const auto& candidate) { return candidate.isConst; }))) return method;
        break;
    }
    return nullptr;
}

std::string_view nativeTypedArrayName(const NativeParam& param) {
    if ((param.kind != NativeParamKind::NumberArray && param.kind != NativeParamKind::MutableInt32Array) ||
        param.type.parts.empty()) return {};
    const Type& element = param.type.parts.front();
    if (element.isNumber()) return "Float64Array";
    if (element.name == "f32") return "Float32Array";
    if (element.name == "i16") return "Int16Array";
    if (element.name == "u16") return "Uint16Array";
    if (element.name == "i32") return "Int32Array";
    if (element.name == "u32") return "Uint32Array";
    if (element.name == "i64") return "BigInt64Array";
    if (element.name == "u64") return "BigUint64Array";
    return {};
}

bool acceptsNativeHandle(const NativeParam& param, const Type& actual) {
    if (param.kind == NativeParamKind::FileHandle && isNativeHandleType(actual)) {
        const auto& cpp = nativeTypeCpp(actual.name, kNativeHandleTypePrefix);
        return cpp == "FILE" || (cpp == "FILE const" && param.cppType.find("const") != std::string::npos);
    }
    if ((isNativeClassType(actual) || isNativeRecordType(actual)) && isNativeHandleType(param.type) &&
        nativeTypeModule(param.type) == nativeTypeModule(actual)) {
        const auto cpp = nativeTypeCpp(actual.name, isNativeRecordType(actual) ? kNativeRecordTypePrefix : kNativeClassTypePrefix);
        const auto expected = nativeTypeCpp(param.type.name, kNativeHandleTypePrefix);
        return cpp == expected || cpp + " const" == expected;
    }
    if (!isNativeHandleType(actual) ||
        nativeTypeModule(param.type) != nativeTypeModule(actual)) return false;
    const std::string cpp = nativeTypeCpp(actual.name, kNativeHandleTypePrefix);
    if (param.kind == NativeParamKind::RecordPointer) {
        const std::string pointee = nativeTypeCpp(param.type.name, kNativeRecordTypePrefix);
        return cpp == pointee || (cpp == pointee + " const" && param.cppPointer == cpp);
    }
    if (param.kind == NativeParamKind::CppReference) {
        const auto pointee = nativeTypeCpp(param.type.name, isNativeRecordType(param.type) ? kNativeRecordTypePrefix : kNativeClassTypePrefix);
        return cpp == pointee || (cpp == pointee + " const" && param.cppType.find("const") != std::string::npos);
    }
    if (!isNativeHandleType(param.type)) return false;
    const std::string expected = nativeTypeCpp(param.type.name, kNativeHandleTypePrefix);
    return cpp == expected || cpp + " const" == expected;
}

const NativeFunction* findNativeMethod(const NativeModule& module, const Type& receiver,
                                       const std::string& name) {
    if (!isNativeHandleType(receiver) || nativeTypeModule(receiver) != module.id) return nullptr;
    const NativeFunction* exact = findNativeFunction(module, name);
    if (exact != nullptr && !exact->params.empty() &&
        acceptsNativeHandle(exact->params.front(), receiver)) return exact;
    const NativeFunction* match = nullptr;
    const std::string suffix = "_" + name;
    for (const auto& fn : module.functions) {
        if (fn.params.empty() || !fn.cppName.ends_with(suffix) || nativeHeaderOnly(module, fn.name) ||
            !acceptsNativeHandle(fn.params.front(), receiver)) continue;
        if (match != nullptr) return nullptr;
        match = &fn;
    }
    return match;
}

const NativeField* findNativeField(const NativeModule& module, const Type& receiver,
                                   const std::string& name) {
    if ((!isNativeRecordType(receiver) && !isNativeHandleType(receiver)) ||
        nativeTypeModule(receiver) != module.id) return nullptr;
    auto cpp = nativeTypeCpp(receiver.name,
        isNativeRecordType(receiver) ? kNativeRecordTypePrefix : kNativeHandleTypePrefix);
    const bool readOnly = isNativeHandleType(receiver) && cpp.ends_with(" const");
    if (readOnly) cpp.resize(cpp.size() - 6);
    for (const NativeBoundClass& cls : module.classes) {
        if ((!cls.plainRecord && !cls.flexibleRecord) || cls.cppQualified != cpp) continue;
        for (const NativeField& field : cls.fields) {
            if (field.name == name && (!readOnly ||
                    (field.arrayLength == 0 && !field.cppType.ends_with("[]") &&
                     !isNativeRecordType(field.type)))) return &field;
        }
    }
    return nullptr;
}

std::string nativePropertyName(const ObjectProperty& property) {
    if (property.computed || !property.key) return {};
    if (property.key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*property.key).name;
    }
    return {};
}

bool isNativeClassType(const Type& t) {
    return t.kind == TypeKind::Class && startsWith(t.name, kNativeClassTypePrefix);
}

bool isNativeEnumType(const Type& t) {
    return t.kind == TypeKind::Enum && startsWith(t.name, kNativeEnumTypePrefix);
}

}  // namespace cp3
