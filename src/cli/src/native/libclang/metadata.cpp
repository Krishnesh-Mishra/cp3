// =============================================================================
// src/cli/src/native/metadata.cpp - `native.json` read/write and validation.
//
// OWNERSHIP: cli module (native-install). Implements native/metadata.hpp.
// =============================================================================
#include "native/libclang/metadata.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "cp3/host/native_bindings.hpp"
#include "detail/cache/checksum.hpp"
#include "detail/pkg/json.hpp"

namespace cp3::cli::native {

namespace {

std::string arrayOfStrings(const std::vector<std::string>& values) {
    std::string out = "[";
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i != 0) out += ", ";
        out += jsonQuote(values[i]);
    }
    out += "]";
    return out;
}

std::string typeJson(const Type& t) {
    switch (t.kind) {
        case TypeKind::Native:
            return "{\"kind\": \"native\", \"name\": " + jsonQuote(t.name) + "}";
        case TypeKind::TypeParam: return "{\"kind\": \"typeParam\", \"name\": " + jsonQuote(t.name) + "}";
        case TypeKind::Function:
        case TypeKind::Union: {
            std::string out = t.kind == TypeKind::Function ? "{\"kind\": \"function\""
                                                          : "{\"kind\": \"union\"";
            if (isNativeFunctionPointerType(t)) out += ", \"nativePointer\": " + jsonQuote(t.name);
            out += ", \"parts\": [";
            for (std::size_t i = 0; i < t.parts.size(); ++i) {
                if (i != 0) out += ", ";
                out += typeJson(t.parts[i]);
            }
            return out + "]}";
        }
        case TypeKind::Object:
            return t.name == "$fs:FileHandle" ? "{\"kind\": \"fileHandle\"}" : "{\"kind\": \"unknown\"}";
        case TypeKind::F64: return "{\"kind\": \"number\"}";
        case TypeKind::String: return "{\"kind\": \"string\"}";
        case TypeKind::Boolean: return "{\"kind\": \"boolean\"}";
        case TypeKind::Undefined: return "{\"kind\": \"undefined\"}";
        case TypeKind::Void: return "{\"kind\": \"void\"}";
        case TypeKind::Array: {
            const Type elem = t.parts.empty() ? Type::unknown() : t.parts.front();
            return "{\"kind\": \"array\", \"elem\": " + typeJson(elem) + "}";
        }
        case TypeKind::Class: {
            if (isNativePointerType(t)) {
                return "{\"kind\": \"pointer\", \"cpp\": " +
                       jsonQuote(nativeTypeCpp(t.name, kNativePointerTypePrefix)) +
                       ", \"elem\": " + typeJson(t.parts.front()) +
                       ", \"bounded\": " + (nativePointerBounded(t) ? "true}" : "false}");
            }
            if (isNativeHandleType(t) || isNativeRecordType(t)) {
                const bool handle = isNativeHandleType(t);
                const char* prefix = handle ? kNativeHandleTypePrefix : kNativeRecordTypePrefix;
                return "{\"kind\": " + jsonQuote(handle ? "handle" : "record") +
                       ", \"cpp\": " + jsonQuote(nativeTypeCpp(t.name, prefix)) + "}";
            }
            if (!isNativeClassType(t) && t.name == "Buffer") {
                return "{\"kind\": \"buffer\"}";
            }
            const std::string cpp =
                isNativeClassType(t)
                    ? nativeTypeCpp(t.name, kNativeClassTypePrefix)
                    : t.name;
            return "{\"kind\": \"class\", \"cpp\": " + jsonQuote(cpp) + "}";
        }
        case TypeKind::Enum: {
            const std::string cpp =
                isNativeEnumType(t)
                    ? nativeTypeCpp(t.name, kNativeEnumTypePrefix)
                    : t.name;
            return "{\"kind\": \"enum\", \"cpp\": " + jsonQuote(cpp) + "}";
        }
        default: return "{\"kind\": \"unknown\"}";
    }
}

