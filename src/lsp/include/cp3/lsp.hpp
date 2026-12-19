// =============================================================================
// src/lsp/include/cp3/lsp.hpp - the `cp3c lsp` server boundary (LSP MVP).
//
// OWNERSHIP: LSP workstream (src/lsp/**, PKG-CONTRACTS sec.2 and sec.5).
//
// The language server is a subcommand of cp3c.exe (never a second binary) and
// speaks LSP 3.17 over stdio with Content-Length framing, UTF-8. This header
// is the module's public boundary: the CLI supplies a transport-neutral file
// checker; the server owns framing, JSON-RPC, document state and diagnostics
// publishing.
//
// Protocol surface implemented this round (PKG-CONTRACTS sec.2):
//   initialize / initialized, shutdown / exit,
//   textDocument/{didOpen,didChange,didSave,didClose},
//   textDocument/publishDiagnostics.
// The intel round adds the query requests behind IntelHooks: completion, hover,
// definition, documentSymbol, workspaceSymbol, signatureHelp, formatting,
// foldingRange (computed from text, no hook required), references,
// prepareRename, rename, and the type hierarchy (prepareTypeHierarchy,
// supertypes, subtypes).
// =============================================================================
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace cp3::lsp {

// A structured edit attached to a diagnostic (an IDE quick fix), in the
// same compiler coordinates as AdditionalEdit below: 1-based line, 1-based
// BYTE column; start == end is an insertion.
struct DiagnosticEdit {
    std::uint32_t line = 1;
    std::uint32_t column = 1;
    std::uint32_t endLine = 1;
    std::uint32_t endColumn = 1;
    std::string newText;
};

// One compiler diagnostic in a transport-neutral shape.
//
// Positions follow the compiler's own convention (cp3/source.hpp): 1-based
// lines and 1-based BYTE columns. The server converts them into 0-based
// UTF-16 LSP positions when it builds `publishDiagnostics`.
struct RawDiagnostic {
    std::string code;              // stable compiler code ("CP3401"); may be empty
    int severity = 1;              // LSP severity: 1 error, 2 warning, 3 information, 4 hint
    std::uint32_t line = 1;        // 1-based
    std::uint32_t column = 1;      // 1-based, in bytes
    std::uint32_t endLine = 0;     // 1-based; 0 = unknown (advance one column)
    std::uint32_t endColumn = 0;   // 1-based, in bytes; 0 = unknown
    std::string message;           // compiler message text
    // The compiler's own advice ("Did you mean 'x'?", "Add `import ...`").
    // The editor turns them into quick fixes.
    std::vector<std::string> suggestions;
    // Optional machine-applicable fix, published as `data.edit` for clients
    // that turn it into a quick-fix CodeAction; nullopt when absent.
    std::optional<DiagnosticEdit> edit;
    bool deprecated = false;
};

// Compiles `text` as the file at `path` and returns the diagnostics that
// belong to that document.
//
// Called on the server loop thread for every didOpen/didChange/didSave. It
// must not write to stdout, should not throw, and must be fast enough for the
// interactive path: the MVP runs the in-process frontend, which satisfies all
// three. Diagnostics located in other files (imports, injected preludes) are
// not part of the MVP surface and are dropped by the implementation.
using CheckFn = std::function<std::vector<RawDiagnostic>(const std::string& path,
                                                         const std::string& text)>;

// A text edit produced alongside a completion item: the compiler runtime
// fills it with the additional edits an LSP client applies when the item is
// accepted (e.g. inserting `import console from "std/console";`). The range
// is in compiler coordinates: 1-based line, 1-based BYTE column.
struct AdditionalEdit {
    std::uint32_t line = 1;
    std::uint32_t column = 1;
    std::uint32_t endLine = 1;
    std::uint32_t endColumn = 1;
    std::string newText;
};

// One completion candidate, transport-neutral.
struct CompletionCandidate {
    std::string label;         // insert text and filter text
    int kind = 1;              // LSP CompletionItemKind (3 function, 5 field, ...)
    std::string detail;        // type or signature line; may be empty
    std::string documentation; // Markdown documentation; may be empty
    std::string insertText;    // when non-empty and different from `label`
    int insertTextFormat = 1;  // 1 plain text, 2 snippet
    std::vector<AdditionalEdit> additionalEdits; // auto-import inserts; may be empty
    bool deprecated = false;
};

// A hover answer: the signature/type line and the documentation. The server
// wraps the line into a markdown code block and appends the documentation as
// markdown, so the editor formats the description and the parameter list.
struct HoverAnswer {
    std::string contents;       // the signature or type line; may be empty
    std::string documentation;  // the Markdown documentation; may be empty
};

// File URI used by source locations and documentation links.
std::string pathToUri(const std::string& path);

// A jump target in compiler coordinates (1-based line, 1-based BYTE column).
// Positions are relative to `path`, which may differ from the queried file
// (definition reaches local imports).
struct SourceTarget {
    std::string path;
    std::uint32_t line = 1;
    std::uint32_t column = 1;
    std::uint32_t endLine = 1;
    std::uint32_t endColumn = 1;
};

// One type/call hierarchy item, in compiler coordinates (1-based line, 1-based BYTE column).
// `kind` is an LSP SymbolKind (class 5, interface 11, enum 10, variable 13, function 12).
struct HierarchyEntry {
    std::string name;
    int kind = 5;
    std::string detail;
    std::string path;
    std::uint32_t line = 1, column = 1, endLine = 1, endColumn = 1;   // the declaration span
    std::uint32_t nameLine = 1, nameColumn = 1, nameEndLine = 1, nameEndColumn = 1;  // the name span
    // Call hierarchy edges only: the call sites (callee expression spans) this
    // entry covers, in compiler coordinates. The server turns these into the
    // LSP `fromRanges` of an incoming/outgoing call. Empty everywhere else.
    std::vector<SourceTarget> callRanges;
};

// One document-symbol (outline) entry in compiler coordinates.
struct SymbolEntry {
    std::string name;
    int kind = 13;  // LSP SymbolKind (12 function, 5 class, 13 variable, ...)
    std::uint32_t line = 1;
    std::uint32_t column = 1;
    std::uint32_t endLine = 1;
    std::uint32_t endColumn = 1;
};

// The active call's signature at the cursor.
struct SignatureAnswer {
    std::string label;                      // full signature line
    std::vector<std::string> parameters;    // one entry per parameter
    std::string documentation;              // the Markdown documentation
    std::vector<std::string> parameterDocs; // one entry per parameter
    int activeParameter = 0;                // 0-based index
};

// Transport-neutral intelligence queries. The CLI owns the frontend and the
// semantic engine; the server owns positions, documents and JSON shapes.
//
// Positions in and out use the compiler convention (1-based line, 1-based
// BYTE column); the server converts UTF-16 <-> bytes at the boundary. Every
// hook must be total: it returns empty answers for unknown/broken documents
// and never writes to stdout or exits. `readFile` reads a file from disk so
// the server can convert positions in a definition target it has not opened.
struct IntelHooks {
    struct TypeHint {
        std::uint32_t line, column;
        std::string type;
    };
    std::function<std::vector<TypeHint>(const std::string&, const std::string&)> typeHints;
    std::function<std::vector<CompletionCandidate>(
        const std::string& path, const std::string& text, std::uint32_t line,
        std::uint32_t column)> completion;
    std::function<std::optional<HoverAnswer>(
        const std::string& path, const std::string& text, std::uint32_t line,
        std::uint32_t column)> hover;
    std::function<std::vector<SourceTarget>(
        const std::string& path, const std::string& text, std::uint32_t line,
        std::uint32_t column)> definition;
    // References/rename reuse SourceTarget: every occurrence (including the
    // declaration itself) is a plain location; rename replaces the name text
    // in each, prepareRename answers a single location for the name being
    // renamed (placeholder = the current name, derived from the span).
    std::function<std::vector<SourceTarget>(
        const std::string& path, const std::string& text, std::uint32_t line,
        std::uint32_t column, bool includeDeclaration)>
        references;
    std::function<std::optional<SourceTarget>(
        const std::string& path, const std::string& text, std::uint32_t line,
        std::uint32_t column)>
        prepareRename;
    std::function<std::vector<SourceTarget>(
        const std::string& path, const std::string& text, std::uint32_t line,
        std::uint32_t column, const std::string& newName)>
        rename;
    // Prepare / relate a type hierarchy. `supertypes` (textDocument/supertypes) asks for ancestors,
    // otherwise descendants. Returns empty when the position is not on a class/interface/enum/type-alias
    // declaration or a use bound to one.
    std::function<std::vector<HierarchyEntry>(
        const std::string& path, const std::string& text, std::uint32_t line,
        std::uint32_t column)>
        typeHierarchyPrepare;
    std::function<std::vector<HierarchyEntry>(
        const std::string& path, const std::string& text, const HierarchyEntry& entry,
        bool supertypes)>
        typeHierarchyRelatives;
    // Call hierarchy: the callable at the position (prepare), the callers of
    // an item (incoming) and the callees inside it (outgoing). The entries use
    // the hierarchy item shape.
    std::function<std::vector<HierarchyEntry>(
        const std::string& path, const std::string& text, std::uint32_t line,
        std::uint32_t column)>
        callHierarchyPrepare;
    std::function<std::vector<HierarchyEntry>(
        const std::string& path, const std::string& text, const HierarchyEntry& entry)>
        callHierarchyIncoming;
    std::function<std::vector<HierarchyEntry>(
        const std::string& path, const std::string& text, const HierarchyEntry& entry)>
        callHierarchyOutgoing;
    std::function<std::vector<SymbolEntry>(const std::string& path,
                                           const std::string& text)>
        documentSymbols;
    std::function<std::optional<SignatureAnswer>(
        const std::string& path, const std::string& text, std::uint32_t line,
        std::uint32_t column)> signatureHelp;
    std::function<std::optional<std::string>(const std::string& path,
                                             const std::string& text)>
        format;
    std::function<std::optional<std::string>(const std::string& path)> readFile;
};

// Runs the LSP server over stdin/stdout until the client sends `exit`.
//
// Returns the process exit code: 0 after shutdown + exit, 1 for `exit`
// without a prior `shutdown` (LSP 3.17 "exit"), and 2 when the stdio transport
// fails (a malformed header block, a frame over the size cap, or a client
// stream that closed mid-frame - the stream can no longer be trusted, so the
// server stops instead of buffering blindly).
int runStdioServer(const CheckFn& check);

// The intel round: the same server plus the query providers. A hook that is
// null answers empty (the client's capability advertisement omits the
// provider, so this is a safety net, not a mode).
int runStdioServer(const CheckFn& check, const IntelHooks& intel);

}  // namespace cp3::lsp
