// =============================================================================
// src/lsp/src/detail/lsp_intel.hpp - query providers (wire shape) declarations.
//
// OWNERSHIP: LSP workstream (src/lsp/**). PRIVATE header.
//
// The server owns documents, positions and JSON shapes; the CLI supplies the
// semantic answers through IntelHooks (cp3/lsp.hpp). This unit is the middle
// layer: it converts request positions (0-based line, UTF-16 character) into
// the compiler's byte coordinates, calls the hooks, and packages the answers
// as the exact LSP result objects. Every function is total: an unknown
// document, a missing hook or a throwing hook answers empty, never an error.
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "cp3/lsp.hpp"

#include "detail/lsp_json.hpp"

namespace cp3::lsp {

// One open document, borrowed from the server's store for the duration of a
// request. A document whose URI did not map to a file has an empty path.
struct DocumentView {
    const std::string* uri = nullptr;
    const std::string* path = nullptr;
    const std::string* text = nullptr;
};

// Completion result: { isIncomplete: false, items: [...] }. An unknown
// document answers an empty item list (a well-formed answer, not an error).
Json completionResult(const DocumentView& document, std::uint32_t line,
                      std::uint32_t character, const IntelHooks& intel);

// Hover result: { contents } or null when there is nothing to say.
Json hoverResult(const DocumentView& document, std::uint32_t line,
                 std::uint32_t character, const IntelHooks& intel);

// Definition result: Location[] (possibly empty; std imports answer empty
// instead of a wrong location).
Json definitionResult(const DocumentView& document, std::uint32_t line,
                      std::uint32_t character, const IntelHooks& intel);

// References result: Location[] of every occurrence (includeDeclaration
// controls whether the declaration itself is present); empty when the
// document/hook cannot answer.
Json referencesResult(const DocumentView& document, std::uint32_t line,
                      std::uint32_t character, bool includeDeclaration,
                      const IntelHooks& intel);

// PrepareRename result: { range, placeholder } or null when the position
// is not renamable.
Json prepareRenameResult(const DocumentView& document, std::uint32_t line,
                         std::uint32_t character, const IntelHooks& intel);

// Rename result: WorkspaceEdit { changes: TextEdit[] } with every
// occurrence replaced by `newName`; empty when the position is not renamable.
Json renameResult(const DocumentView& document, std::uint32_t line,
                  std::uint32_t character, const std::string& newName,
                  const IntelHooks& intel);

// PrepareTypeHierarchy result: TypeHierarchyItem[] (empty when the position is
// not on a hierarchy declaration).
Json prepareTypeHierarchyResult(const DocumentView& document, std::uint32_t line,
                               std::uint32_t character, const IntelHooks& intel);

// Supertype/subtype result: TypeHierarchyItem[] for the item passed in
// params.item (empty when the provider declines). `itemLine`/`itemColumn` are
// the 0-based LSP coordinates of the item's range.start; the compiler
// coordinates are recovered from the target file's text.
Json typeHierarchyRelativesResult(const DocumentView& document, std::uint32_t itemLine,
                                  std::uint32_t itemColumn,
                                  const std::string& itemName,
                                  const std::string& itemUri, std::uint32_t itemKind,
                                  const IntelHooks& intel, bool supertypes);

// DocumentSymbol result: DocumentSymbol[].
Json typeHintResult(const DocumentView& document, const IntelHooks& intel,
                    std::uint32_t firstLine, std::uint32_t firstChar,
                    std::uint32_t lastLine, std::uint32_t lastChar);
Json documentSymbolResult(const DocumentView& document, const IntelHooks& intel);

// Call hierarchy: the item at the position, the callers of an item and the
// callees inside it.
Json prepareCallHierarchyResult(const DocumentView& document, std::uint32_t line,
                                std::uint32_t character,
                                const IntelHooks& intel);
Json callHierarchyIncomingResult(const DocumentView& document,
                                 std::uint32_t itemLine,
                                 std::uint32_t itemColumn,
                                 const std::string& itemName,
                                 const std::string& itemUri,
                                 std::uint32_t itemKind,
                                 const IntelHooks& intel);
Json callHierarchyOutgoingResult(const DocumentView& document,
                                 std::uint32_t itemLine,
                                 std::uint32_t itemColumn,
                                 const std::string& itemName,
                                 const std::string& itemUri,
                                 std::uint32_t itemKind,
                                 const IntelHooks& intel);

// SignatureHelp result: { signatures, activeSignature, activeParameter } or
// null when the cursor is not inside an argument list.
Json signatureHelpResult(const DocumentView& document, std::uint32_t line,
                         std::uint32_t character, const IntelHooks& intel);

// Formatting result: a single whole-document TextEdit, or an empty list when
// the document is already formatted (the client then keeps its buffer).
Json formattingResult(const DocumentView& document, const IntelHooks& intel);

// WorkspaceSymbol result: SymbolInformation[] gathered from the open
// documents whose names contain `query` (case-insensitive; empty = all).
Json workspaceSymbolResult(const std::string& query,
                           const std::vector<DocumentView>& documents,
                           const IntelHooks& intel);

// Lightweight declaration scan for workspace-symbol queries across files the
// semantic engine has not opened (regex-free, linear). Positions are reported
// exactly like the outline provider (1-based line, 1-based BYTE column).
std::vector<SymbolEntry> scrapeSymbols(const std::string& text);

// SymbolInformation for one outline entry (the same shape documentSymbol
// uses; exposed so the server can package scraped workspace entries without
// duplicating the position conversions).
Json symbolInformationFor(const std::string& text, const std::string& uri,
                          const SymbolEntry& entry);

// FoldingRange array for `textDocument/foldingRange`, computed from pure
// text: multi-line block comments and template literals, brace pairs that
// open and close on different lines, and runs of >= 3 consecutive import
// lines. Total on any input.
Json foldingRangeResult(const DocumentView& document);

}  // namespace cp3::lsp
