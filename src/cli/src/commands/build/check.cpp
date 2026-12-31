// =============================================================================
// src/cli/src/commands/check.cpp - `cp3c check` (frontend + worker diagnostics).
//
// OWNERSHIP: cli module (src/cli/**). Implements cp3::cli::cmdCheck.
//
// Loads the entry file plus its module graph (prelude injection, import
// resolution), type-checks the program (entry and dependencies) and renders
// diagnostics. Codegen is not run for output, but the whole program is lowered
// so the compile diagnostics (codegen reps of declarations and members) are
// available in check mode exactly as in build/run mode; a broken dependency
// must not pass `cp3 check` either.
// =============================================================================
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/core/analysis.hpp"
#include "cp3/codegen.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/meta/module.hpp"
#include "cp3/core/source.hpp"

#include "detail/cache/cache.hpp"
#include "detail/core/commands.hpp"
#include "detail/lsp/lsp_intel_walk.hpp"
#include "detail/pkg/package_json.hpp"
#include "detail/toolchain/pipeline.hpp"
#include "detail/core/util.hpp"
#include "detail/core/worker_module.hpp"
#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/core/ast.hpp"

namespace cp3::cli {

namespace {

// ---------------------------------------------------------------------------
// Per-function optimization report (`cp3 check --report`), cli-side half.
//
// Codegen does not yet publish per-function survival facts (allocations that
// remain heap allocations after escape analysis, retain/release pairs that
// survive, bounds checks that survive), so this report counts source-level
// candidates from the checked ASTs instead: allocation sites (`new`, array
// and object literals), the subset inside a loop in the same function
// (allocation-free-hot-path candidates), index accesses and calls. Nested
// functions are attributed to themselves, never to their enclosing function.
// The producer half (structured survival counts from codegen) is tracked
// separately; when it lands, these columns become exact without a format
// change.
// ---------------------------------------------------------------------------
struct FunctionReportRow {
    std::string name;
    int allocSites = 0;
    int allocInLoop = 0;
    int indexAccesses = 0;
    int calls = 0;
};

bool reportIsFunctionLike(const Node& node) {
    switch (node.kind) {
        case NodeKind::FunctionDeclaration:
        case NodeKind::MethodDeclaration:
        case NodeKind::ConstructorDeclaration:
        case NodeKind::AccessorDeclaration:
        case NodeKind::ArrowFunction:
            return true;
        default:
            return false;
    }
}

bool reportIsLoop(const Node& node) {
    switch (node.kind) {
        case NodeKind::WhileStatement:
        case NodeKind::DoWhileStatement:
        case NodeKind::ForStatement:
        case NodeKind::ForOfStatement:
        case NodeKind::ForInStatement:
            return true;
        default:
            return false;
    }
}

const Node* reportFunctionBody(const Node& node) {
    switch (node.kind) {
        case NodeKind::FunctionDeclaration:
            return static_cast<const FunctionDeclaration&>(node).body.get();
        case NodeKind::MethodDeclaration:
            return static_cast<const MethodDeclaration&>(node).body.get();
        case NodeKind::ConstructorDeclaration:
            return static_cast<const ConstructorDeclaration&>(node).body.get();
        case NodeKind::AccessorDeclaration:
            return static_cast<const AccessorDeclaration&>(node).body.get();
        case NodeKind::ArrowFunction:
            return static_cast<const ArrowFunction&>(node).body.get();
        default:
            return nullptr;
    }
}

std::string reportKeyName(const ExprPtr& key, const char* fallback) {
    if (key && key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*key).name;
    }
    return fallback;
}

std::string reportFunctionName(const Node& node, const SemaResult* sema) {
    if (sema != nullptr) {
        const auto it = sema->functions.find(node.nodeId);
        if (it != sema->functions.end() && !it->second.name.empty()) {
            return it->second.name;
        }
    }
    switch (node.kind) {
        case NodeKind::FunctionDeclaration:
            return static_cast<const FunctionDeclaration&>(node).name;
        case NodeKind::MethodDeclaration:
            return reportKeyName(
                static_cast<const MethodDeclaration&>(node).key, "<method>");
        case NodeKind::AccessorDeclaration:
            return reportKeyName(
                static_cast<const AccessorDeclaration&>(node).key, "<accessor>");
        case NodeKind::ConstructorDeclaration:
            return "<init>";
        case NodeKind::ArrowFunction:
            return "<arrow>";
        default:
            return "<function>";
    }
}

void reportCollectSubtreeIds(const Node* root,
                             std::unordered_set<std::uint32_t>& out) {
    if (root == nullptr) return;
    visitSubtree(root, [&out](const Node& node) { out.insert(node.nodeId); });
}

// Counts one function (or the module pseudo-function when `self` is null and
// `body` is the unit's Program root).
FunctionReportRow reportCountFunction(const Node* self, const Node* body,
                                      const std::string& name) {
    FunctionReportRow row;
    row.name = name;
    if (body == nullptr) return row;
    std::unordered_set<std::uint32_t> nestedIds;
    std::vector<const Node*> nested;
    visitSubtree(body, [&](const Node& node) {
        if (&node != self && reportIsFunctionLike(node)) {
            nested.push_back(&node);
        }
    });
    for (const Node* fn : nested) reportCollectSubtreeIds(fn, nestedIds);
    std::unordered_set<std::uint32_t> loopIds;
    std::vector<const Node*> loops;
    visitSubtree(body, [&](const Node& node) {
        if (!nestedIds.count(node.nodeId) && reportIsLoop(node)) {
            loops.push_back(&node);
        }
    });
    for (const Node* loop : loops) reportCollectSubtreeIds(loop, loopIds);
    visitSubtree(body, [&](const Node& node) {
        if (nestedIds.count(node.nodeId)) return;
        switch (node.kind) {
            case NodeKind::NewExpr:
                ++row.allocSites;
                if (loopIds.count(node.nodeId)) ++row.allocInLoop;
                break;
            case NodeKind::ArrayLiteral:
            case NodeKind::ObjectLiteral:
                ++row.allocSites;
                if (loopIds.count(node.nodeId)) ++row.allocInLoop;
                break;
            case NodeKind::IndexExpr:
                ++row.indexAccesses;
                break;
            case NodeKind::CallExpr:
                ++row.calls;
                break;
            default:
                break;
        }
    });
    return row;
}

void printFunctionReport(const std::vector<CheckedModuleUnit>& units,
                         std::size_t generatedBytes) {
    std::fprintf(stderr,
                 "per-function optimization report (source-level candidates; "
                 "refcount/bounds-check survival not yet produced by "
                 "codegen; generated C++ %zu bytes):\n",
                 generatedBytes);
    int hotWithAlloc = 0;
    for (const CheckedModuleUnit& checked : units) {
        if (checked.unit == nullptr || !checked.unit->ast) continue;
        const Node* program = checked.unit->ast.get();
        std::vector<FunctionReportRow> rows;
        rows.push_back(reportCountFunction(nullptr, program, "<module>"));
        std::vector<const Node*> functions;
        visitSubtree(program, [&](const Node& node) {
            if (reportIsFunctionLike(node)) functions.push_back(&node);
        });
        for (const Node* fn : functions) {
            rows.push_back(reportCountFunction(
                fn, reportFunctionBody(*fn),
                reportFunctionName(*fn, checked.sema)));
        }
        for (const FunctionReportRow& row : rows) {
            std::fprintf(stderr,
                         "  %s (%s): alloc-sites=%d (in-loop=%d) "
                         "index-accesses=%d calls=%d\n",
                         row.name.c_str(), checked.unit->moduleName.c_str(),
                         row.allocSites, row.allocInLoop, row.indexAccesses,
                         row.calls);
            if (row.allocInLoop > 0) ++hotWithAlloc;
        }
    }
    std::fprintf(stderr,
                 "functions with in-loop allocation sites: %d (hoist/pool "
                 "candidates)\n",
                 hotWithAlloc);
}

}  // namespace