std::string paramKindName(NativeParamKind kind) {
    switch (kind) {
        case NativeParamKind::Callback: return "callback";
        case NativeParamKind::CStr: return "cstr";
        case NativeParamKind::WideCStr: return "wideCStr";
        case NativeParamKind::FileHandle: return "fileHandle";
        case NativeParamKind::MutableByteBuffer: return "mutableByteBuffer";
        case NativeParamKind::RecordPointer: return "recordPointer";
        case NativeParamKind::ByteBuffer: return "byteBuffer";
        case NativeParamKind::NumberArray: return "numberArray";
        case NativeParamKind::MutableInt32Array: return "mutableInt32Array";
        case NativeParamKind::BufferRecord: return "bufferRecord";
        case NativeParamKind::StringArray: return "stringArray";
        case NativeParamKind::HandleArray: return "handleArray";
        case NativeParamKind::RecordArray: return "recordArray";
        case NativeParamKind::CppSequence: return "cppSequence";
        case NativeParamKind::CppSharedPointer: return "cppSharedPointer";
        case NativeParamKind::CppReference: return "cppReference";
        case NativeParamKind::PointerArguments: return "pointerArguments";
        default: return "value";
    }
}

std::string fieldJson(const NativeField& field) {
    return "{\"name\": " + jsonQuote(field.name) +
           ", \"cppName\": " + jsonQuote(field.cppName) +
           ", \"type\": " + typeJson(field.type) +
           ", \"cppType\": " + jsonQuote(field.cppType) +
           (field.arrayLength == 0 ? "" : ", \"arrayLength\": " + std::to_string(field.arrayLength)) +
           (field.cppDeclaration.empty() ? "" : ", \"cppDeclaration\": " + jsonQuote(field.cppDeclaration)) + "}";
}

