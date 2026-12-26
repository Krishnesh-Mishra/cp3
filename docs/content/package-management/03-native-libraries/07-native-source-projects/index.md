---
title: Native source projects
---

## Definition

A **native source project** is a C or C++ library developed inside a CP3 project. It has its own public headers, implementation files and build configuration.

The source lives in the root `native/` directory. A validated build produces a package-owned SDK and lets CP3 generate its interface inside `.cp3/native/`.

There are two ways to build a native source project:

1. **CP3-managed** — CP3 invokes its selected native compiler and prepares the compiled library.
2. **External** — the author's configured command invokes a build tool such as CMake or Ninja and produces the declared libraries for CP3 to import.

Both modes lead to an ordinary native import:

```ts
import native "sdk" as sdk;
```

The binding uses the same C and C++ call conventions as bindings created with `native-install`. The earlier [Installation and calls](../01-install-and-call/index.md) pages explain that interface.

## C or C++ in the same repository

Use `cp3 init-native` to add a source project under `native/<name>/`. A normal `cp3 run` or `cp3 build` prepares the library and generates its binding in `.cp3/native/<name>/`. [Build C code in a CP3 project](/package-management/03-native-libraries/07-native-source-projects/00-c-in-a-cp3-project/) follows the generated function from its header to a running application, then changes the implementation and verifies the rebuild.

## Contents of this section

- [Initialize a native source project](./01-initialize-a-project.md) — choose its name, language, build mode and source distribution policy.
- [CP3-managed native builds](./02-cp3-managed-builds.md) — implement a native function and call it after a normal CP3 build.
- [External build commands](./03-external-builds.md) — supply a script, headers and target-specific outputs.
- [Development watching and rebuilds](./04-development-and-rebuilds.md) — control when changes trigger a native rebuild.
- [Bundling source and binaries](./05-bundling-source-and-binaries.md) — choose what reaches consumers and which builds they can reuse.

## Next step

[Initialize a native source project](./01-initialize-a-project.md).
