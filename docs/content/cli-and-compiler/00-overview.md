---
title: CLI
---
This section describes `cp3c`, the command-line tool supplied with CP3. It covers the commands used to create, check, run, build, test, and package CP3 programs, together with the project settings and environment variables that control those commands. The executable is named `cp3c` in compiler output; some installations name the same executable `cp3`. Both names accept the same commands. This section uses `cp3c`; substitute the installed name where necessary.

Building a `.cp3` program with `cp3c` is a separate activity from building the CP3 compiler itself, which uses CMake. Commands in this section concern `.cp3` programs. Building and running a program also requires a C++ compiler (Clang); see [Native toolchains](./05-native-toolchains.md) for how CP3 locates and selects one.

## Commands

| Purpose | Commands |
| --- | --- |
| Create and run programs | `init`, `check`, `run`, `build`, `warm`, `dev`, `test` |
| Maintain a project | `fmt`, `clean` |
| Select the C++ compiler | `toolchain` |
| Use packages | `install`, `publish`, `link`, `unlink`, `update`, `upgrade`, `exec`, `recompile` |
| Use native libraries | `native-install` |
| Editor integration | `editor-plugin`, `lsp`, `dap` |
| Documentation and information | `docs`, `version`, `help` |

A bare `.cp3` path in place of a command is equivalent to `run`: `cp3c app.cp3` builds and runs `app.cp3`. A project may also define named scripts in `package.json`; entering the script name, for example `cp3c start`, runs the stored command. See [Scripts and hooks](./01-cli-commands/07-scripts-and-hooks.md).

Most commands terminate with exit code `0` on success, `1` on a compile error, or `2` on a usage error (an incorrect command line). `run` and `exec` instead return the exit code of the program they launched when the program starts successfully. See [CLI commands](./01-cli-commands/index.md) for invocation details, flags, and exit behaviour for each command.

## First project

```sh
cp3c init hello-app --yes
cd hello-app
cp3c check src/index.cp3
cp3c run src/index.cp3
cp3c build
cp3c test
```

`init` creates `package.json` and `src/index.cp3`. `check` verifies the source and its imports without producing an executable. `run` builds and runs the program. `build` produces the executable under `.cp3/out/`. `test` builds and runs the project test files. Each command is described in [CLI commands](./01-cli-commands/index.md).

## Project settings and environment variables

Project settings are recorded in the `package.json` file at the project root. The file defines the project type (`application` or `package`), the entry file, the type mode, scripts, and optional build and toolchain settings. [Manifest fields](./09-project-settings-and-cache/01-manifest-fields.md) lists every field and its default. Settings may also be supplied through environment variables, for example `CP3_TOOLCHAIN` to select the C++ compiler for one shell session; [Environment variables](./09-project-settings-and-cache/04-environment-variables.md) lists the variables `cp3c` reads.

## Packages

A project declared with `"type": "package"` is a library. Building it produces a `.cp3pak` file instead of an executable. Packages are installed, linked, updated, and published with the commands listed above; there is no package registry, and the `.cp3pak` file itself is the distribution unit. See [Packages and .cp3pak](./12-packages.md).

## Section contents

| Lesson | Contents |
| --- | --- |
| [CLI commands](./01-cli-commands/index.md) | Everyday commands, one at a time: `run`, `build`, `check`, `dev`, `fmt`, `clean`, `init`, `test`, scripts, editor tools, `docs`, `version`, and `help`, including flags and exit codes. |
| [Native toolchains](./05-native-toolchains.md) | Locating the C++ compiler (Clang): inspection, selection per command, per project, or per machine, and the relevant environment variables. |
| [Diagnostics](./06-diagnostics.md) | Reading diagnostic codes and messages, the generated help page, and the information to include in a defect report. |
| [Native interop](./07-native-interop.md) | Calling existing C and C++ libraries from CP3: generating bindings with `native-install`, the type mapping, and the ownership rules at the boundary. |
| [Tests and verification](./08-tests-and-verification.md) | Testing CP3 programs with `cp3c test`, and verifying the compiler itself with the repository test suites. |
| [Project settings](./09-project-settings-and-cache/index.md) | The `package.json` settings file and the environment variables read by `cp3c`. |
| [Generated C++ inspection](./10-generated-cpp-inspection.md) | Inspecting the C++ files written under `.cp3/build/` with `--show` and `--show-runtime`. |
| [Build profiles and PGO](./11-build-profiles-and-pgo.md) | The incremental, debug, and release profiles, the flags that select them, and profile-guided optimisation. |
| [Packages and .cp3pak](./12-packages.md) | Authoring a package project and the `publish`, `install`, `link`, `update`, `upgrade`, `exec`, and `recompile` commands. |

## Further material

The following sections cover the language itself and the internal operation of the compiler:

- [Quick start](/quick-start) — creating and running a first program.
- [Language guide](/language/00-overview) — CP3 syntax, types, modules, and semantics.
- [Standard library](/standard-library/00-overview) — the `std/*` modules available to programs.
- [How a build flows](/internal-engineering/08-compilation-pipeline/) — how compilation, type checking, and code generation proceed.
- [Compiler optimization and guarantees](/internal-engineering/09-optimization-pipeline/) — the optimisations CP3 may apply and the conditions required for each.
- [Generics and the build](/internal-engineering/10-generics-and-the-build/) — the consequences of generics for checking and building.
- [Build cache and reuse](/internal-engineering/11-build-cache/) — how build output is stored under `.cp3/` and when cached output is reused.

For a failure during checking or building, begin with [Diagnostics](./06-diagnostics.md), which explains how to read the first diagnostic and which additional information to collect.
