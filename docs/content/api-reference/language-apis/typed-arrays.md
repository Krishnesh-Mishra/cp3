---
title: Typed arrays
---
A typed array is a fixed-length sequence of numeric slots, each occupying a fixed number of bytes (1, 2, 4 or 8). Typed arrays model binary storage directly — file formats, images and network data — and are not interchangeable with growable `T[]` arrays or with the builtin `Buffer` type. They cannot grow, and every slot always holds a number.

Typed arrays, `ArrayBuffer`, `SharedArrayBuffer` and `DataView` are language builtins; no import is required. The full model is in the [typed arrays guide](/standard-library/16-typed-arrays); this page is a lookup table. For text encodings and byte buffers, see [Buffer, Blob and File](../standard-library/buffer.md).

## The families

| Name | Bytes per number | What each slot stores |
| --- | --- | --- |
| `Int8Array` | 1 | Whole number from −128 to 127. |
| `Uint8Array` | 1 | Whole number from 0 to 255. |
| `Uint8ClampedArray` | 1 | Whole number 0 to 255, but out-of-range writes are squeezed into range instead of wrapping. |
| `Int16Array` | 2 | Whole number from −32,768 to 32,767. |
| `Uint16Array` | 2 | Whole number from 0 to 65,535. |
| `Int32Array` | 4 | Whole number from about −2.1 billion to 2.1 billion. |
| `Uint32Array` | 4 | Whole number from 0 to about 4.3 billion. |
| `Float32Array` | 4 | Decimal number with single precision (fewer digits). |
| `Float64Array` | 8 | Decimal number with double precision (the usual `f64`). |
| `BigInt64Array` | 8 | Very large whole numbers — but read back through a `f64`, so values past the exact `f64` range lose precision (see below). |
| `BigUint64Array` | 8 | Same idea, without negatives. |

Every slot reads back as a plain CP3 `f64`. The two "Big…" arrays store 64-bit values, but since values are exposed only as `f64`, huge values come back rounded — do not use them for exact giant-integer arithmetic through normal reads.

## Making one

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| Length form | `new Float64Array(3): Float64Array` | How many slots to make (no argument makes an empty view) | A new typed array | Fresh storage, every slot zero. Same pattern for all eleven families. |
| From values | `new Uint8Array([65, 66, 67]): Uint8Array` | A list of numbers | A new typed array | Fresh storage filled with the given values, converted to the slot kind. |
| From a typed array | `new Uint8Array(source): Uint8Array` | Another typed array | A new typed array | Fresh storage holding the source view's values, converted to this family's slot kind. |
| View form | `new Uint32Array(buffer, byteOffset?, length?): Uint32Array` | An `ArrayBuffer` (or shared buffer), optional byte offset, optional slot count | A view | Views the existing bytes using this family's element type. The offset must line up with the slot size (a multiple of 2, 4 or 8 bytes for wider kinds), and the length must fit in the bytes that remain — otherwise a `RangeError` stops the program. |

`new ArrayBuffer(byteLength)` makes a plain bag of that many zero bytes; `new SharedArrayBuffer(byteLength)` makes one that several threads can share — sharing does **not** make reads and writes safe, so coordinate access yourself. `DataView` is covered at the end of this page.

## Reading, writing and viewing

Writing converts the value into the slot's kind first:

- Whole-number kinds drop any fractional part and wrap around their range (`257` written into a `Uint8Array` becomes `1`).
- `Uint8ClampedArray` instead squeezes into 0–255 and rounds halves to even (`257` becomes `255`, `-1` becomes `0`).
- A non-finite number (`NaN`, infinities) written into a whole-number kind becomes 0.
- `Float32Array` rounds to its smaller precision; `Float64Array` keeps full precision.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `ta[i]` read | `ta[i]` | A slot position; a negative integer counts back from the last slot (D99) | `f64 \| undefined` | The slot's number. A fractional/`NaN` position, or one still out of range after the D99 adjustment, gives `undefined`. |
| `ta[i]` write | `ta[i] = value` | A slot position and a number | — | Stores the converted value. Writing outside the list (including at a negative position — writes do not wrap) is silently ignored. |
| `at` | `at(index: isize): f64 \| undefined` | A slot position; negative counts back from the end (D99) | `f64 \| undefined` | The slot's number, or `undefined` when the position is outside the list after adjustment. Never throws for a missing slot. |
| `subarray` | `subarray(begin?, end?): this` | Optional first and last positions (end not included; negative positions count from the end) | A view | A second window onto the **same** bytes. Writing through either window changes what the other sees. |
| `slice` | `slice(begin?, end?): this` | Optional first and last positions (negative positions count from the end) | A new typed array | An independent copy with its own storage. |
| `set` | `set(source, offset?): undefined` | Values to copy in, optional starting slot | `undefined` | Copies values into the slots without resizing. If they do not fit — or the offset is negative — a `RangeError` stops the program. |
| `fill` | `fill(value, start?, end?): this` | The value, optional range (negative positions count from the end) | The typed array | Writes the converted value into every slot in the range. |
| `copyWithin` | `copyWithin(target, start?, end?): this` | Copy destination, source start, optional source end (negative positions count from the end) | The typed array | Copies a stretch of slots onto another stretch of the same list. |
| `reverse` | `reverse(): this` | — | The typed array | Flips the slots around, in place. |
| `indexOf` | `indexOf(value: f64, fromIndex?: isize): isize` | A number to find, optional starting slot (negative counts from the end) | `isize` | First matching slot position, or `-1`. |
| `includes` | `includes(value, fromIndex?): bool` | A number to find, optional starting slot (negative counts from the end) | `bool` | Yes if the number is in there. |
| `join` | `join(separator?): string` | Optional separator text | `string` | All slot values glued into one text. |
| `length` | `length: usize` | — | `usize` | How many slots the view has. |
| `byteLength` | `byteLength: usize` | — | `usize` | How many bytes the view covers. |
| `byteOffset` | `byteOffset: usize` | — | `usize` | Where the view starts inside its buffer, in bytes. |
| `buffer` | `buffer: ArrayBuffer` | — | `ArrayBuffer` | The underlying bag of bytes this window looks through. |
| `BYTES_PER_ELEMENT` | `BYTES_PER_ELEMENT: usize` | — | `usize` | Bytes in one slot (the middle column of the families table). |

