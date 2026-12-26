---
title: Manifest fields
---
`package.json` is the project settings file: one JSON object at the project root. `cp3c init` writes the standard initial version (see [Init](../01-cli-commands/05-init.md)); afterwards the file may be edited directly. The table below describes fields used by the project, package and build commands.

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

## Build and package fields

| Field | Meaning | Default / notes |
| --- | --- | --- |
| `scripts` | Object of named shell commands. Run them as `cp3c <name>`; `pre<command>`/`post<command>` entries act as lifecycle hooks. | Must be an object whose values are non-empty strings, or invocation fails with a precise message. Full rules: [Scripts and hooks](../01-cli-commands/07-scripts-and-hooks.md). |
| `build.bundleNativeDlls` | Applications: copy native-binding runtime libraries (DLL/shared objects) beside the executable. | `true` when absent or not a boolean. |
| `build.files` | Packages: extra project files packed verbatim into the `.cp3pak`, e.g. `["README.md"]`. | A listed file that does not exist fails the pack with a clear error. |
| `bin` | Object mapping tool command names to package-relative `.cp3` paths, for packages that ship executables. Read by `cp3c exec <tool>`. | See [Packages and .cp3pak](/package-management/00-overview). |
| `dependencies` | Maps direct import names to version requirements. | `install` writes exact resolutions and origins to the root `lock.json`. |
| `native` | Array of native binding names registered in this project. | [Native commands](../01-cli-commands/12-native-projects.md) maintain the matching records under `root.native` in the lockfile. |
| `compiler.allowPerfCost` | Array of acknowledged representation costs. | By default an acknowledgement is required at the declaration for each applicable category. |

## Acknowledging a representation across a package

```json
{
  "compiler": {
    "allowPerfCost": ["heterogeneous-union", "heterogeneous-array"]
  }
}
```

A variable such as `let result: i32 | string = 7;` can store more than one kind of value. CP3 records the active kind with the payload. The first category acknowledges the storage and checks associated with that representation. The second applies to arrays with heterogeneous elements.

A package setting affects declarations in that package. For one declaration, place a directive on the immediately preceding line.

```ts
// @allowPerfCost("heterogeneous-union")
let result: i32 | string = 7;
```

See [CP3422](/api-reference/error-codes/40-types/cp3422/), [CP3423](/api-reference/error-codes/40-types/cp3423/) and [CP3424](/api-reference/error-codes/40-types/cp3424/) for the checks on each category.
