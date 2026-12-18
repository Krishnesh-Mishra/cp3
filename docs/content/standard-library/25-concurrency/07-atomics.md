---
title: "Shared arrays and atomic operations"
---

Workers can exchange values by message or operate on a typed shared-memory buffer. Use the latter for numeric coordination, counters, flags, and other individual integer values that several workers must access.

```ts
import { SharedArrayBuffer, SharedArray, Atomics } from "std/concurrency";
import console from "std/console";

const buffer = new SharedArrayBuffer(16);
const counters = new SharedArray<i32>(buffer);

Atomics.store(counters, 0, 10);
const previous = Atomics.add(counters, 0, 2);
console.log(previous);                // 10
console.log(Atomics.load(counters, 0)); // 12
```

The imported `SharedArrayBuffer` owns shared backing bytes. `new SharedArray<T>(buffer, byteOffset?, length?)` creates a typed view over those bytes. Supported element types are `i8`, `u8`, `i16`, `u16`, `i32`, `u32`, `i64`, and `u64`. `buffer.byteLength` and `view.length` report bytes and elements respectively. Offset, length, alignment, and access bounds are checked. All views over one backing use the same element width; their signedness may differ.

## Atomic access

| Operation | Result |
| --- | --- |
| `Atomics.load(view, index)` | Current element value. |
| `Atomics.store(view, index, value)` | Stored value. |
| `Atomics.add`, `sub`, `and`, `or`, `xor` | Previous value; applies the specified operation to the element atomically. |
| `Atomics.exchange(view, index, value)` | Previous value; replaces unconditionally. |
| `Atomics.compareExchange(view, index, expected, replacement)` | Previous value; replaces only when it equals `expected`. |

Atomic operations use sequentially consistent ordering and integer arithmetic wraps at the element width. Plain index access is unavailable on these views. Use an atomic operation for each read or write.

## Counter versus compound operation

When multiple workers increment one counter, `Atomics.add(counters, 0, 1)` performs one indivisible read-and-update. A separate load followed by a store would let two workers both read the old value and overwrite each other's increments.

Individual atomics do not automatically combine updates to two different indexes into one transaction. Use message-based ownership or a dedicated shared resource when correctness depends on maintaining several related fields as a unit.

A shared buffer or shared view can be sent in a Worker message; both workers retain the same backing. Ordinary arrays still follow the usual message copying rules.

Import `SharedArrayBuffer`, `SharedArray`, and `Atomics` from `std/concurrency` for this API. The ambient typed-array `SharedArrayBuffer` name refers to the older non-shared typed-array spelling and cannot be passed to `SharedArray<T>`. Blocking atomic-wait operations and notification APIs are outside this surface.
