// =============================================================================
// src/modules/src/support/native_import.cpp - the `native` import kind.
//
// OWNERSHIP: modules module (src/modules/**). Implements the native_import
// concern declared in detail/loader.h.
//
// `import native "id" as alias` resolves to
// `.cp3/native/<id>/native.json` (the metadata `cp3c native-install` wrote)
// and its sibling `index.cp3`. Installed package assets can also live at the
// consuming project root. The binding is read
// and validated here, so a missing, malformed or stale binding is reported at
// the import site - not as an opaque C++ error three stages later.
//
// The loaded model travels to sema and codegen through the module graph
// (cp3/module.hpp), which is the only channel between the stages.
// =============================================================================
#include "detail/loader.h"

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_bindings.hpp"
#include "cp3/meta/checksum.hpp"

#include "detail/file_paths.h"

namespace cp3::modules {

namespace fs = std::filesystem;

namespace {

// The recorded paths of a binding are absolute, or relative to the project
// root (the directory that holds `.cp3/native/<id>`). A relative path is
// resolved once, here, so every later stage sees the same absolute path.
void resolveRecordedPath(std::string& path, const fs::path& projectRoot) {
    if (path.empty()) return;
    const fs::path recorded(path);
    if (recorded.is_absolute()) return;
    path = (projectRoot / recorded).generic_string();
}

// A binding id is a plain name, never a path: the binding lives in
// `<project>/.cp3/native/<id>`, and an id with a separator in it would read
// outside that folder.
bool isPlainBindingId(const std::string& id) {
    if (id.empty() || id == "." || id == "..") return false;
    for (const char c : id) {
        if (c == '/' || c == '\\' || c == ':') return false;
    }
    return true;
}

void scopeNativeTypes(NativeModule& module, const std::string& scope) {
    const std::string original = module.id;
    const auto remap = [&](auto&& self, Type& type) -> void {
        for (const char* prefix : {kNativeClassTypePrefix, kNativeEnumTypePrefix,
                                   kNativeRecordTypePrefix, kNativeHandleTypePrefix}) {
            const std::string old = std::string(prefix) + original + ":";
            if (type.name.starts_with(old)) {
                type.name.replace(std::string_view(prefix).size(), original.size(), scope);
                break;
            }
        }
        for (auto& part : type.parts) self(self, part);
    };
    const auto function = [&](auto&& self, NativeFunction& fn) -> void {
        remap(remap, fn.returnType);
        for (auto& param : fn.params) {
            remap(remap, param.type);
            for (auto& field : param.recordFields) remap(remap, field.type);
            for (auto& type : param.implicitFrom) remap(remap, type);
        }
        for (auto& output : fn.outputs) remap(remap, output.type);
        for (auto& item : fn.unionCases) remap(remap, item.type);
        for (auto& item : fn.templateParameters) remap(remap, item.valueType);
        for (auto& overload : fn.overloads) self(self, overload);
    };
    for (auto& fn : module.functions) function(function, fn);
    for (auto& global : module.globals) remap(remap, global.type);
    for (auto& cls : module.classes) {
        for (auto& field : cls.fields) remap(remap, field.type);
        for (auto& fn : cls.methods) function(function, fn);
        for (auto& fn : cls.constructors) function(function, fn);
    }
    module.id = scope;
}

}  // namespace

void ProgramLoader::resolveNativePaths(NativeModule& module,
                                        const fs::path& projectRoot) {
    for (std::string& dir : module.includeDirs) {
        resolveRecordedPath(dir, projectRoot);
    }
    for (std::string& dir : module.libDirs) {
        resolveRecordedPath(dir, projectRoot);
    }
    for (auto* libraries : {&module.staticLibraries, &module.sharedLibraries, &module.runtimeDlls}) {
        for (auto& path : *libraries) {
            resolveRecordedPath(path, projectRoot);
        }
    }
    resolveRecordedPath(module.isolatedRuntime, projectRoot);
}

// The diagnostic a failed binding load reports, and its remedy.
void ProgramLoader::reportNativeFailure(const std::string& id,
                                         const fs::path& dir,
                                         const NativeReadResult& result,
                                         const SourceSpan& span) {
    const char* code = diagcode::kNativeBindingInvalid;
    std::string message = result.message;
    std::string remedy = result.remedy;
    std::vector<std::string> suggestions;
    switch (result.status) {
        case NativeReadStatus::Missing:
            code = diagcode::kNativeBindingNotFound;
            message = "no native binding '" + id + "' at '" +
                      dir.generic_string() + "'";
            remedy = "run 'cp3 native-install <sdk> --name " + id +
                     "' to create it";
            break;
        case NativeReadStatus::Stale:
            code = diagcode::kNativeBindingStale;
            break;
        default:
            code = diagcode::kNativeBindingInvalid;
            break;
    }
    // The remedy is part of the message: the compact renderer does not print
    // the `help:` lines, and the remedy is the answer to the question.
    if (!remedy.empty()) {
        message += "; " + remedy;
        suggestions.push_back(remedy);
    }
    reportOnce(code, span, message, suggestions);
}

// Resolves one `import native "id" as alias` statement. Returns true when the
// binding was loaded and parked in the graph.
bool ProgramLoader::loadNativeBinding(const CompilationUnit& unit,
                                     const ImportDeclaration& decl) {
    const std::string& id = decl.source;
    if (!isPlainBindingId(id)) {
        reportOnce(diagcode::kNativeBindingNotFound, decl.span,
                   "a native import needs a binding id: "
                   "import native \"<id>\" as <alias>");
        return false;
    }
    const fs::path relative = fs::path(".cp3") / "native" / id;
    fs::path root = unit.packageRoot;
    if (nativeOwner_) {
        const auto derived = nativeOwner_(root, id);
        if (!derived.empty()) root = derived;
    }
    fs::path dir = root / relative;
    if (!nativeTriple_) nativeTriple_ = nativeTarget_ ? nativeTarget_() : std::string();
    NativeReadResult result = readNativeBinding(dir, *nativeTriple_);
    std::error_code ec;
    const bool legacyFlatOwner = unit.packageRoot.parent_path() == projectRoot_ / ".cp3" / "packages";
    if (result.status == NativeReadStatus::Missing && root != projectRoot_ &&
        (legacyFlatOwner || !fs::is_regular_file(unit.packageRoot / "cp3pak.json", ec))) {
        // Pre-scoped installations kept their companion assets at the
        // consumer root. Versioned package owners never use this fallback.
        const auto installed = projectRoot_ / relative;
        auto installedResult = readNativeBinding(installed, *nativeTriple_);
        if (installedResult.status != NativeReadStatus::Missing) {
            root = projectRoot_;
            dir = installed;
            result = std::move(installedResult);
        }
    }
    if (result.status != NativeReadStatus::Ok) {
        reportNativeFailure(id, dir, result, decl.span);
        return false;
    }
    NativeBinding binding;
    binding.id = id;
    binding.alias = decl.alias.empty() ? id : decl.alias;
    binding.dir = dir.generic_string();
    binding.module = std::move(result.module);
    if (fs::is_regular_file(unit.packageRoot / "cp3pak.json", ec)) {
        // Identity follows the logical owner even when its binaries come from
        // a derived source-build cache.
        scopeNativeTypes(binding.module, id + "@" + sha256Hex(canonicalKey(unit.packageRoot)).substr(0, 24));
    }
    binding.packageRoots.push_back(unit.packageRoot.generic_string());
    resolveNativePaths(binding.module, root);
    graph_->addNativeBinding(std::move(binding));
    return true;
}

}  // namespace cp3::modules
