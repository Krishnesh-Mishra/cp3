---
title: Format and clean
---
Two maintenance commands are described. `fmt` formats the *text* of one source file in place. `clean` removes the *build folder* contents so that the next build starts from a clean state. `fmt` edits source code (whitespace only); `clean` deletes compiler output and never edits source code.

## Examples

```sh
cp3c fmt src/index.cp3
cp3c clean
cp3c clean --all
cp3c clean --verbose
```

## `fmt`: the conservative formatter

**Formatting** means adjusting spacing to align code. `cp3c fmt <file.cp3>` takes exactly one file. The command requires a `.cp3` path; without one it prints `fmt needs a .cp3 file` and exits `2`.

`fmt` performs only the following operations:

1. Normalizes line endings.
2. Strips trailing whitespace at line ends.
3. Ensures the file ends with exactly one newline.
4. Re-indents code lines by brace depth — two spaces per `{` level.

It never reflows code (long lines remain long), never rewrites tokens, and never changes a non-whitespace character. It therefore cannot change program meaning. The same formatter implements the editor format-on-save feature (see [Editor, LSP, and DAP](./08-editor-lsp-and-dap.md)).

If the file contains lexical errors, `fmt` prints the diagnostics and **refuses to rewrite the file**, exiting `1`. Correct the syntax first, then format.

On success it prints `formatted <file>` to standard error (or, with `--verbose`, `<file> already formatted` when nothing changed) and exits `0`. If the file cannot be read, exit `2`; if it cannot be written, exit `1`.

```text
cp3c: formatted src/index.cp3
```

Common pitfall: expecting `fmt` to correct errors or apply an extensive style guide. It is deliberately zero-configuration and minimal; it formats whitespace and does not rewrite code. There is no `--check` mode flag and no directory mode; run it on one file at a time.

## `clean`: emptying the build folder

`cp3c clean` removes, under the **current directory's** `.cp3/` folder:

- `.cp3/build/` — generated C++;
- `.cp3/cache/` — compiled objects and the build manifest;
- `.cp3/out/` — the linked executable (or a packed `.cp3pak`).

It deliberately **keeps** `.cp3/native/` (native SDK bindings), because regenerating those bindings can be expensive and they originate from an external SDK.

`cp3c clean --all` additionally removes:

- `.cp3/packages/` — installed packages;
- `.cp3/native/` — native bindings;
- `.cp3/lock.json` — the lockfile recording what was installed.

Each removed path is reported on standard error (`removed <path>`). With `--verbose`, paths that do not exist are reported as "nothing to remove". Exit is `0` on success.

| Situation | Use |
| --- | --- |
| "Something looks stale; rebuild from scratch" | `cp3c clean` |
| "Also forget installed packages and bindings" | `cp3c clean --all` |
| "Format source text" | `cp3c fmt <file>` (not `clean`) |

## Common pitfalls

- **Running `clean` in the wrong directory.** It operates on `./.cp3/` in the current directory only and does not search parent directories for a project. Run it from the project root.
- **Unexpected scope of `--all`.** Plain `clean` never touches `.cp3/link/` (linked-package caches are removed by `cp3 unlink`; see [Packages and .cp3pak](../12-packages.md)). `--all` removes all build storage, including the lockfile.
- **Confusing the two clean operations.** `clean` here deletes outputs of the current project. It has no relation to rebuilding the CP3 compiler itself, which uses CMake (see the [overview](../00-overview.md)).

## Retention of native bindings by plain `clean`

Native bindings are generated from third-party SDK headers by `cp3c native-install`. Regenerating them requires time, the SDK, and its header parser. Because they describe an external interface rather than result from project code, a routine clean leaves them unchanged. Use `--all` only when regeneration of the bindings is intended.
