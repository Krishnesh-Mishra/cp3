---
title: Diagnostics and generated help
---
A **diagnostic** is a compiler error message consisting of a stable code, a statement of the problem, the exact location in the source file, and often notes and suggestions. This lesson describes how to interpret a diagnostic correctly. The first diagnostic normally identifies the underlying problem; subsequent diagnostics usually report consequences.

## Examples

```sh
cp3c check src/index.cp3
cp3c build src/index.cp3
cp3c docs
```

Introduce a minor error deliberately, run `check`, and interpret the output using this lesson.

## Structure of a diagnostic

Every diagnostic printed by the CLI has up to four components. Read them in order:

1. **The machine line** — always printed, even to a pipe: the code (for example `CP3411`), severity, file and span, and message. This line is the interface on which tools and test suites rely.
2. **The formatted block** — on an interactive terminal, or with `--verbose`: the source line with carets (`^^^^`) under the exact span. The environment variable `NO_COLOR` disables colour while retaining the formatted layout.
3. **Notes** — related facts, often naming the declaration that conflicts with the current use. A note is substantive; it forms part of the explanation.
4. **Suggestions** — specific corrective actions, such as the exact import line to add when a standard-module name is used without its import.

After error/fatal diagnostics the compiler also prints a `help: file:` line (see below). Warnings print too, but a `check` or build fails (exit `1`) only on error/fatal severity.

## Diagnostic priority

**Begin with the earliest diagnostic. Correct that diagnostic. Re-run.** Compilers continue after an error to identify further problems in the same pass, so later messages often describe consequences rather than causes. A single correction commonly removes numerous subsequent errors.

**Rely on the span.** The location is a `.cp3` file and line, and is more informative than any generated-C++ line. If the message names a missing member, compare the spelling with the module guide page: CP3 standard modules have closed, documented surfaces, and a similar API from Node or the browser is not automatically included.

## Diagnostic codes

Codes such as `CP3401`, `CP3411`, or `CP3906` are stable labels for *categories* of problem. They support searching, citation in defect reports, and comparison of behaviour across versions. A code alone does not indicate the required change; the message, notes, and surrounding types provide that information.

Two codes from the two-type-modes release (v0.3.0), as examples of new checking strictness:

| Code | Kind | Meaning |
| --- | --- | --- |
| `CP3809` | error | A condition is not boolean — applies to `if`/`while`/`do-while`/`for`/ternary tests in **both** modes (banned JavaScript-style truthiness). |
| `CP3411` | error | An implicit numeric conversion in native mode (mixed widths or kinds). The message names both types and suggests the explicit conversion `parseTo<T>(x)`. |

The per-code reference lives under [Error codes](../api-reference/error-codes/00-overview.md).

## The generated help page

For each error/fatal diagnostic, the compiler writes a small local HTML page to the system temporary directory and prints its `file:` address:

```text
help: file:///C:/Users/you/AppData/Local/Temp/cp3-diagnostic-CP3411-123456789.html
```

The page contains the code and message, the source excerpt with a caret, the notes and suggestions, and up to three guide sections ranked by textual similarity between the diagnostic and each guide section. The page states explicitly that the ranking measures *word overlap*, is not a probability, and that the compiler message remains authoritative for the required change.

Treat the page as an aid to interpretation, not as a determination. If no page is produced (for example, if the temporary directory is unavailable), the terminal output is complete.

## Documentation server

```sh
cp3c docs
```

This serves the documentation embedded in the compiler on loopback, port `4173` by default (`--port 0` selects a free port). Full details are given in [Docs, version, and help](./01-cli-commands/09-docs-version-help.md). The generated help page provides per-diagnostic access to the same material.

## CP3 errors versus native failures

| Output clue | Stage | Meaning |
| --- | --- | --- |
| `CP3xxxx` code and span | Read / load / check | CP3 rejected the source or an imported interface. The binary was never built. |
| Generated `.cpp` with a C++ diagnostic | Native compile | Compiler/runtime/toolchain issue, or a code-generation bug — report it. |
| `undefined symbol` / missing library | Link | A native dependency is missing or misconfigured. Check the toolchain. |
| Stack trace or thrown value after launch | Execution | The built program failed at runtime. It is a program bug until proven otherwise. |

Note the limit of `cp3c check`: it covers the front-end stages plus an internal rehearsal of code generation. A successful result proves nothing about C++ compilation, linking, or execution. It nevertheless provides a rapid initial verification and should be used routinely.

## Defect reporting requirements

Include all of the following items; omission is the principal cause of delayed resolution:

- a minimal CP3 source reproducer (the smallest file that reproduces the failure);
- the exact compiler version (`cp3c version`) and operating system;
- the full diagnostic output, earliest first;
- the project `typeSystem` (`"typescript"` or `"native"`) and the exact command executed;
- the failing stage (reading, loading, checking, native compile, link, run).
- For code-generation or performance issues: the generated C++ from the same build (use `--show-runtime`), the toolchain choice (`cp3c toolchain current`), the profile and flags, and measurement details.

A screenshot of a timing graph is not sufficient.

## Machine and formatted renderings

The machine line and the formatted block are two renderings of the same diagnostic: the first for tools (stable and searchable), the second for human readers (excerpts, carets, and colour on a terminal unless `NO_COLOR` is set). Notes always receive their own machine line; formatted rendering is added when output is a terminal or `--verbose` was supplied. Scripts that process diagnostics must match on the machine line code and span, never on formatted text, which may change between versions.
