---
title: "The .cp3/ folder"
---
All compiler output for a project is stored in one folder at the project root: `.cp3/`. Source files and settings remain outside it. Deleting the entire folder is safe; the next build recreates the required contents. Deletion may lose cached build speed and installed packages, but never source code.

## Examples

```sh
cp3c build
ls .cp3
cp3c clean
cp3c clean --all
```

## Contents by entry

| Entry | Holds | Created by | Removed by |
| --- | --- | --- | --- |
| `.cp3/build/` | Generated C++ for project modules and installed package sources; the shared header (`cp3_program.hpp` in incremental builds); the precompiled-header files; the `_runtime/` mirror when `--show-runtime` was used. | Every build/run | `clean`, `clean --all`; also cleared at the start of every release build |
| `.cp3/cache/` | Compiled objects mirroring the source tree; stock runtime objects under `_runtime/`; the build manifest; the link stamp; the link-arguments response file when the object list is long. | Incremental builds | `clean`, `clean --all`; cleared by release builds |
| `.cp3/out/` | The linked executable (`<entry-name>`, with `.exe` on Windows), or `<name>.cp3pak` for package projects. | `build`, `run`, `warm` (link), package `build` (pack) | `clean`, `clean --all` |
| `.cp3/packages/<name>/` | Installed (unpacked) packages. Their sources compile as part of the project build. | `cp3c install` | `clean --all` only |
| `.cp3/native/<id>/` | Native SDK bindings from `cp3c native-install`: generated surface plus `native.json`. | `native-install` | `clean --all` only (plain `clean` keeps them deliberately) |
| `.cp3/link/<name>/` | Extracted `.cp3pak` link caches for `cp3c link`ed artifacts. | `link` (artifact links) | `cp3c unlink <name>` — never by `clean` |
| `.cp3/lock.json` | The lockfile: per package, version, origin (`resolved`), integrity hash, and GitHub/link records. `lockfileVersion: 1`, entries sorted by name. | `install`, `link`, `update` | `clean --all` only |
| `.cp3/pgo/` | `default.profdata` (auto-detected by release builds) and `raw/` (instrumentation output of `--pgo-generate` with no directory). | Manual placement / PGO builds (see [Build profiles and PGO](../11-build-profiles-and-pgo.md)) | Not removed by `clean` (it is training data, not build output) |
| `.cp3/tmp/` | Scratch space for in-flight downloads during GitHub installs. | `install` (GitHub) | Transient; ignore it |

## Cleaning levels

`cp3c clean` (current directory's `.cp3/` only — it does not search upward):

- removes `build/`, `cache/`, `out/`;
- keeps `native/`, `packages/`, `link/`, `lock.json`, `pgo/`.

`cp3c clean --all` additionally removes `packages/`, `native/`, and `lock.json`. It still keeps `link/` caches (remove those per-package with `unlink`) and `pgo/` training data.

Each removal is reported on standard error. Procedure: for a stale build, run `cp3c clean`; for an invalid installation state, run `cp3c clean --all` and reinstall.

## Common pitfalls

- **Committing `.cp3/` to version control.** It contains machine state: absolute paths, timestamps in cache keys, and platform binaries. Exclude it; `cp3c clean` regenerates it.
- **Editing files inside `.cp3/` manually.** Generated C++, objects, manifests, and the runtime mirror are rebuilt or ignored. The mirror under `build/_runtime/` includes a README stating that edits have no effect.
- **Running `clean` from a subdirectory and concluding that it "does nothing".** It removes only `./.cp3/`. Run it at the project root.
- **Expecting `--all` to remove link caches.** By design it does not; `cp3c unlink <name>` performs that removal.

## Separation of `build/` and `cache/`

`build/` holds *text* (generated C++ available for reading); `cache/` holds *machine code and bookkeeping data* (objects, manifest, stamps). Release builds clear both before rebuilding, so a release binary cannot combine objects from a previous build with current sources. Incremental builds retain both and let the manifest determine reuse; that mechanism is the subject of the next lesson. The division of the runtime mirror (`build/_runtime/` for reading, `cache/_runtime/` for linking) follows the same text-versus-objects distinction.

## Related pages

- [How reuse decides](./03-how-reuse-decides.md)
- [Format and clean](../01-cli-commands/04-fmt-and-clean.md)
- [Packages and .cp3pak](../12-packages.md)
