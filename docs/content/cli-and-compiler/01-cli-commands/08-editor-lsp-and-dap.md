---
title: Editor, LSP, and DAP
---
Three commands provide editor integration. **LSP** (Language Server Protocol) is the standard protocol editors use for completions, go-to-definition, and inline diagnostics. **DAP** (Debug Adapter Protocol) is the corresponding standard protocol for debugging. The **editor-plugin** command installs the editor extension that provides that integration.

`lsp` and `dap` are normally launched by the editor. This lesson describes the arguments each command accepts, for manual invocation and for misconfigured editors.

The language server also reads [documentation comments](/language/01-language-basics/02a-documentation-comments) for hover text, completions and signature help.

## Concurrency in VS Code

In a CP3 file, complete `parallel` or `syncParallel` to insert a named import
from `std/concurrency`. Both receivers offer `run`, `map`, `for` and `reduce`.
Only `parallel` offers `isIdle` and `whenIdle`. A pool lists job controls on
`pool.` and counters on `pool.info.`.

For a complete starting point, insert one of these snippets into a new file.

| Prefix | Inserted code |
| --- | --- |
| `parrun` | Await two independent jobs and unpack their typed tuple |
| `syncparmap` | Transform an existing array and wait for completion |
| `workerreq` | Answer a typed request and close the worker |
| `workerpool` | Submit a job to a pool backed by `./task.cp3` |
| `poolthread` | Define the matching entry in `task.cp3` |

If a task can reach the end of its scope without being awaited, the editor
reports [CP3923](/api-reference/error-codes/90-concurrency/cp3923.md).
Use **Quick Fix** on a standalone job to add `await`. For a single callback
statement, the editor can wrap a write in `if (parallel.isIdle(values))`
or a reply in `if (!request.settled)`. The idle check skips the write while
the array is busy. Use `await parallel.whenIdle(values)` when the write must
eventually happen.

See [concurrency](/standard-library/25-concurrency/index.md) for the rules
on captured values and request lifetimes.

## Examples

```sh
cp3c lsp
cp3c lsp --stdio
cp3c dap
cp3c dap --stdio
cp3c editor-plugin
cp3c editor-plugin status
cp3c editor-plugin install --editor code
cp3c editor-plugin path
cp3c editor-plugin export --out ./cp3.vsix
```

## `lsp` and `dap` arguments

Both commands speak over standard input/output (**stdio**: the editor writes requests to the process's input, reads answers from its output). Each accepts exactly one optional token, `--stdio`; the transport is stdio with or without it. Anything else is a usage error:

```text
cp3c lsp --wat
cp3c: unknown option '--wat'
usage: cp3c lsp [--stdio]
```

Exit `2` in that case. There are no other flags — no `--port`, no `--verbose`. These commands **never run `config/scripts.json` scripts or hooks**: an editor-spawned server must not execute project code while opening a file.

`dap` likewise takes only `--stdio`; it builds with debug information for the debugging session.

Common pitfall: running `cp3c lsp` in a terminal and observing no output. No output is expected; the process waits for protocol messages on standard input. Press Ctrl+C to stop it. To obtain language features, install the extension (below) and run the server from the editor.

## `editor-plugin`: actions

`cp3c editor-plugin` (alias `cp3c editor-plugins`) manages the bundled editor extension (a **VSIX** file — the standard extension package for VS Code-family editors). With no action word it opens an interactive wizard on a terminal, or reports status when input is not a terminal. The five actions:

| Action | Job |
| --- | --- |
| `status` (default) | List detected editors and whether the CP3 extension is installed in each. |
| `install` | Install the bundled VSIX into the chosen editor(s) — only when needed. |
| `uninstall` | Remove the CP3 extension from the chosen editor(s). |
| `export` | Copy the bundled VSIX to `--out` for sideloading (installing by hand). |
| `path` | Print the bundled VSIX path. |

## `editor-plugin` flags

| Flag | Default | Meaning |
| --- | --- | --- |
| `--editor <id\|path>` | auto-detect | One editor: `code`, `code-insiders`, `cursor`, `antigravity`, `codium`, `all`, or a custom editor CLI path. |
| `--vsix <path>` | bundled VSIX | Install this specific VSIX instead. **Only valid with `install`.** |
| `--extensions-dir <dir>` | detected | Override the extensions folder for status/install checks. Needs **exactly one** editor (not `all`, not unset), and only with `status`, `install`, or `uninstall`. |
| `--out <file\|dir>` | — | Export destination. **Only valid with `export`.** |
| `--force` | off | Reinstall even if current, allow downgrade, or overwrite an export. |
| `--yes`, `-y` | off | Skip the confirmation prompt used when `--editor all` targets multiple editors. |
| `--dry-run` | off | Print the editor command that *would* run; run nothing. **Only valid with `install` or `uninstall`.** |
| `--interactive` | off | Force the wizard even when stdin is not a terminal. |
| `--json` | off | Stable machine-readable report on stdout. |

Conflicts are usage errors (exit `2`) with a specific message, for example `--out is only valid with export`. Unknown actions also exit `2` after printing usage.

## Output and exit behaviour

- Human output goes to stdout (status tables, wizard text); `--json` replaces it with a stable JSON report whose `result` is `ok` on success.
- Exit `0` on success, `2` on usage problems (conflicts, missing values, extra positional words). Installation failures that reach the editor CLI are reported as action failures with the editor's own error text.

## Common pitfalls

- **Typing `cp3c lsp --help`.** These two commands accept only `--stdio`; help flags are usage errors. Use `cp3c help` for usage information.
- **Expecting `editor-plugin` with no arguments to install silently.** On a terminal it opens the wizard; in a pipe it reports `status`. Pass `install` explicitly in scripts.
- **Combining `--editor all` with `--extensions-dir`.** One extensions directory cannot describe every editor; the command rejects the combination by design.

## Hook bypass

`lsp`, `dap`, `native-install`, and `docs` never trigger `pre`/`post` hooks (see [Scripts and hooks](./07-scripts-and-hooks.md)): merely opening a file in an editor must not execute shell commands from that project. These commands also accept only the flags listed above; flags valid for other commands are usage errors here.
