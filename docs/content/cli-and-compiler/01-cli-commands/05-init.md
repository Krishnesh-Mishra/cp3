---
title: Init a project
---
`init` creates a new project: a `package.json` settings file, an initial source file at `src/index.cp3`, and, for library projects, a `README.md`. The project may then be checked and run.

## Examples

```sh
cp3c init hello-app --yes
cp3c init --yes
cp3c init my-lib --type package --yes
cp3c init web --type-system typescript --author "Ada <ada@example.com>" --description "My web app" --yes
cp3c init hello-app --force
cd hello-app
cp3c check src/index.cp3
cp3c run src/index.cp3
```

## Files created

Always:

- `<dir>/package.json` — name, `version` `1.0.0`, description, author (only when given), `type`, `main` (`src/index.cp3`), `typeSystem` (default below), a `scripts` block (`start`, `verify`, `build` invoking `cp3c run|check|build` on the entry), and a `build` block (`{ "bundleNativeDlls": true }` for applications, `{ "files": ["README.md"] }` for packages). All fields are listed in [Manifest fields](../09-project-settings-and-cache/01-manifest-fields.md).
- `<dir>/src/index.cp3` — for an application, a minimal program; for a package, a library entry exporting a sample `add` function.

For `"type": "package"` only: `<dir>/README.md`, listed in `build.files` so it ships inside the package.

If a scaffold file already exists it is left unchanged and reported — unless `--force` (or `-f`) is given, in which case the scaffold files are overwritten. Unrelated files are never touched.

## Flags

| Flag | Default | Meaning |
| --- | --- | --- |
| `--yes`, `-y` | off | Accept all defaults; never prompt. Required for scripts and non-interactive shells to get a deterministic result. |
| `--force`, `-f` | off | Overwrite existing scaffold files instead of leaving them. |
| `--type <application\|package>` | `application` | What kind of project. `package` builds a `.cp3pak` library instead of an executable. |
| `--type-system <typescript\|cpp\|rust>` | `typescript` | Supply the type-system answer in advance. See the vocabulary mismatch below. |
| `--description <text>` | `a C+++ project` | One-line description written into `package.json`. |
| `--author <who>` | empty (field omitted) | Author written into `package.json`, for example `Name <mail@example.com>`. |

Value flags accept both `--author "Ada"` and `--author="Ada"` forms. Invalid values (for example `--type library`) fail with exit `2` before anything is written.

## Interactive mode

On a terminal without `--yes`, `init` asks five questions in order — type, name, description, author, type system — using arrow-key menus for the two choice questions (numbered fallback when input is piped). Pressing cancel (q/Esc in a menu) aborts with "init cancelled; nothing written" and exit `2`. Flags supply answers in advance: `--type-system`, `--description`, and `--author` exist precisely so scripts and pipes can answer without a terminal.

The project name defaults to the target directory's name (`cp3-app` when the directory has no usable name).

## `--type-system` vocabulary mismatch

The flag and the settings file currently use **different vocabularies**, and both are real:

- The **flag** `--type-system` accepts exactly `typescript`, `cpp`, or `rust` (default `typescript`), as the parser and `cp3c help` state. The interactive menu offers the same three words.
- The **`package.json` field** `typeSystem`, which the flag's answer is written into verbatim, accepts only `typescript` or `native` when a project is later loaded. The old values `cpp` and `rust` are hard errors at project load.

Consequently, `cp3c init --type-system cpp` completes scaffolding, but the first `check`/`run`/`build` operation in that project fails with a `"typeSystem" ... is no longer supported` error indicating that the manifest must be changed to `"native"`.

Pass `--type-system typescript` (the default) for a default project. To obtain native numeric types, edit the generated `package.json` to `"typeSystem": "native"` after scaffolding. Do not pass `cpp` or `rust` if a working native project is required.

## Output and exit behaviour

- Success prints `initialized cp3 project '<name>' in <dir>` (or `package` for a library) to standard error and exits `0`.
- Existing files left unchanged print `already exists; leaving it unchanged` per file; with `--force`, `overwriting <path>` per file. Overall exit stays `0`.
- Usage problems (too many arguments, bad flag values, cancelled prompt) exit `2`. Write failures exit `1`.

## Common pitfalls

- **Running `init` twice and expecting a merge.** Subsequent runs keep existing files unless `--force` is given. Edits are never merged.
- **Omitting `--yes` in a script.** Without it, a non-terminal run does not prompt, but answers are not controlled. Pass answers as flags in automation.
- **Use of `cpp`/`rust` values.** These values produce a project that fails at load, as described above.

## Prompt order and file format

The question order (type → name → description → author → type system) and the written `package.json` structure follow the CLI contract (§5.1) used by the rest of the toolchain. Everything written by `init` is plain JSON and may be edited afterwards; the compiler reads the file contents, not the history of creation.
