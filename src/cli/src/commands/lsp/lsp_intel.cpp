// =============================================================================
// src/cli/src/commands/lsp_intel.cpp - the semantic engine's plumbing.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/lsp_intel.hpp.
//
// This unit owns the parts every query shares: running the document through
// the check stages (loadModuleGraph + analyzeProgram) and the position/span
// helpers. The AST walk lives in lsp_intel_walk.cpp; the query answers live in
// the sibling units (lsp_intel_query / lsp_intel_define / lsp_intel_*) and
// the factory at the bottom assembles them into the IntelHooks the server
// consumes, with one try/catch per hook so a broken document can never take
// the server down.
// =============================================================================
#include "detail/lsp/lsp_intel.hpp"

#include <cstddef>
#include <cstdint>
#include <cctype>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "cp3/core/analysis.hpp"
#include "cp3/core/ast.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "cp3/lexer.hpp"
#include "cp3/lsp.hpp"
#include "cp3/meta/module.hpp"
#include "cp3/core/source.hpp"

#include "detail/editor/format.hpp"
#include "detail/pkg/package_json.hpp"
#include "detail/toolchain/pipeline.hpp"
#include "detail/core/util.hpp"

namespace cp3::cli {
namespace {

bool beforePos(std::uint32_t line, std::uint32_t column, const SourcePos& pos) {
    if (line != pos.line) return line < pos.line;
    return column < pos.column;
}

}  // namespace

bool belongsToEntry(const SourceSpan& span, const SourceFile& file) {
    // A span-less diagnostic is whole-program: keep it.
    if (!span.valid()) return true;
    if (span.file == &file) return true;
    return span.file->canonicalPath == file.canonicalPath;
}

std::unique_ptr<AnalyzedDocument> analyzeDocument(const std::string& path,
                                                  const std::string& text) {
    auto document = std::make_unique<AnalyzedDocument>();
    document->file = document->sources.addFile(path, text);
    if (document->file == nullptr) return document;
    CollectingDiagnosticSink sink;
    document->graph = loadModuleGraph(document->sources, *document->file, sink);
    if (document->graph != nullptr) {
        document->entry = document->graph->entry();
        if (document->entry != nullptr && document->entry->ast != nullptr) {
            CompileOptions compile;
            std::filesystem::path root;
            if (findPackageRoot(std::filesystem::path(path).parent_path(),
                                root)) {
                std::string typeErr;
                if (!validateProjectManifest(root, typeErr)) {
                    std::fprintf(stderr, "cp3c: %s\n", typeErr.c_str());
                }
            }
            compile.nativeBindings = document->graph->nativeBindings();
            // The same wiring `cp3c check` applies: analyze every reachable
            // unit in dependency order, with the import bindings between
            // units, so import-scoped diagnostics (unused imports) fire in
            // the entry exactly like the batch check.
            analyzeProgramGraph(*document->graph, document->sema,
                                document->unitSemas, sink, compile);
        }
    }
    // Diagnostics for other files (an imported module, an injected prelude)
    // are outside this document's answer; the server publishes its own
    // diagnostics only.
    std::vector<Diagnostic> diagnostics;
    diagnostics.reserve(sink.diagnostics().size());
    for (const Diagnostic& diagnostic : sink.diagnostics()) {
        if (belongsToEntry(diagnostic.span, *document->file)) {
            diagnostics.push_back(diagnostic);
        }
    }
    document->diagnostics = std::move(diagnostics);
    return document;
}

std::uint32_t offsetOf(const SourceFile& file, std::uint32_t line,
                       std::uint32_t column) {
    const std::uint32_t size = static_cast<std::uint32_t>(file.text.size());
    if (line == 0 || line > file.lineStarts.size()) return size;
    const std::uint32_t start = file.lineStarts[line - 1];
    const std::uint32_t lineEnd = line < file.lineStarts.size()
                                      ? file.lineStarts[line]
                                      : size;
    const std::uint32_t want = column > 0 ? column - 1 : 0;
    const std::uint32_t offset = start + want;
    return offset > lineEnd ? lineEnd : offset;
}

bool spanContains(const SourceSpan& span, const SourceFile& file,
                  std::uint32_t line, std::uint32_t column) {
    if (!span.valid() || span.file != &file) return false;
    if (beforePos(line, column, span.begin)) return false;
    return beforePos(line, column, span.end);
}

const Node* innermostNodeAt(const Program& program, const SourceFile& file,
                            std::uint32_t line, std::uint32_t column) {
    const Node* best = nullptr;
    std::uint32_t bestLength = 0;
    forEachNode(program, [&](const Node& node) {
        if (!spanContains(node.span, file, line, column)) return;
        const std::uint32_t length = node.span.length();
        if (best == nullptr || length < bestLength) {
            best = &node;
            bestLength = length;
        }
    });
    return best;
}

bool analysisReady(const AnalyzedDocument& document) {
    return document.file != nullptr && document.entry != nullptr &&
           document.entry->ast != nullptr;
}

bool isPlaceholderType(const Type& type) {
    if (type.isUnknown() || type.isError()) return true;
    return type.kind == TypeKind::Object && !type.name.empty() &&
           type.name.front() == '$';
}

const SymbolInfo* nearestSymbolAt(const SemaResult& sema, const std::string& name,
                                  const SourceFile& file, std::uint32_t offset) {
    const SymbolInfo* best = nullptr;
    for (const auto& entry : sema.symbols) {
        const SymbolInfo& symbol = entry.second;
        if (symbol.name != name) continue;
        if (!symbol.span.valid() || symbol.span.file != &file) continue;
        if (symbol.span.begin.offset > offset) continue;
        if (best == nullptr || symbol.span.begin.offset > best->span.begin.offset) {
            best = &symbol;
        }
    }
    return best;
}

SourceSpan nameSpanIn(const SourceSpan& span, const std::string& name) {
    if (!span.valid() || name.empty()) return span;
    const std::string_view text = span.file->slice(span);
    // The first occurrence of `name` as a whole word: a declaration whose
    // statement starts with the same letters the name does (`function f`)
    // must not carve its keyword's `f`. Mirrors memberCarveName
    // (lsp_intel_members.cpp) for in-span carves.
    const auto isIdentByte = [](unsigned char c) {
        return std::isalnum(c) != 0 || c == '_' || c == '$';
    };
    std::size_t at = 0;
    for (;;) {
        at = text.find(name, at);
        if (at == std::string_view::npos) return span;
        const std::size_t end = at + name.size();
        const bool leftOk = at == 0 ||
            !isIdentByte(static_cast<unsigned char>(text[at - 1]));
        const bool rightOk = end >= text.size() ||
            !isIdentByte(static_cast<unsigned char>(text[end]));
        if (leftOk && rightOk) {
            const std::uint32_t begin =
                span.begin.offset + static_cast<std::uint32_t>(at);
            SourceSpan found;
            found.file = span.file;
            found.begin = span.file->positionAt(begin);
            found.end = span.file->positionAt(
                begin + static_cast<std::uint32_t>(name.size()));
            return found;
        }
        at = end;
    }
}

std::string keyName(const Expr* key) {
    if (key == nullptr) return std::string();
    if (key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*key).name;
    }
    if (key->kind == NodeKind::StringLiteral) {
        return static_cast<const StringLiteral&>(*key).value;
    }
    return std::string();
}

