---
title: Manifest fields
---
`package.json` is the project settings file: one JSON object at the project root. `cp3c init` writes the standard initial version (see [Init](../01-cli-commands/05-init.md)); afterwards the file may be edited directly. This lesson lists every field read by the toolchain, its function, and its default when absent. Fields not listed here are preserved without effect (for example `license`); the build ignores them.

```json
{
  "name": "hello-app",
  "version": "1.0.0",
  "description": "...",
  "author": "...",
  "type": "application",
  "main": "src/index.cp3",
  "scripts": {
    "start": "cp3c run src/index.cp3",
    "verify": "cp3c check src/index.cp3",
    "build": "cp3c build src/index.cp3"
  },
  "build": { "bundleNativeDlls": true }
}
```

## Identity fields

| Field | Meaning | Default / notes |
| --- | --- | --- |
| `name` | Package name. Flows into publish/install output and the `.cp3pak` file name. | Falls back to the project directory's name, then `"package"`. |
| `version` | Package version string. Recorded in the lockfile and package metadata. | `"0.0.0"` when absent (`init` writes `"1.0.0"`). |
| `description`, `author` | Human metadata from `init` prompts/flags. | Carried; not used by the build. `author` is omitted by `init` when empty. |
| `license`, others | Any additional field. | Preserved and has no effect on the build. |

## Shape fields

| Field | Meaning | Default / notes |
| --- | --- | --- |
| `type` | `"application"` (a runnable program) or `"package"` (a library that packs into a `.cp3pak`). | Anything other than exactly `"package"` is treated as an application. A package's entry must export a default; see [Packages and .cp3pak](/package-management/00-overview). |
| `main` | Entry file for bare commands (`cp3c run` with no argument). | `"src/index.cp3"`. The bare-command search order consults `src/index.cp3` **before** this field (see [Run, build, and warm](../01-cli-commands/01-run-build-and-warm.md)). An explicit path argument takes precedence. |

## The type-mode field

| Field | Meaning | Default / notes |
| --- | --- | --- |
| `strictNumericCasts` | **Removed in v0.3.0.** Its presence, with any value, is a hard error: delete the field. Native mode has no implicit conversions at all; typescript mode has no native types. | — |

Each package keeps its own mode when consumed as a dependency; values crossing a package boundary convert by a fixed table (see [Native interop](/package-management/03-native-libraries/)).

## Behaviour fields

| Field | Meaning | Default / notes |
| --- | --- | --- |
| `scripts` | Object of named shell commands. Run them as `cp3c <name>`; `pre<command>`/`post<command>` entries act as lifecycle hooks. | Must be an object whose values are non-empty strings, or invocation fails with a precise message. Full rules: [Scripts and hooks](../01-cli-commands/07-scripts-and-hooks.md). |
| `build.bundleNativeDlls` | Applications: copy native-binding runtime libraries (DLL/shared objects) beside the executable. | `true` when absent or not a boolean. |
| `build.files` | Packages: extra project files packed verbatim into the `.cp3pak`, e.g. `["README.md"]`. | A listed file that does not exist fails the pack with a clear error. |
| `build.cacheBinary` | **No longer used.** The `.cp3pak` format ships no binary cache; package builds warn `build.cacheBinary is ignored` and continue. | Remove it to silence the warning. |
| `build.excludeSource` | **No effect** for source packages (the sources *are* the package). Ignored silently. | — |
| `bin` | Object mapping tool command names to package-relative `.cp3` paths, for packages that ship executables. Read by `cp3c exec <tool>`. | See [Packages and .cp3pak](/package-management/00-overview). |
| `dependencies` | Where the project's packages come from: GitHub releases, `file:` paths, or linked directories. `cp3c update` re-resolves the GitHub ones. | Recorded with hashes in `.cp3/lock.json`; see [Packages and .cp3pak](/package-management/00-overview). |
| `toolchain` | Pin written by `cp3c toolchain use ... --project`: an object `{ "id": "...", "version": "...", "policy": "latest" }` (or `"exact"`). | Read with precedence below the command flag and `CP3_TOOLCHAIN`, above the global config. Full lesson: [Native toolchains](../05-native-toolchains.md). |

## Common pitfalls

- **Retaining `strictNumericCasts` in an older manifest.** It is a hard error by design, so obsolete behaviour cannot enter new semantics unnoticed.
- **Expecting unknown fields to have an effect.** The toolchain reads only the fields listed above. All other fields serve as documentation.
- **Writing a `toolchain` pin for a machine-specific path by hand.** Use of an explicit path with `--project` warns that a machine-specific path is stored in a shared file. Prefer `--global` for machine-specific paths.
