---
title: Keep a buffer alive across calls
---

A C function can borrow bytes until it returns or save their address for later. Read the contract before reusing the buffer.

```c
void write_bytes(unsigned char data[4]);
```

```ts
const bytes = Buffer.alloc(4);
sdk.write_bytes(bytes);
console.log(bytes.toString());
```

This function finishes before it returns. The next CP3 statement sees the writes. A subarray shares the original storage, so changing a slice changes the corresponding bytes in its parent.

## When C saves the address

A package author can mark a supported register and unregister pair with a shared group. See [Keep a buffer registered with C](./03-adapt-native-apis.md#keep-a-buffer-registered-with-c) for the exact declaration and call pattern.

Do not change the storage while a native thread may be reading or writing it. Keeping a buffer alive prevents premature reclamation. It does not order concurrent operations. Use the SDK's synchronization or completion operation before reading the result.

If the SDK expects ownership of the allocation and may free it, use the SDK allocator. A CP3 buffer remains CP3-managed storage even when C can write into it.