std::optional<std::string> formatAt(const std::string& path,
                                    const std::string& text) {
    // Mirror `cmdFmt` exactly: lexical problems are refused, never rewritten.
    SourceManager sources;
    SourceFile* file = sources.addFile(path, text);
    if (file == nullptr) return std::nullopt;
    CollectingDiagnosticSink sink;
    Lexer lexer(*file, sink);
    (void)lexer.lex();
    if (sink.hasErrors()) return std::nullopt;
    return formatDocumentText(text);
}

std::optional<std::string> readFileAt(const std::string& path) {
    std::string text;
    if (!readTextFile(fs::path(path), text)) return std::nullopt;
    return text;
}

lsp::IntelHooks makeIntelHooks() {
    lsp::IntelHooks hooks;
    hooks.typeHints = [](const std::string& path, const std::string& text) {
        std::vector<lsp::IntelHooks::TypeHint> result;
        const auto doc = analyzeDocument(path, text);
        if (!doc->entry || !doc->entry->ast) return result;
        // Match declaration offsets, not names: shadowed locals can have different widths.
        std::unordered_map<std::uint32_t, const SymbolInfo*> declarations;
        for (const auto& [key, symbol] : doc->sema.symbols) {
            if (symbol.span.file != doc->file || !symbol.span.valid() ||
                symbol.isFunction || isPlaceholderType(symbol.type)) continue;
            declarations.emplace(nameSpanIn(symbol.span, symbol.name).begin.offset, &symbol);
        }
        forEachNode(*doc->entry->ast, [&](const Node& node) {
            if (node.kind != NodeKind::VariableDeclarator) return;
            const auto& d = static_cast<const VariableDeclarator&>(node);
            if (d.type || !d.init || !d.id || d.id->kind != NodeKind::Identifier) return;
            const auto& id = static_cast<const Identifier&>(*d.id);
            const auto it = declarations.find(id.span.begin.offset);
            if (it == declarations.end() || it->second->name != id.name) return;
            const std::string type = describe(it->second->type);
            if (type.empty() || type.size() > 48 || type.find('\n') != std::string::npos) return;
            result.push_back({id.span.end.line, id.span.end.column, type});
        });
        return result;
    };
    hooks.completion = [](const std::string& path, const std::string& text,
                          std::uint32_t line, std::uint32_t column) {
        try {
            return completeAt(path, text, line, column);
        } catch (...) {
            return std::vector<lsp::CompletionCandidate>();
        }
    };
    hooks.hover = [](const std::string& path, const std::string& text,
                     std::uint32_t line, std::uint32_t column) {
        try {
            return hoverAt(path, text, line, column);
        } catch (...) {
            return std::optional<lsp::HoverAnswer>();
        }
    };
    hooks.definition = [](const std::string& path, const std::string& text,
                          std::uint32_t line, std::uint32_t column) {
        try {
            return definitionAt(path, text, line, column);
        } catch (...) {
            return std::vector<lsp::SourceTarget>();
        }
    };
    hooks.references = [](const std::string& path, const std::string& text,
                          std::uint32_t line, std::uint32_t column,
                          bool includeDeclaration) {
        try {
            return referencesAt(path, text, line, column, includeDeclaration);
        } catch (...) {
            return std::vector<lsp::SourceTarget>();
        }
    };
    hooks.prepareRename = [](const std::string& path, const std::string& text,
                             std::uint32_t line, std::uint32_t column) {
        try {
            return prepareRenameAt(path, text, line, column);
        } catch (...) {
            return std::optional<lsp::SourceTarget>();
        }
    };
    hooks.rename = [](const std::string& path, const std::string& text,
                      std::uint32_t line, std::uint32_t column,
                      const std::string& newName) {
        try {
            return renameAt(path, text, line, column, newName);
        } catch (...) {
            return std::vector<lsp::SourceTarget>();
        }
    };
    hooks.typeHierarchyPrepare = [](const std::string& path,
                                    const std::string& text, std::uint32_t line,
                                    std::uint32_t column) {
        try {
            return typeHierarchyPrepareAt(path, text, line, column);
        } catch (...) {
            return std::vector<lsp::HierarchyEntry>();
        }
    };
    hooks.typeHierarchyRelatives = [](const std::string& path,
                                      const std::string& text,
                                      const lsp::HierarchyEntry& entry,
                                      bool supertypes) {
        try {
            return typeHierarchyRelativesAt(path, text, entry, supertypes);
        } catch (...) {
            return std::vector<lsp::HierarchyEntry>();
        }
    };
    hooks.callHierarchyPrepare = [](const std::string& path,
                                    const std::string& text, std::uint32_t line,
                                    std::uint32_t column) {
        try {
            return callHierarchyPrepareAt(path, text, line, column);
        } catch (...) {
            return std::vector<lsp::HierarchyEntry>();
        }
    };
    hooks.callHierarchyIncoming = [](const std::string& path,
                                     const std::string& text,
                                     const lsp::HierarchyEntry& entry) {
        try {
            return callHierarchyIncomingAt(path, text, entry);
        } catch (...) {
            return std::vector<lsp::HierarchyEntry>();
        }
    };
    hooks.callHierarchyOutgoing = [](const std::string& path,
                                     const std::string& text,
                                     const lsp::HierarchyEntry& entry) {
        try {
            return callHierarchyOutgoingAt(path, text, entry);
        } catch (...) {
            return std::vector<lsp::HierarchyEntry>();
        }
    };
    hooks.documentSymbols = [](const std::string& path,
                               const std::string& text) {
        try {
            return symbolsAt(path, text);
        } catch (...) {
            return std::vector<lsp::SymbolEntry>();
        }
    };
    hooks.signatureHelp = [](const std::string& path, const std::string& text,
                             std::uint32_t line, std::uint32_t column) {
        try {
            return signatureAt(path, text, line, column);
        } catch (...) {
            return std::optional<lsp::SignatureAnswer>();
        }
    };
    hooks.format = [](const std::string& path, const std::string& text) {
        try {
            return formatAt(path, text);
        } catch (...) {
            return std::optional<std::string>();
        }
    };
    hooks.readFile = [](const std::string& path) {
        try {
            return readFileAt(path);
        } catch (...) {
            return std::optional<std::string>();
        }
    };
    return hooks;
}

}  // namespace cp3::cli
