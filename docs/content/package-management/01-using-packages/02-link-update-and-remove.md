---
title: Link, update, and remove dependencies
---

## Definition

A version changes when you explicitly update a dependency or install a different requirement. While you develop two CP3 projects together, it can also be useful to work with the library's current source using a development link.

Use the application's project directory for the commands on this page.

## Work on a package locally

```sh
cp3c link ../basickit
cp3c link --list
cp3c unlink basickit
```

A directory link uses the package in place, including its own locked dependency graph and native bindings. Edits to its source are visible to the application the next time it builds. A linked package archive is installed into a local graph under `.cp3/link/<name>/graph/`, with its embedded snapshot and resolved references. Its dependency names remain scoped to that graph.

`--name <name>` sets the link's import name, and `--force` replaces an existing development link. If the alias already names a directly installed package, remove that dependency before creating the link. Unlinking removes the link while leaving its original directory or archive in place.

For a portable local dependency, install the directory instead. The installer takes a snapshot of that package, which you can commit as part of the project.

```sh
cp3c install ../basickit
```

This is a useful check before releasing a package because the snapshot should be sufficient for another checkout of the application.

## Update an installed package

```sh
cp3c update --dry-run
cp3c update basickit
cp3c update
```

The update command uses the requirements in `config/lock.json` and the recorded package sources. Without a name it considers the project's dependencies, and with a name it selects that direct dependency. An exact requirement remains exact. A range can select a newer eligible release. The root lock records the resulting exact versions.

When a dependency uses a locally embedded snapshot, refresh it explicitly from its original source. Keep the old snapshot and its lock record together in Git until you intend to update them.

## Inspect the resolved graph

```sh
cp3c tree
cp3c tree --json
```

The tree describes the project's installed dependencies, including versions used by other packages. Shared reference copies and embedded snapshots are part of the same graph. Use this view to check which package requires a particular version and why. Use `cp3c link --list` to inspect local development links.

## Remove an unused package

After changing the program so it no longer imports a dependency, remove its direct relationship.

```sh
cp3c remove basickit
```

CP3 removes the dependency edge and keeps packages still required by other dependents. Use the importing alias when the installation used an alias. Remove a development link with `cp3c unlink`.

Plain `cp3c clean` clears generated build products. Your versioned dependency graph and tracked snapshots are needed to reproduce a project, so keep them in Git.

## Common pitfalls

- **Updating a library inside its reference directory.** Updating changes the selected artifact and lockfile. Editing the installed copy can cause an integrity failure.
- **Removing a directory from the store by hand.** Several dependents may use it. The graph determines which instances can be removed.
- **Expecting a local development link to travel with a release.** Test the installed archive as well as the linked source.

## Next step

[Run an installed package tool](./03-package-tools.md).
