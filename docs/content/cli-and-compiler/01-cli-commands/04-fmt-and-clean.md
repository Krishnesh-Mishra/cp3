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

## What `--all` removes

Check for `lock.json` **in the current directory** before using `--all`. A file named `.cp3/lock.json` holds local link information and serves a different purpose.

| Project state | Additional paths removed by `cp3c clean --all` |
| --- | --- |
| Root `lock.json` present | `.cp3/packages/reference/` |
| Root `lock.json` absent | `.cp3/packages/`, `.cp3/native/` and `.cp3/lock.json` |

In a locked project, embedded dependencies and native SDK snapshots remain in place. After removing the referenced packages, run `cp3c install` to restore them. Downloading a private release requires repository access.

Use plain `cp3c clean` to investigate a stale build. Before removing any package or native directory, verify that you have the original inputs or a committed copy. A local snapshot can be the only available copy of a dependency.

[Project restoration](../../package-management/01-using-packages/06-lockfile-and-restore.md) explains which files a checkout needs.
