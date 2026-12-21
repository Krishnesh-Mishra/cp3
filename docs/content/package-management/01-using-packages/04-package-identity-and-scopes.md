---
title: Package identity and import scopes
---

## Definition

An **import scope** is the set of direct dependencies visible to a project or package. CP3 resolves an import using the owner of the source file containing the import.

A package has its own name and version. Its canonical source identity is also significant. Two authors can independently publish a package named `logger`. Those releases may expose different APIs and represent distinct libraries, even if they happen to have the same version number.

## Two packages asking for the same library

Consider an application that uses an analytics package. Analytics also uses a logger.

```text
Application
├── logger 2.0.0 (from repository A)
└── analytics 1.0.0
    └── logger 1.0.0 (from repository A)
```

The application's import is:

```ts
import { write } from "logger";
```

An analytics source file can contain exactly the same import:

```ts
import { write } from "logger";
```

The application resolves to Logger 2.0.0, while the analytics file resolves to Logger 1.0.0. Each owner selects its own locked dependency edge.

## How the reference store holds several copies

GitHub assigns a repository ID. CP3 uses the ID in the reference store. For these illustrative repository IDs, the previous graph can occupy:

```text
.cp3/packages/reference/
├── G-123/logger/1.0.0/
├── G-123/logger/2.0.0/
└── G-456/analytics/1.0.0/
```

The `G-` prefix identifies the GitHub source namespace. A path differentiates two versions of the same library, and also distinguishes a library from a different GitHub repository.

If a second dependency selects Logger 1.0.0 from the same repository with the same verified artifact, both reference edges can use one installed copy.

## Embedded dependencies

A package may contain dependencies as snapshots. For example, a package named `sdk` may embed a local logger.

```text
sdk/
└── .cp3/packages/embedded/
    └── logger/1.2.3/
        ├── cp3pak.json
        └── src/
```

The logger is part of the SDK package's content. It belongs to that package's scope. A different library elsewhere in the application can use a logger of its own, including a logger with the same name and version from another source.

## Direct import names and aliases

Within a single owner, each dependency uses a unique import name. For example, an application that intentionally uses two similarly named packages can declare them under `logger` and `logger-alt`.

```ts
import { write } from "logger";
import { logEvent } from "logger-alt";
```

Choose an alias when adding the second dependency so the source is unambiguous. The lockfile distinguishes the alias, actual package name and source. Different package instances can also expose types with different identities. Follow the public types of the package you imported.

## Common pitfalls

- **Importing a transitive dependency by guessing its name.** The application should declare its own dependency before importing it directly.
- **Treating a version alone as identity.** The repository and package name are also part of the resolved identity.
- **Assuming an application's new dependency changes another package's imports.** Each package has separate locked edges.

## Next step

[Selecting versions](./05-selecting-versions.md) explains how those edges are chosen.
