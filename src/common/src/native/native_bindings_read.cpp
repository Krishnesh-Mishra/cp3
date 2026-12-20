// =============================================================================
// src/common/src/native_bindings_read.cpp - the `native.json` reader.
//
// OWNERSHIP: common module. Implements the reader half of
// cp3/native_bindings.hpp: it parses the metadata `cp3c native-install`
// wrote, validates it against the "cp3-native-binding/1" schema, and checks
// the recorded `contentHash` against the on-disk `index.cp3`.
//
// The document's fields are read by the private field readers
// (detail/native_fields.hpp); the JSON reader is private to the common module
// (detail/native_json.hpp). The package manager and the language server keep
// their own.
// =============================================================================
#include "cp3/host/native_bindings.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "cp3/meta/checksum.hpp"
#include "detail/native_fields.hpp"
#include "detail/native_json.hpp"

namespace cp3 {

namespace {

namespace fs = std::filesystem;

using detail::JsonValue;

// Reads a whole file as text. False when it cannot be opened.
bool readTextFile(const fs::path& path, std::string& out) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return false;
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    out = buffer.str();
    return true;
}

// Older bindings exposed macro names in lower case. Keep that spelling as
// an unambiguous compatibility alias while preferring the original spelling.
bool legacyMacroName(std::string_view spelling, std::string_view name) {
    return spelling.size() == name.size() &&
        std::equal(spelling.begin(), spelling.end(), name.begin(), [](unsigned char c, char n) {
            return static_cast<char>(std::tolower(c)) == n;
        });
}

bool occupiedNativeName(const NativeModule& module, const std::string& name) {
    return std::any_of(module.functions.begin(), module.functions.end(), [&](const auto& fn) {
        return fn.name == name || fn.cppName == name;
    }) || std::any_of(module.globals.begin(), module.globals.end(), [&](const auto& global) {
        return global.name == name || (global.macroConstant && global.cppName == name);
    }) || std::any_of(module.classes.begin(), module.classes.end(), [&](const auto& cls) {
        return cls.name == name;
    }) || std::any_of(module.enums.begin(), module.enums.end(), [&](const auto& en) {
        return en.name == name;
    });
}

}  // namespace

std::string nativeStaleRemedy(const std::string& id) {
    return "re-run 'cp3 native-install <sdk> --name " + id + " --force'";
}

NativeReadResult readNativeMetadata(std::string_view text) {
    NativeReadResult result;
    detail::JsonValue root;
    std::string err;
    if (!detail::parseJson(text, root, err)) {
        result.status = NativeReadStatus::ParseError;
        result.message = "the native binding metadata is not valid JSON: " + err;
        return result;
    }
    if (!root.isObject()) {
        result.status = NativeReadStatus::ParseError;
        result.message = "the native binding metadata is not a JSON object";
        return result;
    }
    const JsonValue* schema = root.find("schema");
    if (schema == nullptr || !schema->isString()) {
        result.status = NativeReadStatus::SchemaMismatch;
        result.message = "the native binding metadata has no 'schema' field";
        return result;
    }
    if (schema->text != kNativeMetadataSchema) {
        result.status = NativeReadStatus::SchemaMismatch;
        result.message = "the native binding metadata has schema '" + schema->text +
                         "', but this compiler reads '" +
                         std::string(kNativeMetadataSchema) + "'";
        return result;
    }
    detail::FieldError fieldError;
    if (!detail::readNativeModule(root, result.module, fieldError)) {
        result.status = NativeReadStatus::Invalid;
        result.message = "the native binding metadata is invalid: " +
                         fieldError.message;
        return result;
    }
    return result;
}

NativeReadResult readNativeBinding(const fs::path& dir) {
    NativeReadResult result;
    const fs::path jsonPath = dir / "native.json";
    std::error_code ec;
    if (!fs::exists(jsonPath, ec)) {
        result.status = NativeReadStatus::Missing;
        result.message = "no native binding at '" + dir.generic_string() + "'";
        return result;
    }
    std::string text;
    if (!readTextFile(jsonPath, text)) {
        result.status = NativeReadStatus::IoError;
        result.message = "cannot read '" + jsonPath.generic_string() + "'";
        return result;
    }
    result = readNativeMetadata(text);
    if (result.status != NativeReadStatus::Ok) return result;

    // The staleness check: the recorded contentHash is the SHA-256 of the
    // exact index.cp3 bytes. A binding that records none is not checked (a
    // hand-written binding may carry no fingerprint).
    const std::string& expected = result.module.contentHash;
    if (expected.empty()) return result;
    const std::string id = result.module.id;
    std::string indexText;
    if (!readTextFile(dir / "index.cp3", indexText)) {
        result.status = NativeReadStatus::Invalid;
        result.message = "the native binding '" + id +
                         "' has no readable index.cp3 next to its native.json";
        result.remedy = nativeStaleRemedy(id);
        return result;
    }
    if (sha256Hex(indexText) == expected) return result;
    result.status = NativeReadStatus::Stale;
    result.module = NativeModule{};
    result.message = "the native binding '" + id +
                     "' is stale: its index.cp3 no longer matches the "
                     "contentHash recorded in native.json";
    result.remedy = nativeStaleRemedy(id);
    return result;
}

