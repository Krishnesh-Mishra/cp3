---
title: Packages and .cp3pak
---
A **package** is a library project: `"type": "package"` in `package.json`, with `export default { ... }` as its entry contract. Building it produces one portable file, a **`.cp3pak`**, instead of an executable. This lesson describes the complete life cycle: authoring a package, packing it, publishing it, installing it, linking it for development, running its tools, and updating it.

There is **no registry**. The `.cp3pak` file itself is the distribution: copy it, attach it to a GitHub release, or hand it over directly.

## Authoring a package

```json
{
  "name": "basickit",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3",
  "typeSystem": "typescript",
  "build": { "files": ["README.md"] }
}
```

```ts
export function add(a: number, b: number): number {
  return a + b;
}
export default { add };
```

- `"type": "package"` selects the package workflow. `cp3c init --type package` scaffolds exactly this (see [Init](./01-cli-commands/05-init.md)).
- The entry module must export a default: `export default { ... }` is mandatory. `cp3c check` warns early when a package entry exports nothing at all; packing requires the default export.
- `build.files` — optional extra files packed verbatim, e.g. `{ "files": ["README.md"] }`. A listed file that does not exist fails the pack.
- `build.cacheBinary` — **no longer used**. The format ships no binary cache; builds warn `build.cacheBinary is ignored` and continue. `build.excludeSource` likewise has no effect (the sources are the package).
- `typeSystem` — the package's own mode (`"typescript"` default, or `"native"`). It ships inside the pak and is the mode the package compiles in for consumers. All fields are described in [Manifest fields](./09-project-settings-and-cache/01-manifest-fields.md).
- `bin` — optional object mapping tool names to `.cp3` paths, for packages that also ship runnable tools (used by `cp3c exec`, below).

## Contents of a `.cp3pak`

A current-format pak is a gzip-compressed archive carrying exactly:

- **`cp3pak.json`** — the container manifest, written first, with integer `formatVersion: 2` and `main` equal to the `main` declared in `package.json` (plus any platform cache claims older toolchains recorded);
- **`package.json`** — verbatim as the author wrote it, `typeSystem` included;
- the **entry's relative-import closure** — every `.cp3` module reachable from the entry through relative imports, stored as plain source at its authored relative path (`src/main.cp3` stays `src/main.cp3`);
- any **native binding members** the module graph resolved (metadata/assets from `import native`), and the `build.files` extras.

Nothing else: no generated signatures stub, no compiled `.cpp`/`.hpp`, no per-platform binaries, no binary cache. A package is its source, its manifest, and a format marker — which is why the same pak installs on any platform: **the consumer compiles it**, with the consumer's own compiler, alongside the consumer's modules.

One mode per package: it compiles in the mode its own manifest records, regardless of the consumer's mode. Values crossing the boundary convert from the declared types on both sides (see [Native interop](./07-native-interop.md)).

## Building and publishing

```sh
cp3c build
cp3c publish
cp3c publish --out ./dist
cp3c publish --out ./basickit.cp3pak --dry-run
cp3c publish --json
cp3c publish --force
```

`cp3c build` in a package project packs `.cp3/out/<name>.cp3pak` (validating the mandatory default export; no C++ compiler involved). `cp3c publish [dir]` runs the same pack operation, then reports the artifact, including its name, version, size, and SHA-256, and copies it if a destination was supplied. There is no upload step; publishing consists of producing and, optionally, copying the file.

Publish flags: `--out <dir|file>` (an existing directory receives `<name>.cp3pak`; an existing file or a path ending in `.cp3pak` is the target itself; any other new path is created as a directory), `--dry-run` (print what would be built/copied, copy nothing), `--json` (machine-readable report), `--force` (overwrite an existing `--out` target instead of refusing).

`[dir]`, when given, is the package directory to publish (the current directory otherwise).

## Installing

```sh
cp3c install ./basickit.cp3pak
cp3c install ./my-package-dir
cp3c install file:./basickit.cp3pak
cp3c install https://github.com/owner/repo
cp3c install https://github.com/owner/repo --auto
cp3c install ./basickit.cp3pak --json
cp3c install ./basickit.cp3pak --force
```

Sources, in the order they are recognised: a local `.cp3pak` file, a local package directory, a `file:` spec, or a public GitHub repository URL (latest non-prerelease release; `.cp3pak` assets are offered through an interactive selector unless `--auto` picks one). A bare package *name* is deliberately not interpreted as a path or a registry lookup; named registry installs do not exist in this version.

Install procedure:

