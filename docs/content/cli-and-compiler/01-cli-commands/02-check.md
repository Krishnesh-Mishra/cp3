---
title: Check
---
`check` verifies the source without completing the build. It reads the code, loads all imports, and type-checks the whole program, and then terminates. No generated C++ files are written, no C++ compiler is invoked, and no executable is produced.

`check` detects source-level errors. It does not establish that subsequent C++ compilation, linking, or execution will succeed.

## Examples

```sh
cp3c check src/index.cp3
cp3c check
cp3c check src/index.cp3 --verbose
cp3c check src/index.cp3 --report
```

With no file, `check` resolves the entry exactly like `run` and `build` (`src/index.cp3` first, then the manifest `main`, then the conventional names — see [Run, build, and warm](./01-run-build-and-warm.md)). No file and no fallback means a hint and exit `2`.

## What `check` reports

- Errors in the entry file and in every local import and installed package the program reaches.
- An invalid project type mode in `package.json` (`"typescript"` by default, or `"native"`). An obsolete value such as `"cpp"`, or a removed field such as `strictNumericCasts`, is a hard error reported before checking begins.
- Declaration and member problems of the kind that a full build would otherwise report, without writing any files. An invalid dependency is therefore also reported by `check`.
- For a `"type": "package"` project whose entry exports nothing, a warning that the package has no public surface.

`check` does not compile C++, link, or execute any code.

## Flags

| Flag | Default | Meaning |
| --- | --- | --- |
| `--report` | off | Print additional detail about reference cycles in the program. Described below. |
| `--verbose` | off | Formatted diagnostic rendering (coloured on a terminal) and additional detail. |
| `--toolchain`, `--strict-toolchain` | saved choice | Accepted by the shared parser; `check` itself never invokes a C++ compiler, so these do not change its work. |

All other shared flags (profiles, PGO, `--show-runtime`, …) are parsed and ignored by `check`. Accordingly, `cp3c check --release` is equivalent to `cp3c check`.

## Output and exit behaviour

- Diagnostics are written to standard error: a machine-readable line first, then, on a terminal or with `--verbose`, a formatted block containing the source excerpt and carets.
- Exit `0` when no errors are found (warnings may still print).
- Exit `1` when any error-severity diagnostic exists, in the project code or in a dependency.
- Exit `2` when the file cannot be opened, the manifest's type mode is invalid, or the command line is wrong.

## The `--report` flag

CP3 objects reference one another, and references can form a **cycle**: A holds B, B holds A. Unsafe cycles are reported as errors by default.

`--report` prints additional detail about the cycles in the program:

- every class that can participate in a cycle, marked accepted or unresolved;
- the places where a cycle-capable object is stored;
- the unresolved share, such as `0/3 (0%)`;
- the cycle groups with their field paths.

Use `--report` only when a cycle diagnostic is unclear. For ordinary checking, leave it disabled.

## Common pitfalls

- **"Check passed, so the build will pass."** This inference is invalid. `check` never compiles C++ or links. A missing native library, an invalid C++ header, or a toolchain problem appears only at `build`/`run` time.
- **Editing generated files after a failed build.** `check` writes no generated files, and builds regenerate them. Correct the `.cp3` source.
- **Expecting a program to run.** `check` executes nothing. Use `run` to execute the program.

## Related pages

- [How a build flows](/internal-engineering/08-compilation-pipeline/) — how the complete build proceeds beyond checking.
- [Generated C++ inspection](../10-generated-cpp-inspection.md) — inspecting the files that a build writes.
