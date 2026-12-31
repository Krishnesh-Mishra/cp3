---
title: Package Management
description: Install, resolve, build, and publish CP3 packages and their native libraries.
---

## Definition

A **package** is a named library with a version. A program imports its public API and uses the exported functions, types and values. CP3 packages ship source code for the consuming project's compiler to build, together with any required assets and native bindings.

For example, suppose a program has installed a package named `basickit`.

```ts
import console from "std/console";
import { add } from "basickit";

console.log(add(20.0, 22.0)); // 42
```

The package name on the import line connects the program to an installed library. The package version determines the implementation that the application uses.

## C or C++ in the same repository

Use `cp3 init-native` to add a source project under `native/<name>/`. A normal `cp3 run` or `cp3 build` prepares the library and generates its binding in `.cp3/native/<name>/`. [Build C code in a CP3 project](/package-management/03-native-libraries/07-native-source-projects/00-c-in-a-cp3-project/) follows the generated function from its header to a running application, then changes the implementation and verifies the rebuild.

## Terminology

1. **Dependency** — a package requested by another package or application. A dependency has a name in the importing scope and a version requirement.
2. **Transitive dependency** — a dependency of one of your dependencies. If an application installs an HTTP helper that uses a parser, that parser is a transitive dependency of the application.
3. **Resolution** — the selection of the exact package, source and version that satisfies a dependency requirement.
4. **Lockfile** — the generated `config/lock.json` in the project. It records the complete resolved graph so another checkout can use the same versions and content.
5. **Reference** — a package whose downloadable artifact is recorded in the graph and can be restored into the project's reference store.
6. **Embedded package** — a snapshot stored with its owning package. A local package is installed this way so it remains available when the original local directory is absent.
7. **Native binding** — the CP3 interface to a C or C++ library. Its owner supplies the native headers and library files needed by the binding.

## What is in this guide

| Chapter | What it covers |
| --- | --- |
| [Using packages](./01-using-packages/index.md) | Install and import packages, understand dependency scopes and versions, restore a checkout, update and remove dependencies, and run package tools. |
| [Authoring packages](./02-authoring-packages/index.md) | Create a library, decide which dependencies to bundle, build an archive, and publish a verified release. |
| [Native libraries](./03-native-libraries/index.md) | Call C and C++ libraries, manage SDKs for multiple targets, and author a native library from source. |

Commands use `cp3c`. Installations that provide the `cp3` launcher accept the same commands.

## Next step

[Using packages](./01-using-packages/index.md) explains where CP3 stores each dependency, and begins with your first install.
