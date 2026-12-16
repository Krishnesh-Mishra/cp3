// =============================================================================
// src/sema/src/detail/docs.h - PRIVATE doc-comment reader.
//
// Declares the doc-comment surface of the sema module: the reader that finds
// the comment documenting a declaration, and the parser that turns its text
// into a `DocComment` (cp3/analysis.hpp).
//
// Everything here is implementation detail: this header lives under
// `src/sema/src/detail/` and is never included by another module (STYLE.md §3).
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "cp3/core/analysis.hpp"
#include "cp3/core/source.hpp"

namespace cp3 {

// The doc comment that documents the declaration starting at `offset` in
// `file`, or an empty comment when there is none.
//
// Two spellings are recognised, both JSDoc-style:
//   * a block comment `/** ... */` that ends on an earlier line than the
//     declaration, with no blank line in between;
//   * a run of `///` lines directly above the declaration.
//
// A doc comment never changes what a program does: this reader only reads.
DocComment readDocComment(const SourceFile& file, std::uint32_t offset);

// The parsed form of a doc comment's text: the free-text description plus the
// `@param <name> <text>` and `@returns` / `@return <text>` tags. Any other
// `@tag` is kept as plain text instead of failing.
DocComment parseDocComment(const std::vector<std::string>& lines);

// One `@allowPerfCost("category")` directive found on a `//`/`///` line:
// the 1-based line it sits on and the category string as written (unknown
// categories are returned as-is so the analyzer can report CP3424).
struct PerfCostDirective {
    std::uint32_t line = 0;
    std::string category;
};

// Scans a source file line by line for performance-acknowledgement
// directives (Slice A): a line whose trimmed start begins with `//`
// (covering `///`) and contains `@allowPerfCost("<category>")`. Like the
// doc reader above this is a raw-text scan; string/template contents that
// happen to start a line with `//` can false-positive, accepted exactly as
// the doc reader accepts its own limits.
std::vector<PerfCostDirective> scanAllowPerfCostDirectives(
    const SourceFile& file);

}  // namespace cp3
