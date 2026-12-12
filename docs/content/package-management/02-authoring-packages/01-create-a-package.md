---
title: Create a package
---

Scaffold a new package and enter the generated project directory.

```sh
cp3c init basickit --type package --yes
cd basickit
```

The manifest selects the package workflow and names the file CP3 loads when a consumer imports `basickit`. These are the relevant fields for this example.

```json
{
  "name": "basickit",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3",
  "typeSystem": "typescript"
}
```

Replace the contents of `src/index.cp3` with a function and a default export containing it.

```ts
export function add(a: number, b: number): number {
  return a + b;
}

export default { add };
```

The default export is the package entry contract. A user imports the object and calls `kit.add(2, 3)`. As the package grows, use relative imports with the `.cp3` extension to put implementation into other modules. CP3 includes the modules reachable through those imports. Review the exported signatures when releasing an update, since consumers compile against them.

## Include files the package needs

Use `build.files` for assets and other files outside the entry's relative import graph. For example, add `"build": { "files": ["README.md", "data/units.json"] }` if those files should travel with the archive. Paths are relative to the package. Every listed file must exist. Include file-based worker entries and any of their source files that the package entry does not reach through relative imports. For `bin`, see [Run an installed package tool](../01-using-packages/03-package-tools.md).

## Wrap a native binding

If your package uses `import native`, edit the package manifest to `"typeSystem": "native"` after scaffolding. Create the binding by running `cp3c native-install` from the package directory. For example, the [compiled C library](../03-native-libraries/01-install-and-call.md#call-a-compiled-c-function) provides a binding called `demo_c`.

```ts
import native "demo_c" as sdk;

export function answer(): i32 {
  const left: i32 = 20;
  const right: i32 = 22;
  return sdk.demo_add(left, right);
}
```

Consumers install your package and use a regular import. For a package named `native-demo`, call `answer()` after `import { answer } from "native-demo"`. A TypeScript-mode consumer sees this `i32` result as a `number`. Choose your exported types with the consumer's mode in mind, and document any resources the caller must close, SDK status codes they should handle, and operations that can block. [Types across a package boundary](../03-native-libraries/02-pass-values-and-bytes.md#types-across-a-package-boundary)

## Try the public API

From a separate application, run `cp3c link ../basickit` and import `basickit` just as an installed user would. A link lets you edit the library and immediately rebuild the consumer. Before publishing, also [install the actual .cp3pak](./02-build-and-publish.md#install-the-archive-locally) in a separate project and try the same import. For a native binding, [verify an SDK call from that installation](./02-build-and-publish.md#check-a-native-package-before-publishing).
