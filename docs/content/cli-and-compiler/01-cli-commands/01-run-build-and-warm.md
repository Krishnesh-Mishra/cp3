---
title: Run, build, and warm
---
These three commands share the full build pipeline and differ only in the final operation. `run` also launches the program. `build` terminates after producing the executable. `warm` builds all artifacts in advance so that subsequent commands complete without a cold build, and launches nothing.

## Examples

```sh
cp3c run src/index.cp3
cp3c run src/index.cp3 -- hello world
cp3c src/index.cp3
cp3c build
cp3c build src/index.cp3 --release
cp3c build src/index.cp3 --debug
cp3c warm
cp3c run --verbose src/index.cp3
```

## Command syntax

`cp3c run <file.cp3> [args]` builds the file, starts the finished program, and passes the remaining words to it. Words after `--` are always program arguments. Without `--`, plain words after the file are also program arguments, because `run` treats extra positional words as program arguments. A flag-like word (beginning with `-`) before `--` is read as a compiler flag and is rejected if the compiler does not recognize it.

`cp3c <file.cp3> [args]` is the same command with the verb omitted. Only `run` has this shorthand.

`cp3c build [file.cp3]` builds and links the program to an executable under `.cp3/out/` and then terminates. Nothing is executed. This command produces the executable for distribution or manual testing.

`cp3c warm [file.cp3]` forces the incremental profile, builds all components (per-module files, the precompiled header, runtime units, and the executable), caches them under `.cp3/`, and exits. Run `warm` at the start of an editing session so that a subsequent `run` or `dev` rebuild does not incur a cold build.

## Default file resolution

`run`, `build`, `check`, `dev`, and `warm` may omit the file. The compiler then looks **in the current directory only**, in this exact order:

1. `src/index.cp3`;
2. the `main` field of `./package.json`, if that file exists (and only if the named file exists);
3. `src/main.cp3`, `src/index.cp3`, `index.cp3`, `main.cp3`.

The order is significant: the conventional `src/index.cp3` takes precedence **before** `package.json` is consulted. An explicit file argument overrides all default resolution; the manifest `main` field is a fallback only.

If no file is found, the command prints a hint to pass a file path or run `cp3c init`, and exits `2` (usage error).

## Flags these commands honour

| Flag | Default | Meaning |
| --- | --- | --- |
| `--release` | on for `build` | Optimized whole-program build. See [Build profiles and PGO](../11-build-profiles-and-pgo.md). |
| `--incremental` | on for `run` (and forced by `warm`) | Cached incremental build. |
| `--debug` | off | `-O0` plus debug information, for debuggers. |
| `--verbose`, `-v` (after the command) | off | Print the chosen C++ compiler and the pipeline steps. |
| `--show-runtime`, `--show` | off | Copy the runtime sources this build used into `.cp3/build/_runtime/`, read-only. See [Generated C++ inspection](../10-generated-cpp-inspection.md). |
| `--max-memory <MB\|N%>` | 70% of system RAM | Cap memory used by the code-generation stage. A percentage such as `50%` is taken of total physical RAM. |
| `--toolchain <clang[@version]\|path>` | saved choice | Use this C++ compiler for this one command only. See [Native toolchains](../05-native-toolchains.md). |
| `--strict-toolchain` | off | Fail if a saved exact compiler pin is missing, instead of falling back. |
| Release-only flags (`--no-lto`, `--no-native`, `--no-unroll`, `--strict-fp`, `--opt-level`, `--pgo`, `--pgo-generate`, `--no-pgo`) | profile defaults | Described in full in [Build profiles and PGO](../11-build-profiles-and-pgo.md). |

Two parser details are significant:

- `--release`, `--debug`, and `--incremental` are mutually exclusive. Naming two is a usage error (exit `2`).
- `-v` means `--verbose` **after** a command word, but version when it is the first word. Position decides.

## Output and exit behaviour

- Diagnostics (error messages concerning the source code) are written to standard error. On an interactive terminal they use coloured rendering; `NO_COLOR` in the environment disables colour. Program output remains unmodified on standard output.
- During `run` on a terminal, short progress lines such as "checking source and imports…" and "generating native code…" may appear on standard error. They are not intermixed with program output.
- `build` exits `0` on success, `1` when compilation fails, and `2` when the command line is incorrect.
- `run` exits with **the program exit code** when the program starts. A program that exits `3` causes `cp3c run` to exit `3`. Only a build failure causes `run` to use `1` or `2`.
- `warm` prints a confirmation on standard error ("artifacts built and cached under .cp3/; the program was not run") and exits `0` on success.

## Package project handling

If the nearest `package.json` says `"type": "package"`, the project is a library, not a runnable program:

- `build` packs it into a `.cp3pak` instead of linking an executable. No C++ compiler is involved. See [Packages and .cp3pak](../12-packages.md).
- `run` refuses, because a library has nothing to launch.

Common pitfall: running `cp3c run` inside a package project and expecting output. Use `cp3c build` to pack the package or `cp3c test` to build test files that import the package.

## `--verbose` output

With `--verbose`, each build reports the selected toolchain and the pipeline stages, including the exact native compile and link commands when a failure reaches that stage. Retain that output when reporting a compiler defect; it identifies the stage at which the build stopped.
