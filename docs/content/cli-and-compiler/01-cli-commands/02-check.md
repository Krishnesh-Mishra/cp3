---
title: Check
---
`check` verifies the source without completing the build. It reads the code, loads all imports, and type-checks the whole program, and then terminates. No generated C++ files are written, no C++ compiler is invoked, and no executable is produced.

`check` detects errors in the front-end stages. It does not establish that subsequent C++ compilation, linking, or execution will succeed.

## Examples

```sh
cp3c check src/index.cp3
cp3c check
cp3c check src/index.cp3 --verbose
cp3c check src/index.cp3 --report
```

With no file, `check` resolves the entry exactly like `run` and `build` (`src/index.cp3` first, then the manifest `main`, then the conventional names — see [Run, build, and warm](./01-run-build-and-warm.md)). No file and no fallback means a hint and exit `2`.

## Operation

1. Loads the entry file and its complete module graph (every local import and every installed package reached).
2. Applies the project type mode from `package.json` (`"typescript"` by default, or `"native"`). An obsolete value such as `"cpp"` or a removed field such as `strictNumericCasts` produces a hard error at this stage, before checking.
3. Parses and type-checks every unit.
4. **Lowers the program internally** to surface code-generation-level diagnostics (declaration and member problems), that is, the same findings that a build would report, without writing any files.
5. For a `"type": "package"` project whose entry exports nothing, warns that the package has no public surface.

`check` therefore extends beyond parsing and type-checking: an invalid dependency is also reported. It does not compile C++, link, or execute any code.

## Flags

| Flag | Default | Meaning |
| --- | --- | --- |
| `--report` | off | Print the automatic cycle-handling decisions: which classes can form reference cycles, which cycles were accepted or unresolved, where objects are stored/escaped, and the unresolved share. Described below. |
| `--verbose` | off | Formatted diagnostic rendering (coloured on a terminal) and additional detail. |
| `--toolchain`, `--strict-toolchain` | saved choice | Accepted by the shared parser; `check` itself never invokes a C++ compiler, so these do not change its work. |

All other shared flags (profiles, PGO, `--show-runtime`, …) are parsed and ignored by `check`. Accordingly, `cp3c check --release` is equivalent to `cp3c check`.

## Output and exit behaviour

- Diagnostics are written to standard error: a machine-readable line first, then, on a terminal or with `--verbose`, a formatted block containing the source excerpt and carets.
- Exit `0` when no errors are found (warnings may still print).
- Exit `1` when any error-severity diagnostic exists — in the project code, a dependency code-generation lowering, or a worker unit.
- Exit `2` when the file cannot be opened, the manifest's type mode is invalid, or the command line is wrong.

## The `--report` flag

CP3 objects reference one another, and references can form a **cycle**: A holds B, B holds A. Cycles require special handling to prevent memory leaks. By default the compiler handles certain cycles automatically and reports unsafe cycles as errors.

`--report` prints the automatic classification:

- every class that *could* participate in a cycle, marked accepted or unresolved;
- every place where a cycle-capable object is stored (an "escape site");
- the unresolved share, such as `0/3 (0%)`;
- the cycle groups with their concrete field paths, and the acyclic classes that cost nothing.

Use `--report` only when a cycle diagnostic is unclear. For ordinary checking, leave it disabled.

## Common pitfalls

- **"Check passed, so the build will pass."** This inference is invalid. `check` never compiles C++ or links. A missing native library, an invalid C++ header, or a toolchain problem appears only at `build`/`run` time.
- **Editing generated files after a failed build.** `check` writes no generated files, and builds regenerate them. Correct the `.cp3` source.
- **Expecting a program to run.** `check` executes nothing. Use `run` to execute the program.

## Position of `check` in the pipeline

`check` executes the first three pipeline stages (read, load, type-check) plus an internal lowering pass, and terminates before writing files. The complete pipeline is described in [How a build flows](../02-compilation-pipeline/index.md); generated C++ is covered in [Generated C++ inspection](../10-generated-cpp-inspection.md).
