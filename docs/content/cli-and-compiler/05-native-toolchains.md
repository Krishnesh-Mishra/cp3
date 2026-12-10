---
title: Native toolchains
---
CP3 translates the program to C++, but C++ text is not yet a runnable program. The final stages, compiling each C++ file to machine code and linking the objects into one executable, are performed by a separate, general-purpose C++ compiler called **Clang**. Clang together with its linker and libraries is called a **toolchain**. This lesson describes how to locate the toolchain, inspect it, and select the toolchain used by each build.

## Contents of a CP3 installation

A full CP3 installation includes a private, versioned toolchain beside the compiler: a Clang driver, the LLD linker, libclang (needed by native binding generation), and target headers/libraries in a sysroot (the directory of system headers and libraries the compiler reads). It works offline after installation, and `cp3c run`, `cp3c build`, and header parsing in `cp3c native-install` use those files by default.

On Windows the target is **MinGW-w64 GNU with the UCRT** (the universal C runtime); generated programs do not link against MSVC runtimes. Development/source builds may instead use a system Clang **16 or newer** with a compatible C++ toolchain — older Clang versions are found by probes but reported unusable. macOS uses the system libc++/STL; Linux uses the system STL.

## Inspection

```sh
cp3c toolchain list
cp3c toolchain list --json
cp3c toolchain detect
cp3c toolchain current
cp3c toolchain
```

- `toolchain` with no arguments prints the effective choice in **one line** when a bundled toolchain exists (this is the form packaging scripts and `cp3c toolchain current` consume verbatim); in a source build with no bundled toolchain it opens the interactive selector instead.
- `toolchain list` prints the candidate table (each candidate: `ready`, `not usable`, or `missing`, with the reason), installed versions, the saved global and project choices, the effective choice and its source, and version details. `--json` gives the machine-readable form.
- `toolchain detect` shows what automatic discovery finds (the newest usable system Clang, validated by compiling, linking, and running a small C++20 probe), alongside the effective choice.
- `toolchain current` prints exactly one line: the effective choice plus where it came from.

Note the distinction shown by `list`: **"found" is not "ready."** A compiler may be installed yet unable to serve the active target (too old, or wrong target). The table states this explicitly; record the exact version and path when comparing builds.

## Choose a toolchain

```sh
cp3c toolchain use clang
cp3c toolchain use clang@18
cp3c toolchain use C:\llvm\bin\clang++.exe
cp3c toolchain use clang@18 --project
cp3c toolchain use clang --global
cp3c toolchain clear --project
cp3c toolchain clear
```

Three spellings of the choice (**spec**):

1. `clang` — the family only; the newest usable version wins ("latest" policy).
2. `clang@18` — a specific major version ("exact" policy).
3. An explicit path to a `clang++` executable ("custom").

Saving needs a **scope** — where the choice is remembered:

- `--project`: in the project `package.json`, as a `"toolchain"` object. Appropriate for shared, reproducible builds in which all contributors and CI use one compiler. Requires a `package.json`; without one it is a usage error.
- `--global`: in the user config file, for all projects on this machine.
- No scope flag: inside a project a scope must be supplied (the command does not infer it); outside any project it defaults to global.

`toolchain clear` removes saved choices: with `--project`, only the project pin; with `--global`, only the global pin; with no flag, both reachable pins. It then reports what was cleared, or `no saved toolchain choice`.

The single-command alternative requires no saved choice:

```sh
cp3c build --toolchain clang@18
cp3c run --toolchain C:\llvm\bin\clang++.exe app.cp3
```

These use that Clang for this command only and are validated before taking precedence (see Precedence below).

## Storage locations for toolchain choices

