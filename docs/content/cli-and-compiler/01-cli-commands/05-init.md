---
title: Init a project
---
`init` creates a new project: a `package.json` settings file, an initial source file at `src/index.cp3`, and, for library projects, a `README.md`. The project may then be checked and run.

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

Always:

- `<dir>/package.json` — name, `version` `1.0.0`, description, author (only when given), `type`, `main` (`src/index.cp3`), a `scripts` block (`start`, `verify`, `build` invoking `cp3c run|check|build` on the entry), and a `build` block (`{ "bundleNativeDlls": true }` for applications, `{ "files": ["README.md"] }` for packages). All fields are listed in [Manifest fields](../09-project-settings-and-cache/01-manifest-fields.md).
- `<dir>/src/index.cp3` — for an application, a minimal program; for a package, a library entry exporting a sample `add` function.

The scaffold also writes `.gitignore` if absent. It excludes generated build output, downloaded references and local link state while allowing embedded and native snapshots to be tracked. A pre-existing `.gitignore` is preserved even with `--force`.

For `"type": "package"` only: `<dir>/README.md`, listed in `build.files` so it ships inside the package.

If a scaffold file already exists it is left unchanged and reported — unless `--force` (or `-f`) is given, in which case the scaffold files are overwritten. Unrelated files are never touched.

## Flags

| Flag | Default | Meaning |
| --- | --- | --- |
| `--yes`, `-y` | off | Accept all defaults; never prompt. Required for scripts and non-interactive shells to get a deterministic result. |
| `--force`, `-f` | off | Overwrite existing scaffold files instead of leaving them. |
| `--type <application\|package>` | `application` | What kind of project. `package` builds a `.cp3pak` library instead of an executable. |
| `--description <text>` | `a C+++ project` | One-line description written into `package.json`. |
| `--author <who>` | empty (field omitted) | Author written into `package.json`, for example `Name <mail@example.com>`. |

Value flags accept both `--author "Ada"` and `--author="Ada"` forms. Invalid values (for example `--type library`) fail with exit `2` before anything is written.

## Interactive mode

Without `--yes`, the interactive prompts ask for project type, name, description, and author. Scripts can supply `--description` and `--author`.

The project name defaults to the target directory's name (`cp3-app` when the directory has no usable name).

Scaffolds use native numeric types. A package exports an example `add` function with `i32` parameters.

## Output and exit behaviour

- Success prints `initialized cp3 project '<name>' in <dir>` (or `package` for a library) to standard error and exits `0`.
- Existing files left unchanged print `already exists; leaving it unchanged` per file; with `--force`, `overwriting <path>` per file. Overall exit stays `0`.
- Usage problems (too many arguments, bad flag values, cancelled prompt) exit `2`. Write failures exit `1`.

## Common pitfalls

- **Running `init` twice and expecting a merge.** Subsequent runs keep existing files unless `--force` is given. Edits are never merged.
- **Omitting `--yes` in a script.** Without it, a non-terminal run does not prompt, but answers are not controlled. Pass answers as flags in automation.

Everything written by `init` is plain JSON and may be edited afterwards.
