# Building CP3 from source

Run commands from the repository root. PowerShell uses `.\cp3dev.cmd`,
Command Prompt uses `cp3dev.cmd` and Linux uses `./cp3dev`. PowerShell needs
the relative path unless the launcher is already on PATH.

Run `.\cp3dev.cmd init --wizard` once to install the optional terminal UI.
Open `.\cp3dev.cmd` to browse. Type to filter, use the arrow keys to move,
Space to mark several cases, Enter to select and Esc to return. Direct
subcommands work without the UI package. Use `--help` at any level.

## Repository layout

| Path | Contents |
| --- | --- |
| `src/` | Compiler and runtime C++ sources (`lexer`, `parser`, `sema`, `codegen`, `runtime`, `cli`, `std/…`) |
| `tests/areas/` | Conformance corpus by area (`executions`, `errors`, `cli`, `lsp`, `network`, `native-install`); each case is a folder with `main.cp3` + `output.json` |
| `tests/runner/run_tests.py` | The conformance harness (executions+errors corpus); `tests/runner/test_suite.py` dispatches all areas |
| `benchmarks/` | Case inputs, local runner.py files and published results |
| `docs/` | This documentation; `docs/content/` is the site source |
| `vendor/` | Third-party sources and build scripts (`vendor/tools/`) |
| `dist/packaging/` | MSI/tarball packaging scripts |
| `build/` | Generated workspaces managed exclusively through cp3dev |

## Prerequisites

The host-checker reports what is installed and can install the rest on a
consenting host (`winget` on Windows, `apt-get` on Linux):

```sh
./cp3dev tool prerequisites -- --report   # findings only
```

### Windows (canonical)

- Windows x64, PowerShell 5.1+
- Python 3
- CMake 3.20+ and Ninja
- MinGW-w64 `g++` with C++23 (the WinLibs/UCRT g++ environment is what the
  canonical `windows-release` preset auto-detects)
- Clang with C++23 support on `PATH` (or in a standard LLVM location) — cp3
  programs are compiled by Clang, independently of which compiler built
  `cp3c` itself (the `std/json` surface requires C++23 since glaze landed)
- For the MSI: .NET SDK with `dotnet` on `PATH` (WiX 5.0.2 is pinned in
  `dist/packaging/windows/.config/dotnet-tools.json` and restored
  automatically; the first MSI build needs network access)

### Linux (WSL)

- A WSL distro with a normal user toolchain (the release Linux build ran
  under WSL; paths such as `/mnt/c/Users/…/build/linux-release` are normal)
- Python 3, CMake 3.20+, Ninja, `g++` or `clang++` with C++23
- Clang with C++23 support for cp3 programs and the staged smoke test
- `sha256sum`, `tar`, `file` (only `file` is used just to warn about vendor
  archive formats)

**Vendor archives**: the checked-in `vendor/third_party/*/lib/*.a` files are
Windows MinGW (COFF) archives. They cannot be linked by a Linux target.
`std/network` and `std/crypto` need Linux-built archives; x64 Linux archives
for xxhash/simdutf/pcre2 are committed and staged. The arm64 outputs are
marked `-untested` until they run on hardware — see
[`ROADMAP.md`](../ROADMAP.md) and the release notes.

## Generated files

The test and benchmark menus default to **Clean temporary files**. Choose
**Keep for debugging** or pass `--keep-output` to retain generated files.
Direct commands clean automatically. Runnable conformance cases clean their
new project outputs before the next case uses that project. A final pass
handles other test areas. Packages and lockfiles remain intact.

Benchmarks discard the managed work folder after collecting reports. The
run record, reports and shared dependencies remain. Build-only checks
keep the requested binaries. Explicit external output paths are yours to manage.

## Build and test

```powershell
.\cp3dev.cmd status
.\cp3dev.cmd doctor
.\cp3dev.cmd build --jobs 6
.\cp3dev.cmd compiler -- --version
.\cp3dev.cmd test --list-areas
.\cp3dev.cmd test executions --list-cases
.\cp3dev.cmd test errors --filter constant-numeric-reassignment --json -- --timeout 60
.\cp3dev.cmd test
```

