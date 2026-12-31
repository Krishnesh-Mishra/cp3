---
title: Using packages
---

## Definition

A **dependency** is a library that a project requests by name. CP3 locates the project by looking for its package manifest in the current directory and then its parents. Run installation commands inside the project that needs the library.

The examples use `basickit`, the sample library built in [Authoring packages](../02-authoring-packages/index.md).

```ts
import { add } from "basickit";
```

Three pieces of information make this import work.

1. `config/lock.json` declares which version of `basickit` the project requires.
2. `config/lock.json` records the resolution of that requirement, including the precise package version, source, integrity and outgoing dependency edges.
3. The installed package contains the source and metadata of that resolution.

A dependency of `basickit` itself can have a different version requirement from the application's own dependencies.

## Contents of this chapter

- [Install and import a package](./01-install-and-import.md) — install an archive, a local package or a GitHub release.
- [Package identity and import scopes](./04-package-identity-and-scopes.md) — several versions and packages with similar names.
- [Selecting versions](./05-selecting-versions.md) — exact versions, ranges, and shared resolutions.
- [The lockfile and project restoration](./06-lockfile-and-restore.md) — reproduce a project from its manifest and lock.
- [Link, update, and remove dependencies](./02-link-update-and-remove.md) — develop against a local library and change resolved packages.
- [Run an installed package tool](./03-package-tools.md) — use programs supplied by a package.

## Next step

[Install and import a package](./01-install-and-import.md).
