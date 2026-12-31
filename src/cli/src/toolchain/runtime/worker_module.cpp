// =============================================================================
// src/cli/src/toolchain/worker_module.cpp - implements detail/worker_module.hpp.
//
// OWNERSHIP: cli module (src/cli/**). The worker-file linkage of spec 13 / D80:
//
//   * resolve each `new Worker("./x.cp3")` literal against the containing
//     unit's folder (an entry-unit site's folder IS the entry folder, so
//     entry sites resolve exactly as they always have), appending `.cp3`
//     when the literal omits it (the same rule `ProgramLoader::loadLocal`
//     applies to imports);
//   * load the worker unit in a fresh module graph (its own imports, preludes
//     and folder-relative resolutions), run graph sema on it (every unit
//     with its imported bindings, like the entry pipeline), and read its
//     `Thread<In, Out>` annotation - the channel's single source of truth;
//   * generate the worker TU with `CodegenOptions::workerModule` (through
//     the whole-program pipeline when the worker graph has local/package
//     modules), and hand the
//     entry's codegen one `WorkerSite` per call site plus the generated module
//     for the toolchain to compile and link.
//
// Two sites that name the same file share one generated TU (deduped by
// canonical path) but each keeps its own node id. Unit diagnostics - a missing
// file, a failed sema, a missing annotation, a codegen error - are collected in
// `ResolvedWorkers::diagnostics`; the caller renders them and stops when
// `failed` is set, so a broken worker never silently compiles without its TU.
// =============================================================================
#include "detail/core/worker_module.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/meta/module.hpp"

#include "detail/core/commands.hpp"
#include "detail/toolchain/pipeline.hpp"

namespace cp3::cli {

namespace {

namespace fs = std::filesystem;

bool endsWith(const std::string& value, const std::string& suffix) {
    return value.size() >= suffix.size() &&
           value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

fs::path resolveWorkerPath(const fs::path& folder, const std::string& literal) {
    std::error_code ec;
    fs::path candidate = folder / fs::path(literal);
    if (!fs::is_regular_file(candidate, ec) && !endsWith(literal, ".cp3")) {
        candidate += ".cp3";
    }
    if (!fs::is_regular_file(candidate, ec)) return {};
    return candidate;
}

std::string canonicalKey(const fs::path& path) {
    std::error_code ec;
    const fs::path canonical = fs::weakly_canonical(path, ec);
    return (ec ? path : canonical).generic_string();
}

std::string sanitizeStem(std::string stem) {
    for (char& c : stem) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (!(std::isalnum(byte) != 0 || c == '_')) c = '_';
    }
    if (stem.empty()) stem = "worker";
    return stem;
}

std::string uniqueModuleName(const std::string& literal,
                             std::set<std::string>& used) {
    const std::string stem = sanitizeStem(fs::path(literal).stem().string());
    std::string name = stem;
    int suffix = 2;
    while (!used.insert(name).second) {
        name = stem + "_" + std::to_string(suffix);
        ++suffix;
    }
    return name;
}

// The enum a top-level statement declares, including `export enum`.
const EnumDeclaration* topLevelEnum(const Stmt& s) {
    if (s.kind == NodeKind::EnumDeclaration) {
        return &static_cast<const EnumDeclaration&>(s);
    }
    if (s.kind == NodeKind::ExportDeclaration) {
        const auto& ed = static_cast<const ExportDeclaration&>(s);
        if (ed.declaration &&
            ed.declaration->kind == NodeKind::EnumDeclaration) {
            return static_cast<const EnumDeclaration*>(ed.declaration.get());
        }
    }
    return nullptr;
}

// The include path of the worker's generated header: the bare file name.
// Generated worker headers sit at the build directory root (`<name>.hpp`
// beside the entry/unit TUs and the plural `cp3_program.hpp`), and every TU
// compiles with `-I<buildDir>`, so the bare name resolves from any TU depth.
// A path relative to the entry TU's directory would break in the plural
// pipeline, where the include is spelled from the shared header at the
// build root instead.
std::string workerHeaderPath(const std::string& /*entryModuleName*/,
                             const std::string& workerModuleName) {
    return workerModuleName + ".hpp";
}

// One entry compile's worker resolution state: the dedupe maps, the modules
// already generated, and the diagnostics collected on the way.
struct WorkerResolver {
    SourceManager& sm;
    bool lineDirectives;
    CollectingDiagnosticSink& sink;
    const std::string& entryModuleName;
    const fs::path& entryFolder;
    ResolvedWorkers& out;
    std::unordered_map<std::string, std::string> nameByKey;
    // The namespace identity the supervisor spells for this worker: the
    // file stem for a single-unit worker, `<stem>__<entry module>` for a
    // whole-program worker (its TU namespaces are worker-prefixed).
    std::unordered_map<std::string, std::string> siteNameByKey;
    std::unordered_map<std::string, WorkerChannel> channelByKey;
    std::set<std::string> usedNames;
    const CompileOptions& compile;
    ModuleGraph* sharedGraph;

