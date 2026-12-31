---
title: "Command-line interface"
---

CP3 uses the same project files when checking a program, running it during development and preparing a release. The `cp3` launcher forwards compiler commands to `cp3c`. The launcher also provides `cp3 doctor` for inspecting an installation. Compiler diagnostics use the executable name `cp3c`.

## From a project to an executable

```sh
cp3 init readings --yes
cd readings
cp3 check
cp3 run
cp3 build
```

1. `init` writes a project manifest, a source entry and Git ignore rules. The **manifest** is the `config/package.json` file that describes the project.
2. `check` loads the entry and its imports. It reports errors in the source before the program runs.
3. `run` builds the program and starts the executable. It uses the incremental profile by default. A second run can reuse output from the first.
4. `build` produces a release executable in `.cp3/out/`. In a project with `"type": "package"` it produces a source archive for other projects to install.

A **profile** is a set of compilation settings. To test the release profile with the same input, use `cp3 run --release`. To produce an executable with debugging information, use `cp3 build --debug`.

## Choose a command

| Task | Commands |
| --- | --- |
| [Start a project](./01-cli-commands/05-init.md) | `init`, [`create`](./01-cli-commands/05a-create.md) |
| [Build or run](./01-cli-commands/01-run-build-and-warm.md) | `check`, `run`, `build`, `warm`, `dev` |
| [Maintain a project](./01-cli-commands/04-fmt-and-clean.md) | `fmt`, `clean`, [`test`](./01-cli-commands/06-test.md) |
| [Manage dependencies](./01-cli-commands/10-dependencies.md) | `install`, `tree`, `update`, `remove` |
| [Develop and distribute a library](./01-cli-commands/11-package-tools.md) | `link`, `unlink`, `exec`, `publish` |
| [Bind a native library](./01-cli-commands/12-native-projects.md) | `native-install`, `init-native` |
| [Connect an editor](./01-cli-commands/08-editor-lsp-and-dap.md) | `editor-plugin`, `lsp`, `dap` |
| [Inspect or update CP3](./01-cli-commands/09-docs-version-help.md) | `help`, `version`, `docs`, `upgrade` |

## Reading the output

A **diagnostic** identifies a problem, often with a source location and a code such as `CP3401`. Start with [Diagnostics](./06-diagnostics.md) to interpret it or use the [error code reference](/api-reference/error-codes/00-overview/). A process can also fail after compilation. For example, `run` returns the exit status of the program it started.

[Project settings](./09-project-settings-and-cache/index.md) describes the files CP3 reads. [Build profiles](./11-build-profiles-and-pgo.md) explains which options affect the executable. To trace a source change through compilation, see [Generated C++ inspection](./10-generated-cpp-inspection.md) and [Build cache and reuse](/internal-engineering/11-build-cache/).
