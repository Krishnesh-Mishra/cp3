---
title: "Build and allocation"
---

## What a build selects

The driver collects native packages from imports and checks the generated C++ for core features. A package can contribute include directories, defines, source files and static archives. Some of its source files have a second check for the generated call that needs them.

For example, a program using only `JSON.stringify` can use header templates without compiling the JSON reader. Adding `JSON.parse` selects the reader and the simdjson translation unit. Adding a file operation also selects the file runtime. A single build can share the same file runtime between `std/json` and `std/fs`.

The link command can list an archive without pulling every member into the executable. Outside Debug, the driver also requests function and data sections and passes `--gc-sections` to discard unused sections. See [Incremental builds and linking](../06-optimization-inventory/11-native-build/02-incremental-and-linking.md).

## Allocation across the program

On MinGW and Linux, the compiler links mimalloc 3.7.2 (MIT) through CMake. Generated programs select the allocator independently of imports on GNU-compatible Windows and Linux x64 and arm64 targets. The driver requests the `mi_version` symbol so the allocator object is included even when allocation calls originate in a shared library. Other target triples and MSVC targets skip this package.

Ordinary allocation, such as growing an array, can reach this backend. CP3 still decides when a value dies and when its storage can be reused. See [Ownership and garbage collection](../06-optimization-inventory/03-ownership-and-garbage-collection.md) and the [allocator comparison](./07-library-evaluations.md#allocator-comparison).

## Toolchain dependencies

The LLVM 23.1.0 clang-c headers (Apache-2.0 with LLVM exception) declare the libclang interface for `cp3c native-install`. Full distributions can load the bundled libclang to read native headers. This toolchain operation is separate from linking a generated program. See [Native interop](/package-management/03-native-libraries/).

The driver in `src/cli/src/commands/build/build.cpp` selects the packages. The allocator row lives in `src/cli/src/detail/native/native_allocator.hpp` and the profile flags in `src/cli/src/toolchain/toolchain/toolchain.cpp`.