- Local file/directory → copied into `.cp3/packages/<name>/`, recorded in `.cp3/lock.json` with version, `resolved` origin (such as `file:<path>`), and a SHA-256 `integrity` value. GitHub installs additionally record `repo`, `tag`, and `asset` so the same release asset can be re-fetched and hash-verified.
- **The delete-source prompt** (local `.cp3pak` *file* only): on an interactive terminal, before installing, it asks `delete source package file '<path>' after successful install? [y/N]: `. Default **No**. The file is deleted only after a *successful* install and only on an explicit yes. With `--json`, `--auto`, `--yes`, or a non-interactive terminal it never prompts and never deletes.
- Linked packages are never overwritten without `--force`.
- Older v1-format paks are rejected at install with `unsupported .cp3pak formatVersion` and the remedy `rebuild the package with a newer cp3c`. Rebuild from sources with a current compiler.

Install flags: `--auto` (select the GitHub release asset automatically), `--force` (overwrite an existing or linked install), `--json` (machine-readable output, no prompts), `--yes`/`-y` (omit the confirmation prompts). At most one path or URL argument is accepted.

## Linking for development

```sh
cp3c link ../basickit
cp3c link ./basickit.cp3pak --name basickit
cp3c link --list
cp3c unlink basickit
cp3c link --list --json
```

`link` differs from `install` in one significant respect: **no copy is made for directories**. A linked directory package is used in place, so edits are reflected in the next build immediately. This supports the development loop for a library maintained alongside its consumer. A linked `.cp3pak` (immutable input) is instead extracted into `.cp3/link/<name>/` as a refreshable cache. Neither operation accesses a registry, and `unlink` removes only the lock entry and the link cache, never the source directory or artifact file.

Link flags: `--list` (print current links instead of linking; with no path argument), `--name <name>` (record under a different name), `--force` (replace an existing entry), `--json` (machine-readable). Note: `--dry-run` is accepted by the shared parser but **not honoured by `link`/`unlink`** — there is no preview mode; `--list` is the inspection tool.

## Running a package's tool: `exec`

```sh
cp3c exec my-tool -- --verbose-input file.txt
```

A package may declare tools in its manifest:

```json
{ "bin": { "my-tool": "src/tool.cp3" } }
```

`cp3c exec <tool> [args...]` finds an *already installed or linked* package declaring that `bin` command, builds its `.cp3` file through the normal pipeline (a tool is a runnable program even though its package packs as a library), caches the executable in the package `.bin/` directory keyed by source hash plus package version, and runs it with the supplied arguments. Later invocations reuse the cached binary until the tool source changes. `exec` installs and fetches nothing; the package must already be a dependency. An unknown tool name exits `2` with a corrective message. `exec` propagates the tool exit code, as `run` does.

## Updating and upgrading

```sh
cp3c update
cp3c update basickit
cp3c update --dry-run
cp3c update --json
cp3c upgrade
cp3c upgrade --dry-run
cp3c upgrade --yes
```

- `cp3c update [name]` — for each **GitHub** dependency (one, if named), re-resolve to the latest release of the same repository and reinstall when newer than the locked tag; `.cp3/lock.json` updates in place. Local `file:` and linked dependencies are not modified. `--dry-run` previews; `--json` summarises per package (`updated`/`up-to-date`/`skipped`/`error`).
- `cp3c upgrade` — upgrades **cp3 itself** from the latest public GitHub release (`Krishnesh-Mishra/cp3`): Windows x64 runs the release `.msi` via `msiexec /qb`; Linux x64 extracts the tarball and runs its `install.sh`. The asset is verified against the release's `SHA256SUMS-<tag>.txt` before any installer launches. `--dry-run` prints the plan; `--yes` skips confirmation (required when not on a terminal); `--json` reports machine-readably. `upgrade` always checks the network; it does not consult the throttled reminder cache.

## `recompile`: the legacy binary-cache command

```sh
cp3c recompile ./old.cp3pak
```

`recompile` adds (or refreshes) this platform's cached binary inside a pak that carries transpiled C++ (`pak/*.cpp`) — the pre-format-2 layout, and the only layout it can operate on. Current source packages (formatVersion 2, the only new output) ship verified `.cp3` sources and no transpiled C++ and no binary cache; for those it fails with a clear message. The operation is idempotent: an already-current cache leaves the archive byte-identical. (The shared parser accepts `--force` here; the command does not read it.)

Note: if packages are built only with the current compiler, `recompile` is normally not required. It exists so that older paks can gain a platform binary without their original project.

## Lockfile

`.cp3/lock.json` (`lockfileVersion: 1`, entries sorted by name) records, per package: exact `version`, `resolved` origin (`file:<path>` or `github:<owner>/<repo>#<tag>/<asset>`), `integrity` SHA-256, and for links `source: "link"` with `kind` (`directory`/`artifact`) and `target`. Paths inside the project are stored project-relative. A missing lockfile is an empty lock; a malformed one is an error, never silently discarded. Plain `cp3c clean` keeps it; `clean --all` removes it with the packages it describes.

## Related pages

- [Manifest fields](./09-project-settings-and-cache/01-manifest-fields.md)
- [Native interop](./07-native-interop.md)
- [CLI commands](./01-cli-commands/index.md)
- [Quick start](../quick-start.md)
