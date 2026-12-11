---
title: Install and import a package
---

Start from an existing project or create one with `cp3c init hello-app --yes`. Run the install command from the consuming project. Choose the form that describes where you received the package.

| Source | Command |
| --- | --- |
| A downloaded archive | `cp3c install ./basickit.cp3pak` |
| A package project on disk | `cp3c install ../basickit` |
| An explicit local file origin | `cp3c install file:./basickit.cp3pak` |
| A public GitHub repository with a release asset | `cp3c install https://github.com/owner/basickit` |
| The dependencies already declared in this project | `cp3c install` |

## Install from GitHub

Use the repository URL with `https://`. CP3 looks for `.cp3pak` assets on the latest public, non-prerelease release. Choose an asset when prompted or pass `--auto` to let the installer pick. If the release has no `.cp3pak` asset, ask the maintainer for one or obtain a local copy of the package project and install that directory. CP3 resolves the GitHub repository and local paths directly. A bare name such as `cp3c install basickit` would require a registry.

## Import the installed package

Use the `name` in the installed package's manifest, which may differ from its filename or GitHub repository name.

```ts
import console from "std/console";
import kit from "basickit";

console.log(kit.add(2, 3)); // 5
```

## Declare dependencies for another checkout

An install with an explicit argument records the resolved package in `.cp3/lock.json`. To let collaborators install declared dependencies with a single command, also put the source in the consuming project's `package.json`.

```json
{
  "dependencies": {
    "basickit": "https://github.com/owner/basickit",
    "local-tools": "file:../local-tools"
  }
}
```

Merge these fields into the existing manifest. A `file:` path in `dependencies` resolves relative to that manifest's project. `cp3c install` reads these entries, preserves active links, and records the resolved origins. Make local sources available at the same relative path to collaborators.

## Read the install result

Installed files live under `.cp3/packages/<name>/`. The lockfile records the version, source and SHA-256 integrity. A GitHub record also identifies the repository, tag and asset. Keep the original local archive unless you intend to discard it. An interactive local-file install can offer to delete that input after a successful install, with **No** as the default. `--auto`, `--yes`, `--json` and noninteractive input suppress that prompt. `--force` explicitly allows replacement of an existing entry, including a link.
