---
title: Project settings
---
A CP3 project consists of two primary elements: a `package.json` file that defines the project, and an entry `.cp3` file that defines the program start point. All other artifacts, including generated C++, cached objects, installed packages, and lockfiles, are working storage created by the compiler under `.cp3/`. This chapter describes the settings file and the environment variables; how the `.cp3/` storage is organised and when cached output is reused is described in [Build cache and reuse](/internal-engineering/11-build-cache/).

## Project layout

```text
my-project/
  package.json          ← project settings (edited manually)
  src/index.cp3         ← program entry (the "main")
  .cp3/                 ← compiler working storage (safe to delete)
```

`cp3c init` creates the first two files; the compiler creates `.cp3/` on demand. If `.cp3/` is incorrect, `cp3c clean` (or `cp3c clean --all`) deletes it and the next build recreates it. Cleaning never modifies source files or settings. The contents of `.cp3/` are described in [Build cache and reuse](/internal-engineering/11-build-cache/).

## Lessons in this chapter

1. [Manifest fields](./01-manifest-fields.md) — every `package.json` field read by the toolchain, its default, and the fields that are now hard errors.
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
