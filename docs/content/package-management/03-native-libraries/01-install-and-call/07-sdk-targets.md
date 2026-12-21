---
title: SDK targets and platform support
---

## Definition

A **target** describes the execution environment the compiler is building for. It identifies the processor architecture, operating system and binary interface (ABI) conventions. A target triple spells this identity as a string.

| Target | Environment |
| --- | --- |
| `x86_64-w64-mingw32` | 64-bit x86 Windows with a MinGW-compatible ABI |
| `x86_64-unknown-linux-gnu` | 64-bit x86 Linux with a GNU-compatible ABI |

Other targets require the relevant toolchain and libraries. A header describes a function's public declaration, and a library's compiled implementation must be compatible with the target that calls it.

## The same native import on several targets

Suppose a C library exposes this function in its public header:

```c
int sdk_add(int left, int right);
```

The following CP3 source calls the package's native binding.

```ts
import console from "std/console";
import native "sdk" as sdk;

const result: i32 = sdk.sdk_add(20, 22);
console.log(result); // 42
```

A package can expose the same CP3 entry point across its supported targets. Windows and Linux each provide their own compiled implementation of the library.

## Installed SDK structure

After an author installs validated SDK variants, the binding under the owner's project might look like this:

```text
.cp3/native/sdk/
├── native.json
├── index.cp3
├── include/
│   └── sdk.h
└── targets/
    ├── x86_64-w64-mingw32/
    │   ├── lib/
    │   │   └── libsdk.dll.a
    │   ├── runtime/
    │   │   └── sdk.dll
    │   └── bindings.json
    └── x86_64-unknown-linux-gnu/
        ├── lib/
        │   └── libsdk.so
        ├── runtime/
        │   └── libsdk.so.1
        └── bindings.json
```

The `include/` directory holds the common header interface. `index.cp3` represents that interface in CP3. The per-target `lib/` and `runtime/` directories hold the linker inputs and library files used at execution. The target's `bindings.json` describes concrete native representations and calling conventions.

Here are selected fields from a generated `native.json` manifest:

```json
{
  "schema": "cp3-native-binding/2",
  "id": "sdk",
  "version": "1.2.0",
  "abi": "c",
  "headers": ["sdk.h"],
  "targets": {
    "x86_64-w64-mingw32": {
      "linkLibraries": ["lib/libsdk.dll.a"],
      "runtimeLibraries": ["runtime/sdk.dll"]
    },
    "x86_64-unknown-linux-gnu": {
      "linkLibraries": ["lib/libsdk.so"],
      "runtimeLibraries": ["runtime/libsdk.so.1"]
    }
  }
}
```

Headers and ABI family describe the common binding. Library paths are relative to the target's directory. File names come from the SDK.

## Add an SDK variant

For each supported target the author provides an appropriate SDK and native toolchain. CP3 validates that the target exposes a compatible CP3-visible interface, including its applicable native representations. Add a target under the existing binding name when its SDK variant preserves that interface.

An SDK may need a target-specific configuration header. Such a header can describe differences in internal layouts or compiler settings as long as the public CP3 interface remains compatible.

Cross-compilation may require the target's build tools, system headers and import libraries even when the source files are the same. Test each promised native operation under the correct runtime environment.

## Read the supported platforms of a package

A package may depend on multiple binary-only native bindings. Its supported compiled targets are the ones available to every required binding in its resolved dependency graph.

For example:

| SDK | Available targets |
| --- | --- |
| SDK A | Windows x86-64, Linux x86-64 |
| SDK B | Linux x86-64 |
| Application using both | Linux x86-64 |

The application's two native SDKs both need a compatible target. The installer reports the effective platform requirement, and the build selects the corresponding artifacts.

A source-bundled native library can compile additional variants when the required toolchain and dependencies are available. An author-validated source target and an included precompiled target describe different facts about the distribution.

## Independent native libraries

A package's `.cp3/native/` directory belongs to that package. Multiple SDKs can carry a library file with the same filename but different implementations.

The binary loader and linker still have their own naming and symbol-resolution rules. When CP3 diagnoses a conflict, inspect the two package owners, target, library names and dependency chains. Libraries with dependencies identified by a shared basename may require compatible rebuilding or relinking to make the dependency references unambiguous.

## Common pitfalls

- **Matching only the OS.** Check the architecture, ABI and relevant toolchain too.
- **Installing a different public interface as another target of the same binding.** The CP3-visible declarations need to agree.
- **Assuming a header-only SDK and a compiled binary have identical target constraints.** A compiled artifact carries target-specific conventions.
- **Copying a DLL with the same name from another SDK.** Native ownership and binary compatibility both matter.

## Next step

[Authoring native libraries from source](../07-native-source-projects/index.md) covers the case where you manage the C or C++ implementation yourself.
