---
title: "Buffers kept across calls"
---

## Registration

A **registration** lets the library save an address to use in later calls. In this example a recorder writes samples into a part of a larger buffer. The recorder's manual says that `unregister_bytes` waits for the last write and prevents future writes.

```c
/** @cp3 retain_buffer samples */
void register_bytes(unsigned char *data, size_t size);
int store(int offset, int byte);
/** @cp3 release_buffer samples */
void unregister_bytes(unsigned char *data);
```

```ts
const bytes = Buffer.from("ABCD");
const window = bytes.subarray(1, 3);
sdk.register_bytes(window);
try {
  sdk.store(0, 90);
} finally {
  sdk.unregister_bytes(window);
}
console.log(bytes.toString()); // AZCD
```

Offset zero in `window` corresponds to byte one in `bytes`. A value of 90 represents the letter Z. The sample is visible in the original buffer once the writer has stopped.

## Matching the two operations

Both functions return `void`. The first receives a byte pointer and a length. The second receives the same byte pointer. The shared name `samples` tells CP3 which operations belong together. The binding retains the backing storage until the matching unregister call returns.

Pass the same view to both calls. Passing `bytes` to unregister in this example would supply an address one byte earlier than the registered address. Keep the view available even if the application needs only the parent buffer later.

## Concurrent access

While another thread can write to the window, wait for the SDK's completion signal before reading it. Keeping memory alive and determining when a write is complete are separate requirements. If the SDK intends to free the memory itself, allocate through that SDK or an adapter that implements its ownership rules. A CP3 buffer remains CP3-managed storage.

## Next step

[Arrays and pointers](../02-arrays-and-pointers/index.md) — Numbers passed by address, output parameters and bounded views.
