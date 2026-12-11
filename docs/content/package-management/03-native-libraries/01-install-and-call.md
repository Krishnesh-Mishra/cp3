---
title: Install and call a native library
---

## Prepare the project and SDK

Set `"typeSystem": "native"` in the manifest of the project that will contain `import native`. Provide the SDK headers and any libraries the SDK requires for your operating system and architecture. If a package wraps the binding, this setting belongs to the package that directly imports it. Other packages can consume its public CP3 API using their own mode.

```sh
cp3c native-install ./sdk --name demo --dry-run --verbose
cp3c native-install ./sdk --name demo
```

Use an SDK directory or an individual header. The command can also resolve a locally available SDK by name. The installer prints declarations it skipped or rejected. After installation, read `.cp3/native/demo/index.cp3` to see which names and signatures the binding exports. That file describes the import surface. To use it, write `import native "demo" as sdk`.

## Call one function

For example, suppose the SDK exposes this small header. It is a self-contained entry point in the C++ namespace `demo`.

```cpp
#pragma once

namespace demo {
inline int increment(int value) {
    return value + 1;
}
}
```

Install the header with `cp3c native-install ./demo.hpp --name demo`. In the native-mode application, pass a CP3 `i32` for the C++ `int` parameter and read the `i32` result.

```ts
import console from "std/console";
import native "demo" as sdk;

const value: i32 = 41;
const result: i32 = sdk.increment(value);
console.log(result); // 42
```

For an SDK with a separately compiled library, supply the header search path, library search path, and link name where needed.

```sh
cp3c native-install ./sdk --name demo --include ./sdk/include --lib-dir ./sdk/lib --link demo
```

The application and library need compatible target architecture and calling conventions. Check the program and build it to verify both the CP3 call and the linker setup. A type check alone establishes the CP3 signature.

## Call a compiled C function through an adapter

For an SDK written in C, the C header and library may look like this. Build the library with a C toolchain for the same target your application uses.

```c
/* sdk/include/demo.h */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif
int demo_add(int left, int right);
#ifdef __cplusplus
}
#endif
```

```c
/* sdk/demo.c */
#include "demo.h"

int demo_add(int left, int right) {
    return left + right;
}
```

Expose a free function for the binder in a C++ adapter header. The adapter calls the original C symbol through the SDK header.

```cpp
// sdk/include/demo_cp3.hpp
#pragma once
#include "demo.h"

namespace demo {
inline int add(int left, int right) {
    return demo_add(left, right);
}
}
```

For example, on a system using GNU-style tools, build a static archive and bind the adapter.

```sh
mkdir -p sdk/lib
cc -I sdk/include -c sdk/demo.c -o sdk/lib/demo.o
ar rcs sdk/lib/libdemo.a sdk/lib/demo.o
cp3c native-install ./sdk/include/demo_cp3.hpp --name demo_c --lib-dir ./sdk/lib --link demo
```

```ts
import native "demo_c" as sdk;

const left: i32 = 20;
const right: i32 = 22;
const sum: i32 = sdk.add(left, right);
```

Use the include and link flags required by the SDK in a real project. If its original headers are C-only even under C++ compilation, put the adapter's implementation in a C translation unit and give the C++ side a header with compatible declarations.

## Options and common failures

| Option | Effect |
| --- | --- |
| `--name <id>` | Sets the identifier used in `import native`. |
| `--include <dir>`, `--define <name[=value]>` | Adds a header search directory or preprocessor definition. Repeat for multiple entries. |
| `--lib-dir <dir>`, `--link <name>` | Adds a library search directory or a library to link. Repeat for multiple entries. |
| `--target <triple>` | Selects the target used to parse declarations and resolve type widths. The library must match the application toolchain when it links. |
| `--out <dir>` | Chooses an output root. The normal import location is `.cp3/native/`. |
| `--dry-run`, `--verbose`, `--json` | Previews the binding, reports discovery details, or emits machine-readable output. |
| `--force` | Allows replacing an existing binding. |

If the installer finds no supported declarations, check the public headers and the reported rejections. The binder walks guarded `extern "C"` blocks and places headers parsed as C inside a C-linkage block in generated code. The application still compiles those includes as C++, so C-only syntax can require an adapter header and a C bridge. If a declaration appears but the application fails to link, check the library, target, search paths, and symbol name in the verbose build output.

See [Pass values and bytes](./02-pass-values-and-bytes.md) for the supported shapes and [Native toolchains](/cli-and-compiler/05-native-toolchains) for compiler selection.
