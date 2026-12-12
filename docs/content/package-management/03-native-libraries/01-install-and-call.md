---
title: Install and call a native library
---

## Prepare the project and SDK

Set `"typeSystem": "native"` in the `package.json` of the project that will contain `import native`. If you are writing a package, set the mode in the package itself. Its consumers can use the public CP3 API from their own mode. [Types across a package boundary](./02-pass-values-and-bytes.md#types-across-a-package-boundary)

Locate the SDK files for the target you plan to build for. Start with the public header that declares the function you want to call. A compiled SDK also needs its link libraries, and a shared library may require separate runtime files. For example, a Windows SDK can supply an import library for the linker and a DLL that must be available when the program runs. Use the SDK's installation instructions to find these files and any required dependencies. [Native toolchains](/cli-and-compiler/05-native-toolchains)

## Preview and install the binding

Pass a directory or a public header to `native-install`. Choose a binding name for the string in `import native`. The command can also resolve a locally available SDK by name.

```sh
cp3c native-install ./sdk --name demo --dry-run --verbose
cp3c native-install ./sdk --name demo
```

Use `--dry-run --verbose` to see what the installer finds and which declarations it skips. For a separately compiled library, name the header and supply the search directories and link name required by the SDK.

```sh
cp3c native-install ./sdk/include/demo.h --name demo --include ./sdk/include --lib-dir ./sdk/lib --link demo
```

After installation, open `.cp3/native/demo/index.cp3` for the names and types available to your application. Use the name and signature listed there when writing the first call. If the SDK changes, run `native-install` again with `--force` to replace the binding.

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

Save this example as `main.cp3` and run it from the project directory. The check verifies the CP3 signature. The run also compiles and executes the program, which exercises the SDK call.

```sh
cp3c check main.cp3
cp3c run main.cp3
```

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

Some headers written for C can be imported directly. For a declaration the installer skips, check [the available adapters](./03-adapt-native-apis.md#adapt-api-shapes-the-binder-skips). An adapter is a small function that calls the SDK and presents a supported signature to CP3.

## Options and common failures

| Option | Effect |
| --- | --- |
| `--name <id>` | Sets the identifier used in `import native`. |
| `--include <dir>`, `--define <name[=value]>` | Adds a header search directory or preprocessor definition. Repeat for multiple entries. |
| `--lib-dir <dir>`, `--link <name>` | Adds a library search directory or a library to link. Repeat for multiple entries. |
| `--target <triple>` | Selects the target used to parse declarations and resolve type widths. The build checks for known mismatches with the selected toolchain before linking. |
| `--long-double-as-f64` | Exposes supported `long double` scalar arguments and results as `f64`. The C prototype keeps `long double`, and results can lose precision. |
| `--pointer-args <function:parameter>` | Enables [a typed argument list](./03-adapt-native-apis.md#pass-a-list-of-typed-arguments) for that `void **` parameter. Repeat for more than one function or parameter. |
| `--out <dir>` | Chooses an output root. The normal import location is `.cp3/native/`. |
| `--dry-run`, `--verbose`, `--json` | Previews the binding, reports discovery details, or emits machine-readable output. |
| `--force` | Allows replacing an existing binding. |

## Diagnose a failed call

| Where it fails | What to check |
| --- | --- |
| The installer cannot read the header | Check the SDK version, required header search paths, and required preprocessor definitions. |
| The declaration is missing from the binding | Read the skipped declarations in the verbose preview and confirm that the selected header declares the operation. |
| CP3 rejects an argument | Compare it with the generated signature. For example, use an `i32` when the binding expects an `i32`, and a `Buffer` when it expects a byte buffer. |
| The linker cannot find a library or symbol | Check the link name, library search path, and required companion libraries. Verify that headers and binaries came from compatible SDK versions and that the binaries match CP3's target and toolchain. |
| The executable cannot start | Check whether the SDK's shared libraries and their dependencies are available to the operating system's loader. |
| The function runs but reports a failure | Read the SDK's status or error code and check its initialization, inputs, and resource requirements. |

Once the direct call works, expose it through your [package's public API](../02-authoring-packages/01-create-a-package.md#wrap-a-native-binding).