std::string functionJson(const NativeFunction& fn, const std::string& indent) {
    const std::string inner = indent + "  ";
    std::string out = indent + "{\n";
    out += inner + "\"name\": " + jsonQuote(fn.name) + ",\n";
    out += inner + "\"cppName\": " + jsonQuote(fn.cppName) + ",\n";
    if (!fn.cppDeclaration.empty()) out += inner + "\"cppDeclaration\": " + jsonQuote(fn.cppDeclaration) + ",\n";
    if (!fn.cAbiType.empty()) out += inner + "\"cAbiType\": " + jsonQuote(fn.cAbiType) + ",\n";
    out += inner + "\"returnType\": " + typeJson(fn.returnType) + ",\n";
    out += inner + "\"returnsCStr\": " +
           (fn.returnsCStr ? "true" : "false") + ",\n";
    if (fn.returnsWideCStr) out += inner + "\"returnsWideCStr\": true,\n";
    if (fn.functionTemplate) out += inner + "\"functionTemplate\": true,\n";
    if (!fn.templateParameters.empty()) {
        out += inner + "\"templateParameters\": [";
        for (std::size_t i = 0; i < fn.templateParameters.size(); ++i) {
            if (i != 0) out += ", ";
            const auto& param = fn.templateParameters[i];
            out += "{\"name\": " + jsonQuote(param.name) + ", \"valueType\": " + typeJson(param.valueType) + "}";
        }
        out += "],\n";
    }
    if (fn.macroOperator) {
        out += inner + "\"macroOperator\": " + jsonQuote(std::string(1, fn.macroOperator)) + ",\n";
    }
    if (!fn.unionOutput.empty()) {
        out += inner + "\"unionOutput\": " + jsonQuote(fn.unionOutput) + ",\n";
        out += inner + "\"unionCases\": [";
        for (std::size_t i = 0; i < fn.unionCases.size(); ++i) {
            const auto& item = fn.unionCases[i];
            if (i != 0) out += ", ";
            out += "{\"tag\": " + jsonQuote(item.tag) + ", \"field\": " + jsonQuote(item.field) +
                   ", \"type\": " + typeJson(item.type) + "}";
        }
        out += "],\n";
    }
    if (fn.scalarOutput) out += inner + "\"scalarOutput\": true,\n";
    if (!fn.pointerLengthType.empty()) {
        out += inner + "\"pointerLengthType\": " + jsonQuote(fn.pointerLengthType) + ",\n";
    }
    if (fn.preserveOutputStatus) out += inner + "\"preserveOutputStatus\": true,\n";
    if (!fn.outputs.empty()) {
        out += inner + "\"outputs\": [";
        for (std::size_t i = 0; i < fn.outputs.size(); ++i) {
            const auto& slot = fn.outputs[i];
            if (i != 0) out += ", ";
            out += "{\"name\": " + jsonQuote(slot.name) + ", \"type\": " + typeJson(slot.type) +
                   ", \"cppType\": " + jsonQuote(slot.cppType) + ", \"cppIndex\": " +
                   std::to_string(slot.cppIndex) + "}";
        }
        out += "],\n";
    }
    if (!fn.scalarOutputType.empty()) {
        out += inner + "\"scalarOutputType\": " + jsonQuote(fn.scalarOutputType) + ",\n";
    }
    if (fn.scalarOutputZeroSuccess) out += inner + "\"scalarOutputZeroSuccess\": true,\n";
    if (fn.handleOutputZeroSuccess) out += inner + "\"handleOutputZeroSuccess\": true,\n";
    if (fn.handleOutputVoid) out += inner + "\"handleOutputVoid\": true,\n";
    if (fn.copiesByteResult) out += inner + "\"copiesByteResult\": true,\n";
    if (!fn.bufferRetentionGroup.empty()) {
        out += inner + "\"bufferRetentionGroup\": " + jsonQuote(fn.bufferRetentionGroup) + ",\n";
        if (fn.releasesBuffer) out += inner + "\"releasesBuffer\": true,\n";
    }
    if (fn.variadic) out += inner + "\"variadic\": true,\n";
    if (!fn.overloads.empty()) {
        out += inner + "\"overloads\": [\n";
        for (std::size_t i = 0; i < fn.overloads.size(); ++i) {
            if (i != 0) out += ",\n";
            out += functionJson(fn.overloads[i], inner + "  ");
        }
        out += "\n" + inner + "],\n";
    }
    if (fn.manualCallbacks) out += inner + "\"manualCallbacks\": true,\n";
    if (!fn.callbackRetentionGroup.empty()) {
        out += inner + "\"callbackRetentionGroup\": " + jsonQuote(fn.callbackRetentionGroup) + ",\n";
        if (fn.releasesCallbacks) out += inner + "\"releasesCallbacks\": true,\n";
    }
    if (!fn.queuedCallbackStopCpp.empty()) {
        out += inner + "\"queuedCallbackStopCpp\": " + jsonQuote(fn.queuedCallbackStopCpp) + ",\n";
    }
    out += inner + "\"isStatic\": " + (fn.isStatic ? "true" : "false") + ",\n";
    if (fn.isConst) out += inner + "\"isConst\": true,\n";
    if (fn.returnsReference) out += inner + "\"returnsReference\": true,\n";
    if (fn.returnsSmartPointer) out += inner + "\"returnsSmartPointer\": true,\n";
    out += inner + "\"params\": [";
    if (!fn.params.empty()) {
        out += "\n";
        for (std::size_t i = 0; i < fn.params.size(); ++i) {
            const NativeParam& p = fn.params[i];
            out += inner + "  {\"name\": " + jsonQuote(p.name) + ", \"kind\": " +
                   jsonQuote(paramKindName(p.kind)) + ", \"type\": " +
                   typeJson(p.type) + ", \"cppType\": " + jsonQuote(p.cppType) +
                   ", \"cppPointer\": " + jsonQuote(p.cppPointer) +
                   ", \"cppArgCount\": " + std::to_string(p.cppArgCount);
            if (p.arrayParameter) {
                out += ", \"arrayParameter\": true";
                if (p.arrayLength != 0) out += ", \"arrayLength\": " + std::to_string(p.arrayLength);
            }
            if (p.consumesFile) out += ", \"consumesFile\": true";
            if (!p.cppLength.empty()) out += ", \"cppLength\": " + jsonQuote(p.cppLength);
            if (p.hasDefault) out += ", \"hasDefault\": true";
            if (!p.implicitFrom.empty()) {
                out += ", \"implicitFrom\": [";
                for (std::size_t j = 0; j < p.implicitFrom.size(); ++j) {
                    if (j != 0) out += ", ";
                    out += typeJson(p.implicitFrom[j]);
                }
                out += "]";
            }
            if (!p.recordType.empty()) {
                out += ", \"recordType\": " + jsonQuote(p.recordType) + ", \"recordFields\": [";
                for (std::size_t field = 0; field < p.recordFields.size(); ++field) {
                    if (field != 0) out += ", ";
                    out += fieldJson(p.recordFields[field]);
                }
                out += "]";
            }
            out += "}";
            if (i + 1 < fn.params.size()) out += ",";
            out += "\n";
        }
        out += inner;
    }
    out += "]\n" + indent + "}";
    return out;
}