Views that do not fit their buffer, and `set` copies that overflow, fail with a `RangeError` that exits the program (this one cannot be caught).

Lengths and byte offsets use `usize`, relative indexes use `isize`, and `BYTES_PER_ELEMENT` uses `usize`. Slot reads return `f64 | undefined`.

## `ArrayBuffer` and `SharedArrayBuffer`

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new ArrayBuffer` | `new ArrayBuffer(byteLength): ArrayBuffer` | How many bytes | `ArrayBuffer` | A fixed-length bag of zero bytes. |
| `new SharedArrayBuffer` | `new SharedArrayBuffer(byteLength): SharedArrayBuffer` | How many bytes | `SharedArrayBuffer` | The shared-storage sibling: several workers can hold windows onto the same bytes. Sharing storage does not make reads and writes safe. |
| `byteLength` | `byteLength: usize` | — | `usize` | How many bytes it holds (both kinds). |
| `slice` | `slice(begin?, end?): this` | Optional start and end byte positions (negative positions count from the end) | `ArrayBuffer` / `SharedArrayBuffer` | A new, separate bag copied from that stretch of bytes, of the same kind as the receiver. |

Neither kind locks or synchronises anything; where threads can touch the same bytes, access must be coordinated explicitly.

## `DataView`

A `DataView` is a pair of glasses that reads *individual numbers out of a byte bag at exact byte positions*, at any offset — alignments do not matter. Multi-byte numbers are **big-endian** by default (most significant byte first); pass `true` as the last argument to read little-endian instead. The one-byte forms have no byte order.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new DataView` | `new DataView(buffer, byteOffset?, byteLength?): DataView` | A buffer, optional starting byte, optional length | `DataView` | A view over the whole buffer, or just the chosen stretch. All positions below are counted from the view's own start. |
| `buffer` | `buffer: ArrayBuffer` | — | `ArrayBuffer` | The underlying byte bag. |
| `byteOffset` | `byteOffset: usize` | — | `usize` | Where the view starts inside the buffer. |
| `byteLength` | `byteLength: usize` | — | `usize` | How many bytes the view covers. |
| `getInt8` / `setInt8` | `getInt8(offset: isize): f64` / `setInt8(offset: isize, value: f64): undefined` | Byte position; value to write | `f64` / `undefined` | Reads or writes one signed byte. |
| `getUint8` / `setUint8` | `getUint8(offset: isize): f64` / `setUint8(offset: isize, value: f64): undefined` | Byte position; value to write | `f64` / `undefined` | One unsigned byte (0–255). |
| `getInt16` / `setInt16` | `getInt16(offset: isize, littleEndian?: bool): f64` / `setInt16(offset: isize, value: f64, littleEndian?: bool): undefined` | Byte position; value; optional byte order | `f64` / `undefined` | Two bytes. Default order is big-endian. |
| `getUint16` / `setUint16` | `getUint16(offset: isize, littleEndian?: bool): f64` / `setUint16(offset: isize, value: f64, littleEndian?: bool): undefined` | Byte position; value; optional byte order | `f64` / `undefined` | Two unsigned bytes. |
| `getInt32` / `setInt32` | `getInt32(offset: isize, littleEndian?: bool): f64` / `setInt32(offset: isize, value: f64, littleEndian?: bool): undefined` | Byte position; value; optional byte order | `f64` / `undefined` | Four bytes. |
| `getUint32` / `setUint32` | `getUint32(offset: isize, littleEndian?: bool): f64` / `setUint32(offset: isize, value: f64, littleEndian?: bool): undefined` | Byte position; value; optional byte order | `f64` / `undefined` | Four unsigned bytes. |
| `getFloat32` / `setFloat32` | `getFloat32(offset: isize, littleEndian?: bool): f64` / `setFloat32(offset: isize, value: f64, littleEndian?: bool): undefined` | Byte position; value; optional byte order | `f64` / `undefined` | A single-precision decimal in four bytes. |
| `getFloat64` / `setFloat64` | `getFloat64(offset: isize, littleEndian?: bool): f64` / `setFloat64(offset: isize, value: f64, littleEndian?: bool): undefined` | Byte position; value; optional byte order | `f64` / `undefined` | A double-precision decimal in eight bytes. |

A read or write that starts inside the view but runs past its end — or starts at a negative position — stops the program with a `RangeError`. The host byte order must not be assumed; the flag must be passed explicitly whenever the order matters.

## Related pages

- [Typed arrays guide](/standard-library/16-typed-arrays)
- [Array](./array.md) — the growable list type
- [Buffer, Blob and File](../standard-library/buffer.md) — byte buffers with text encodings (builtins, no import)
