---
title: Selecting versions
---

## Definition

A **version requirement** specifies the releases a dependency can accept. A **resolved version** is the exact release chosen and recorded in the lockfile.

CP3 uses semantic version numbers of the form `major.minor.patch`. In the lockfile, the requested version is a string.

| Requirement | Eligible versions |
| --- | --- |
| `1.2.3` | Exactly 1.2.3. |
| `=1.2.3` | Exactly 1.2.3. |
| `1.2` | Existing patch-series shorthand for 1.2.x. |
| `>=1.2.3` | 1.2.3 or a higher eligible version. |
| `^1.2.3` | At least 1.2.3, below 2.0.0. |
| `^0.2.3` | At least 0.2.3, below 0.3.0. |
| `^0.0.3` | At least 0.0.3, below 0.0.4. |

Malformed or unsupported version requirements are errors.

## Requirements in the lockfile root

For example, a package might require an exact Logger version and permit compatible releases of Kafka.

```json
{
  "requirements": {
    "logger": "1.2.3",
    "kafka": "^2.1.0"
  }
}
```

The sources are chosen when the dependencies are installed. CP3 records those sources together with the exact resolved versions in `config/lock.json`.

## Fresh resolution and restoration

Suppose the author tested Kafka 2.1.0, and Kafka 2.2.0 is now available.

1. In a fresh project, CP3 may share an already resolved version from the same source if it satisfies the requirement.
2. A published reference includes the author's tested release. When no eligible shared version exists, that pin gives CP3 a verified selection.
3. Once a project has successfully resolved a graph, `cp3c install` restores the locked versions. An explicit update can choose newer eligible versions.

If two requirements are incompatible, CP3 keeps the needed versions side by side. For example, Logger 1.0.0 and Logger 2.0.0 can both appear in the dependency graph.

## Integrity of a released version

The graph stores the SHA-256 integrity of downloaded artifacts. Suppose the project records Logger 1.2.3 with hash H, and somebody replaces the asset for the same release with bytes whose hash is different. The recorded version is still 1.2.3, but the integrity check fails. Restore the original release artifact or publish the change under a new version.

A fresh installation of a version never previously recorded by the project cannot infer whether its asset changed earlier. A published dependency pin or trusted artifact hash provides the additional information needed to detect such a replacement.

## Common pitfalls

- **Expecting an install to upgrade a locked range.** Use the update workflow when you intend to select a newer version.
- **Changing the contents of an existing public release.** Publish a new version for modified content.
- **Using a version requirement instead of choosing the dependency's source.** Names and versions are insufficient to distinguish different repositories.

## Next step

[The lockfile and project restoration](./06-lockfile-and-restore.md).
