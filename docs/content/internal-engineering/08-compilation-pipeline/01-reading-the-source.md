---
title: "Step 1: Reading the source"
---
**Input:** one `.cp3` text file. **Output:** a structured tree for subsequent stages. **Inspected by:** [`cp3c check`](/cli-and-compiler/01-cli-commands/02-check) (which reports these errors) and [`cp3c fmt`](/cli-and-compiler/01-cli-commands/04-fmt-and-clean) (which refuses to modify a file that fails at this stage). The implementation resides in `src/lexer` and `src/parser`.

## Two passes: lexing and parsing

The compiler performs two passes. The first identifies words; the second determines how the words connect.

**Lexing** (from "lexicon", a dictionary of words) divides the raw text into **tokens**: keywords, names, numbers, strings, and punctuation. Whitespace is largely discarded at this stage, which is why the formatter, which only *lexes*, must never rewrite text that it cannot tokenize.

**Parsing** groups tokens into structure: one token block constitutes a function, another a loop, and a name belongs to a particular call. The result is an **AST** (abstract syntax tree). It is abstract because it retains meaning and omits exact spacing and parentheses that serve only a human reader. The source becomes a flowchart of nested nodes.

```text
console.log("hi");
    │
    ├─ statement: expression statement
    │    └─ call expression
    │         ├─ callee: console.log
    │         └─ argument: "hi"
```

## Failure modes

- An unterminated string or comment (lexing).
- A missing brace, a stray keyword, a `;` in the wrong place (parsing).

Errors at this stage carry a `CP3xxxx` code, the file, and the exact span (line and column) of the offending text. No subsequent stage executes: no modules load, no types are checked, and no files are written. Correct the text and re-run.

This property also makes `cp3c fmt` safe: it lexes first, and if lexing reports errors it refuses to rewrite the file (exit `1`). A formatter that cannot recognize the words must not modify the source.

## Inspection

No command prints the AST. The available evidence is the diagnostics: every lex and parse diagnostic names the file and span, and `--verbose` on `check` renders them with source excerpts and carets. For a parse error, the caret position identifies where parsing failed; examine the surrounding text.

## Source spans

Every token and tree node retains its source span (file, offset, line, column). Later stages attach diagnostics to those spans, which is why a type error discovered at step 3 points to the corresponding line of CP3 source, not to a line of generated C++. The same spans provide line information in generated code for debug builds.
