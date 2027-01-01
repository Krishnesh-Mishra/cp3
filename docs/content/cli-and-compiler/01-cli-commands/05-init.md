---
title: Init a project
---
`init` creates a new project: four files under `config/`, an initial source file at `src/index.cp3`, and, for library projects, a `README.md`. The project may then be checked and run.

## Examples

```sh
cp3c init hello-app --yes
cp3c init --yes
cp3c init my-lib --type package --yes
cp3c init web --author "Ada <ada@example.com>" --description "My web app" --yes
cp3c init hello-app --force
cd hello-app
cp3c check src/index.cp3
cp3c run src/index.cp3
```

## Files created

- `config/package.json` describes the project, its main file and the minimum compiler version. See [Manifest fields](../09-project-settings-and-cache/01-manifest-fields.md).
- `config/build.json` sets the default build and run profiles, resource limits, output name and native library bundling. See [Build profiles](../11-build-profiles-and-pgo.md).
- `config/scripts.json` starts with empty `scripts` and `hooks` objects. Use `cp3c run`, `cp3c check` and `cp3c build` directly.
- `config/lock.json` starts with an empty package graph. Commit all four files.
- `src/index.cp3` contains a runnable greeting or a package exporting an `add` function. Packages also get a README.
- `.gitignore` ignores generated state under `.cp3/` while allowing embedded packages and native bindings. Local environment files, profiling data and native output directories are ignored.

Existing files are preserved by default. Even with `--force`, the dependency lock and existing Git ignore rules are preserved.

## Inspect the default build

Here is the generated `config/build.json` for `hello-app`. Change the name or directory under `output` to choose a different executable path. Omitted settings fall back to compiler defaults.

```json
{
  "build": "release",
  "run": "incremental",
  "compiler": {
    "maxMemory": "70%",
    "jobs": "auto"
  },
  "output": {
    "name": "hello-app",
    "directory": ".cp3/out",
    "bundleNativeLibraries": true
  },
  "profiles": {
    "incremental": {
      "optimization": 0,
      "cache": true
    },
    "debug": {
      "optimization": 0,
      "debugSymbols": true,
      "cache": true
    },
    "release": {
      "optimization": 3,
      "lto": true,
      "nativeCPU": true,
      "unrollLoops": true,
      "strictFP": false,
      "pgo": "auto",
      "strip": true
    }
  }
}
```

## Flags

| Flag | Default | Meaning |
| --- | --- | --- |
| `--yes`, `-y` | off | Accept all defaults; never prompt. Required for scripts and non-interactive shells to get a deterministic result. |
| `--force`, `-f` | off | Overwrite existing scaffold files instead of leaving them. |
| `--type <application\|package>` | `application` | What kind of project. `package` builds a `.cp3pak` library instead of an executable. |
| `--description <text>` | `a C+++ project` | One-line description written into `config/package.json`. |
| `--author <who>` | empty string | Author written into `config/package.json`, for example `Name <mail@example.com>`. |

Value flags accept both `--author "Ada"` and `--author="Ada"` forms. Invalid values (for example `--type library`) fail with exit `2` before anything is written.

## Interactive mode

Without `--yes`, the interactive prompts ask for project type, name, description, and author. For packages it also asks whether the package is private or public. Applications start private and noninteractive packages start public. This metadata has no effect on Git or publishing. Scripts can supply `--description` and `--author`.

The project name defaults to the target directory's name (`cp3-app` when the directory has no usable name).

Scaffolds use native numeric types. A package exports an example `add` function with `i32` parameters.

## Output and exit behaviour

- Success prints `initialized cp3 project '<name>' in <dir>` (or `package` for a library) to standard error and exits `0`.
- Existing files left unchanged print `already exists; leaving it unchanged` per file; with `--force`, `overwriting <path>` per file. Overall exit stays `0`.
- Usage problems (too many arguments, bad flag values, cancelled prompt) exit `2`. Write failures exit `1`.

## Common pitfalls

- **Running `init` twice and expecting a merge.** Subsequent runs keep existing files unless `--force` is given. Edits are never merged.
- **Omitting `--yes` in a script.** Without it, a non-terminal run does not prompt, but answers are not controlled. Pass answers as flags in automation.

Edit the project, build and script settings directly. Use package commands to maintain the lockfile.

## Start from an example

Use `cp3c create hello-world readings` to copy the bundled example into a new directory. Run `cp3c run` inside `readings` to use its configured entry. For library examples the suggested command is `cp3c build`. If the template uses its project name as the output name, the copy uses the new name too. A custom output name stays unchanged.
