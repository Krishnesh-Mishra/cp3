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

std::string nativeTargetKey(std::string_view triple) {
    auto arch = triple.substr(0, triple.find('-'));
    if (arch == "amd64") arch = "x86_64";
    if (arch == "arm64") arch = "aarch64";
    if (arch == "i386" || arch == "i486" || arch == "i586" || arch == "i686") arch = "x86";
    std::string key(arch);
    if (triple.find("windows") != std::string_view::npos ||
        triple.find("mingw") != std::string_view::npos) {
        return key + (triple.find("msvc") != std::string_view::npos ? "-windows-msvc" : "-windows-gnu");
    }
    if (triple.find("android") != std::string_view::npos) return key + "-android";
    if (triple.find("linux") != std::string_view::npos) {
        for (const auto* abi : {"musleabihf", "musleabi", "musl", "gnueabihf", "gnueabi"})
            if (triple.find(abi) != std::string_view::npos) return key + "-linux-" + abi;
        return key + "-linux-gnu";
    }
    if (triple.find("darwin") != std::string_view::npos) return key + "-darwin";
    return std::string(triple);
}

std::string hostNativeTarget() {
#if defined(_M_ARM64) || defined(__aarch64__)
    std::string arch = "aarch64";
#elif defined(_M_IX86) || defined(__i386__)
    std::string arch = "i686";
#elif defined(_M_X64) || defined(__x86_64__)
    std::string arch = "x86_64";
#else
    return {};
#endif
#if defined(_WIN32)
    return arch + "-w64-mingw32";
#elif defined(__APPLE__)
    return arch + "-apple-darwin";
#elif defined(__linux__)
    return arch + "-unknown-linux-gnu";
#else
    return {};
#endif
}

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

NativeReadResult readNativeBinding(const fs::path& dir, const std::string& requestedTarget) {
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
    detail::JsonValue doc;
    std::string parseError;
    std::string bindingId, variantTarget;
    bool scopedMetadata = false;
    if (detail::parseJson(text, doc, parseError)) {
        const auto* schema = doc.find("schema");
        if (schema && schema->isString() && schema->text == "cp3-native-binding/2") {
            scopedMetadata = true;
            const auto* id = doc.find("id");
            if (id && id->isString()) bindingId = id->text;
            const auto* targets = doc.find("targets");
            const auto target = requestedTarget.empty() ? hostNativeTarget() : requestedTarget;
            std::string selected;
            if (targets && targets->isObject()) {
                for (const auto& triple : targets->keys) {
                    if (nativeTargetKey(triple) != nativeTargetKey(target)) continue;
                    if (triple == target || selected.empty()) selected = triple;
                }
            }
            const auto* source = doc.find("source");
            if (selected.empty() && source && source->isObject() &&
                readTextFile(dir / "interface.json", text)) {
                selected.clear();
            } else if (selected.empty() || selected.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") != std::string::npos ||
                selected == "." || selected == "..") {
                result.status = NativeReadStatus::Invalid;
                result.message = "native binding '" + dir.filename().string() +
                                 "' does not provide target '" + target + "'";
                return result;
            }
            if (!selected.empty() &&
                !readTextFile(dir / "targets" / selected / "bindings.json", text)) {
                result.status = NativeReadStatus::IoError;
                result.message = "cannot read target bindings for '" + selected + "'";
                return result;
            }
            variantTarget = std::move(selected);
        }
    }
    result = readNativeMetadata(text);
    if (result.status != NativeReadStatus::Ok) return result;
    if (scopedMetadata && (bindingId != dir.filename().string() || result.module.id != bindingId ||
                           result.module.target != variantTarget)) {
        result.status = NativeReadStatus::Invalid;
        result.message = "native target metadata does not match its binding and target directory";
        return result;
    }
    const auto& module = result.module;
    if (!module.isolatedRuntime.empty()) {
        const fs::path library(module.isolatedRuntime);
        const auto prefix = ".cp3/native/" + bindingId + "/targets/" + variantTarget + "/";
        if (!scopedMetadata || variantTarget.empty() || !module.isolatedRuntime.starts_with(prefix) ||
            library.lexically_normal().generic_string() != module.isolatedRuntime ||
            module.runtimeDlls != std::vector<std::string>{module.isolatedRuntime} ||
            module.isolatedRuntimeHash.size() != 64 || module.isolatedRuntimeHash.find_first_not_of(
                "0123456789abcdef") != std::string::npos || !module.classes.empty() ||
            !module.enums.empty() || !module.globals.empty() || module.functions.empty() ||
            std::any_of(module.functions.begin(), module.functions.end(), [](const auto& fn) {
                return fn.cAbiType.empty() || !fn.overloads.empty();
            })) {
            result.status = NativeReadStatus::Invalid;
            result.message = "invalid isolated native runtime metadata";
            return result;
        }
    }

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