Builds use `build/compiler/<target>/<config>`. Tests and benchmarks rebuild the
managed compiler as needed. Use `--cp3c PATH` to pin an existing binary
or set `CP3C` for the session. An explicit flag takes precedence.
See [developer tooling](../scripts/README.md) for environment settings.
Use `--dry-run` to inspect a build command. A fresh build discards the
selected compiler tree, so review the target and configuration first.
Options after `--` go to the underlying command.

## Run and inspect benchmarks

```powershell
.\cp3dev.cmd bench custom --list
.\cp3dev.cmd bench custom --only hello-world,string-churn --local --reps 3
.\cp3dev.cmd bench custom --case stdlib/durable-checkpoint --language python -- --selftest
.\cp3dev.cmd bench custom -- --help
.\cp3dev.cmd bench industry --list
.\cp3dev.cmd bench industry --only kostya/base64 --local --reps 3
.\cp3dev.cmd bench industry -- benchmarks-game --list
.\cp3dev.cmd bench standalone --case pcm-gain --language cpp
.\cp3dev.cmd results custom hello-world
.\cp3dev.cmd results runs
.\cp3dev.cmd results runs RUN_ID
```

Use `--local` for exploratory suite runs. The default can update the tracked
results tables. Run details and artifacts go under `build/benchmarks/runs/`.
Upstream launchers take their own flags after `--`, including required paths.
See [benchmark details](../benchmarks/README.md) for inputs and dependencies.

Add a custom case with its own `runner.py` and language folders in
`benchmarks/custom/cases/<category>/<case>/`. Both the wizard and CLI
discover it there. Shared orchestration lives under `scripts/benchmarks/`.
Run `.\cp3dev.cmd tool benchmark-tests` to check the harness. Use
`.\cp3dev.cmd tool --help` for other repository helpers.

## Documentation site

Use Node.js 24 and a checkout with release tags. Dev and build regenerate
content from the repository and benchmark results. Stop dev with Ctrl+C
before exporting. Use `docs --help` to see all package scripts.

```powershell
.\cp3dev.cmd docs install
.\cp3dev.cmd docs dev -- --port 3100
.\cp3dev.cmd docs typecheck
.\cp3dev.cmd docs build
.\cp3dev.cmd docs verify
```

## Workspace lifecycle

Keep generated files out of source folders and the build root. Use a unique
task name for experiments. Move reusable checks into the test suite before
finishing. Finishing deletes that scratch workspace after confirmation.

```powershell
.\cp3dev.cmd status --disk
git worktree list
.\cp3dev.cmd scratch create example-task
.\cp3dev.cmd scratch path example-task
.\cp3dev.cmd build --scratch example-task
.\cp3dev.cmd scratch finish example-task --dry-run
.\cp3dev.cmd scratch finish example-task
.\cp3dev.cmd clean cache
.\cp3dev.cmd clean tests
.\cp3dev.cmd organize --verbose
.\cp3dev.cmd organize --archive OLD_FOLDER
.\cp3dev.cmd organize --list
.\cp3dev.cmd organize --restore MOVE_ID
```

Review each clean or organize preview and repeat with `--apply` only after
checking all candidates. Organization moves files into `build/legacy/` with
a restore manifest. It frees no space. Cache cleanup preserves installed
benchmark dependencies and run receipts. Keep worktrees outside generated
directories. Leave unclassified files and live databases in place.

## Release checklist

1. Update `version.txt` and run `.\cp3dev.cmd release prepare` to synchronize metadata.
2. Run the full test suite on Windows and Linux with matching toolchains.
3. Run `.\cp3dev.cmd release package` on each target host. Review the MSI
   or tarball and checksum file under `build/release/`.
4. Run `.\cp3dev.cmd release verify` and smoke-test the staged package.
   Mark unverified arm64 builds as untested. Publishing is a separate step.