std::string classJson(const NativeBoundClass& cls, const std::string& indent) {
    const std::string inner = indent + "  ";
    std::string out = indent + "{\n";
    out += inner + "\"name\": " + jsonQuote(cls.name) + ",\n";
    if (!cls.cppDeclaration.empty()) out += inner + "\"cppDeclaration\": " + jsonQuote(cls.cppDeclaration) + ",\n";
    if (cls.plainRecord) out += inner + "\"plainRecord\": true,\n";
    if (cls.unionRecord) out += inner + "\"unionRecord\": true,\n";
    if (cls.flexibleRecord) out += inner + "\"flexibleRecord\": true,\n";
    if (!cls.constructors.empty()) {
        out += inner + "\"constructors\": [\n";
        for (std::size_t i = 0; i < cls.constructors.size(); ++i) {
            if (i != 0) out += ",\n";
            out += functionJson(cls.constructors[i], inner + "  ");
        }
        out += "\n" + inner + "],\n";
    }
    out += inner + "\"cpp\": " + jsonQuote(cls.cppQualified) + ",\n";
    out += inner + "\"fields\": [";
    if (!cls.fields.empty()) {
        out += "\n";
        for (std::size_t i = 0; i < cls.fields.size(); ++i) {
            const NativeField& f = cls.fields[i];
            out += inner + "  " + fieldJson(f);
            if (i + 1 < cls.fields.size()) out += ",";
            out += "\n";
        }
        out += inner;
    }
    out += "],\n";
    out += inner + "\"methods\": [";
    if (!cls.methods.empty()) {
        out += "\n";
        for (std::size_t i = 0; i < cls.methods.size(); ++i) {
            out += functionJson(cls.methods[i], inner + "  ");
            if (i + 1 < cls.methods.size()) out += ",";
            out += "\n";
        }
        out += inner;
    }
    out += "]\n" + indent + "}";
    return out;
}

std::string enumJson(const NativeEnum& en, const std::string& indent) {
    const std::string inner = indent + "  ";
    std::string out = indent + "{\n";
    out += inner + "\"name\": " + jsonQuote(en.name) + ",\n";
    if (!en.cppDeclaration.empty()) out += inner + "\"cppDeclaration\": " + jsonQuote(en.cppDeclaration) + ",\n";
    out += inner + "\"cpp\": " + jsonQuote(en.cppQualified) + ",\n";
    out += inner + "\"members\": [";
    if (!en.members.empty()) {
        out += "\n";
        for (std::size_t i = 0; i < en.members.size(); ++i) {
            out += inner + "  {\"name\": " + jsonQuote(en.members[i].name) +
                   ", \"cppName\": " + jsonQuote(en.members[i].cppName) + "}";
            if (i + 1 < en.members.size()) out += ",";
            out += "\n";
        }
        out += inner;
    }
    out += "]\n" + indent + "}";
    return out;
}
}  // namespace

