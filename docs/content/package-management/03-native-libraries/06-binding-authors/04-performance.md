---
title: "Performance and data copies"
---

## Reusing a destination

Keep data in the form the SDK expects for the duration of a group of calls. For example, if a function updates four bytes on every iteration, a single buffer can hold successive results.

```c
void write_bytes(unsigned char data[4]);
```

```ts
const scratch = Buffer.alloc(4);
for (let i = 0; i < 1000; i++) {
    sdk.write_bytes(scratch);
}
const lastResult = scratch.toString();
```

This works when the library finishes writing before it returns and only the last result matters. If consumers need earlier results, preserve those bytes before the next call.

## Choose the representation

* Use an existing compatible numeric array or typed array for a sequence of numbers. Avoid converting the sequence to text to pass it across the boundary.
* Pass a byte view when the API works on part of a buffer. Respect the count and the units in the C declaration.
* Read through a bounded view while its native owner remains valid. Copy values that need to survive the owner.
* Prefer a batch API when the SDK offers one. It can reduce repeated validation, conversion and scheduling work.

## Measure the call you use

Build with the release profile. Warm up the library, measure several runs and check that the results match. Keep file I/O, logging and program startup outside a loop that measures call overhead. A comparison of simple scalar calls cannot predict the cost of text conversion, a cross-thread notification or a device transfer.

## Deciding when to copy

A [view](../02-native-data/02-arrays-and-pointers/03-pointer-views.md) saves a copy while its owner remains valid. A package that returns a result after closing the native resource must first obtain an independent value. For instance, [copying image bytes](../02-native-data/03-structs-and-unions/02-pixel-data.md) lets callers keep the image after closing the decoder. Measure both the memory cost of the copy and the cost of keeping the decoder open for a longer period.

## Next step

[Native libraries](../index.md).
