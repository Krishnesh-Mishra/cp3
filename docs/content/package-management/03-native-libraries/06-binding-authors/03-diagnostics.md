---
title: "Diagnosing a native call"
---

## Locating the failure

Start with one function from the SDK. Confirm that the declaration appears in the binding before investigating the linker or runtime.

```sh
cp3c native-install sdk.h --name sdk --dry-run --json
```

A rejected declaration includes a reason. Check the target and the header search paths when entire families of declarations are missing. A conditional declaration may depend on `--define`. A declaration inside another header can appear under [an include path](../01-install-and-call/02-header-names.md).

## The argument has the wrong type

```c
int write_number(FILE *file, int value);
```

Passing `"result.txt"` supplies a string. Open the file with `fs.openSync` and pass the [file handle](../02-native-data/04-handles/03-open-files.md). For byte destinations use a `Buffer`. For a pointer to a resource, pass the handle returned by the matching SDK function.

## The program cannot link

A header declares the name and types. A separately compiled implementation must also be linked. Check `--lib-dir`, `--link`, architecture and the SDK's dependent libraries. A successful dry run verifies the declarations the installer accepts. Build and execute a small call against the library before distributing a wrapper.

## The program waits after the last statement

Check for a live registration, outstanding worker, timer or open asynchronous operation. Finish the SDK operation before releasing its listener. A registration that receives thread notifications can keep the event loop alive.

## Checks by stage

| Where it fails | What to check |
| --- | --- |
| The installer cannot read the header | Check the SDK version, required header search paths, and required preprocessor definitions. |
| The declaration is missing from the binding | Read the skipped declarations in the verbose preview and confirm that the selected header declares the operation. |
| CP3 rejects an argument | Compare it with the generated signature. For example, use an `i32` when the binding expects an `i32`, and a `Buffer` when it expects a byte buffer. |
| The linker cannot find a library or symbol | Check the link name, library search path, and required companion libraries. Verify that headers and binaries came from compatible SDK versions and that the binaries match CP3's target and toolchain. |
| The executable cannot start | Check whether the SDK's shared libraries and their dependencies are available to the operating system's loader. |
| The function runs but reports a failure | Read the SDK's status or error code and check its initialization, inputs, and resource requirements. |

## Next step

[Performance and data copies](./04-performance.md) — Reuse storage and measure the operation the package exposes.
