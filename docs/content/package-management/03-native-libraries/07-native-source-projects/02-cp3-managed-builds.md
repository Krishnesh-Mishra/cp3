---
title: CP3-managed native builds
---

## Definition

A CP3-managed native build uses the selected native toolchain to compile the source project's C or C++ implementation and produce the declared SDK outputs. CP3 then imports the generated binding.

Consider the native project initialized with binding name `sdk`.

## Write a public header

Save this declaration in `native/sdk/include/sdk.h`.

```c
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

int sdk_add(int left, int right);

#ifdef __cplusplus
}
#endif
```

The `extern "C"` guard keeps the C-compatible symbol name when a C++ implementation includes the header.

Write the implementation in `native/sdk/src/sdk.cpp` for a C++ project, or `native/sdk/src/sdk.c` for a C project.

```cpp
#include "sdk.h"

int sdk_add(int left, int right) {
    return left + right;
}
```

## The source project manifest

A compact `native-project.json` for a CP3-managed source project on Windows has this shape.

```json
{
  "name": "sdk",
  "description": "Example native SDK implementation",
  "buildMode": "cp3",
  "watchUnderDev": false,
  "bundleSource": true,
  "includeDirs": ["include"],
  "headers": ["include/sdk.h"],
  "targets": {
    "x86_64-w64-mingw32": {
      "linkLibraries": ["lib/libsdk.dll.a"],
      "runtimeLibraries": ["runtime/sdk.dll"]
    }
  }
}
```

The name corresponds to the project directory and the binding. The include roots and public header paths are relative to the native source project. The targets describe the build outputs for compatible native toolchains.

CP3 compiles C and C++ source files from the conventional `src/` directory. Shared libraries are the default, with target-dependent linking and runtime files. A more advanced native build can configure its own source and build settings.

## Call from CP3

In the owning application's entry point:

```ts
import console from "std/console";
import native "sdk" as sdk;

const answer: i32 = sdk.sdk_add(20, 22);
console.log(answer); // 42
```

From the CP3 project root, build or run the application.

```sh
cp3c build
cp3c run
```

CP3 prepares the required native SDK before it compiles the CP3 program. A matching valid cached native result can be reused. CP3 checks the generated declarations against the common binding interface and validates the runtime library format and architecture for the selected target. The program's build and runtime test exercise the actual linkage and exported API.

## Add other build targets

To provide another target, configure its expected compiled libraries and select a compatible compiler and SDK environment. All supported native variants must agree on the public CP3 declarations. The actual binary representations can depend on their target.

For the installed binding's layout and platform rules, see [SDK targets and platform support](../01-install-and-call/07-sdk-targets.md).

## Next step

[External build commands](./03-external-builds.md) teaches how to use your own CMake, Make, Ninja or other build tool.
