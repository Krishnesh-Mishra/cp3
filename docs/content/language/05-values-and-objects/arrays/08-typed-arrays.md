---
title: Typed Arrays
---
## What this lesson covers

Ordinary CP3 arrays hold values of one kind, stored as language values. **Typed arrays** are a second family: fixed-element-kind numeric lists backed by raw storage, for binary layouts, measured data, and interop with bytes. Their constructors are **ambient** — no import — and their names also resolve as annotation types.

## The words in plain language

- A **typed array** is a list whose every element has one exact numeric kind: an `Int32Array` holds 32-bit integers and nothing else.
- **`ArrayBuffer`** is the raw byte storage underneath: a sized block of bytes with no element kind of its own. **`DataView`** reads and writes typed values (any kind, either endianness) over such a block, and over typed arrays.
- **`SharedArrayBuffer`** has the same behavior as `ArrayBuffer` when used as an ambient typed-array constructor. For real shared backing, import the names from `std/concurrency` and use [Shared arrays and atomic operations](/standard-library/25-concurrency/07-atomics.md).

## The family

Ambient constructors, no import required:

```text
Int8Array  Uint8Array  Uint8ClampedArray  Int16Array  Uint16Array  Int32Array
Uint32Array  Float32Array  Float64Array  BigInt64Array  BigUint64Array
ArrayBuffer  SharedArrayBuffer  DataView
```

Their names also resolve as annotation types, so a field or parameter can be declared `data: Uint8Array`. Constructors, element kinds, bounds behaviour, `DataView` reads/writes, and sorting are taught in the standard library's [Typed arrays](/standard-library/16-typed-arrays) chapter; the family's index rules (integer-kind indexes, `length` as `usize`) are shared with ordinary arrays and stated in [Numeric Rules](/language/04-numbers/03-numeric-rules).

Two boundaries worth knowing before you reach for them:

- A typed array is **not** an ordinary array: `Array.isArray` folds by type, and the two families are distinct kinds. `Buffer.from(...)` accepts typed arrays (and `DataView`/`ArrayBuffer` views) and copies the viewed bytes — see [Creating Buffers](/language/14-buffers-and-binary-data/01-creating-buffers).
- Element assignment follows the element kind. What a fractional or out-of-range write does is defined per kind (truncation, wrapping, or clamping) — the exact table is in the standard library chapter above, and binary code that depends on it should check there first.

## Recap

- Typed arrays (`Int8Array` … `BigUint64Array`, plus `ArrayBuffer`, `SharedArrayBuffer`, `DataView`) are ambient constructors and annotation names — no import needed.
- They are a distinct family from ordinary arrays: exact element kinds over raw storage, for binary data and measurement.
- Depth lives in the standard library's [Typed arrays](/standard-library/16-typed-arrays) chapter.
