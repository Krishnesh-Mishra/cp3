---
title: "Open files and streams"
---

## A stream and a path

When a parameter is `FILE *`, the library expects an open stream. A path such as `"report.txt"` only identifies the file. Open the stream in CP3 and pass the resulting `FileHandle`.

```c
int write_number(FILE *file, int value);
```

```ts
import fs from "std/fs";
import native "native_types" as sdk;

const file = fs.openSync("report.txt", "w");
try {
    const written = sdk.write_number(file, 42);
    if (written < 0) throw new Error("Could not write the report");
} finally {
    await file.close();
}
```

The function borrows the stream. Both sides use the same file position. Wait for outstanding writes to finish before passing the file across the boundary. Closing the stream flushes buffered output.

## Open a stream through the SDK's includes

An SDK that includes `stdio.h` may expose the C library's own `fopen` and `fclose` through its [header namespace](../../01-install-and-call/02-header-names.md).

```c
#include <stdio.h>
int write_number(FILE *file, int value);
```

```ts
const stream = sdk.header.stdio.fopen("report.txt", "w");
if (stream.isNull()) throw new Error("Could not open report.txt");
try {
    const written = sdk.write_number(stream, 42);
    if (written < 0) throw new Error("Could not write the report");
} finally {
    sdk.header.stdio.fclose(stream);
}
```

The result of `fopen` is a native stream pointer. Check whether it is null before using it. Close it once and stop using all copies of the pointer. Only a CP3 `FileHandle` shares a closed state with its aliases. Prefer `fs.openSync` when the SDK supplies no function for opening a file.

## When C closes the file

A binding author can mark a function that always takes ownership of the stream. The built-in rule for the C function `fclose` also consumes its stream.

```c
/** @cp3 consume_file */
int take_file(FILE *file);
```

```ts
const file = fs.openSync("report.txt", "w");
const alias = file;
const status = sdk.take_file(alias);
// Both file and alias now refer to the closed CP3 handle.
```

Use this annotation only when the library takes responsibility even on error. If the contract depends on a status code, write a small adapter that settles ownership on both paths. An integer file descriptor and a Windows operating system handle have different interfaces. Use the type the SDK declares. On Windows the stream must belong to a compatible C runtime.

## File position

Writing the number `42` advances the stream position by the number of characters written. If the next operation also writes at the current position, it continues after those characters. Use the stream's positioning operations when the next call must start at a specific offset. Check the file mode and the SDK's rules for switching between reads and writes.

## Next step

[Callbacks](../../03-callbacks/index.md) — Supply a function to C and decide when it can be released.
