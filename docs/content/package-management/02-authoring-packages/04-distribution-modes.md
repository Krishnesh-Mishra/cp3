---
title: Distribution modes
---

## Definition

A package can depend on libraries from other authors. A **distribution mode** determines how a dependency reaches consumers of your package.

A **reference** records how to obtain a verified package artifact. An **embedded dependency** contains the package snapshot within the owning package's files. Both are resolved using the same rules for import names and dependency scopes.

| Source | Normal installation choice |
| --- | --- |
| Local package folder or archive | Embedded |
| Public GitHub repository | Reference |
| Private GitHub repository | Author chooses Reference or Embed |

## A package that has both kinds

Consider a package named `sdk` using a local logger and a public Kafka library.

```json
{
  "name": "sdk",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3",
  "dependencies": {
    "logger": "1.2.3",
    "kafka": "^2.1.0"
  }
}
```

When the author installs Logger from a local project, CP3 creates an embedded snapshot. The author's lock can retain the original path for a deliberate refresh later. That local path is not needed by a consumer.

When the author installs Kafka from a public GitHub release, CP3 records its repository ID, the selected version, release tag, asset and integrity. The published package carries the external dependency information so the consumer can install Kafka.

## Choosing how a private dependency travels

For a private GitHub source, choose one of the following modes when adding the dependency. You can select the mode interactively or provide the option explicitly.

```sh
cp3c install https://github.com/owner/private-library --embed
```

- **Reference** — the installed graph records the source. Consumers must have access to the verified release asset.
- **Embed** — the package snapshot travels with the published package. The consumer receives it as part of the archive without needing access to the original private repository. The snapshot may itself contain external dependencies.

Choose embedding only when you have permission to distribute the included package. Authentication stays in the user's authentication store.

## Bundle the entire graph

Sometimes a package should travel with all of its CP3 dependencies. Set the top-level `bundleDependencies` option in the author's manifest.

```json
{
  "name": "sdk",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3",
  "bundleDependencies": true,
  "dependencies": {
    "logger": "1.2.3",
    "kafka": "^2.1.0"
  }
}
```

The packer materializes the complete resolved graph as embedded snapshots. The resulting archive supplies the selected dependencies recursively. Each owner has the same effective import relationships it had in the resolved graph.

With `bundleDependencies: false` or when the setting is omitted, the packer follows the modes already recorded.

Full bundling can increase the archive size. It also changes which code is physically distributed with your package. Inspect the archive's dependencies and check your permission to distribute any private or third-party material.

## Shared instances and cycles

If two references select the same verified release, a consuming project can use one shared instance. Different versions may coexist. A chain such as Kafka 2.0.0 → SDK 1.0.0 → Kafka 1.0.0 contains three distinct instances and is finite.

A chain such as Kafka 2.0.0 → SDK 2.0.0 → Kafka 2.0.0 repeats the same resolved instance on its own dependency path. CP3 rejects that cycle so a pack or install cannot continue expanding indefinitely.

## Common pitfalls

- **Publishing a local origin as the only means to obtain a private library.** Use an embedded snapshot for portable local installs and private dependencies that you are allowed to distribute.
- **Assuming embedding pulls in every external dependency.** A regular embedded package still records any external references of its own. Full bundling includes these recursively.
- **Releasing a snapshot containing machine-specific paths or credentials.** The published manifest uses portable metadata.

## Next step

[The published package format](./05-package-format.md).
