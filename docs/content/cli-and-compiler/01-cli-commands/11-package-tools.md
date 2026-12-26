---
title: "Link, run tools and publish"
---

A **link** gives the current project a local package for development. A directory link reads the package from its working directory. An archive link reads an extracted copy. Use the first form while editing a library and the second when verifying the files that will reach a consumer.

## Inspect a local change

```sh
cp3 link ../basickit --name arithmetic
cp3 link --list
cp3 check
cp3 unlink arithmetic
```

In this application `"arithmetic"` is the import name. The link belongs to the workspace. A collaborator who checks out the repository needs an installed dependency or a link of their own. `unlink` removes the link and its local cache. It leaves the original directory intact.

To test a distributable dependency, unlink the development copy before installing the archive under the same name. Use [`remove`](./10-dependencies.md) for a dependency recorded in the root lockfile.

## Run a package command

A package can declare a `bin` mapping, for example `"bin": { "summarize": "src/report.cp3" }`. The name on the left is the command name. The path on the right is relative to the package root.

```sh
cp3 exec summarize -- --format csv readings.txt
```

CP3 looks up `summarize` in the available package manifests and builds the entry as a program. The generated executable receives `--format`, `csv` and `readings.txt`. `exec` returns the program's exit code. See [Package tools](/package-management/01-using-packages/03-package-tools/) for an author and consumer example.

## Prepare an archive

In a project whose manifest sets `"type": "package"`, run the following commands.

```sh
cp3 publish --dry-run
cp3 publish --out ../artifacts/basickit.cp3pak --json
```

The preview lets you check the proposed package. The second command produces the archive and copies it to the requested destination. `--out` accepts a directory or file path. Use `--force` to replace an existing destination intentionally. The command writes files locally. Uploading a release asset is a separate operation.

Before publishing, install the resulting file in a separate application. Exercise an exported function and any declared command. This checks that the [published manifest](/package-management/02-authoring-packages/05-package-format/) and the archive carry the same entry paths.
