---
title: Typed arrays
---
There is no `std/typed-arrays` module. Typed arrays, `ArrayBuffer`, `SharedArrayBuffer` and `DataView` are language builtins, available without an import; the surface is documented on the [language typed arrays page](../language-apis/typed-arrays.md). This page summarises that surface for discoverability; the [typed arrays guide](/standard-library/16-typed-arrays) provides the full treatment.

A typed array is a fixed-length sequence of numeric slots of 1, 2, 4 or 8 bytes over a byte buffer. The eleven families are `Int8Array`, `Uint8Array`, `Uint8ClampedArray`, `Int16Array`, `Uint16Array`, `Int32Array`, `Uint32Array`, `Float32Array`, `Float64Array`, `BigInt64Array` and `BigUint64Array`: signed and unsigned integers, single- and double-precision decimals, and two 64-bit integer arrays whose values are exposed as `f64` (values outside the exact `f64` range lose precision).

The principal characteristics are as follows (full tables on the [language page](../language-apis/typed-arrays.md)):

- **Construction:** by length (`new Float64Array(3)`), from values (`new Uint8Array([65, 66])`), or as a view over an `ArrayBuffer`/`SharedArrayBuffer` with an optional offset and length. Multi-byte views require aligned offsets.
- **Writes convert** into the slot's kind: whole-number kinds wrap around their range, `Uint8ClampedArray` squeezes into 0–255 instead, and non-finite numbers become 0 in whole-number kinds.
- **Out-of-range access:** an out-of-range read gives `undefined`; an out-of-range write is ignored. `length`, `byteLength`, `byteOffset`, `buffer` and `BYTES_PER_ELEMENT` describe the view.
- **The checked methods** are `subarray` (a second window on the same bytes), `slice` (an independent copy), `copyWithin`, `reverse`, `at` (the slot at a relative index — negatives count from the end, missing reads give `undefined`), `indexOf`, `includes`, `join`, `set` and `fill`.
- **`ArrayBuffer`** owns fixed-length bytes and can be sliced into a copy; views keep working while they exist. **`SharedArrayBuffer`** is shareable between threads but provides no synchronization; access must be coordinated explicitly.
- **`DataView`** reads and writes individual numbers at exact byte offsets with explicit endianness (big-endian by default, unaligned offsets allowed): the `getInt8/16/32`, `getUint8/16/32`, `getFloat32/64` readers and matching setters, bounds-checked against the view.
- **Widths:** typed-array elements and data-view values are `f64`; `.length` is `usize`, relative indexes are `isize`, and `BYTES_PER_ELEMENT` is `usize`.

For byte buffers with text encodings (`Buffer.from`/`toString`), use the builtin `Buffer` instead (see [Buffer, Blob and File](./buffer.md)).

Behavior details: [typed arrays guide](/standard-library/16-typed-arrays)
