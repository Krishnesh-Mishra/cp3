---
title: SDK targets and platform support
---

## Definition

A **target** describes the execution environment the compiler is building for. It identifies the processor architecture, operating system and binary interface (ABI) conventions. A target triple spells this identity as a string.

| Target | Environment |
| --- | --- |
| `x86_64-w64-windows-gnu` | 64-bit x86 Windows with a MinGW-compatible ABI |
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
│   └── 0/sdk.h
└── targets/
    ├── x86_64-w64-windows-gnu/
    │   ├── include/0/sdk.h
    │   ├── lib/
    │   │   ├── 0/libsdk.dll.a
    │   │   └── 1/sdk.dll
    │   └── bindings.json
    └── x86_64-unknown-linux-gnu/
        ├── include/0/sdk.h
        ├── lib/0/libsdk.so
        └── bindings.json
```

The common `include/` directory preserves the header interface, and `index.cp3` represents it in CP3. Each target has its own snapshot of headers and native artifacts. Numbered directories preserve distinct include and library roots from the original SDK. A runtime library may share a directory with the linker inputs or live in its own directory. The target's `bindings.json` describes concrete native representations and calling conventions.

Here are selected fields from a generated `native.json` manifest:

```json
{
  "schema": "cp3-native-binding/2",
  "id": "sdk",
  "version": "1.2.0",
  "abi": "c",
  "headers": ["sdk.h"],
  "targets": {
    "x86_64-w64-windows-gnu": {
      "linkLibraries": ["lib/1/sdk.dll", "lib/0/libsdk.dll.a"],
      "runtimeLibraries": ["lib/1/sdk.dll"]
    },
    "x86_64-unknown-linux-gnu": {
      "linkLibraries": ["lib/0/libsdk.so"],
      "runtimeLibraries": ["lib/0/libsdk.so"]
    }
  }
}
```

Headers and ABI family describe the common binding. Library paths are relative to the target's directory. The installed paths and numbering depend on the SDK's inputs and are recorded by CP3. A shared library can be in both lists.

## Add an SDK variant

For each supported target the author provides an appropriate SDK and native toolchain. CP3 checks that the generated public CP3 declarations agree with an existing binding and that the supplied runtime binaries match the target's format and architecture. Add a target under the existing binding name when its SDK variant preserves the public interface.

For example, with separate SDK inputs configured for the two toolchains:

```sh
cp3c native-install ./sdk-windows --name sdk --target x86_64-w64-windows-gnu
cp3c native-install ./sdk-linux --name sdk --target x86_64-unknown-linux-gnu
```

Use `--force` when deliberately replacing an installed variant. A replacement that changes the public interface invalidates the old incompatible variants, which need to be rebuilt before redistribution.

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

CP3 can isolate eligible CP3-managed C shared libraries by loading each library from its own path. An eligible source project uses only C sources, declares no additional native dependencies or system libraries, and generates a single runtime library. Its public binding must consist of direct C function exports with supported scalar or C-string signatures, without globals, classes, enums or overloads. When these conditions hold, CP3 copies the library to `.cp3-native/<binding-id>-<library-hash>/` beside the executable and resolves the functions separately for each binding. Two independent libraries can retain the same filename.

Other SDKs use the target's normal linker and loader. If CP3 reports a naming conflict, inspect the reported package binding paths, target, library names and dependency chains. Libraries whose dependencies are identified by a common basename may need compatible rebuilding or relinking to make their dependency references unambiguous.

## Common pitfalls

- **Matching only the OS.** Check the architecture, ABI and relevant toolchain too.
- **Installing a different public interface as another target of the same binding.** The CP3-visible declarations need to agree.
- **Assuming a header-only SDK and a compiled binary have identical target constraints.** A compiled artifact carries target-specific conventions.
- **Copying a DLL with the same name from another SDK.** Native ownership and binary compatibility both matter.

## Next step

[Authoring native libraries from source](../07-native-source-projects/index.md) covers the case where you manage the C or C++ implementation yourself.
