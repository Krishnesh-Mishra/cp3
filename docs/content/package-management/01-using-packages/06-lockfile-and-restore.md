---
title: The lockfile and project restoration
---

## Definition

The **lockfile** is the generated `config/lock.json` in the project. It records the exact resolved dependencies, their origins, content integrity, and the edges between them. It also records native SDK snapshots.

Direct version requirements live in `root.requirements`. Install development tools with `cp3c install ../tool --dev` to record them in `root.devDependencies` and leave them out of the published dependency graph. The resolved keys for both groups live in `root.dependencies`. Commit the lockfile. Deleting it loses declarations as well as resolutions.

Use `cp3c install --frozen` in CI. It requires a lockfile, restores the recorded graph and fails if restoration would change the lock. A corrupt lock must be repaired or restored from Git.

## Read the graph

Consider an application that embeds a local logger and references a remote Kafka package. The relevant lockfile fields look like this. IDs and integrity hashes are illustrative.

```json
{
  "lockfileVersion": 2,
  "root": {
    "requirements": { "logger": "1.2.3", "kafka": "^2.1.0" },
    "devDependencies": {},
    "dependencies": {
      "logger": "embedded/logger/1.2.3",
      "kafka": "reference/G-67890/kafka/2.1.0"
    },
    "native": {}
  },
  "packages": {
    "embedded/logger/1.2.3": {
      "name": "logger",
      "version": "1.2.3",
      "mode": "embedded",
      "origin": { "kind": "local", "path": "../logger" },
      "integrity": "sha256:2222222222222222222222222222222222222222222222222222222222222222",
      "snapshotIntegrity": "sha256:2222222222222222222222222222222222222222222222222222222222222222",
      "dependencies": {}
    },
    "reference/G-67890/kafka/2.1.0": {
      "name": "kafka",
      "version": "2.1.0",
      "mode": "reference",
      "origin": {
        "kind": "github-release",
        "repositoryId": "67890",
        "repository": "https://github.com/example/kafka",
        "private": false,
        "tag": "v2.1.0",
        "asset": "kafka.cp3pak"
      },
      "integrity": "sha256:1111111111111111111111111111111111111111111111111111111111111111",
      "snapshotIntegrity": "sha256:3333333333333333333333333333333333333333333333333333333333333333",
      "dependencies": {}
    }
  }
}
```

The keys under `packages` correspond to paths relative to the project's `.cp3/packages/` directory.

- `root.dependencies` maps the project's import names to installed package instances.
- Each instance records its own exact version and origin.
- A reference's `integrity` identifies the release archive, while `snapshotIntegrity` records the extracted content when available. An embedded instance uses the snapshot's hash as its integrity.
- The instance's `dependencies` map connects its own import names to other instances.
- `root.native` records native bindings owned by the root project.

The CLI writes these records. Inspect them when investigating a dependency chain, and change the requirements or source through the CLI.

## Clone and restore a project

The project is designed to be reproducible from its tracked files.

```text
application/
├── config/
│   ├── package.json
│   ├── build.json
│   ├── scripts.json
│   └── lock.json
├── src/
├── native/
└── .cp3/
    ├── native/
    └── packages/
        └── embedded/
```

A project may omit any directory it does not use. Commit the embedded and native snapshots you intend to share.

After cloning the project, enter its directory and run:

```sh
cp3c install
```

CP3 checks the locked requirements and the tracked snapshots. It restores missing referenced packages from their recorded release artifacts or verified local cache. The original author's local package directory is unnecessary when its embedded snapshot is present. A private reference still requires access to its artifact.

## Git tracking

| Path | Keep in Git? |
| --- | --- |
| `config/`, `src/` | Yes |
| `native/` source projects | Yes |
| `.cp3/native/` installed SDK snapshots | Yes |
| `.cp3/packages/embedded/` | Yes |
| `.cp3/packages/reference/` | No |
| `.cp3/link/` and `.cp3/lock.json` (local development link state) | No |
| `.cp3/build/`, `.cp3/cache/`, `.cp3/out/`, `.cp3/tmp/` | No |
| `native/<binding>/out/` or configured external output | No |

The parent `.cp3/` and `.cp3/packages/` directories must be traversable by Git's ignore rules. Keep required native binaries and archives in tracked snapshots even if the project uses broad ignore rules for those extensions elsewhere.

## What happens when a restore fails

If the downloaded bytes differ from the recorded integrity or a committed snapshot is missing or changed, resolve the reported error using the original verified content. An author can explicitly refresh a local dependency when deliberately changing its source. A successful restore reproduces the graph already recorded, while an update selects permitted new releases.

## Next step

[Link, update, and remove dependencies](./02-link-update-and-remove.md).
