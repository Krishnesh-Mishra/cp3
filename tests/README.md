# CP3 test suite

Test fixtures are organized by area. The suite runner recursively discovers
each area's `run_<area>.py` entry point.

```text
tests/
  runner/
    test_suite.py
    run_tests.py
    area_checks.py
  areas/
    executions/     Compile checks, runnable projects, process and versioned regressions
    errors/         Expected compiler diagnostics
    lsp/            Language-server integration
    cli/            Commands, debugger, package, distribution and dev-watch scenarios
    native-install/ Native SDK fixtures
    network/        Independent network verification
```

```powershell
./cp3dev test --list-areas
./cp3dev test --list-cases
./cp3dev test --cp3c path/to/cp3c.exe
./cp3dev test executions -- --filter executions/string
./cp3dev test errors
./cp3dev test cli --filter distribution -- --stage path/to/installation
./cp3dev test cli --filter development-watch -- --run-watch
./cp3dev test cli --filter commands -- --command-filter config/,init/ --command-jobs 4 --command-timeout 120
```

The [execution layout](areas/executions/README.md) describes reusable check
modules. CMake's `cp3c-tests` target runs the shared conformance harness.
Distribution verification needs an assembled installation, and the
Windows development-watch scenario runs on explicit request.

After each runnable conformance case, `.\cp3dev.cmd test` removes new `.cp3/build`,
`.cp3/cache` and `.cp3/out` directories under the test areas, including on
filtered runs and failures. A final pass handles other areas after their workers exit. Empty `.cp3` directories are removed. Packages,
lockfiles and previously retained output directories stay in place.
Use `--keep-output` for debugging. Preview retained outputs with
`.\cp3dev.cmd clean tests` before adding `--apply`.

## Conformance fixture format

This directory holds the conformance cases for `cp3c`. The format below is
the contract between fixtures and the harness (`tests/runner/run_tests.py`):
`output.json` with `mode`/`stdout`/`exitCode`/`error` (see schema below).

## Layout

```
tests/areas/<area>/cases/
  <category>/                 one folder per feature area
    main.cp3                  the entry point under test
    output.json               the expected result (schema below)
    config/package.json       project manifest (scope name)
    methods/                  behavior modules the entry point calls
```

A case is a folder holding `main.cp3` and `output.json`. The harness
discovers every `output.json` under the cases directory and pairs it with
the sibling `main.cp3`. Feature folders group compatible checks into one
project (`main.cp3` calls `methods/<behavior>.cp3` checks in a fixed order);
checks that need isolation (diagnostics, nonzero exit, fresh process) stay
as independent folders.

> **Ownership:** each `<category>/` folder maps to one feature area; a wave
> adds new cases inside the areas it touches. Crossing into another area needs
> a lead grant recorded here: the typed-arrays landing (2026-10-18) added 20
> new files to `arrays-strings/` under such a grant (new files only, no
> existing case edited).

## `output.json` schema

```jsonc
{
  // Required. How the case is invoked:
  //   "run"   -> build the program, execute it, compare stdout + exitCode
  //   "check" -> frontend only (parse + type-check), no C++ generation/exec
  "mode": "run",

  // Expected process stdout. Exact match after newline normalization
  // (CRLF/CR are folded to LF). Omit for "".
  // Use a literal string for exact text, including a missing final newline.
  // A string array appends LF after each line. An ordered section array
  // emits each name as a line followed by its lines, e.g.
  // [{"name": "math.add", "lines": ["18"]}] emits "math.add\n18\n".
  "stdout": ["18"],

  // Expected process exit code. Omit for 0.
  "exitCode": 0,

  // Optional. When present, the case asserts a *compile error* instead:
  // the exit code must match and at least one diagnostic must match all of
  // these constraints. Omit for a success case.
  "error": {
    "code": "CP3408",     // CP3xxxx code; see wildcard rules below
    "line": 3,            // 1-based; omit/null to accept any line
    "col": 1,             // 1-based; omit/null to accept any column
    "contains": "const"   // substring that must appear in the diagnostic text
  }
}
```

All fields except `mode` are optional. Unknown fields are ignored.

### Modes

* **`run`** - the harness runs `cp3c run <file.cp3>`, then compares the process
  `stdout` to `"stdout"` and the exit code to `"exitCode"`.
* **`check`** - the harness runs `cp3c check <file.cp3>` (frontend only). The
  same stdout/exitCode comparison applies.

If `error` is present in either mode, the harness instead requires a **compile
error**: the exit code must match `"exitCode"` (default 1) and a diagnostic
matching `error` must appear on stdout/stderr.

### Error-code wildcards

Because some cases assert "any diagnostic of this family", the `code` field
supports wildcards:

* `x` / `X` / `?` - one character; a **run of two or more** means "any run"
* `*` - any run

So the frozen placeholder `"CP3xxxx"` matches any real code such as `CP3408`,
while `"CP3408"` matches exactly. Prefer the exact code once the real diagnostic
exists.

### Diagnostic line format

The harness reads diagnostics from the combined stdout/stderr. The canonical
shape the CLI is expected to emit is:

```
<path>:<line>:<col>: <severity>: <CODE>: <message>
```

for example:

```
src/main.cp3:3:1: error: CP3408: cannot reassign to const 'z'
```

A tolerant fallback also accepts any line carrying both a `CP3xxxx` code and a
`:line:col:` location, in any order.

## Running the harness

```bash
./cp3dev test executions errors [--cp3c <path>] [--filter <substr>] [--json] -- [--verbose]
```

| Flag | Meaning |
| --- | --- |
| `--cp3c <path>` | Path to the `cp3c` executable (default: the platform release build). |
| `--cases <dir>` | Override discovery across executions and errors. |
| `--filter <substr>` | Only run cases whose relative path contains `<substr>`. |
| `--jobs N` | Run up to `N` cases concurrently during the corpus pass (default: up to four; `--jobs 1` is the strictly sequential runner). |
| `--json` | Emit a machine-readable JSON summary instead of text. |
| `--verbose` / `-v` | Print a line for every case, not just failures. |
| `--timeout <sec>` | Per-case timeout (default 60). |

Exit codes: **0** when no case failed (all passed), **1** if any case failed.
A missing or unrunnable `cp3c` is reported as skipped; a compiler diagnostic is
a real failure.

## Adding a case

1. Choose the relevant area and feature category.
2. Add a named check to an existing compatible execution project, or add an independent fixture pair when the check needs isolation.
3. Run `./cp3dev test <area> -- --filter <category>`.
