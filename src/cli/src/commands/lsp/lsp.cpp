// =============================================================================
// src/cli/src/commands/lsp.cpp - `cp3c lsp` command surface (LSP MVP glue).
//
// OWNERSHIP: cli module (src/cli/**) for the command; the protocol server
// itself lives in src/lsp/** (PKG-CONTRACTS sec.2 and sec.5).
//
// The command owns ONE thing: adapting the in-process frontend (the same
// stages `cp3c check` runs, detail/pipeline.hpp) into the transport-neutral
// CheckFn the server calls. In-process reuse was chosen over spawning
// `cp3c check` because it needs no subprocess per keystroke, no re-parsing of
// rendered machine lines, and cannot interleave anything into stdout - the
// stages report through a DiagnosticSink that is never rendered here.
// =============================================================================
#include <exception>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "cp3/core/analysis.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/meta/module.hpp"
#include "cp3/core/source.hpp"

#include "cp3/lsp.hpp"

#include "detail/core/commands.hpp"
#include "detail/lsp/lsp_intel.hpp"
#include "detail/lsp/lsp_intel_docs.hpp"
#include "detail/pkg/package_json.hpp"
#include "detail/toolchain/pipeline.hpp"

namespace cp3::cli {
namespace {

// The compiler reports four severities; LSP has error/warning/information.
int lspSeverity(Severity severity) {
    switch (severity) {
        case Severity::Error:
        case Severity::Fatal:
            return 1;
        case Severity::Warning:
            return 2;
        case Severity::Note:
            return 3;
    }
    return 1;
}

// True when the span sits in the document the client asked about. Diagnostics
// in other files (an imported module, an injected prelude) are outside the MVP
// surface, which publishes a document's own diagnostics only.
bool belongsTo(const SourceSpan& span, const SourceFile& file) {
    return span.file == &file || span.file->canonicalPath == file.canonicalPath;
}

std::vector<lsp::RawDiagnostic> collectDiagnostics(
    const SourceFile& file, const std::vector<Diagnostic>& diagnostics) {
    std::vector<lsp::RawDiagnostic> out;
    out.reserve(diagnostics.size());
    for (const Diagnostic& d : diagnostics) {
        // A span-less diagnostic is whole-program: attach it to the document.
        if (d.span.valid() && !belongsTo(d.span, file)) continue;
        lsp::RawDiagnostic raw;
        raw.code = d.code;
        raw.severity = lspSeverity(d.severity);
        raw.message = d.message;
        // The compiler's advice ("Did you mean 'x'?", "Add `import ...`")
        // travels with the diagnostic: the editor turns it into a quick fix.
        raw.suggestions = d.suggestions;
        // The structured quick fix, when the diagnostic carries one, travels
        // the same way (editorDiagnostics spans are the document's own, so
        // the compiler coordinates need no translation here).
        if (d.edit) {
            raw.edit = lsp::DiagnosticEdit{d.edit->line, d.edit->column,
                                           d.edit->endLine, d.edit->endColumn,
                                           d.edit->newText};
        }
        if (d.span.valid()) {
            const auto begin = file.positionAt(d.span.begin.offset);
            const auto end = file.positionAt(d.span.end.offset);
            raw.line = begin.line;
            raw.column = begin.column;
            raw.endLine = end.line;
            raw.endColumn = end.column;
        }
        out.push_back(std::move(raw));
    }
    return out;
}

// One compile-check of `text` as `path`: the `cp3c check` stages, but the
// diagnostics are handed back as data instead of being rendered.
std::vector<lsp::RawDiagnostic> checkTextOnce(const std::string& path,
                                              const std::string& text) {
    AnalyzedDocument document;
    document.file = document.sources.addFile(path, text);
    if (document.file == nullptr) return {};
    CollectingDiagnosticSink sink;
    document.graph = loadModuleGraph(document.sources, *document.file, sink);
    if (document.graph) document.entry = document.graph->entry();
    CompileOptions compile;
    compile.editorDiagnostics = true;
    std::filesystem::path root;
    if (findPackageRoot(std::filesystem::path(path).parent_path(), root)) {
        std::string typeErr;
        if (!validateProjectManifest(root, typeErr)) {
            std::fprintf(stderr, "cp3c: %s\n", typeErr.c_str());
        }
        // Slice A: seed the entry manifest's categories (the pipeline
        // still overwrites per unit from each unit's own manifest).
        std::string perfErr;
        (void)allowPerfCostForRoot(root, compile.allowPerfCost, perfErr);
    }
    if (document.graph) compile.nativeBindings = document.graph->nativeBindings();
    if (document.entry && document.entry->ast) {
        // The same wiring `cp3c check` applies: analyze every reachable unit
        // in dependency order with the import bindings between units, so the
        // entry gets the import-scoped diagnostics the batch check emits.
        analyzeProgramGraph(*document.graph, document.sema, document.unitSemas, sink, compile);
    }
    auto diagnostics = collectDiagnostics(*document.file, sink.diagnostics());
    appendDeprecatedUses(document, diagnostics);
    return diagnostics;
}

lsp::RawDiagnostic internalError(const std::string& what) {
    lsp::RawDiagnostic raw;
    raw.code = diagcode::kInternalError;
    raw.severity = 1;
    raw.message = "internal error while checking: " + what;
    return raw;
}

// The LSP entry point must never take the server down with an exception.
std::vector<lsp::RawDiagnostic> checkText(const std::string& path,
                                          const std::string& text) {
    try {
        return checkTextOnce(path, text);
    } catch (const std::exception& error) {
        return {internalError(error.what())};
    } catch (...) {
        return {internalError("unknown exception")};
    }
}

}  // namespace

// The LSP command also installs the intel hooks (src/commands/lsp_intel*.cpp):
// the semantic engine behind completion/hover/definition/symbols/signature/
// formatting (M2-LSP-INTEL). `src/format/format.cpp` is shared with `cp3c fmt`
// so the formatter's bytes and the LSP formatting result cannot drift.
int cmdLsp(const CliOptions& opt) {
    (void)opt;  // `lsp` has its own argument surface (validated in cli.cpp)
    return lsp::runStdioServer(&checkText, makeIntelHooks());
}

}  // namespace cp3::cli