std::string renderMetadata(const NativeModule& module,
                           const std::string& indexText) {
    std::string out = "{\n";
    out += "  \"schema\": " + jsonQuote(kNativeMetadataSchema) + ",\n";
    out += "  \"id\": " + jsonQuote(module.id) + ",\n";
    out += "  \"source\": " + jsonQuote(module.source) + ",\n";
    out += "  \"includeDirs\": " + arrayOfStrings(module.includeDirs) + ",\n";
    out += "  \"defines\": " + arrayOfStrings(module.defines) + ",\n";
    if (module.cHeaders) out += "  \"cHeaders\": true,\n";
    out += "  \"headers\": " + arrayOfStrings(module.headers) + ",\n";
    out += "  \"libDirs\": " + arrayOfStrings(module.libDirs) + ",\n";
    out += "  \"linkNames\": " + arrayOfStrings(module.linkNames) + ",\n";
    out += "  \"staticLibraries\": " + arrayOfStrings(module.staticLibraries) +
           ",\n";
    out += "  \"sharedLibraries\": " + arrayOfStrings(module.sharedLibraries) +
           ",\n";
    out += "  \"runtimeDlls\": " + arrayOfStrings(module.runtimeDlls) + ",\n";
    out += "  \"abi\": " + jsonQuote(module.abi) + ",\n";
    out += "  \"target\": " + jsonQuote(module.target) + ",\n";
    out += "  \"libclangVersion\": " + jsonQuote(module.libclangVersion) + ",\n";
    out += "  \"contentHash\": " + jsonQuote(sha256Hex(indexText)) + ",\n";
    out += "  \"functions\": [";
    if (!module.functions.empty()) {
        out += "\n";
        for (std::size_t i = 0; i < module.functions.size(); ++i) {
            out += functionJson(module.functions[i], "    ");
            if (i + 1 < module.functions.size()) out += ",";
            out += "\n";
        }
        out += "  ";
    }
    out += "],\n  \"globals\": [";
    for (std::size_t i = 0; i < module.globals.size(); ++i) {
        const auto& global = module.globals[i];
        if (i != 0) out += ",";
        out += "\n    {\"name\": " + jsonQuote(global.name) + ", \"cppName\": " +
               jsonQuote(global.cppName) + ", \"type\": " + typeJson(global.type) +
               ", \"readOnly\": " + (global.readOnly ? "true" : "false") +
               (global.macroConstant ? ", \"macroConstant\": true" : "") +
               (global.cppDeclaration.empty() ? "" : ", \"cppDeclaration\": " + jsonQuote(global.cppDeclaration)) + "}";
    }
    if (!module.globals.empty()) out += "\n  ";
    out += "],\n  \"classes\": [";
    if (!module.classes.empty()) {
        out += "\n";
        for (std::size_t i = 0; i < module.classes.size(); ++i) {
            out += classJson(module.classes[i], "    ");
            if (i + 1 < module.classes.size()) out += ",";
            out += "\n";
        }
        out += "  ";
    }
    out += "],\n  \"enums\": [";
    if (!module.enums.empty()) {
        out += "\n";
        for (std::size_t i = 0; i < module.enums.size(); ++i) {
            out += enumJson(module.enums[i], "    ");
            if (i + 1 < module.enums.size()) out += ",";
            out += "\n";
        }
        out += "  ";
    }
    out += "],\n  \"headerOnly\": " + arrayOfStrings(module.headerOnly);
    out += ",\n  \"headerScopes\": [";
    for (std::size_t i = 0; i < module.headerScopes.size(); ++i) {
        if (i != 0) out += ",";
        const auto& scope = module.headerScopes[i];
        out += "\n    {\"label\": " + jsonQuote(scope.label) + ", \"children\": [";
        for (std::size_t j = 0; j < scope.children.size(); ++j) {
            if (j != 0) out += ", ";
            const auto& edge = scope.children[j];
            out += "{\"name\": " + jsonQuote(edge.name) + ", \"target\": " + std::to_string(edge.target) + "}";
        }
        out += "], \"members\": [";
        for (std::size_t j = 0; j < scope.members.size(); ++j) {
            if (j != 0) out += ", ";
            const auto& member = scope.members[j];
            out += "{\"name\": " + jsonQuote(member.name) + ", \"bindingName\": " + jsonQuote(member.bindingName) + "}";
        }
        out += "]}";
    }
    if (!module.headerScopes.empty()) out += "\n  ";
    out += "],\n  \"rejected\": " + arrayOfStrings(module.rejected) + "\n}\n";
    return out;
}

}  // namespace cp3::cli::native
