---
title: Link, update, and remove dependencies
---

## Work on a package locally

```sh
cp3c link ../basickit
cp3c link --list
cp3c unlink basickit
```

A directory link uses the package in place. Edits to its source are visible to the consumer the next time it builds. You can also link an archive with `cp3c link ./basickit.cp3pak`. CP3 expands a linked archive into `.cp3/link/<name>/`. `--name <name>` sets the link's import name, and `--force` replaces an existing entry. `unlink` removes the link and its extracted cache, while leaving the source directory or original archive in place.

## Update an installed package

```sh
cp3c update --dry-run
cp3c update basickit
cp3c update
```

`update` checks GitHub-installed dependencies for newer releases in their recorded repositories. Supply one name to update only that dependency. Local installs and links continue to use their local sources. To refresh a local install, install its rebuilt archive or directory again, using `--force` if CP3 reports an existing entry. Machine-readable output is available with `--json`.

## Remove an unused package

1. Remove imports of the package from the application, and remove its entry from `package.json` under `dependencies` if it is declared there. Check other packages in the project for references before removing a shared dependency.
2. For a link, use `cp3c unlink <name>`.
3. For an installed copy, remove only `.cp3/packages/<name>/` from the consuming project and remove that name's entry from the `packages` object in `.cp3/lock.json`. Keep the rest of the lockfile valid JSON. The current CLI provides `unlink` for links and no per-package uninstall command for installed copies.

Plain `cp3c clean` preserves installed packages and the lockfile. `cp3c clean --all` removes installed copies, native bindings, and the whole project's lockfile along with build outputs. Use the per-package procedure above to preserve the other installed dependencies.
