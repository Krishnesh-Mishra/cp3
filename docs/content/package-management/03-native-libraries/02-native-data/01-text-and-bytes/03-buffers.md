---
title: "Reading and writing buffers"
---

## A read-only input

A **buffer** holds bytes. A C checksum function needs the address of the first byte and the number of bytes available. The binding can take both from a single CP3 `Buffer`.

```c
int checksum(const unsigned char *data, size_t length);
```

```ts
const bytes = Buffer.from("CP3");
const checksum: i32 = sdk.checksum(bytes);
```

`Buffer` is built in. The count supplied to C is the byte length of this buffer. A zero byte inside it is part of the input.

## A writable destination

```c
size_t read_bytes(unsigned char *dst, size_t capacity);
```

```ts
const bytes = Buffer.alloc(4096);
const written: usize = sdk.read_bytes(bytes);
const page = bytes.subarray(0, parseTo<isize>(written));
console.log(page.length);
```

1. `Buffer.alloc(4096)` creates storage for 4,096 bytes.
2. `read_bytes` receives that capacity. In this example it returns the number of bytes it actually wrote.
3. `subarray` uses signed indexes. The count is at most 4,096, so it fits in `isize`. When the call returns 120, the page contains 120 bytes even though the original allocation still holds 4,096.

Check the SDK's definition of its return value. Some APIs report the space required for a complete result, which can exceed the space available. Check for that case before taking a slice.

## Limiting where C can write

```c
void write_bytes(unsigned char data[4]);
```

```ts
const frame = Buffer.from("......");
sdk.write_bytes(frame.subarray(1, 5));
console.log(frame.toString()); // .abcd.
```

Here the SDK writes the four letters `abcd`. The view begins at byte 1 and ends before byte 5. Both values share the same storage, so the first and last dots remain visible in `frame`. Passing fewer than four bytes fails before the call. When a capacity is passed, CP3 checks whether it fits the C parameter's integer width.

## A byte destination declared as void *

For a function that documents a writable region of bytes, a binding author can specify `@cp3 byte_buffer`.

```c
/** @cp3 byte_buffer */
size_t fill_memory(void *dst, size_t capacity);
```

```ts
const dst = Buffer.alloc(128);
const count = sdk.fill_memory(dst);
```

Many SDKs also use `void *` for a [handle](../04-handles/01-open-and-close.md). Only use the byte annotation when the library treats the address as storage of the stated capacity. See [Buffers and binary data](/language/14-buffers-and-binary-data/) for encoding and slicing.

## Next step

[Buffers kept across calls](./04-retained-buffers.md) — Keep a view valid until the library finishes using it.
