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

## Call a compiled C function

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

For example, on a system using GNU-style tools, build a static archive and bind the header directly.

```sh
mkdir -p sdk/lib
cc -I sdk/include -c sdk/demo.c -o sdk/lib/demo.o
ar rcs sdk/lib/libdemo.a sdk/lib/demo.o
cp3c native-install ./sdk/include/demo.h --name demo_c --lib-dir ./sdk/lib --link demo
```

```ts
import native "demo_c" as sdk;

const left: i32 = 20;
const right: i32 = 22;
const sum: i32 = sdk.demo_add(left, right);
```

Use the include and link flags required by the SDK. If a header contains C-only syntax, the installer can generate a C++-readable header for portable external declarations with supported scalar or pointer types. It can forward-declare named structs used through opaque handles. Declarations that need the original record layout, preprocessor definition, or an ABI attribute need a C++-compatible adapter. Implement the adapter in C when it must include the original C-only header.

## Options and common failures

| Option | Effect |
| --- | --- |
| `--name <id>` | Sets the identifier used in `import native`. |
| `--include <dir>`, `--define <name[=value]>` | Adds a header search directory or preprocessor definition. Repeat for multiple entries. |
| `--lib-dir <dir>`, `--link <name>` | Adds a library search directory or a library to link. Repeat for multiple entries. |
| `--target <triple>` | Selects the target used to parse declarations and resolve type widths. The build checks for known mismatches with the selected toolchain before linking. |
| `--long-double-as-f64` | Exposes supported `long double` scalar arguments and results as `f64`. The C prototype keeps `long double`, and results can lose precision. |
| `--out <dir>` | Chooses an output root. The normal import location is `.cp3/native/`. |
| `--dry-run`, `--verbose`, `--json` | Previews the binding, reports discovery details, or emits machine-readable output. |
| `--force` | Allows replacing an existing binding. |

If the installer finds no supported declarations, check the public headers and the reported rejections. If a declaration appears but the application fails to link, check the library, target, search paths, and symbol name in the verbose build output.

See [Pass values and bytes](./02-pass-values-and-bytes.md) for the supported shapes and [Native toolchains](/cli-and-compiler/05-native-toolchains) for compiler selection.
