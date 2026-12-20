---
title: Pass an open file to C
---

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
