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
    executions/     Successful programs and runtime regressions
    errors/         Expected compiler diagnostics
    process/        Isolated process behavior
    lsp/            Language-server integration
    dap/            Debugger integration
    cli/            CLI and package workflows
    native-install/ Native SDK fixtures
    network/        Independent network verification
    legacy/         Historical development and packaging scenarios
    packaging/      Distribution and editor verification
    ambiguous/      Spec question registry
    manual/         Manual development-watch check
```

```powershell
python tests/runner/test_suite.py --list-areas
python tests/runner/test_suite.py --list-cases
python tests/runner/test_suite.py --cp3c build/windows-release/bin/cp3c.exe
python tests/runner/test_suite.py --area executions -- --filter executions/string
python tests/runner/test_suite.py --area errors
python tests/runner/test_suite.py --area packaging -- --stage path/to/installation
```

The [execution layout](areas/executions/README.md) describes reusable check
modules. Existing CMake calls to `tests/runner/run_tests.py --cases tests/cases`
continue to discover the conformance corpus across areas. Some specialized
checks have their own options, available through each runner's `--help`.
Packaging needs an assembled installation. The manual watch check requires
an explicit `--run`.

## Conformance fixture format

This directory holds the conformance cases for `cp3c`. The format below is
**frozen** - the harness (`tests/runner/run_tests.py`) and every existing case
already depend on it. Do not change it; add new cases instead.

## Layout

```
tests/areas/<area>/cases/
  <category>/                 one folder per feature area
    <name>.cp3                the source under test
    <name>.expect.json        the expected result (frozen schema below)
```

A case is a pair `<category>/<name>.cp3` + `<category>/<name>.expect.json`,
or a project with `main.cp3` and `output.json` in the same folder.
The harness discovers the expectation file and derives its source path.

> **Ownership:** each `<category>/` folder maps to one feature area; a wave
> adds new cases inside the areas it touches. Crossing into another area needs
> a lead grant recorded here: the typed-arrays landing (2026-10-18) added 20
> new files to `arrays-strings/` under such a grant (new files only, no
> existing case edited).

## `.expect.json` schema

```jsonc
{
  // Required. How the case is invoked:
  //   "run"   -> build the program, execute it, compare stdout + exitCode
  //   "check" -> frontend only (parse + type-check), no C++ generation/exec
  "mode": "run",

  // Expected process stdout. Exact match after newline normalization
  // (CRLF/CR are folded to LF). Omit for "".
  "stdout": "18\n",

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
python tests/runner/run_tests.py [--cp3c <path>] [--cases <dir>] \
                                 [--filter <substr>] [--json] [--verbose]
```

| Flag | Meaning |
| --- | --- |
| `--cp3c <path>` | Path to the `cp3c` executable (default: the platform release build). |
| `--cases <dir>` | Override the default corpus discovery across execution, error, process, and ambiguity areas. |
| `--filter <substr>` | Only run cases whose relative path contains `<substr>`. |
| `--jobs N` | Run up to `N` cases concurrently during the corpus pass (default: one per logical CPU minus one; `--jobs 1` is the strictly sequential runner). |
| `--json` | Emit a machine-readable JSON summary instead of text. |
| `--verbose` / `-v` | Print a line for every case, not just failures. |
| `--timeout <sec>` | Per-case timeout (default 60). |

Exit codes: **0** when no case failed (all passed), **1** if any case failed.
A missing or unrunnable `cp3c` is reported as skipped; a compiler diagnostic is
a real failure.

## Adding a case

1. Choose the relevant area and feature category.
2. Add a named check to an existing compatible execution project, or add an independent fixture pair when the check needs isolation.
3. Run `python tests/runner/test_suite.py --area <area> -- --filter <category>`.

The Linux packaging script and native header benchmark still use their old
entry point paths. Those files are small forwarding modules and their
implementations live under their respective areas.
