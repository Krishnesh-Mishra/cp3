---
title: Install and import a package
---

## Definition

**Installing** a package makes a particular version of a library available inside your project and records the relationship in the project manifest and lockfile. Installing a source package does not require it to be compiled into executable code first. The consuming project compiles the library's CP3 source when it builds the application.

Start from an existing project or create one.

```sh
cp3c init hello-app --yes
cd hello-app
```

## Choose an installation source

| Source | Command |
| --- | --- |
| Downloaded package archive | `cp3c install ./basickit.cp3pak` |
| Package project on disk | `cp3c install ../basickit` |
| Explicit local file origin | `cp3c install file:./basickit.cp3pak` |
| GitHub repository with a release asset | `cp3c install https://github.com/owner/basickit` |
| Dependencies already recorded in the project | `cp3c install` |

A repository needs a release containing a `.cp3pak` asset. GitHub's generated source archive alone is insufficient for a release installation. CP3 uses the repository's identity to distinguish similarly named packages.

The example name `basickit` can refer to a folder produced by the [package authoring examples](../02-authoring-packages/01-create-a-package.md) or to a package that you've received from someone else.

## Choose a version and an import name

Install an explicit version requirement with `--version`. Supply an alternative import name with `--name` when the project already uses another library with the same name.

```sh
cp3c install https://github.com/owner/basickit --version ^1.0.0
cp3c install https://github.com/other-owner/basickit --version 1.2.0 --name second-kit
```

A public GitHub dependency defaults to reference mode. For a private source, you can explicitly choose `--reference` or `--embed`. Without a supplied choice, an interactive install asks which mode to use.

## Import and call the installed library

Create an entry file in your application.

```ts
import console from "std/console";
import { add } from "basickit";

console.log(add(2.0, 3.0)); // 5
```

Use the dependency's import name in the project manifest. An import name usually matches the library's package name. When an alias has been assigned at installation, use that alias instead. [Package identity and import scopes](./04-package-identity-and-scopes.md) explains how CP3 chooses the package behind the import string.

## Read the manifest and lockfile

The install records a direct dependency in `config/lock.json`. For an exact installation of version 1.0.0, the relevant fields would be:

```json
{
  "requirements": {
    "basickit": "1.0.0"
  }
}
```

The value is a version requirement. The source and selected version are recorded in the project's root `config/lock.json`.

A local package is installed as an embedded snapshot. A public GitHub release is normally installed as a reference. For private GitHub packages, the author chooses between an external reference and an embedded snapshot. See [Distribution modes](../02-authoring-packages/04-distribution-modes.md).

## Read platform information

Pure CP3 packages need the regular CP3 toolchain. A native-backed package can require a particular operating system, processor architecture or ABI (the binary calling and data-layout conventions). The install reports the platforms supported by required compiled native libraries in the dependency graph. A package with bundled native source may support additional platforms once the source builds successfully.

A successful install therefore confirms that the package is available. Running a real call with your build target also verifies the native toolchain, linking and runtime dependencies. See [SDK targets and platform support](../03-native-libraries/01-install-and-call/07-sdk-targets.md).

## Common pitfalls

1. **Using a repository or archive filename as the import name.** Check the dependency name recorded in `config/lock.json`. It can be different.
2. **Treating a transitive dependency as a direct import.** Declare a dependency in your project before importing it from your own source.
3. **Changing the version by moving a directory.** The project's lockfile records the selected version and source. Use the update or install command to change that relationship.
4. **Assuming a native package is compatible because it downloaded.** A binary-only native SDK needs a matching target or compatible build environment.

## Next step

[Package identity and import scopes](./04-package-identity-and-scopes.md) — what happens when two packages need different copies of a library.