    std::string resolveSite(const WorkerPathSite& site);
    bool generateUnit(const fs::path& resolved, const WorkerPathSite& site,
                      const std::string& key);
};

bool WorkerResolver::generateUnit(const fs::path& resolved,
                                  const WorkerPathSite& site,
                                  const std::string& key) {
    SourceFile* file = nullptr;
    std::string error;
    if (!loadEntrySource(resolved.string(), sm, file, error)) {
        sink.error(diagcode::kModuleNotFound, site.span, error);
        return false;
    }
    std::unique_ptr<ModuleGraph> graph = loadModuleGraph(sm, *file, sink);
    CompilationUnit* unit = graph != nullptr ? graph->entry() : nullptr;
    if (unit == nullptr || !unit->ast) {
        sink.error(diagcode::kModuleNotFound, site.span,
                   "cannot load worker module '" + site.literal + "'");
        return false;
    }
    // The worker unit's std imports select the D68 native backends for this
    // build alongside the entry's; record them before the unit's graph is
    // dropped.
    for (const std::string& specifier : importedStdModules(*graph)) {
        if (std::find(out.stdModules.begin(), out.stdModules.end(),
                      specifier) == out.stdModules.end()) {
            out.stdModules.push_back(specifier);
        }
    }
    // Same threading for the worker graph's native bindings: the entry
    // graph cannot see a native package only the worker imports, so its
    // include roots/libraries would never join the toolchain build.
    for (const NativeBinding& binding : graph->nativeBindings()) {
        NativeBinding* known = nullptr;
        for (NativeBinding& recorded : out.nativeBindings) {
            if (recorded.id == binding.id && recorded.dir == binding.dir) {
                known = &recorded;
                break;
            }
        }
        if (known == nullptr) {
            out.nativeBindings.push_back(binding);
        } else {
            for (const std::string& root : binding.packageRoots) {
                if (std::find(known->packageRoots.begin(),
                              known->packageRoots.end(),
                              root) == known->packageRoots.end()) {
                    known->packageRoots.push_back(root);
                }
            }
        }
    }
    // The worker unit's own native bindings (an `import native` in the
    // worker): they are type-checked and lowered like the entry's.
    CompileOptions workerCompile = compile;
    workerCompile.nativeBindings = graph->nativeBindings();
    SemaResult sema;
    std::unordered_map<std::uint32_t, SemaResult> unitSemas;
    const std::uint32_t errorsBefore = sink.errorCount();
    analyzeProgramGraph(*graph, sema, unitSemas, sink, workerCompile);
    if (sink.errorCount() != errorsBefore) return false;
    const std::optional<WorkerChannel> channel =
        resolveWorkerChannel(*unit->ast, sema);
    if (!channel) {
        sink.error(diagcode::kWorkerMissingAnnotation, site.span,
                   "the worker module '" + site.literal + "' must default-export "
                   "an arrow whose single parameter is `thread: Thread<In, Out>` "
                   "(the annotation is the single source of truth for its "
                   "channel)");
        return false;
    }
    const std::string moduleName = uniqueModuleName(site.literal, usedNames);
    if (sharedGraph != nullptr) {
        auto* root = sharedGraph->importWorkerGraph(std::move(*graph));
        nameByKey[key] = moduleName;
        siteNameByKey[key] = root->moduleName;
        channelByKey[key] = *channel;
        return true;
    }
    std::string siteModuleName = moduleName;
    GeneratedModule module;
    if (hasProgramModules(*graph)) {
        // Whole-program worker: `analyzeProgramGraph` above checked every
        // unit with its imported bindings, exactly like the entry
        // pipeline, so imported functions, classes and values resolve in
        // the worker too. Lower the graph through the program pipeline
        // with `workerModule` set: the entry unit becomes `cp3_default`
        // and every unit namespace is prefixed with `moduleName`, so
        // this TU cannot collide with (or reuse) the entry program's
        // same-named units.
        std::vector<CheckedModuleUnit> checked;
        for (CompilationUnit* other : graph->units()) {
            if (other == nullptr || !other->ast || other->isPrelude) continue;
            const SemaResult* otherSema = nullptr;
            if (other->isEntry) {
                otherSema = &sema;
            } else {
                const auto it = unitSemas.find(other->id);
                if (it == unitSemas.end()) continue;
                otherSema = &it->second;
            }
            checked.push_back(CheckedModuleUnit{other, otherSema});
        }
        CodegenOptions options;
        options.workerModule = true;
        options.importedEnums = importedEnumsFor(*graph, *unit);
        options.importedClasses = importedClassesFor(*graph, *unit);
        for (ImportedClass& imported : options.importedClasses) {
            imported.moduleName = moduleName + "__" + imported.moduleName;
        }
        options.importedInterfaces = importedInterfacesFor(*graph, *unit);
        options.nativeBindings = workerCompile.nativeBindings;
        siteModuleName = moduleName + "__" + unit->moduleName;
        module = generateProgramModule(
            {*graph, checked, moduleName, sink, lineDirectives, options});
    } else {
        CodegenOptions options;
        options.workerModule = true;
        options.importedEnums = importedEnumsFor(*graph, *unit);
        options.importedClasses = importedClassesFor(*graph, *unit);
        options.importedInterfaces = importedInterfacesFor(*graph, *unit);
        options.nativeBindings = workerCompile.nativeBindings;
        module = generateModule(
            {*unit->ast, sema, moduleName, sink, lineDirectives, options});
    }
    if (module.source.empty()) return false;  // codegen diagnostics explain
    nameByKey[key] = moduleName;
    siteNameByKey[key] = siteModuleName;
    channelByKey[key] = *channel;
    out.moduleNames.push_back(moduleName);
    out.sourceKeys.push_back(key);
    out.modules.push_back(std::move(module));
    return true;
}

// The folder a site's literal resolves against: its containing unit's
// folder, falling back to the entry folder for a site that carries none
// (the legacy single-program scan).
fs::path siteFolder(const WorkerPathSite& site, const fs::path& entryFolder) {
    return site.folder.empty() ? entryFolder : site.folder;
}

std::string WorkerResolver::resolveSite(const WorkerPathSite& site) {
    const fs::path resolved =
        resolveWorkerPath(siteFolder(site, entryFolder), site.literal);
    if (resolved.empty()) {
        sink.error(diagcode::kModuleNotFound, site.span,
                   "cannot find worker module '" + site.literal + "'");
        return std::string();
    }
    const std::string key = canonicalKey(resolved);
    const auto known = nameByKey.find(key);
    if (known != nameByKey.end()) return known->second;
    if (!generateUnit(resolved, site, key)) return std::string();
    return nameByKey[key];
}

}  // namespace

std::vector<const EnumDeclaration*> importedEnumsFor(const ModuleGraph& graph,
                                                     const CompilationUnit& unit) {
    std::vector<const EnumDeclaration*> out;
    for (const CompilationUnit* other : graph.units()) {
        if (other == nullptr || other == &unit || !other->ast) continue;
        for (const auto& stmtPtr : other->ast->body) {
            if (!stmtPtr) continue;
            const EnumDeclaration* e = topLevelEnum(*stmtPtr);
            if (e != nullptr && !e->name.empty()) out.push_back(e);
        }
    }
    return out;
}

// The interface a top-level statement declares, including `export interface`.
const InterfaceDeclaration* topLevelInterface(const Stmt& s) {
    if (s.kind == NodeKind::InterfaceDeclaration) {
        return &static_cast<const InterfaceDeclaration&>(s);
    }
    if (s.kind == NodeKind::ExportDeclaration) {
        const auto& ed = static_cast<const ExportDeclaration&>(s);
        if (ed.declaration &&
            ed.declaration->kind == NodeKind::InterfaceDeclaration) {
            return static_cast<const InterfaceDeclaration*>(ed.declaration.get());
        }
    }
    return nullptr;
}

std::vector<const InterfaceDeclaration*> importedInterfacesFor(
    const ModuleGraph& graph, const CompilationUnit& unit) {
    std::vector<const InterfaceDeclaration*> out;
    for (const CompilationUnit* other : graph.units()) {
        if (other == nullptr || other == &unit || !other->ast) continue;
        for (const auto& stmtPtr : other->ast->body) {
            if (!stmtPtr) continue;
            const InterfaceDeclaration* i = topLevelInterface(*stmtPtr);
            if (i != nullptr && !i->name.empty()) out.push_back(i);
        }
    }
    return out;
}

// The class a top-level statement declares, including `export class`.
const ClassDeclaration* topLevelClass(const Stmt& s) {
    if (s.kind == NodeKind::ClassDeclaration) {
        return &static_cast<const ClassDeclaration&>(s);
    }
    if (s.kind == NodeKind::ExportDeclaration) {
        const auto& ed = static_cast<const ExportDeclaration&>(s);
        if (ed.declaration &&
            ed.declaration->kind == NodeKind::ClassDeclaration) {
            return static_cast<const ClassDeclaration*>(ed.declaration.get());
        }
    }
    return nullptr;
}

std::vector<ImportedClass> importedClassesFor(
    const ModuleGraph& graph, const CompilationUnit& unit) {
    std::vector<ImportedClass> out;
    for (const CompilationUnit* other : graph.units()) {
        if (other == nullptr || other == &unit || !other->ast) continue;
        for (const auto& stmtPtr : other->ast->body) {
            if (!stmtPtr) continue;
            const ClassDeclaration* c = topLevelClass(*stmtPtr);
            if (c != nullptr && !c->name.empty()) {
                out.push_back(ImportedClass{c, other->moduleName});
            }
        }
    }
    return out;
}

ResolvedWorkers resolveWorkerUnits(const std::vector<WorkerPathSite>& sites,
                                   const fs::path& entryFolder,
                                   const std::string& entryModuleName,
                                   SourceManager& sm, bool lineDirectives,
                                   const CompileOptions& compile,
                                   ModuleGraph* sharedGraph) {
    ResolvedWorkers out;
    CollectingDiagnosticSink sink;
    WorkerResolver resolver{sm,          lineDirectives, sink,
                            entryModuleName, entryFolder,   out,
                            {},          {},             {}, {}, compile, sharedGraph};
    for (const WorkerPathSite& site : sites) {
        const std::string moduleName = resolver.resolveSite(site);
        if (moduleName.empty()) continue;
        const fs::path resolved =
            resolveWorkerPath(siteFolder(site, entryFolder), site.literal);
        const auto channel = resolver.channelByKey.find(canonicalKey(resolved));
        if (channel == resolver.channelByKey.end()) continue;  // unreachable
        WorkerSite workerSite;
        workerSite.nodeId = site.nodeId;
        const auto siteName =
            resolver.siteNameByKey.find(canonicalKey(resolved));
        workerSite.moduleName =
            siteName != resolver.siteNameByKey.end() ? siteName->second
                                                    : moduleName;
        workerSite.unitModuleName = site.unitModuleName;
        if (sharedGraph == nullptr) {
            workerSite.headerPath = workerHeaderPath(entryModuleName, moduleName);
        }
        workerSite.in = channel->second.in;
        workerSite.out = channel->second.out;
        workerSite.request = channel->second.request;
        workerSite.response = channel->second.response;
        workerSite.closeResult = channel->second.closeResult;
        workerSite.protocol = channel->second.protocol;
        workerSite.pool = channel->second.pool;
        workerSite.asyncEntry = channel->second.asyncEntry;
        workerSite.inlineSite = false;
        out.sites.push_back(std::move(workerSite));
    }
    out.diagnostics = sink.diagnostics();
    out.failed = sink.hasErrors();
    return out;
}

}  // namespace cp3::cli