- **Project pin:** the `"toolchain"` object in `package.json`, for example `{ "id": "clang", "version": "18", "policy": "exact" }` (`toolchain use` writes it; see [Manifest fields](./09-project-settings-and-cache/01-manifest-fields.md)).
- **Global pin:** a plain `key=value` file named `toolchain.conf` holding `id`, `version`, `policy`, `program`, and a `saved` date. Its directory is `%APPDATA%\cp3` on Windows, `$XDG_CONFIG_HOME/cp3` (or `~/.config/cp3`) elsewhere; the environment variable **`CP3_CONFIG_DIR`** overrides the directory (used by tests and CI). If no home directory is determinable, the fallback is `./.cp3-config`.
- **Environment pin:** **`CP3_TOOLCHAIN`** accepts the same spec spellings (`clang`, `clang@18`, a path) for one shell session.
- **Bundled toolchain:** expected beside the executable as `toolchain/` with `bin/clang++`, `bin/ld.lld`, `sysroot/`, and `version.txt`; a missing piece means "not a bundled install", not an error.

## Precedence

Resolution proceeds once, in the following order; the first usable source prevails, and an unusable saved choice is reported and skipped in favour of the next source:

1. `--toolchain` on this command line;
2. `CP3_TOOLCHAIN`;
3. the project's `package.json` `"toolchain"` pin;
4. the global `toolchain.conf`;
5. the private Clang bundled with this installation;
6. automatic detection (newest usable system Clang).

`cp3c toolchain list` and `toolchain current` always show the effective choice **and its source**.

**Strict pins.** A saved *exact* pin (`clang@18`) that no longer matches anything normally falls back to a usable compiler **with a warning**. `--strict-toolchain` (valid on build commands) turns that fallback into a hard failure:

```sh
cp3c build --strict-toolchain
```

Use it in CI when an unreported substitution of the compiler would invalidate results. A `latest` family choice also prefers the bundled Clang when one exists.

## If no compiler is found

Run `cp3c toolchain select` (or `cp3c toolchain` in a source build). On a terminal, the selector offers detected compilers and may offer to install Clang through the platform package manager after confirmation. Without a terminal, it presents numbered choices. Nothing is installed without confirmation.

## Requirements and platform notes

- Minimum system Clang major version: **16**. Probes reject older drivers as unusable.
- Release builds add machine-specific flags (`-march=native`, or `-mcpu=native` on ARM). Such a binary may not run on a different CPU — use `--no-native` for portable binaries (see [Build profiles and PGO](./11-build-profiles-and-pgo.md)).
- Windows targets MinGW-w64/UCRT only for generated programs; on Windows the build also links statically and names `winpthread` explicitly, and prefers `ld.lld` when it sits beside the compiler.

## Troubleshooting

1. Name the failing stage first (see [How a build flows](./02-compilation-pipeline/index.md)): a `CP3xxxx` code is a CP3-side error; a `.cpp` diagnostic is this step; `undefined symbol` is linking.
2. For a native compile failure, preserve the first diagnostic, the full command (`--verbose` prints it), the generated source path, and the toolchain version (`cp3c toolchain current`).
3. For a link failure, keep the search paths (`-L` directories), link order, and the complete link command.
4. Do not hand-edit generated `.cpp` files to work around a toolchain problem; fix the CP3 source or the toolchain choice.

## Target in compiler identity and cache keys

The same `clang++` program under a different target triple produces different objects, so the build cache keys objects by compiler **plus target flags plus language standard (`-std=c++23`)** — not by program path alone. Switching targets therefore retires cached objects automatically. On the bundled Windows target the triple is `x86_64-w64-windows-gnu` (or ARM64), and the driver is invoked with `--no-default-config`, an explicit `--target`, and `--sysroot`. This also explains why a "same compiler, different project settings" machine can legitimately produce cache misses.

## Related pages

- [CLI commands](./01-cli-commands/index.md)
- [Build profiles and PGO](./11-build-profiles-and-pgo.md)
- [Project settings and build cache](./09-project-settings-and-cache/index.md)
- [How a build flows](./02-compilation-pipeline/index.md)
