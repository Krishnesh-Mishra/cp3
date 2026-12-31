# Using cp3dev

Run commands from the **repository root**. Examples use PowerShell. In Command
Prompt replace `.\cp3dev.cmd` with `cp3dev.cmd`. On Linux use `./cp3dev`.

[Task workflow](#one-workspace-per-task) · [Build and test](#build-and-test) ·
[Benchmarks](#benchmarks) · [Docs](#documentation-site) · [Releases](#releases) ·
[Cleanup](#storage-and-cleanup) · [Extend cp3dev](#extend-cp3dev)

## First use

```powershell
.\cp3dev.cmd --help
.\cp3dev.cmd status
.\cp3dev.cmd doctor
.\cp3dev.cmd tool prerequisites -- --report
```

See [host prerequisites](../docs/BUILD.md#prerequisites) for compiler and
platform requirements. Use `init` to initialize managed folders. For the
optional keyboard wizard, run `.\cp3dev.cmd init --wizard` once, then
`.\cp3dev.cmd`. Type to filter, move with the arrows, mark multiple cases
with Space, select with Enter and go back with Esc.

Use `COMMAND --help` for launcher options. A separate `--` passes the
remaining arguments unchanged to the underlying tool. For example,
`bench industry --help` describes the launcher and `bench industry -- --help`
describes the suite.

## One workspace per task

1. **Choose a small goal.** Inspect existing changes and tools. Pick a unique
   name that describes the task. Replace the example name throughout.

```powershell
git status --short
.\cp3dev.cmd status
.\cp3dev.cmd scratch list
.\cp3dev.cmd scratch create json-check-01 --purpose "Check JSON parsing performance"
.\cp3dev.cmd scratch path json-check-01
```

2. **Work and verify.** Use the returned directory for temporary scripts,
   inputs and experiments. Edit permanent source and tests in their tracked
   directories. Creating scratch does not switch directories or select a
   compiler. The compiler command uses `--cwd` for the working directory.
   Pass the same name to each command that should use its build.
   Check for a session-level `CP3C` override first.

```powershell
$env:CP3C
.\cp3dev.cmd doctor
.\cp3dev.cmd build --scratch json-check-01 --release
.\cp3dev.cmd compiler --scratch json-check-01 --cwd json-check-01 -- --version
.\cp3dev.cmd test executions --scratch json-check-01
.\cp3dev.cmd bench industry --scratch json-check-01 --only kostya/json --local --reps 3
```

3. **Preserve the work.** Move reusable checks into the relevant test area.
   Save any evidence you need outside scratch. Review the diff and stage only
   your changes. The example uses interactive staging for tracked files.
   Add new files by their exact paths. Commit each coherent change separately.

```powershell
git diff
git add -p
git diff --cached
git commit -m "Cover JSON parsing edge cases"
```

4. **Finish and report.** Stop task processes. Check worktrees and preview
   the size and exact path. **Finishing deletes the entire named scratch
   directory**, including its compiler and any unsaved experiments. Confirm
   only after reviewing its contents. The final command prompts by default.

```powershell
git worktree list
.\cp3dev.cmd scratch finish json-check-01 --dry-run
.\cp3dev.cmd scratch finish json-check-01
.\cp3dev.cmd scratch list
.\cp3dev.cmd status --disk
git status --short
```

Report the commit, checks run, failures, saved results and cleanup. If work
is ongoing, record the workspace name and why it is still needed.

## Build and test

```powershell
.\cp3dev.cmd build --release --jobs 6
.\cp3dev.cmd build --debug --dry-run
.\cp3dev.cmd compiler -- --version
.\cp3dev.cmd test --list-areas
.\cp3dev.cmd test executions --list-cases
.\cp3dev.cmd test errors --filter constant-numeric-reassignment --json -- --timeout 60
.\cp3dev.cmd test
```

- Native builds use the host OS and architecture. Choose `--config release`
  (default), `debug` or `relwithdebinfo`. Use `--target` on a matching host.
  Run `doctor` before reusing a build. Preview `--fresh` with `--dry-run`
  because it replaces the selected compiler tree.
- `--cxx` selects the C++ compiler used to build CP3. Use separate scratch
  names for different flags or toolchains. Keep the same settings when
  reusing a build. Automatic builds replace a single `build.log` in that tree.
- For compiler commands, tests and managed benchmarks, `--cp3c PATH` wins
  over the session variable `CP3C`. Either skips the managed compiler build.
  With neither set, cp3dev builds the selected configuration as needed.
  Child processes receive `CP3_ROOT`, `CP3C` and the compiler directory on PATH.
  `CP3DEV_PYTHON` overrides the launcher interpreter.
- Runnable conformance cases clean generated project outputs between cases.
  Other test areas have a final cleanup pass. Use `--keep-output` for debugging
  or select **Keep for debugging** in the wizard. Packages and lockfiles remain.

## Benchmarks

### Compare runs with a specific compiler

Set the path to an existing executable. Record its actual revision, target,
configuration and flags alongside the results. An external binary may have
been built from a different commit than the checkout.

```powershell
$compiler = 'C:\tools\cp3\bin\cp3c.exe'
.\cp3dev.cmd compiler --cp3c $compiler -- --version
.\cp3dev.cmd test executions --cp3c $compiler
.\cp3dev.cmd bench custom --only hello-world --cp3c $compiler --local --reps 3
.\cp3dev.cmd bench industry --only kostya/base64 --cp3c $compiler --local --reps 3
```

Repeat with the second binary, keeping inputs, flags, host and repetition
count fixed. Save both run IDs. **Use `--local` for experiments.** Omitting
it can update tracked Markdown tables. Review those diffs before committing.

### Select a suite, case or implementation

```powershell
.\cp3dev.cmd bench custom --list
.\cp3dev.cmd bench industry --list
.\cp3dev.cmd bench custom --only hello-world,string-churn --local --reps 3
.\cp3dev.cmd bench industry --only wrk2/plain --duration 5 --wrk-warmup 1 --local
.\cp3dev.cmd bench custom --case stdlib/durable-checkpoint --language python -- --selftest
.\cp3dev.cmd bench standalone --case pcm-gain --language cpp
.\cp3dev.cmd bench industry -- benchmarks-game --list
```

`bench` is an alias for `benchmark`. Use `--only` or `--except` with comma-separated
names for suite runs. Use `--case` and `--language` for a supported driver.
Upstream commands after `--` take their own compiler and output flags.
See [benchmark inputs and dependencies](../benchmarks/README.md).

Industry runs stream a table. Use `--verbose` for raw logs. WRK2 uses
`--duration` and `--wrk-warmup` in seconds. k6 uses `--seconds` and a request
count for `--warmup`. On Windows the suite can select installed GNU Rust if
default stable MSVC Rust lacks its linker. Set `RUSTUP_TOOLCHAIN` to pin Rust.

### Find the results

```powershell
.\cp3dev.cmd results custom hello-world
.\cp3dev.cmd results industry
.\cp3dev.cmd results runs
.\cp3dev.cmd results runs RUN_ID
```

Replace `RUN_ID` with the ID printed by the run. Managed runs save metadata
and available reports before removing temporary work. `--keep-output` and
supported `--build-only` runs retain work. Manage any explicit external
`--results` directory yourself.

## Documentation site

Use Node.js 24 and a checkout with release tags. Stop the dev server with
Ctrl+C before building the export.

```powershell
.\cp3dev.cmd docs install
.\cp3dev.cmd docs dev -- --port 3100
.\cp3dev.cmd docs typecheck
.\cp3dev.cmd docs build
.\cp3dev.cmd docs verify
```

For individual generation steps use `docs prepare-docs`, `docs generate-benchmarks`
or `docs generate-llms`. Both dev and build regenerate the ignored
`docs/content/benchmarks/custom/` and `docs/content/benchmarks/industry/` trees.
Edit benchmark inputs under `benchmarks/` and hand-written industry pages in
`docs/site/benchmark-templates/industry/`. To check the generated files without
writing, use `docs generate-benchmarks -- --check-generated`.
Run `docs test-benchmarks` to check ranking and result parsing.

## Releases

Check metadata with `version show` and `version check`. For a planned release,
update `version.txt` and use `release prepare` to synchronize metadata.
`version sync` also writes version files. Run the full tests on each target
host. Use `release build` for the compiler and `release package` for the
distribution. Preview with `--dry-run`. Check the package and checksum with
`release verify` and smoke-test the staged installation. Publishing is manual.
See the [release checklist](../docs/BUILD.md#release-checklist).

## Storage and cleanup

Manage generated directories through cp3dev. Run `status` first and
`git worktree list` before moving or cleaning files. Never delete the whole
build tree. Keep new Git worktrees outside disposable directories. Preserve
active tasks, live databases, unknown files and other contributors' work.

| Directory | Contents |
| --- | --- |
| `build/scratch/<task>/` | One task's temporary files and optional isolated builds |
| `build/compiler/<target>/<config>/` | Reusable compiler and CMake intermediates |
| `build/benchmarks/runs/<id>/` | Run record, reports, logs and any retained work |
| `build/cache/` | Shared caches and installed benchmark dependencies |
| `build/release/` | Versioned packages, matrix outputs and packaging stages |
| `build/legacy/` | Archived material and move manifests |

Use the smallest relevant preview. Check every candidate before repeating
the command with `--apply`. Cleanup is permanent. Routine task completion
usually needs only `scratch finish`.

| Preview | Scope |
| --- | --- |
| `clean tests` | Generated test outputs. Use `--test-root` to narrow the scan |
| `clean benchmarks` | Leftover work explicitly marked disposable by finished runs |
| `clean compiler --config debug` | One managed compiler configuration |
| `cache stats`, `cache prune`, `clean cache` | Inspect or prune caches while preserving installed benchmark dependencies |
| `clean legacy-builds`, `clean legacy-scripts` | Recognized old build outputs or loose scripts |
| `clean archived-cache --plan ID` | Archived benchmark cache from a selected migration |
| `organize --verbose`, `organize --layout` | Group loose files or known older directories |
| `organize --archive NAME`, `organize --benchmark-cache` | Archive reviewed inactive folders or migrate benchmark outputs |

Moving files does not free disk space. Use `organize --list` to find a move
ID and `organize --restore ID` to preview reversal. Add `--apply` to restore.
A move manifest cannot recover deleted files.

## Extend cp3dev

Check `.\cp3dev.cmd tool --help` and existing commands first. Add missing
operations under `scripts/` and expose them through the launcher. Keep aliases,
forwarded flags, help, wizard choices, usage examples and CI calls in sync.
For a helper with its own arguments, follow the registry in
[tools.py](../scripts/cp3dev/commands/tools.py) and support `tool NAME -- FLAGS`.

### Package boundaries within `scripts/`

| Path | Responsibility |
| --- | --- |
| `cp3dev/__main__.py` | Start the package from either repository launcher |
| `cp3dev/cli.py` | Parse forwarded arguments, dispatch handlers, manage the workspace lock and exit codes |
| `cp3dev/commands/registry.py` | Register command modules in help order |
| `cp3dev/commands/` | Own the flags and behavior of each command family |
| `cp3dev/options.py` | Share build targets, configurations and argument types |
| `cp3dev/process.py` | Set up child processes and compiler environment variables |
| `cp3dev/workspace.py` | Resolve paths, validate removal boundaries, lock operations and write receipts |
| `cp3dev/output_cleanup.py` | Identify and discard generated test directories |
| `cp3dev/ui/controls.py` | Implement keyboard navigation, text fields and confirmations |
| `cp3dev/ui/wizard.py` | Turn menu choices into the same arguments used by the CLI |
| `benchmarks/` | Implement the shared suite engines and upstream adapters |
| `tests/` | Exercise the CLI, terminal controls, process environment and filesystem safeguards |

### Adding a command

1. Add a module in `cp3dev/commands/`, or extend the module that already owns
   the operation. Use lowercase names with underscores. Define `register(sub)`
   and bind the handler with `set_defaults(handler=run)`. Return an integer
   exit code. Use `needs_confirm=True` for handlers receiving a confirmation
   callback. Keep imports free of process launches and file writes.
2. Add the module to `COMMAND_MODULES` in `registry.py`. Operations acquire
   the workspace lock by default. Review read-only behavior in `cli.py` if
   the command needs to run concurrently. Reuse shared options and import
   definitions from their owning module.
3. Expose interactive choices in `ui/wizard.py`. Return arguments to the
   dispatcher. Keep optional terminal imports inside `ui/` so a clean
   checkout can use direct commands before installing the wizard.
4. Add focused tests under `scripts/tests/test_*.py`. Use temporary directories
   for filesystem tests. Run `.\cp3dev.cmd tool workspace-tests` and exercise
   the command and its wizard path. Update examples and CI consumers together.

For a new custom benchmark, keep `runner.py` with the case inputs in
`benchmarks/custom/cases/<category>/<case>/`. The CLI and wizard discover
the case automatically. Verify with `.\cp3dev.cmd bench custom --list`.


Keep case-specific runners beside their inputs. Shared suite code goes in
`scripts/benchmarks/`. For a new case, follow a working sibling's runner
interface, include a correctness check, verify discovery, then run the case
with `--local`. Check suite-specific catalogs before adding an industry case.

```powershell
.\cp3dev.cmd tool workspace-tests
.\cp3dev.cmd tool test-runner-tests
.\cp3dev.cmd tool benchmark-tests
.\cp3dev.cmd tool nativejson-tests
```

Run the relevant checks and exercise the changed command directly and through
the wizard. Verify failure reporting, default cleanup and explicit retention.