int cmdCheck(const CliOptions& opt) {
    SourceManager sm;
    SourceFile* file = nullptr;
    std::string err;
    if (!loadEntrySource(opt.file, sm, file, err)) {
        std::fprintf(stderr, "cp3c: %s\n", err.c_str());
        return kExitUsageError;
    }

    // v0.3.0 §1: the project's package.json selects the type-system mode.
    // An old value or a removed field is a hard error at project load.
    CliOptions effective = opt;
    {
        std::string typeErr;
        if (!validateProjectManifest(findProjectRoot(fs::path(opt.file)), typeErr)) {
            std::fprintf(stderr, "cp3c: %s\n", typeErr.c_str());
            return kExitUsageError;
        }
    }

    CollectingDiagnosticSink sink;
    const std::unique_ptr<ModuleGraph> graph = loadModuleGraph(sm, *file, sink);
    // The native bindings the program imports: sema type-checks the calls
    // against them, codegen lowers them.
    effective.compile.nativeBindings = graph->nativeBindings();
    SemaResult sema;
    CompilationUnit* entry = graph->entry();
    std::unordered_map<std::uint32_t, SemaResult> unitSemas;
    if (entry != nullptr && entry->ast) {
        analyzeProgramGraph(*graph, sema, unitSemas, sink, effective.compile);
    }
    // A `type: package` entry module with no exports fails only at pack time
    // (the packer reports CP3604 for the missing contract after the fact).
    // Surface it at check time so an author sees it on every save. The warning
    // is emitted with the rest of the diagnostics below, through the same
    // render path.
    const bool isPackageProjectEntry =
        entry != nullptr && entry->ast && isPackageProject(findProjectRoot(fs::path(opt.file)));
    const bool packageEntryExports = [&]() {
        if (!isPackageProjectEntry) return true;
        for (const StmtPtr& s : entry->ast->body) {
            if (s && s->kind == NodeKind::ExportDeclaration) return true;
        }
        return false;
    }();
    if (opt.reportCycle) {
        // Cycle decision summary (automatic cycle handling, Stages 0-1):
        //   * cycleCapableClasses - classes that can reach themselves through
        //     strong edges (weak edges excluded, unknown fail-closed).
        //   * cycleEscapeSites - one line per strong field storing an object
        //     of a cycle-capable (or unknown) type.
        //   * unresolved cycles named by the ownership diagnostic.
        const std::unordered_set<std::string> capable(
            sema.cycleCapableClasses.begin(), sema.cycleCapableClasses.end());
        std::unordered_set<std::string> unresolved;
        for (const Diagnostic& d : sink.diagnostics()) {
            if (d.code != diagcode::kTypeMismatch) continue;
            if (!d.message.starts_with("reference cycle ") ||
                d.message.find(" cannot be reclaimed automatically ") == std::string::npos) {
                continue;
            }
            // The cycle path is the only identifier-bearing phrase in this
            // message, so any capable class named in it is unresolved.
            std::string token;
            for (const char ch : d.message) {
                const bool ident =
                    (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                    (ch >= '0' && ch <= '9') || ch == '_';
                if (ident) {
                    token.push_back(ch);
                } else {
                    if (capable.count(token)) unresolved.insert(token);
                    token.clear();
                }
            }
            if (capable.count(token)) unresolved.insert(token);
        }

        const int total = static_cast<int>(sema.cycleCapableClasses.size());
        std::fprintf(stderr, "cycle-capable classes (%d):\n", total);
        int unresolvedCount = 0;
        for (const std::string& c : sema.cycleCapableClasses) {
            if (unresolved.count(c) != 0) {
                ++unresolvedCount;
                std::fprintf(stderr, "  unresolved: %s\n",
                             c.c_str());
            } else {
                std::fprintf(stderr, "  accepted: %s\n",
                             c.c_str());
            }
        }

        std::vector<std::string> sites = sema.cycleEscapeSites;
        std::sort(sites.begin(), sites.end());
        sites.erase(std::unique(sites.begin(), sites.end()), sites.end());
        std::fprintf(stderr, "store/escape sites (%d):\n",
                     static_cast<int>(sites.size()));
        for (const std::string& s : sites) {
            std::fprintf(stderr, "  store/escape: %s\n", s.c_str());
        }

        const double pct = total == 0
                               ? 0.0
                               : 100.0 * unresolvedCount / static_cast<double>(total);
        std::fprintf(stderr, "unresolved cycle share: %d/%d (%.0f%%)\n",
                     unresolvedCount, total, pct);

        // The collector's view (the whole-program reference graph): every
        // cycle-capable strongly connected component with the concrete field
        // path that forms the cycle, and every acyclic class as zero-cost.
        std::fprintf(stderr, "cycle components (%d):\n",
                     static_cast<int>(sema.cycleComponents.size()));
        for (const auto& component : sema.cycleComponents) {
            std::string names;
            for (const std::string& c : component.classes) {
                if (!names.empty()) names += ",";
                names += c;
            }
            std::fprintf(stderr, "  cycle-capable: %s%s\n", names.c_str(),
                         component.hasOpaque ? " (reaches an opaque carrier)"
                                             : "");
            for (const std::string& path : component.paths) {
                std::fprintf(stderr, "    path: %s\n", path.c_str());
            }
        }
        std::fprintf(stderr, "acyclic classes (zero collector cost) (%d):\n",
                     static_cast<int>(sema.acyclicClasses.size()));
        for (const std::string& c : sema.acyclicClasses) {
            std::fprintf(stderr, "  zero-cost: %s\n", c.c_str());
        }
    }

    const RenderOptions ro = makeRenderOptions(effective, file->path);
    if (isPackageProjectEntry && !packageEntryExports) {
        Diagnostic d(diagcode::kPackageNoExports, Severity::Warning,
                     entry->ast->span,
                     "package entry module exports nothing: the package "
                     "produces no public surface. Add an exported "
                     "function/class/type or set 'type': 'application'.");
        CollectingDiagnosticSink packageSink;
        packageSink.report(std::move(d));
        renderDiagnostics(packageSink.diagnostics(), ro, stderr);
        if (packageSink.hasErrors()) return kExitCompileError;
    }
    renderDiagnostics(sink.diagnostics(), ro, stderr);
    if (sink.hasErrors()) {
        return kExitCompileError;
    }
    if (entry == nullptr || !entry->ast) return kExitSuccess;

    const std::filesystem::path entryPath(opt.file);
    const std::string moduleName =
        moduleNameFor(entryPath, findProjectRoot(entryPath));
    CodegenOptions options;
    options.importedEnums = importedEnumsFor(*graph, *entry);
    options.importedClasses = importedClassesFor(*graph, *entry);
options.importedInterfaces = importedInterfacesFor(*graph, *entry);
    options.nativeBindings = effective.compile.nativeBindings;

    // Resolve file Workers before lowering the application. Shared imports
    // must have the same native type in check and build/run.
    const std::vector<WorkerPathSite> sites = collectWorkerPathSites(*graph);
    std::vector<Diagnostic> workerDiagnostics;
    if (!sites.empty()) {
        ResolvedWorkers workers =
            resolveWorkerUnits(sites, entryPath.parent_path(), moduleName, sm,
                               false, effective.compile,
                               isPackageProjectEntry ? nullptr : graph.get());
        workerDiagnostics = std::move(workers.diagnostics);
        options.workers = std::move(workers.sites);
        renderDiagnostics(workerDiagnostics, ro, stderr);
        for (const Diagnostic& d : workerDiagnostics) {
            if (d.severity == Severity::Error ||
                d.severity == Severity::Fatal) {
                return kExitCompileError;
            }
        }
        if (!isPackageProjectEntry) {
            options.sharedWorkerGraph = true;
            effective.compile.nativeBindings = graph->nativeBindings();
            options.nativeBindings = effective.compile.nativeBindings;
            unitSemas.clear();
            CollectingDiagnosticSink graphSink;
            analyzeProgramGraph(*graph, sema, unitSemas, graphSink, effective.compile);
            renderDiagnostics(graphSink.diagnostics(), ro, stderr);
            if (graphSink.hasErrors()) return kExitCompileError;
        }
    }

    // Inline worker form and the main-side send surface. Run the program's
    // codegen without writing output and surface its diagnostics the same way
    // the build does - a broken program must not pass `cp3 check`, and a
    // broken DEPENDENCY must not pass either (a program-level lowering also
    // sees the dependency's field/member reps, which the entry-only call
    // missed).
    CollectingDiagnosticSink cgSink;
    std::vector<CheckedModuleUnit> checkedUnits;
    checkedUnits.reserve(graph->units().size());
    for (CompilationUnit* unit : graph->units()) {
        if (unit == nullptr || !unit->ast || unit->isPrelude) continue;
        if (unit->isEntry) {
            checkedUnits.push_back(CheckedModuleUnit{unit, &sema});
            continue;
        }
        const auto it = unitSemas.find(unit->id);
        if (it == unitSemas.end()) continue;
        checkedUnits.push_back(CheckedModuleUnit{unit, &it->second});
    }
    const GeneratedModule generated = generateProgramModule(
        {*graph, checkedUnits, moduleName, cgSink, false, options});
    const std::vector<Diagnostic> cgDiagnostics = cgSink.diagnostics();
    renderDiagnostics(cgDiagnostics, ro, stderr);
    for (const Diagnostic& d : cgDiagnostics) {
        if (d.severity == Severity::Error || d.severity == Severity::Fatal) {
            return kExitCompileError;
        }
    }
    if (opt.reportCycle) {
        printFunctionReport(checkedUnits,
                            generated.header.size() + generated.source.size());
    }
    return kExitSuccess;
}

}  // namespace cp3::cli
