---
title: "Compiled libraries"
---

## What a compiled library supplies

A header tells the compiler how to call a function. In a separately compiled library, another file contains the function's implementation. The **linker** connects the call in your program to that implementation.

An SDK may provide a static archive, or a library that the operating system loads when your program runs. On Windows a shared library often comes with both an import library for linking and a DLL for execution. Choose the files for the same target and architecture as your CP3 program.

## Build a C archive

Create `sdk/include` and `sdk/lib` under the project directory. Save the declaration as `sdk/include/demo.h`. The `extern "C"` lines let a C++ compiler refer to the same function name as the C implementation.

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

Save the implementation as `sdk/demo.c`.

```c
/* sdk/demo.c */
#include "demo.h"

int demo_add(int left, int right) {
    return left + right;
}
```

With GNU-style tools, compile the implementation into an object file and collect it in a static archive.

```sh
cc -I sdk/include -c sdk/demo.c -o sdk/lib/demo.o
ar rcs sdk/lib/libdemo.a sdk/lib/demo.o
```

## Install and use the archive

```sh
cp3c native-install ./sdk/include/demo.h --name demo_c --lib-dir ./sdk/lib --link demo
```

Here `demo_c` names the binding, `demo` selects the archive `libdemo.a` and `demo_add` is the name of the function. These names serve different purposes.

```ts
import console from "std/console";
import native "demo_c" as sdk;

const left: i32 = 20;
const right: i32 = 22;
console.log(sdk.demo_add(left, right)); // 42
```

## Use an existing SDK

When the SDK already supplies its libraries, start at installation. Pass its public header, a directory or a locally discoverable SDK name. Preview directory discovery before choosing which headers to expose.

```sh
cp3c native-install ./sdk --name demo_c --dry-run --verbose
```

| Option | Effect |
| --- | --- |
| `--name <id>` | Sets the identifier used in `import native`. |
| `--include <dir>`, `--define <name[=value]>` | Adds a header search directory or preprocessor definition. Repeat for multiple entries. |
| `--lib-dir <dir>`, `--link <name>` | Adds a library search directory or a library to link. Repeat for multiple entries. |
| `--target <triple>` | Selects the target used to parse declarations and resolve type widths. The build checks for known mismatches with the selected toolchain before linking. |
| `--long-double-as-f64` | Exposes supported `long double` scalar arguments and results as `f64`. The C prototype keeps `long double`, and results can lose precision. |
| `--pointer-args <function:parameter>` | Enables [a typed argument list](./06-argument-lists.md#typed-argument-lists) for that `void **` parameter. Repeat for more than one function or parameter. |
| `--handle-output <function:parameter>` | Exposes a writable output slot as a [field alongside the status](../02-native-data/04-handles/02-status-and-outputs.md). Repeat for additional outputs. |
| `--out <dir>` | Chooses an output root. The normal import location is `.cp3/native/`. |
| `--dry-run`, `--verbose`, `--json` | Previews the binding, reports discovery details, or emits machine-readable output. |
| `--force` | Allows replacing an existing binding. |

When you update the SDK, rerun the preview and check for changed signatures. Repeat the installation with `--force` to replace a changed binding. Keep the header and the linked library at compatible versions.

## Link a Windows DLL

Use the SDK's import library when it provides one. The import library tells Windows which DLL to load, even when the DLL's internal name differs from its filename. For example, the CUDA Toolkit supplies `cuda.lib` for applications that use the installed NVIDIA driver.

```c
CUresult CUDAAPI cuDriverGetVersion(int *driverVersion);
```

On 64-bit Windows, set `CUDA_PATH` to the toolkit directory. In PowerShell, install the driver binding and select the output parameter.

```powershell
cp3c native-install "$env:CUDA_PATH/include/cuda.h" --name cuda --lib-dir "$env:CUDA_PATH/lib/x64" --link cuda.lib --handle-output cuDriverGetVersion:driverVersion
```

```ts
import native "cuda" as cuda;
import console from "std/console";

const version = cuda.cuDriverGetVersion();
if (version.status === cuda.CUDA_SUCCESS) {
    console.log(version.driverVersion);
}
```

The return code is in `status`. Read `driverVersion` only after the call succeeds.

If a vendor supplies just a DLL, a Windows GNU toolchain can link directly to its exports. For example, put `demo.dll` in `sdk/bin` and use `--lib-dir ./sdk/bin --link demo`. The loader must be able to find the DLL under the name recorded at link time. CP3 copies recorded runtime DLLs beside the executable by default. Set `"output": { "bundleNativeLibraries": false }` in `config/build.json` when the machine already supplies them.

## Next step

[Names and included headers](./02-header-names.md) — Find an imported function in a header that includes other headers.
