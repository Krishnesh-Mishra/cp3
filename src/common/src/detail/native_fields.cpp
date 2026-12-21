// =============================================================================
// src/common/src/detail/native_fields.cpp - the `native.json` field readers.
//
// OWNERSHIP: common module. Implements detail/native_fields.hpp.
//
// Every reader checks the shape it needs and reports the first problem it
// finds through the FieldError: a binding that does not match the
// "cp3-native-binding/1" schema is rejected, never half-read.
// =============================================================================
#include "detail/native_fields.hpp"
#include "cp3/host/native_types.hpp"

#include <algorithm>
#include <cstddef>
#include <unordered_set>
#include <string>
#include <utility>
#include <vector>

namespace cp3::detail {

namespace {

bool stringField(const JsonValue& obj, std::string_view key, std::string& out) {
    const JsonValue* value = obj.find(key);
    if (value == nullptr || !value->isString()) return false;
    out = value->text;
    return true;
}

bool boolField(const JsonValue& obj, std::string_view key, bool& out) {
    const JsonValue* value = obj.find(key);
    if (value == nullptr || !value->isBool()) return false;
    out = value->boolean;
    return true;
}

bool numberField(const JsonValue& obj, std::string_view key, double& out) {
    const JsonValue* value = obj.find(key);
    if (value == nullptr || !value->isNumber()) return false;
    out = value->number;
    return true;
}

// A boolean flag that may be absent (the default is kept).
void boolFlag(const JsonValue& obj, std::string_view key, bool& out) {
    bool value = false;
    if (boolField(obj, key, value)) out = value;
}

bool stringArrayField(const JsonValue& obj, std::string_view key,
                      std::vector<std::string>& out) {
    const JsonValue* value = obj.find(key);
    if (value == nullptr) return true;  // absent is an empty list
    if (!value->isArray()) return false;
    for (const JsonValue& item : value->items) {
        if (!item.isString()) return false;
        out.push_back(item.text);
    }
    return true;
}

NativeParamKind paramKindFrom(const std::string& name) {
    if (name == "callback") return NativeParamKind::Callback;
    if (name == "cstr") return NativeParamKind::CStr;
    if (name == "wideCStr") return NativeParamKind::WideCStr;
    if (name == "fileHandle") return NativeParamKind::FileHandle;
    if (name == "byteBuffer") return NativeParamKind::ByteBuffer;
    if (name == "mutableByteBuffer") return NativeParamKind::MutableByteBuffer;
    if (name == "recordPointer") return NativeParamKind::RecordPointer;
    if (name == "numberArray") return NativeParamKind::NumberArray;
    if (name == "mutableInt32Array") return NativeParamKind::MutableInt32Array;
    if (name == "bufferRecord") return NativeParamKind::BufferRecord;
    if (name == "stringArray") return NativeParamKind::StringArray;
    if (name == "handleArray") return NativeParamKind::HandleArray;
    if (name == "recordArray") return NativeParamKind::RecordArray;
    if (name == "cppSequence") return NativeParamKind::CppSequence;
    if (name == "cppSharedPointer") return NativeParamKind::CppSharedPointer;
    if (name == "cppReference") return NativeParamKind::CppReference;
    if (name == "pointerArguments") return NativeParamKind::PointerArguments;
    return NativeParamKind::Value;
}

}  // namespace

bool readNativeType(const JsonValue& node, const std::string& id, Type& out,
                    FieldError& err) {
    if (!node.isObject()) {
        err.message = "a type entry is not an object";
        return false;
    }
    std::string kind;
    if (!stringField(node, "kind", kind)) {
        err.message = "a type entry has no 'kind'";
        return false;
    }
    if (kind == "native") {
        std::string name;
        if (!stringField(node, "name", name) || name.empty()) {
            err.message = "a native scalar type has no name";
            return false;
        }
        out = Type::native(name);
        return true;
    }
    if (kind == "typeParam") {
        std::string name = "T";
        stringField(node, "name", name);
        out = Type::named(TypeKind::TypeParam, std::move(name));
        return true;
    }
    if (kind == "function" || kind == "union") {
        const auto* parts = node.find("parts");
        if (!parts || !parts->isArray() || parts->items.empty()) {
            err.message = "a compound type has no parts";
            return false;
        }
        std::vector<Type> types;
        for (const auto& part : parts->items) {
            Type type;
            if (!readNativeType(part, id, type, err)) return false;
            types.push_back(std::move(type));
        }
        if (kind == "union") {
            out = Type::unionOf(std::move(types));
        } else {
            Type result = std::move(types.back());
            types.pop_back();
            out = Type::function(std::move(types), std::move(result));
            stringField(node, "nativePointer", out.name);
            if (!out.name.empty() && !isNativeFunctionPointerType(out)) {
                err.message = "invalid native callable pointer type";
                return false;
            }
        }
        return true;
    }
    if (kind == "number") { out = Type::f64(); return true; }
    if (kind == "string") { out = Type::string(); return true; }
    if (kind == "boolean") { out = Type::boolean(); return true; }
    if (kind == "undefined") { out = Type::undefined(); return true; }
    if (kind == "void") { out = Type::voidType(); return true; }
    if (kind == "unknown") { out = Type::unknown(); return true; }
    if (kind == "fileHandle") { out = Type::named(TypeKind::Object, "$fs:FileHandle"); return true; }
    if (kind == "buffer") { out = Type(TypeKind::Class, "Buffer"); return true; }
    if (kind == "pointer") {
        const auto* elem = node.find("elem");
        std::string cpp;
        Type element;
        bool bounded = false;
        if (!stringField(node, "cpp", cpp) || cpp.empty() || elem == nullptr ||
            !readNativeType(*elem, id, element, err) ||
            !(element.isNative() || element.isNumber() || element.isBoolean() ||
              isNativePointerType(element) || isNativeHandleType(element) || isNativeEnumType(element) ||
              isNativeFunctionPointerType(element) ||
              (element.isString() && (cpp == "const char* const" || cpp == "const char*")))) {
            err.message = "a native pointer needs a C pointee and a supported element type";
            return false;
        }
        boolFlag(node, "bounded", bounded);
        out = nativePointerType(std::move(element), cpp, bounded);
        return true;
    }
    if (kind == "array") {
        const JsonValue* elem = node.find("elem");
        Type element;
        if (elem == nullptr || !readNativeType(*elem, id, element, err)) {
            if (err.message.empty()) err.message = "an array type has no element";
            return false;
        }
        out = Type::array(element);
        return true;
    }
    if (kind == "class" || kind == "enum" || kind == "record" || kind == "handle") {
        std::string cpp;
        if (!stringField(node, "cpp", cpp) || cpp.empty()) {
            err.message = "a " + kind + " type has no 'cpp' name";
            return false;
        }
        if (kind == "record") out = nativeRecordType(id, cpp);
        else if (kind == "handle") out = nativeHandleType(id, cpp);
        else if (kind == "class") out = nativeClassType(id, cpp);
        else out = nativeEnumType(id, cpp);
        return true;
    }
    err.message = "unknown type kind '" + kind + "'";
    return false;
}

bool readNativeField(const JsonValue& node, const std::string& id,
                     NativeField& out, FieldError& err) {
    if (!stringField(node, "name", out.name) ||
        !stringField(node, "cppName", out.cppName)) {
        err.message = "a native record has a malformed field";
        return false;
    }
    const JsonValue* type = node.find("type");
    if (type == nullptr || !readNativeType(*type, id, out.type, err)) {
        err.message = "a native record has a field without a type";
        return false;
    }
    stringField(node, "cppType", out.cppType);
    stringField(node, "cppDeclaration", out.cppDeclaration);
    double count = 0;
    if (numberField(node, "arrayLength", count)) {
        if (!isNativePointerType(out.type) || !nativePointerBounded(out.type) || count < 1 ||
            count > 9007199254740991.0 || static_cast<double>(static_cast<std::size_t>(count)) != count) {
            err.message = "a native array field has an invalid length";
            return false;
        }
        out.arrayLength = static_cast<std::size_t>(count);
    }
    return true;
}

bool readNativeParam(const JsonValue& node, const std::string& id,
                     NativeParam& out, FieldError& err) {
    if (!node.isObject()) {
        err.message = "a parameter entry is not an object";
        return false;
    }
    if (!stringField(node, "name", out.name)) {
        err.message = "a parameter has no 'name'";
        return false;
    }
    std::string kind = "value";
    if (!stringField(node, "kind", kind)) {
        err.message = "parameter '" + out.name + "' has no 'kind'";
        return false;
    }
    out.kind = paramKindFrom(kind);
    boolFlag(node, "hasDefault", out.hasDefault);
    const JsonValue* type = node.find("type");
    if (type == nullptr || !readNativeType(*type, id, out.type, err)) {
        if (err.message.empty()) {
            err.message = "parameter '" + out.name + "' has no usable 'type'";
        }
        return false;
    }
    double count = 1.0;
    if (!numberField(node, "cppArgCount", count) || count < 1.0) count = 1.0;
    out.cppArgCount = static_cast<std::size_t>(count);
    // A buffer or number array parameter is a pointer plus its length: the
    // recorded argument count must say so, or the lowering would pass the
    // wrong number of C++ arguments.
    const bool pair = out.kind == NativeParamKind::ByteBuffer ||
                      out.kind == NativeParamKind::MutableByteBuffer ||
                      out.kind == NativeParamKind::NumberArray ||
                      out.kind == NativeParamKind::MutableInt32Array;
    boolFlag(node, "arrayParameter", out.arrayParameter);
    double arrayLength = 0;
    if (numberField(node, "arrayLength", arrayLength)) {
        if (!out.arrayParameter || arrayLength < 1 || arrayLength > 9007199254740991.0 ||
            static_cast<double>(static_cast<std::size_t>(arrayLength)) != arrayLength) {
            err.message = "a native array parameter has an invalid minimum length";
            return false;
        }
        out.arrayLength = static_cast<std::size_t>(arrayLength);
    }
    const bool table = out.kind == NativeParamKind::HandleArray || out.kind == NativeParamKind::StringArray ||
                       out.kind == NativeParamKind::RecordArray;
    if (out.arrayParameter && (!(pair || table) || out.cppArgCount != 1)) {
        err.message = "a native array parameter needs one pointer argument";
        return false;
    }
    if (!out.arrayParameter && pair != (out.cppArgCount == 2)) {
        err.message = "parameter '" + out.name + "' records cppArgCount " +
                      std::to_string(out.cppArgCount) +
                      ", but a " + (pair ? "pointer-and-length" : "single-value") +
                      " parameter needs " + (pair ? "2" : "1");
        return false;
    }
    stringField(node, "cppType", out.cppType);
    stringField(node, "cppPointer", out.cppPointer);
    if (out.kind == NativeParamKind::RecordArray &&
        (!out.arrayParameter || out.cppPointer.empty() || out.type.kind != TypeKind::Array ||
         out.type.parts.size() != 1 ||
         !(isNativeRecordType(out.type.parts.front()) || isNativeClassType(out.type.parts.front())))) {
        err.message = "a native record array needs an owned record element and a pointer type";
        return false;
    }
    stringField(node, "cppLength", out.cppLength);
    boolFlag(node, "consumesFile", out.consumesFile);
    if (out.consumesFile && out.kind != NativeParamKind::FileHandle) {
        err.message = "a file ownership transfer needs a FileHandle parameter";
        return false;
    }
    if (const auto* conversions = node.find("implicitFrom")) {
        if (!conversions->isArray() || !(isNativeClassType(out.type) || isNativeRecordType(out.type))) {
            err.message = "native object conversions require an object parameter and a type list";
            return false;
        }
        for (const auto& item : conversions->items) {
            Type from;
            if (!readNativeType(item, id, from, err) ||
                !(isNativeClassType(from) || isNativeRecordType(from))) {
                err.message = "a native object conversion needs a source object type";
                return false;
            }
            out.implicitFrom.push_back(std::move(from));
        }
    }
    if (out.kind == NativeParamKind::BufferRecord) {
        const auto* fields = node.find("recordFields");
        if (!stringField(node, "recordType", out.recordType) || out.recordType.empty() ||
            out.cppLength.empty() || fields == nullptr || !fields->isArray()) {
            err.message = "a native Buffer record parameter is missing its layout";
            return false;
        }
        bool foundData = false;
        for (const auto& item : fields->items) {
            NativeField field;
            if (!readNativeField(item, id, field, err)) return false;
            if (field.name == "data") {
                if (foundData || field.type.kind != TypeKind::Class ||
                    field.type.name != "Buffer" || field.cppType.empty()) {
                    err.message = "a native Buffer record needs exactly one data pointer";
                    return false;
                }
                foundData = true;
            }
            out.recordFields.push_back(std::move(field));
        }
        if (!foundData) {
            err.message = "a native Buffer record has no data pointer";
            return false;
        }
    }
    return true;
}

bool readNativeFunction(const JsonValue& node, const std::string& id,
                        NativeFunction& out, FieldError& err) {
    if (!node.isObject()) {
        err.message = "a function entry is not an object";
        return false;
    }
    if (!stringField(node, "name", out.name) || out.name.empty()) {
        err.message = "a function has no 'name'";
        return false;
    }
    if (!stringField(node, "cppName", out.cppName) || out.cppName.empty()) {
        err.message = "function '" + out.name + "' has no 'cppName'";
        return false;
    }
    const JsonValue* type = node.find("returnType");
    if (type == nullptr || !readNativeType(*type, id, out.returnType, err)) {
        if (err.message.empty()) {
            err.message = "function '" + out.name + "' has no usable return type";
        }
        return false;
    }
    stringField(node, "cppDeclaration", out.cppDeclaration);
    boolFlag(node, "returnsCStr", out.returnsCStr);
    stringField(node, "cAbiType", out.cAbiType);
    boolFlag(node, "returnsWideCStr", out.returnsWideCStr);
    boolFlag(node, "isStatic", out.isStatic);
    boolFlag(node, "isConst", out.isConst);
    boolFlag(node, "returnsReference", out.returnsReference);
    boolFlag(node, "returnsSmartPointer", out.returnsSmartPointer);
    if ((out.returnsReference && !isNativeHandleType(out.returnType)) ||
        (out.returnsSmartPointer && !isNativeClassType(out.returnType) && !isNativeRecordType(out.returnType))) {
        err.message = "native reference or smart-pointer result has inconsistent metadata";
        return false;
    }
    boolFlag(node, "scalarOutput", out.scalarOutput);
    stringField(node, "scalarOutputType", out.scalarOutputType);
    stringField(node, "pointerLengthType", out.pointerLengthType);
    if ((!out.pointerLengthType.empty()) !=
        (isNativePointerType(out.returnType) && nativePointerBounded(out.returnType))) {
        err.message = "a bounded native pointer result needs a length output type";
        return false;
    }
    boolFlag(node, "scalarOutputZeroSuccess", out.scalarOutputZeroSuccess);
    boolFlag(node, "handleOutputZeroSuccess", out.handleOutputZeroSuccess);
    boolFlag(node, "handleOutputVoid", out.handleOutputVoid);
    boolFlag(node, "copiesByteResult", out.copiesByteResult);
    stringField(node, "bufferRetentionGroup", out.bufferRetentionGroup);
    boolFlag(node, "releasesBuffer", out.releasesBuffer);
    boolFlag(node, "variadic", out.variadic);
    stringField(node, "queuedCallbackStopCpp", out.queuedCallbackStopCpp);
    boolFlag(node, "preserveOutputStatus", out.preserveOutputStatus);
    boolFlag(node, "manualCallbacks", out.manualCallbacks);
    stringField(node, "callbackRetentionGroup", out.callbackRetentionGroup);
    boolFlag(node, "releasesCallbacks", out.releasesCallbacks);
    if (const auto* outputs = node.find("outputs")) {
        const bool statusType = isNativeInteger(out.returnType) || isNativeEnumType(out.returnType);
        if (!outputs->isArray() || outputs->items.empty() || out.variadic || out.scalarOutput ||
            !out.pointerLengthType.empty() || out.copiesByteResult || out.returnsCStr ||
            out.handleOutputZeroSuccess || out.handleOutputVoid || !out.queuedCallbackStopCpp.empty() ||
            !(out.preserveOutputStatus ? statusType && !out.scalarOutputZeroSuccess :
              out.returnType.isVoid() || (out.scalarOutputZeroSuccess && out.returnType == Type::native("i32")))) {
            err.message = "a native function has inconsistent multiple-output metadata";
            return false;
        }
        for (const auto& item : outputs->items) {
            NativeOutput output;
            double index = 0;
            const auto* type = item.find("type");
            if (!stringField(item, "name", output.name) || output.name.empty() ||
                !stringField(item, "cppType", output.cppType) || output.cppType.empty() ||
                !numberField(item, "cppIndex", index) || index < 0 || index > 65535 ||
                static_cast<double>(static_cast<std::size_t>(index)) != index || !type ||
                !readNativeType(*type, id, output.type, err) ||
                (out.preserveOutputStatus && output.name == "status") ||
                !(output.type.isNative() || output.type.isNumber() || output.type.isBoolean() ||
                  isNativeHandleType(output.type) || output.type.isString() || isNativeFunctionPointerType(output.type))) {
                err.message = "a native function has a malformed output slot";
                return false;
            }
            output.cppIndex = static_cast<std::size_t>(index);
            if (!out.outputs.empty() && output.cppIndex <= out.outputs.back().cppIndex) {
                err.message = "native output slots must be listed in C parameter order";
                return false;
            }
            out.outputs.push_back(std::move(output));
        }
    }
    if (out.preserveOutputStatus && out.outputs.empty()) {
        err.message = "a native status result needs at least one output slot";
        return false;
    }
    if ((out.handleOutputZeroSuccess || out.handleOutputVoid) &&
        (out.scalarOutput || out.returnsCStr || !isNativeHandleType(out.returnType))) {
        err.message = "a native handle output has inconsistent return metadata";
        return false;
    }
    if ((out.scalarOutputZeroSuccess && out.outputs.empty() && (!out.scalarOutput || out.scalarOutputType.empty())) ||
        (out.handleOutputZeroSuccess && out.handleOutputVoid) ||
        (out.copiesByteResult && (out.scalarOutput || out.handleOutputZeroSuccess ||
                                  out.handleOutputVoid || out.returnsCStr ||
                                  out.returnType.kind != TypeKind::Class ||
                                  out.returnType.name != "Buffer"))) {
        err.message = "a native function has inconsistent output metadata";
        return false;
    }
    boolFlag(node, "functionTemplate", out.functionTemplate);
    if (const auto* params = node.find("templateParameters")) {
        if (!out.functionTemplate || !params->isArray() || params->items.empty()) {
            err.message = "native template parameters require a function template";
            return false;
        }
        for (const auto& item : params->items) {
            NativeTemplateParameter parameter;
            const auto* valueType = item.find("valueType");
            if (!stringField(item, "name", parameter.name) || parameter.name.empty() || !valueType ||
                !readNativeType(*valueType, id, parameter.valueType, err) ||
                (!parameter.valueType.isUnknown() && !isNativeInteger(parameter.valueType))) {
                err.message = "invalid native template parameter";
                return false;
            }
            out.templateParameters.push_back(std::move(parameter));
        }
    }
    std::string op;
    if (stringField(node, "macroOperator", op) &&
        op.size() == 1 && std::string_view("+-*/ei").find(op.front()) != std::string_view::npos) {
        out.macroOperator = op.front();
    }
    if (stringField(node, "unionOutput", out.unionOutput) && !out.unionOutput.empty()) {
        const auto* cases = node.find("unionCases");
        if (!cases || !cases->isArray() || cases->items.empty()) {
            err.message = "a native union output has no cases";
            return false;
        }
        for (const auto& item : cases->items) {
            NativeUnionCase match;
            const auto* type = item.find("type");
            if (!stringField(item, "tag", match.tag) || !stringField(item, "field", match.field) ||
                !type || !readNativeType(*type, id, match.type, err)) {
                err.message = "a native union case is incomplete";
                return false;
            }
            out.unionCases.push_back(std::move(match));
        }
    }
    const JsonValue* params = node.find("params");
    if (params != nullptr) {
        if (!params->isArray()) {
            err.message = "function '" + out.name + "' has a malformed 'params'";
            return false;
        }
        for (const JsonValue& item : params->items) {
            NativeParam param;
            if (!readNativeParam(item, id, param, err)) return false;
            out.params.push_back(std::move(param));
        }
    }
    if (!out.bufferRetentionGroup.empty() &&
        (!out.returnType.isVoid() || out.variadic || out.params.size() != 1 ||
         out.params.front().type.kind != TypeKind::Class ||
         out.params.front().type.name != "Buffer" || out.params.front().cppPointer.empty() ||
         (out.releasesBuffer == !out.params.front().cppLength.empty()))) {
        err.message = "a native Buffer retention binding has inconsistent parameters";
        return false;
    }
    if (!out.outputs.empty()) {
        std::size_t count = out.outputs.size();
        for (const auto& param : out.params) count += param.cppArgCount;
        if (out.outputs.back().cppIndex >= count) {
            err.message = "a native output slot is outside the C parameter list";
            return false;
        }
    }
    if (const auto* overloads = node.find("overloads")) {
        if (!overloads->isArray()) {
            err.message = "a native overload set is malformed";
            return false;
        }
        for (const auto& item : overloads->items) {
            NativeFunction candidate;
            if (item.find("overloads") || !readNativeFunction(item, id, candidate, err) ||
                candidate.cppName != out.cppName || candidate.isStatic != out.isStatic) {
                err.message = "a native overload needs the same C++ name and receiver kind";
                return false;
            }
            candidate.name = out.name;
            out.overloads.push_back(std::move(candidate));
        }
    }
    if (out.manualCallbacks || !out.callbackRetentionGroup.empty()) {
        const bool hasCallback = std::any_of(out.params.begin(), out.params.end(),
            [](const NativeParam& param) { return param.kind == NativeParamKind::Callback; });
        if ((out.manualCallbacks && (!out.callbackRetentionGroup.empty() || !hasCallback ||
                                     out.releasesCallbacks)) ||
            (!out.callbackRetentionGroup.empty() &&
             (!out.returnType.isVoid() || out.variadic ||
              (out.releasesCallbacks ? !out.params.empty() : !hasCallback))) ||
            !out.queuedCallbackStopCpp.empty() || !out.outputs.empty() || out.scalarOutput ||
            out.handleOutputZeroSuccess || out.handleOutputVoid || out.copiesByteResult ||
            !out.pointerLengthType.empty() || !out.unionOutput.empty()) {
            err.message = "a retained native callback has inconsistent lifetime metadata";
            return false;
        }
    }
    if (isNativeCallbackSubscriptionType(out.returnType) != !out.queuedCallbackStopCpp.empty() ||
        (!out.queuedCallbackStopCpp.empty() &&
         (out.variadic || out.params.size() != 1 || out.params.front().kind != NativeParamKind::Callback ||
          out.params.front().type.kind != TypeKind::Function ||
          out.params.front().type.parts.empty() ||
          (!out.params.front().type.parts.back().isVoid() &&
           !out.params.front().type.parts.back().isUndefined())))) {
        err.message = "a queued native callback has inconsistent metadata";
        return false;
    }
    return true;
}

bool readNativeClass(const JsonValue& node, const std::string& id,
                     NativeBoundClass& out, FieldError& err) {
    if (!node.isObject()) {
        err.message = "a class entry is not an object";
        return false;
    }
    if (!stringField(node, "name", out.name) || out.name.empty()) {
        err.message = "a class has no 'name'";
        return false;
    }
    if (!stringField(node, "cpp", out.cppQualified)) {
        err.message = "class '" + out.name + "' has no 'cpp' name";
        return false;
    }
    stringField(node, "cppDeclaration", out.cppDeclaration);
    boolFlag(node, "plainRecord", out.plainRecord);
    boolFlag(node, "unionRecord", out.unionRecord);
    boolFlag(node, "flexibleRecord", out.flexibleRecord);
    if (const auto* constructors = node.find("constructors")) {
        if (!constructors->isArray()) {
            err.message = "a native class has malformed constructors";
            return false;
        }
        for (const auto& item : constructors->items) {
            NativeFunction ctor;
            if (!readNativeFunction(item, id, ctor, err)) return false;
            if (ctor.returnType != nativeClassType(id, out.cppQualified) || ctor.cppName != out.cppQualified) {
                err.message = "a native constructor must return its enclosing class";
                return false;
            }
            out.constructors.push_back(std::move(ctor));
        }
    }
    const JsonValue* fields = node.find("fields");
    if (fields != nullptr && fields->isArray()) {
        for (const JsonValue& item : fields->items) {
            NativeField field;
            if (!readNativeField(item, id, field, err)) return false;
            out.fields.push_back(std::move(field));
        }
    }
    const JsonValue* methods = node.find("methods");
    if (methods != nullptr && methods->isArray()) {
        for (const JsonValue& item : methods->items) {
            NativeFunction method;
            if (!readNativeFunction(item, id, method, err)) return false;
            out.methods.push_back(std::move(method));
        }
    }
    return true;
}

bool readNativeEnum(const JsonValue& node, NativeEnum& out, FieldError& err) {
    if (!node.isObject()) {
        err.message = "an enum entry is not an object";
        return false;
    }
    if (!stringField(node, "name", out.name) || out.name.empty()) {
        err.message = "an enum has no 'name'";
        return false;
    }
    if (!stringField(node, "cpp", out.cppQualified)) {
        err.message = "enum '" + out.name + "' has no 'cpp' name";
        return false;
    }
    stringField(node, "cppDeclaration", out.cppDeclaration);
    const JsonValue* members = node.find("members");
    if (members != nullptr && members->isArray()) {
        for (const JsonValue& item : members->items) {
            NativeEnumMember member;
            if (!stringField(item, "name", member.name) ||
                !stringField(item, "cppName", member.cppName)) {
                err.message = "enum '" + out.name + "' has a malformed member";
                return false;
            }
            out.members.push_back(std::move(member));
        }
    }
    return true;
}

bool readNativeModule(const JsonValue& root, NativeModule& out, FieldError& err) {
    boolFlag(root, "cHeaders", out.cHeaders);
    if (!root.isObject()) {
        err.message = "the metadata is not a JSON object";
        return false;
    }
    if (!stringField(root, "id", out.id) || out.id.empty()) {
        err.message = "the metadata has no 'id'";
        return false;
    }
    stringField(root, "source", out.source);
    stringField(root, "abi", out.abi);
    stringField(root, "target", out.target);
    stringField(root, "libclangVersion", out.libclangVersion);
    stringField(root, "contentHash", out.contentHash);
    stringField(root, "isolatedRuntime", out.isolatedRuntime);
    stringField(root, "isolatedRuntimeHash", out.isolatedRuntimeHash);
    if (!stringArrayField(root, "includeDirs", out.includeDirs) ||
        !stringArrayField(root, "defines", out.defines) ||
        !stringArrayField(root, "headers", out.headers) ||
        !stringArrayField(root, "libDirs", out.libDirs) ||
        !stringArrayField(root, "linkNames", out.linkNames) ||
        !stringArrayField(root, "staticLibraries", out.staticLibraries) ||
        !stringArrayField(root, "sharedLibraries", out.sharedLibraries) ||
        !stringArrayField(root, "runtimeDlls", out.runtimeDlls) ||
        !stringArrayField(root, "rejected", out.rejected) ||
        !stringArrayField(root, "headerOnly", out.headerOnly)) {
        err.message = "the metadata has a malformed list field";
        return false;
    }
    const std::string& id = out.id;
    const JsonValue* functions = root.find("functions");
    if (functions != nullptr && functions->isArray()) {
        for (const JsonValue& item : functions->items) {
            NativeFunction fn;
            if (!readNativeFunction(item, id, fn, err)) return false;
            out.functions.push_back(std::move(fn));
        }
    }
    if (const auto* globals = root.find("globals"); globals && globals->isArray()) {
        for (const auto& item : globals->items) {
            NativeGlobal global;
            const auto* type = item.find("type");
            if (!stringField(item, "name", global.name) || !stringField(item, "cppName", global.cppName) ||
                !type || !readNativeType(*type, out.id, global.type, err)) {
                err.message = "a native global is incomplete";
                return false;
            }
            boolFlag(item, "readOnly", global.readOnly);
            boolFlag(item, "macroConstant", global.macroConstant);
            stringField(item, "cppDeclaration", global.cppDeclaration);
            out.globals.push_back(std::move(global));
        }
    }
    const JsonValue* classes = root.find("classes");
    if (classes != nullptr && classes->isArray()) {
        for (const JsonValue& item : classes->items) {
            NativeBoundClass cls;
            if (!readNativeClass(item, id, cls, err)) return false;
            out.classes.push_back(std::move(cls));
        }
    }
    const JsonValue* enums = root.find("enums");
    if (enums != nullptr && enums->isArray()) {
        for (const JsonValue& item : enums->items) {
            NativeEnum en;
            if (!readNativeEnum(item, en, err)) return false;
            out.enums.push_back(std::move(en));
        }
    }
    std::sort(out.headerOnly.begin(), out.headerOnly.end());
    if (const auto* scopes = root.find("headerScopes")) {
        if (!scopes->isArray()) {
            err.message = "the native header graph is malformed";
            return false;
        }
        for (const auto& item : scopes->items) {
            NativeHeaderScope scope;
            const auto* children = item.find("children");
            const auto* members = item.find("members");
            if (!item.isObject() || !stringField(item, "label", scope.label) ||
                !children || !children->isArray() || !members || !members->isArray()) {
                err.message = "a native header scope is malformed";
                return false;
            }
            std::unordered_set<std::string> names;
            for (const auto& child : children->items) {
                NativeHeaderEdge edge;
                double target = 0;
                if (!stringField(child, "name", edge.name) || edge.name.empty() ||
                    !numberField(child, "target", target) || !(target >= 0) ||
                    !(target < scopes->items.size()) ||
                    static_cast<double>(static_cast<std::size_t>(target)) != target ||
                    !names.insert(edge.name).second) {
                    err.message = "a native header scope has an invalid include edge";
                    return false;
                }
                edge.target = static_cast<std::size_t>(target);
                scope.children.push_back(std::move(edge));
            }
            for (const auto& item : members->items) {
                NativeHeaderMember member;
                if (!stringField(item, "name", member.name) || member.name.empty() ||
                    !stringField(item, "bindingName", member.bindingName) || member.bindingName.empty() ||
                    !names.insert(member.name).second) {
                    err.message = "a native header scope has an invalid declaration alias";
                    return false;
                }
                scope.members.push_back(std::move(member));
            }
            out.headerScopes.push_back(std::move(scope));
        }
    }
    return true;
}

}  // namespace cp3::detail