const NativeFunction* findNativeFunction(const NativeModule& module,
                                         const std::string& name) {
    for (const NativeFunction& fn : module.functions) {
        if (fn.name == name && !nativeHeaderOnly(module, fn.name)) return &fn;
    }
    for (const NativeFunction& fn : module.functions) {
        if (fn.cppName == name && !nativeHeaderOnly(module, fn.name)) return &fn;
    }
    if (occupiedNativeName(module, name)) return nullptr;
    const NativeFunction* alias = nullptr;
    for (const auto& fn : module.functions) {
        if (!fn.macroOperator || nativeHeaderOnly(module, fn.name) || !legacyMacroName(fn.cppName, name)) continue;
        if (alias) return nullptr;
        alias = &fn;
    }
    if (alias && std::any_of(module.globals.begin(), module.globals.end(), [&](const auto& global) {
            return global.macroConstant && !nativeHeaderOnly(module, global.name) && legacyMacroName(global.cppName, name);
        })) return nullptr;
    return alias;
}

const NativeGlobal* findNativeGlobal(const NativeModule& module, const std::string& name) {
    for (const auto& global : module.globals) {
        if (global.name == name && !nativeHeaderOnly(module, global.name)) return &global;
    }
    for (const auto& global : module.globals) {
        if (global.macroConstant && global.cppName == name && !nativeHeaderOnly(module, global.name)) return &global;
    }
    if (occupiedNativeName(module, name)) return nullptr;
    const NativeGlobal* alias = nullptr;
    for (const auto& global : module.globals) {
        if (!global.macroConstant || nativeHeaderOnly(module, global.name) ||
            !legacyMacroName(global.cppName, name)) continue;
        if (alias) return nullptr;
        alias = &global;
    }
    if (alias && std::any_of(module.functions.begin(), module.functions.end(), [&](const auto& fn) {
            return fn.macroOperator && !nativeHeaderOnly(module, fn.name) && legacyMacroName(fn.cppName, name);
        })) return nullptr;
    return alias;
}

const NativeBoundClass* findNativeClass(const NativeModule& module,
                                         const std::string& name) {
    for (const NativeBoundClass& cls : module.classes) {
        if (cls.name == name && !nativeHeaderOnly(module, cls.name)) return &cls;
    }
    return nullptr;
}

const NativeEnum* findNativeEnum(const NativeModule& module,
                                 const std::string& name) {
    for (const NativeEnum& en : module.enums) {
        if (en.name == name && !nativeHeaderOnly(module, en.name)) return &en;
    }
    return nullptr;
}

namespace {
template<class Entry>
const Entry* findHeaderMember(NativeScopeRef scope, const std::string& name,
                              const std::vector<Entry>& entries) {
    if (const auto* node = scope.scope()) {
        for (const auto& member : node->members) {
            if (member.name != name) continue;
            for (const auto& entry : entries) {
                if (entry.name == member.bindingName) return &entry;
            }
        }
    }
    return nullptr;
}
}  // namespace

const NativeFunction* findNativeFunction(NativeScopeRef scope, const std::string& name) {
    if (!scope) return nullptr;
    return scope.index == 0 ? findNativeFunction(*scope.module, name) :
        findHeaderMember(scope, name, scope.module->functions);
}
const NativeGlobal* findNativeGlobal(NativeScopeRef scope, const std::string& name) {
    if (!scope) return nullptr;
    return scope.index == 0 ? findNativeGlobal(*scope.module, name) :
        findHeaderMember(scope, name, scope.module->globals);
}
const NativeBoundClass* findNativeClass(NativeScopeRef scope, const std::string& name) {
    if (!scope) return nullptr;
    return scope.index == 0 ? findNativeClass(*scope.module, name) :
        findHeaderMember(scope, name, scope.module->classes);
}
const NativeEnum* findNativeEnum(NativeScopeRef scope, const std::string& name) {
    if (!scope) return nullptr;
    return scope.index == 0 ? findNativeEnum(*scope.module, name) :
        findHeaderMember(scope, name, scope.module->enums);
}

const NativeEnum* findNativeEnumerator(NativeScopeRef scope, const std::string& name) {
    if (!scope || scope.index != 0) return nullptr;
    const NativeEnum* match = nullptr;
    for (const auto& en : scope.module->enums) {
        if (nativeHeaderOnly(*scope.module, en.name)) continue;
        for (const auto& member : en.members) {
            if (member.name != name) continue;
            if (match) return nullptr;
            match = &en;
        }
    }
    return match;
}

}  // namespace cp3
