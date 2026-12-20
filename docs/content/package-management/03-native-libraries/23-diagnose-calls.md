---
title: Diagnose a native call
---

Start with one function from the SDK. Confirm that the declaration appears in the binding before investigating the linker or runtime.

```sh
cp3c native-install sdk.h --name sdk --dry-run --json
```

A rejected declaration includes a reason. Check the target and the header search paths when entire families of declarations are missing. A conditional declaration may depend on `--define`. A declaration inside another header can appear under [an include path](./19-included-headers.md).

## The argument has the wrong type

```c
int write_number(FILE *file, int value);
```

Passing `"result.txt"` supplies a string. Open the file with `fs.openSync` and pass the [file handle](./07-file-handles.md). For byte destinations use a `Buffer`. For a pointer to a resource, pass the handle returned by the matching SDK function.

## The program cannot link

A header declares the name and types. A separately compiled implementation must also be linked. Check `--lib-dir`, `--link`, architecture and the SDK's dependent libraries. A successful dry run verifies the declarations the installer accepts. Build and execute a small call against the library before distributing a wrapper.

## The program waits after the last statement

Check for a live registration, outstanding worker, timer or open asynchronous operation. Finish the SDK operation before releasing its listener. A registration that receives thread notifications can keep the event loop alive.
