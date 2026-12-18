// =============================================================================
// src/cli/src/detail/worker_module.hpp - the worker-file linkage (D80, spec 13).
//
// OWNERSHIP: cli module (src/cli/**). PRIVATE header. Definitions live in
// src/toolchain/worker_module.cpp (STYLE.md §3/§8: headers declare, `.cpp`
// defines).
//
// `new Worker("./x.cp3")` names a compile-time unit: the CLI resolves the
// literal against the containing unit's folder, loads that unit in its own module
// graph, runs sema on it, reads its `Thread<In, Out>` annotation (the single
// source of truth for the channel), and generates its TU. The entry's codegen
// then only needs `CodegenOptions::workers` - the per-site channel types and
// the generated header to include. The inline form needs none of this: it is
// synthesized by codegen from the entry unit itself.
//
// The resolver never guesses: a path that is not a static literal is reported
// by codegen (CP3910), a missing file here (CP3101), and a worker unit that
// does not analyze or lower cleanly lands in `diagnostics` with `failed` set.
// =============================================================================
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "cp3/core/ast.hpp"
#include "cp3/codegen.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "cp3/meta/module.hpp"
#include "cp3/core/source.hpp"

namespace cp3::cli {

// One `new Worker("<literal>")` site, with the folder and module name of the
// unit that contains it. The literal resolves against the CONTAINING unit's
// folder (so `new Worker("./app.cp3")` inside an imported wrapper resolves
// beside the wrapper, and an entry-unit site resolves exactly as it always
// has - against the entry folder, which is its containing folder). A site
// built by a legacy caller leaves both empty: `folder` then falls back to
// the `entryFolder` argument of `resolveWorkerUnits`, and an empty
// `unitModuleName` marks the site as owned by the entry unit.
struct WorkerPathSite {
    std::uint32_t nodeId = 0;
    std::string literal;
    SourceSpan span{};
    std::filesystem::path folder;
    std::string unitModuleName;
};

// Every file-form site in `program`, including sites nested in functions and
// arrows. A user declaration named `Worker` disables the builtin (the form is
// then an ordinary constructor call and codegen reports it). `folder` and
// `unitModuleName` stamp each site with its containing unit.
std::vector<WorkerPathSite> collectWorkerPathSites(
    const Program& program, const std::filesystem::path& folder,
    const std::string& unitModuleName);

// Legacy single-program scan: sites carry no containing-unit folder or module
// name (the resolver falls back to the entry folder).
std::vector<WorkerPathSite> collectWorkerPathSites(const Program& program);

// Every file-form site in every unit of `graph` (prelude units aside), each
// stamped with its containing unit's source folder and module name. Node ids
// restart per unit, so the module name is what keeps a downstream unit's
// sites distinct from the entry's during codegen.
std::vector<WorkerPathSite> collectWorkerPathSites(const ModuleGraph& graph);

// The resolved worker units of one entry compile: `sites` feed
// `CodegenOptions::workers`; `modules[i]` is the generated TU for
// `moduleNames[i]`, keyed incrementally by `sourceKeys[i]`. `stdModules` is
// every `std/...` specifier the worker units import (deduped): the worker
// units live in their own module graphs, so the entry's D68 native-package
// selection cannot see them unless the resolver records them here.
// `nativeBindings` is the same threading for `import native` bindings the
// worker graphs resolve: their include roots/libraries must join the
// toolchain build or a worker-only native package (e.g. postgres reached
// only through the worker) fails at the C++ compile/link step.
struct ResolvedWorkers {
    std::vector<WorkerSite> sites;
    std::vector<std::string> moduleNames;
    std::vector<std::string> sourceKeys;
    std::vector<GeneratedModule> modules;
    std::vector<std::string> stdModules;
    std::vector<NativeBinding> nativeBindings;
    std::vector<Diagnostic> diagnostics;
    bool failed = false;
};

// Resolves each site's literal against its containing unit's folder (an
// empty site folder falls back to `entryFolder`), dedupes by canonical
// source path (two sites may drive the same file), and generates each worker
// TU. Worker-unit diagnostics are collected here; the caller renders them and
// stops on `failed`. `compile` carries the project type-system settings.
ResolvedWorkers resolveWorkerUnits(const std::vector<WorkerPathSite>& sites,
                                   const std::filesystem::path& entryFolder,
                                   const std::string& entryModuleName,
                                   SourceManager& sm, bool lineDirectives,
                                   const CompileOptions& compile,
                                   ModuleGraph* sharedGraph = nullptr);

// Every top-level enum declared in a unit of `graph` other than `unit` (a
// local import, including one reached through another import). The CLI hands
// these to codegen as `CodegenOptions::importedEnums`: imports are compile-time,
// so each unit re-emits the enum names it can see, and a worker channel can
// carry a shared enum as a payload (D80).
std::vector<const EnumDeclaration*> importedEnumsFor(const ModuleGraph& graph,
                                                     const CompilationUnit& unit);

// Every top-level class declared in a unit of `graph` other than `unit` (a
// local import, including one reached through another import). The CLI hands
// these to codegen as `CodegenOptions::importedClasses`: an imported class is
// usable as a member-read and `new` target in consuming units, where the
// local `collectModels` cannot see the declaration; codegen registers the
// model with the DECLARING unit's namespace so the shared header/phase-1
// sections are what the consumer references (a dependency whose emit is
// skipped never runs its own model walk in this process).
std::vector<ImportedClass> importedClassesFor(
    const ModuleGraph& graph, const CompilationUnit& unit);

// Every top-level interface declared in a unit of `graph` other than `unit`.
// The CLI hands these to codegen as `CodegenOptions::importedInterfaces`: a
// type annotation or JSON.parse target of an imported interface resolves the
// wrapper by name in the consumer TU, and the model is emitted per-TU so the
// interfaces link at the ABI (same layout on both sides).
std::vector<const InterfaceDeclaration*> importedInterfacesFor(
    const ModuleGraph& graph, const CompilationUnit& unit);

}  // namespace cp3::cli
