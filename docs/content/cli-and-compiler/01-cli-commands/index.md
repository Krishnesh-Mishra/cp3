---
title: CLI commands
---
This chapter describes `cp3c` commands, one command at a time.

## Command line structure

Each **command** is a verb such as `run`, `build`, or `check`, entered on one line. The command may be followed by:

- a **file** — the `.cp3` program to process;
- **flags** — options that modify one setting, usually beginning with `--`;
- **program arguments** — arguments intended for the program, not for the compiler. Every item after a lone `--` is a program argument. The compiler stops parsing flags at that point.

```sh
cp3c run app.cp3 --release
cp3c run app.cp3 -- --verbose-input hello
```

In the second line, `--verbose-input` is *not* a compiler flag. It is passed to the program because it follows `--`. Common pitfall: omitting `--`. The compiler then reports an "unknown option" for an argument intended for the program.

## Help and version placement

Use any of these forms for the compiler as a whole.

```sh
cp3c help
cp3c --help
cp3c -h
cp3c version
cp3c --version
cp3c -v
```

After a command, the meaning depends on the command. For example, `cp3c -v` prints the compiler version, `cp3c run -v` requests verbose build output, and `cp3c install --version "^1.2.0"` supplies a dependency requirement when adding a source.

`create`, `docs`, `native-install` and `init-native` provide their own `--help`. Use `cp3c help` for the shared options. The editor transports `lsp` and `dap` accept only `--stdio`.

## Exit codes

Every command terminates with a number called the **exit code**. Terminals and scripts may test this value:

- `0` — success. The operation completed.
- `1` — compile error. The source code, or a library used by the program, was rejected; diagnostics were printed.
- `2` — usage error. The command line was incorrect: unknown flag, missing file argument, or conflicting flags.

Two commands also pass through a program exit code: `cp3c run` and `cp3c exec` return **the program exit code** when the program runs. Accordingly, `cp3c run app.cp3` exiting with `7` normally indicates that the program selected `7`, not that the compiler failed.

## Shared flags and ignored flags

Most built-in commands accept the same set of flags. Consequently, `cp3c build --all` is accepted without error even though `--all` has an effect only for `cp3c clean`; `build` ignores it. The same applies to other flags outside the command being run: for example, `cp3c check --release` is equivalent to `cp3c check`.

Absence of an error does not establish that a flag had an effect. Each lesson below lists only the flags honoured by its command. Where a flag is accepted but ignored, the lesson states that fact.

A few parser rules apply everywhere:

- `--release`, `--debug`, and `--incremental` cannot be combined; giving two is a usage error.
- `--pgo` and `--pgo-generate` cannot be combined.
- `--pgo-generate` needs the release profile.
- Most value flags accept both `--name value` and `--name=value`.

Each lesson below states the default value of every flag it lists.

## Command reference

| Lesson | Commands | Function |
| --- | --- | --- |
| [Run, build, and warm](./01-run-build-and-warm.md) | `run`, `build`, `warm` | Build a program; run it (`run`), retain the executable (`build`), or prepare all artifacts in advance (`warm`). |
| [Check](./02-check.md) | `check` | Verify the source without completing the build. |
| [Dev mode](./03-dev.md) | `dev` | Rebuild and restart automatically after each save. |
| [Format and clean](./04-fmt-and-clean.md) | `fmt`, `clean` | Format the source text; remove build output. |
| [Init](./05-init.md) | `init` | Create a new project with initial files. |
| [Test](./06-test.md) | `test` | Discover test files, build and run each one, and report results. |
| [Project configuration](../09-project-settings-and-cache/index.md) | `config show`, `config check` | Inspect and validate project settings. |
| [Scripts and hooks](./07-scripts-and-hooks.md) | `script`, any script name | Run scripts stored in `config/scripts.json`. |
| [Editor, LSP, and DAP](./08-editor-lsp-and-dap.md) | `editor-plugin`, `lsp`, `dap` | Connect editors: install the extension, serve language features, and support debugging. |
| [Docs, version, help](./09-docs-version-help.md) | `docs`, `version`, `help` | Read the bundled guide; report the compiler version. |
| [Create from an example](./05a-create.md) | `create` | Copy a starter into a project directory. |
| [Dependencies](./10-dependencies.md) | `install`, `tree`, `update`, `remove` | Resolve and inspect the package graph. |
| [Package tools](./11-package-tools.md) | `publish`, `link`, `unlink`, `exec` | Distribute a library or run its tools. |
| [Native projects](./12-native-projects.md) | `init-native`, `native-install` | Build or import a native SDK. |

See [Package Management](/package-management/00-overview) for package commands and native bindings. [Build profiles and PGO](../11-build-profiles-and-pgo.md) covers build flags such as `--release`, `--no-lto`, and `--pgo`.

## File shorthand

The verb `run` may be omitted:

```sh
cp3c app.cp3 one two
```

This is equivalent to `cp3c run app.cp3 one two`: the compiler builds the file and the program receives `one` and `two` as arguments. A bare `.cp3` path is the only shorthand; no shorthand exists for `build` or `check`.

## Project scripts

If a project defines a named script in `config/scripts.json`, entering its name runs the script: `cp3c start`. Built-in command words remain reserved; a script cannot shadow `run`. [Scripts and hooks](./07-scripts-and-hooks.md) states the exact rule, including the precedence of built-in commands.

## Related pages

- [How a build flows](/internal-engineering/08-compilation-pipeline/)
- [Build profiles and PGO](../11-build-profiles-and-pgo.md)
- [Project settings](../09-project-settings-and-cache/index.md)
- [Quick start](../../quick-start.md)
