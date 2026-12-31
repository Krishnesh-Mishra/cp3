---
title: Project settings
---
A **project root** contains `config/package.json`. A program can also depend on tracked files under `.cp3/`. The directory name alone does not tell you whether a file can be regenerated.

## Project layout

```text
readings/
  config/
    package.json            Identity, entry and compiler range
    build.json              Build profiles and target settings
    scripts.json            Custom commands and hooks
    lock.json               Requirements, resolutions and native bindings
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

`cp3 init` creates these four files, the entry and Git ignore rules. The other paths appear as the project acquires dependencies or produces build output. Commit the configuration folder, embedded snapshots and required native SDKs with the source. Use [`clean`](../01-cli-commands/04-fmt-and-clean.md) to discard build products and [`install`](../01-cli-commands/10-dependencies.md) to restore referenced packages.

## Lessons in this chapter

1. [Manifest fields](./01-manifest-fields.md) — entry points, package contents and compiler settings.
2. [Environment variables](./04-environment-variables.md) — the `CP3_*` variables read by the compiler from the shell environment.

## The project root rule

Most commands find the project root by walking **upward** from the entry file (or the current directory) to the nearest folder containing `config/package.json`. Bare commands use the project entry. An explicit file selects another entry. `cp3c clean` operates on the current directory.

## Inspect configuration

Run `cp3c config check` to validate project settings and the lock. Use `cp3c config show --profile debug` to see the merged settings on this machine. The VS Code extension associates the four files with bundled JSON schemas. Use completion to find optional keys and hover for their meanings. Diagnostics identify invalid values and unknown profile settings.

## Related pages

- [Manifest fields](./01-manifest-fields.md)
- [Init a project](../01-cli-commands/05-init.md)
- [Packages and .cp3pak](/package-management/00-overview)
- [Build profiles and PGO](../11-build-profiles-and-pgo.md)
- [Build cache and reuse](/internal-engineering/11-build-cache/)
