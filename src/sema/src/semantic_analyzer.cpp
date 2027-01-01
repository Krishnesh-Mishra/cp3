// =============================================================================
// src/sema/src/semantic_analyzer.cpp - sema entry point + orchestration.
//
// Owns the frozen `SemanticAnalyzer::analyze` boundary (cp3/sema.hpp), the
// `Analyzer` diagnostic helpers (D2 anchoring: column 1 of the offending node's
// begin line), and the top-level `Analyzer::run` pass. Scopes and declarations
// live in scopes.cpp / declarations.cpp, type logic in type_check.cpp, and so
// on (STYLE.md §8).
// =============================================================================
#include "detail/analyzer.h"
#include "detail/parallel_flow.h"

#include <cstdint>
#include <string>
#include <utility>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/sema.hpp"
#include "cp3/diag/suggest.hpp"

namespace cp3 {

// =============================================================================
// Analyzer - diagnostics
// =============================================================================
SourceSpan Analyzer::anchorSpan(const SourceSpan& s) const {
    if (options_.editorDiagnostics || !s.file) return s;
    const std::uint32_t line = s.begin.line;
    if (line == 0) return s;
    const auto& starts = s.file->lineStarts;
    std::uint32_t offset = s.begin.offset;
    if (line - 1 < starts.size()) offset = starts[line - 1];
    SourcePos p;
    p.offset = offset;
    p.line = line;
    p.column = 1;
    return SourceSpan{s.file, p, p};
}

void Analyzer::reportWarning(const char* code, const SourceSpan& span,
                             std::string message) {
    sink_.warning(code, anchorSpan(span), std::move(message));
}

void Analyzer::reportOrSuggest(const char* code, const SourceSpan& span,
                               const BinaryExpr* be, const Type& l,
                               const Type& r, std::string message) {
    std::vector<std::string> hints = mixedMathHints(be, l, r);
    if (!hints.empty()) {
        message += "; ";
        message += hints.front();
        reportSuggestive(code, span, std::move(message), std::move(hints));
        return;
    }
    report(code, span, std::move(message));
}

void Analyzer::report(const char* code, const SourceSpan& span,
                      std::string message) {
    sink_.error(code, anchorSpan(span), std::move(message));
}

void Analyzer::reportAt(const char* code, const SourceSpan& span,
                        std::string message) {
    sink_.error(code, span, std::move(message));
}

void Analyzer::reportSuggestive(const char* code, const SourceSpan& span,
                                std::string message,
                                std::vector<std::string> suggestions,
                                std::optional<DiagnosticEdit> edit) {
    Diagnostic d(code, Severity::Error, anchorSpan(span), std::move(message));
    d.suggestions = std::move(suggestions);
    d.edit = std::move(edit);
    sink_.report(std::move(d));
}

void Analyzer::reportUndefinedName(const SourceSpan& span,
                                   const std::string& name) {
    std::string message = "cannot find name '" + name + "'";
    std::vector<std::string> suggestions;
    if (name == "parseInt" || name == "parseFloat") {
        const std::string parser = name == "parseInt" ? "parseTo<i64>" : "parseTo<f64>";
        suggestions.push_back("Use " + parser + "(text) for checked parsing");
    } else if (name == "Number") {
        suggestions.push_back("Use f64, a checked cast, or parseTo<f64>(text)");
    }
    // `Math` / `console` / ... without their import: hand over the exact
    // statement instead of only naming the problem (works without a TTY).
    const std::string hint = stdImportHint(name);
    if (!hint.empty()) {
        message += "; add `" + hint + "`";
        suggestions.push_back("Add `" + hint + "`");
    }
    const std::vector<std::string> ranked = suggestNames(name, visibleNames());
    if (!ranked.empty()) {
        message += "; did you mean '" + ranked.front() + "'?";
        suggestions.push_back(didYouMeanPhrase(ranked));
    }
    reportSuggestive(diagcode::kUndefinedIdentifier, span, std::move(message),
                     std::move(suggestions));
}

void Analyzer::reportMemberMiss(const std::string& receiver,
                                const std::string& prop, const SourceSpan& span,
                                const std::vector<std::string>& candidates) {
    std::string message = receiver + " has no member '" + prop + "'";
    std::vector<std::string> suggestions;
    const std::vector<std::string> ranked = suggestNames(prop, candidates);
    if (!ranked.empty()) {
        message += "; did you mean '" + ranked.front() + "'?";
        suggestions.push_back(didYouMeanPhrase(ranked));
    }
    reportSuggestive(diagcode::kMemberNotFound, span, std::move(message),
                     std::move(suggestions));
}

// =============================================================================
// Analyzer - top-level orchestration
// =============================================================================
void Analyzer::run(Program& program) {
    docComments_ = &program.docComments;
    pushScope();
    declareBuiltins();
    pushScope();
    // The native bindings this unit imports are known before the statements
    // are checked, so a call may appear before its import statement.
    collectNativeAliases(program);
    registerStdImportTypes(program);
    preRegisterImportTypes();
    checkStmts(program.body);
    popScope();
    popScope();
    // The whole-program reference graph behind the automatic cycle
    // collector: it publishes the side tables and the component list
    // (consumed by the step-4 diagnostic gate in computeCycleCapable).
    computeCycleComponents();
    computeCycleCapable();
    checkInterfaceConformance();
    checkUnusedImports(program);
    // v0.4.0 silent proof side tables. These read only the finished AST
    // and the side tables above, and report no diagnostics, so observable
    // behaviour (diagnostic codes, spans, ordering) is unchanged; codegen
    // consumers decide whether to act on the proofs.
    computeFunctionEffects(program);
    bool importedPool = false;
    if (imports_) {
        for (const auto& [name, binding] : *imports_) {
            if (binding.type.name == "$poolHandle") {
                importedPool = true;
                break;
            }
        }
    }
    if (importedPool || !parallelChecked_.empty() || usedNames_.count("Worker") ||
        usedNames_.count("WorkerPool") || usedNames_.count("Thread")) {
        parallel_detail::checkFlow(program, out_, [this](const char* code,
                const SourceSpan& span, std::string message, std::string hint,
                std::optional<DiagnosticEdit> edit) {
            reportSuggestive(code, span, std::move(message), {std::move(hint)}, std::move(edit));
        });
    }
    computeStaticInitializers(program);
    computeDevirtualizedCalls(program);
    // Slice A: unknown @allowPerfCost directive categories in this unit's
    // own file are CP3424 even when no hetero union was gated.
    if (program.span.valid() && program.span.file != nullptr) {
        reportUnknownPerfDirectives(*program.span.file);
    }
}

// =============================================================================
// SemanticAnalyzer entry points (frozen boundary)
// =============================================================================
bool SemanticAnalyzer::analyze(Program& program, SemaResult& out) {
    out.clear();
    Analyzer analyzer(sink_, out, options_, imports_);
    analyzer.run(program);
    out.ok = !sink_.hasErrors();
    return out.ok;
}

bool SemanticAnalyzer::analyze(Program& program) {
    SemaResult discarded;
    return analyze(program, discarded);
}

}  // namespace cp3
