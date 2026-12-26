---
title: Project settings
---
A **project root** contains `package.json`. A program can also depend on tracked files under `.cp3/`. The directory name alone does not tell you whether a file can be regenerated.

## Project layout

```text
readings/
  package.json              Project settings and dependency requirements
  lock.json                 Exact resolutions and native binding records
  src/index.cp3             Application entry
  native/                   Editable native source projects
  .cp3/
    packages/embedded/      Snapshots distributed with the project
    packages/reference/     Restored release dependencies
    native/                 Installed SDK snapshots
    build/                  Generated source
    cache/                  Reusable build products and download cache
    out/                    Executable or package archive
```

`cp3 init` creates the manifest, the entry and Git ignore rules. The other paths appear as the project acquires dependencies or produces build output. Commit the root lockfile, embedded snapshots and required native SDKs with the source. Use [`clean`](../01-cli-commands/04-fmt-and-clean.md) to discard build products and [`install`](../01-cli-commands/10-dependencies.md) to restore referenced packages.

## Lessons in this chapter

1. [Manifest fields](./01-manifest-fields.md) — entry points, package contents and compiler settings.
2. [Environment variables](./04-environment-variables.md) — the `CP3_*` variables read by the compiler from the shell environment.

## The project root rule

Most commands find the project root by walking **upward** from the entry file (or the current directory) to the nearest folder containing `package.json`. Two exceptions are worth knowing now:

- Bare commands with no file (`cp3c run` in a folder) look only in the **current** directory for `src/index.cp3`, `./package.json`, and the conventional names — see [Run, build, and warm](../01-cli-commands/01-run-build-and-warm.md).
- `cp3c clean` works on `./.cp3/` in the current directory only.

An explicit file argument always overrides manifest conveniences: `main` is a fallback for bare commands, never a lock on which file may be built.

## Related pages

- [Manifest fields](./01-manifest-fields.md)
- [Init a project](../01-cli-commands/05-init.md)
- [Packages and .cp3pak](/package-management/00-overview)
- [Build profiles and PGO](../11-build-profiles-and-pgo.md)
- [Build cache and reuse](/internal-engineering/11-build-cache/)
