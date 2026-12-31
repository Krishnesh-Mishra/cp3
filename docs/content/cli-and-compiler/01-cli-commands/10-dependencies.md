---
title: "Install, inspect and update dependencies"
---

A **dependency** is a package used by the current project. A **direct dependency** has a name in the project's `config/lock.json` under `root.dependencies`. A dependency reached through another package belongs to that package's scope.

## Add a dependency

Run these commands in an application directory. Assume that `../basickit` is a package at version `1.2.3`.

```sh
cp3 install ../basickit --name arithmetic --version "^1.2.0"
cp3 tree
```

The first command copies a snapshot of the package, records `"arithmetic": "^1.2.0"` under `root.requirements` and records the selected version in `config/lock.json`. A snapshot is the set of files CP3 installs for that instance. In application source, use `"arithmetic"` as the import name.

```text
arithmetic@1.2.3 [embedded]
```

The tree follows the installed dependencies of each package. Indentation shows which package requested a dependency. A row marked `shared` identifies an instance that appeared earlier in the same traversal. `cp3 tree --json` returns the lock graph, including exact keys and origins.

### Add development tools

Pass `--dev` when adding a tool used only for development. CP3 records the requirement under `root.devDependencies` and omits it from the published runtime graph. Run `cp3c install --frozen` to restore a committed lock without rewriting its contents. The flag requires an existing lock and cannot be combined with adding a source.

## Select the source and distribution mode

| Form | Result |
| --- | --- |
| `cp3 install` | Restore the project's recorded dependencies. |
| `cp3 install ../basickit` | Embed a snapshot of a local package directory. |
| `cp3 install ../basickit/.cp3/out/basickit.cp3pak` | Embed a package from a local archive. |
| `cp3 install https://github.com/owner/repository` | Select a release asset. Public repositories default to a reference. |

A **reference** records where to retrieve a verified archive. An **embedded** package travels with the project. Local sources require embedding. For a private repository choose `--reference` or `--embed` explicitly in scripts. An interactive install can prompt for that decision. Embedding includes the dependency's contents when you distribute the package.

- `--version` restricts the release or checks a local version. Without a requirement the chosen version is recorded exactly. Quote ranges so the shell passes operators such as `>=` unchanged.
- `--name` sets the local import name. Two versions can have different names in one scope.
- `--auto` permits automatic selection among eligible release assets. `--json` requests the resolved graph on standard output.
- `--force` permits replacing a dependency under an existing name. A development link occupying that name must be unlinked first.

## Restore, update or remove

```sh
cp3 install
cp3 update arithmetic --dry-run
cp3 update arithmetic
cp3 remove arithmetic
```

1. Restoration uses the locked resolution. A committed local snapshot can be restored without the author's original directory.
2. The preview resolves the proposed update without committing it. An update of a local snapshot reads the original package path, so the path must be available for this operation.
3. The update keeps the declared requirement. A local version of `1.3.0` satisfies `^1.2.0`. A version of `2.0.0` does not. Omit the name to update all direct dependencies.
4. Removal deletes the direct edge. An instance still reachable through another dependency remains in the graph.

See [Package identity and scopes](/package-management/01-using-packages/04-package-identity-and-scopes/) for a graph with two versions, and [The lockfile](/package-management/01-using-packages/06-lockfile-and-restore/) for the files to commit.
