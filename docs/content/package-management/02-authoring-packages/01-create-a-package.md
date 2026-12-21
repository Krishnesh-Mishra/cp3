---
title: Create a package
---

## Definition

A package starts with a name, version and entry point. A consumer's import reaches the exports of that entry point.

Scaffold a new package and enter its project directory.

```sh
cp3c init basickit --type package --yes
cd basickit
```

The relevant fields in the manifest are:

```json
{
  "name": "basickit",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3"
}
```

- `name` is the library's package name. It becomes the consumer's default import name.
- `version` identifies the library release.
- `type` selects the package workflow.
- `main` tells CP3 which relative file holds the public API.

## Write the public entry point

Replace the contents of `src/index.cp3` with the following function and default export.

```ts
export function add(a: f64, b: f64): f64 {
  return a + b;
}

export default { add };
```

A consumer can import the named function or the default object and call its member. As the package grows, keep implementation code in files reached through relative imports. Review exported names, parameter types and result types when releasing changes.

## Depend on another package

Install dependencies in the author's project the same way you install them in an application. For example:

```sh
cp3c install ../logger
```

The author's manifest now declares a dependency import name and version requirement. The root lockfile records its exact source, integrity and resolved dependency graph. A local dependency is embedded. Remote references and full bundling are explained in [Distribution modes](./04-distribution-modes.md).

## Include files the package needs

Use `build.files` for assets and other files outside its relative import graph. For example:

```json
{
  "build": {
    "files": ["data/units.json"]
  }
}
```

Paths are relative to the package. The packer includes the relative import graph of the main entry, declared `bin` entries and standard README, license and notice files when present. Include file-based worker entries and any otherwise unreachable source files. Also include data files that the package loads at runtime. For command-line tools, see [Run an installed package tool](../01-using-packages/03-package-tools.md).

## Wrap a native binding

A CP3 package can own and call a native SDK. For example, create a binding named `demo_c` using [Compiled libraries](../03-native-libraries/01-install-and-call/01-compiled-libraries.md), then expose the following function from a package named `native-demo`.

```ts
import native "demo_c" as sdk;

export function answer(): i32 {
  const left: i32 = 20;
  const right: i32 = 22;
  return sdk.demo_add(left, right);
}
```

Consumers install the CP3 package and use `import { answer } from "native-demo"`. The native binding belongs to the package and travels according to its distribution settings.

Choose exported widths that match the values your API represents. Document resources the caller must close, SDK status codes to handle and operations that can block. For a reusable multi-loop client or connection pool, see [Sharing one resource between loops](./03-sharing-a-resource.md).

## Test from a second project

In a separate application, run `cp3c link ../basickit` and import the library. A link lets you edit the library and rebuild the consumer while developing.

Before publishing, install the actual `.cp3pak` in a separate project and try the same import. An archive test exercises the content you are distributing to users.

## Next step

[Distribution modes](./04-distribution-modes.md) — choose how the dependencies of your package travel.
