---
title: Typed arrays, buffers, and DataView
---
## Definition

A normal CP3 array (`number[]`, `string[]`) is a row of labeled boxes. Each box holds a full value, and the row can grow by adding more boxes. That flexibility costs space and speed.

A **typed array** is a different beast: a row of *fixed-size slots* packed tightly in raw memory (a **buffer** — a plain stretch of bytes). Every slot in one typed array is the same kind of number, at the same size: all 1-byte whole numbers, all 8-byte decimals, and so on. No labels, no growth — just dense, predictable storage that maps exactly onto files, network packets, and machine memory.

Four characters in this chapter, keep them straight:

1. **`T[]` arrays** — growable rows of CP3 values. Your everyday lists.
2. **Typed arrays** (`Uint8Array`, `Float64Array`, ...) — fixed-width numbers packed in a buffer.
3. **`ArrayBuffer`** — the backing buffer: an owned stretch of raw bytes with no number-interpretation of its own. Typed arrays and `DataView` are *windows* onto a backing buffer.
4. **`DataView`** — the precision instrument: reads and writes individual fields at exact byte offsets, in an explicitly chosen byte order. (Byte order — **endianness** — is explained in Step 6.)

And one neighbor who is *not* family: **`Buffer`** from [`std/data`](/standard-library/11-buffer/). It is CP3's own byte-buffer API with text-encoding helpers. Typed arrays and `Buffer` are not interchangeable — pick per API: typed arrays/DataView for binary layouts, `Buffer` when the API speaks `Buffer`.

These types are **built into the language**. No import is needed — there is no `std/typed-arrays` module.

## Step 1: the club roster

The runtime defines eleven typed-array classes. "Width" is each slot's size in bytes:

| Class | Width | Slot meaning |
| --- | ---: | --- |
| `Int8Array` | 1 | Whole numbers, −128…127 |
| `Uint8Array` | 1 | Whole numbers, 0…255 ("U" = unsigned, no negatives) |
| `Uint8ClampedArray` | 1 | 0…255, but writes are *clamped* into range instead of wrapping (Step 3) |
| `Int16Array` | 2 | Whole numbers, −32768…32767 |
| `Uint16Array` | 2 | Whole numbers, 0…65535 |
| `Int32Array` | 4 | Whole numbers, ±2 billionish |
| `Uint32Array` | 4 | Whole numbers, 0…4 billionish |
| `Float32Array` | 4 | Decimals, single precision (coarser) |
| `Float64Array` | 8 | Decimals, double precision (the usual `number` precision) |
| `BigInt64Array` | 8 | Signed 64-bit storage — see the warning below |
| `BigUint64Array` | 8 | Unsigned 64-bit storage — see the warning below |

**Honest warning about the BigInt-named pair:** the currently exposed indexed value type is `number`. The runtime converts their stored 64-bit values through `double`, so integers beyond what a float represents exactly lose precision when read back. Do **not** use these two classes for exact large-integer arithmetic through indexed reads — that promise does not exist in CP3 today.

## Step 2: making typed arrays — three doors

```ts
const zeros = new Float64Array(3);        // door 1: length — three 0.0 slots, ready to fill
const codes = new Uint8Array([65, 66, 67]); // door 2: initial values — slots 65, 66, 67

const storage = new ArrayBuffer(16);       // a 16-byte backing buffer, all zero bytes
const view = new Uint8Array(storage, 4, 3); // a window: bytes 4..6 of the backing buffer, as 3 slots
```

Step by step:

1. **Length door** — allocate `n` fresh zero slots.
2. **Values door** — allocate and fill from a list of numbers (converted per Step 3).
3. **Backing-buffer form** — look through an existing `ArrayBuffer` at a **byte offset**, optionally for a count of slots. The offset must align with the slot width (a 4-byte-slot view starting at byte 3 is misaligned and the constructor path diagnoses it), and the window must fit inside the backing buffer.

A typed array's length is **fixed forever**. Writes to slots never grow it — out-of-range writes are silently ignored (Step 4), which is the most common pitfall: `arr[100] = 5` on a 3-slot array does nothing, and `arr.length` stays 3.

`ArrayBuffer(n)` allocates `n` zero bytes and owns them. Views keep the backing buffer alive while they exist.

## Step 3: what writes do to values (conversion)

Writing a number into a slot *converts* it to that slot's kind. This conversion is part of the behavior, not an optimization detail:

- **Plain integer slots** drop the decimal part and **wrap** around their range, like an odometer rolling over: `300` into a `Uint8Array` slot becomes `44` (300 − 256); `-1` becomes `255`.
- **`Uint8ClampedArray` slots clamp** instead of wrapping: `300` becomes `255`, `-1` becomes `0`. Ties round to even (round-half-to-even, the "banker's rounding" rule).
- **Non-finite numbers** (NaN, infinities) become `0` in integer slots.
- **Float slots** round to their precision: `Float32Array` keeps single precision (coarser), `Float64Array` keeps double. Writing `0.1` into a `Float32Array` and reading it back gives the nearest single-precision value, which is not exactly `0.1`.

```ts
const wrapped = new Uint8Array([257, -1]);      // slots: 1, 255
const clamped = new Uint8ClampedArray([257, -1]); // slots: 255, 0
```

Rule: plain integers wrap, clamped values clamp, and floats round to their slot precision. When a conversion edge matters to you, test it with the smallest example like the two lines above before building on it.

## Step 4: reading and writing slots — and the out-of-range rules

Indexing is zero-based: slot 0 is first.

```ts
const bytes = new Uint8Array(2);
bytes[0] = 65;
bytes[1] = 66;

const missing: number | undefined = bytes[5]; // undefined — read out of range
bytes[5] = 99;                                 // silently ignored — write out of range
bytes[-1] = 7;                                 // ignored too (negative index)
```

The rules, completely:

- In-range read → the slot's `number` value.
- Read at a negative, fractional, or too-large index → `undefined`. (The `number | undefined` annotation above is required spelling in typescript mode because the compiler knows reads can miss.)
- Out-of-range write → ignored. No error, no growth, no corruption — in every build mode. Indexing mistakes are *boring* here by design.

**View facts, as properties:** `.length` (slot count), `.byteLength` (slots × width), `.byteOffset` (where the window starts in its backing buffer), `.buffer` (the backing buffer itself), and `BYTES_PER_ELEMENT` (the class's slot width, e.g. `view.BYTES_PER_ELEMENT`). In a `"native"` package these are `usize`/`u8`-flavored (length `usize`, indexes `isize`, `BYTES_PER_ELEMENT` `u8`); typescript mode keeps `number` throughout.

## Step 5: the everyday methods

The checked method surface is ten verbs. They all operate on the view's existing slots:

| Method | Plain-words meaning |
| --- | --- |
| `subarray(begin?, end?)` | A new window into the **same** bytes — writes through one window show in the other |
| `slice(begin?, end?)` | A **copy** into fresh storage — independent from now on |
| `copyWithin(target, start?, end?)` | Shuffle slots within the same view; returns the view |
| `reverse()` | Flip the slot order in place |
| `at(index)` | Slot at a relative index — negative counts from the end; missing → `undefined` |
| `indexOf(value, fromIndex?)` | First matching slot index, or `-1` |
| `includes(value, fromIndex?)` | `true` if the value occurs |
| `join(separator?)` | Render slots as one text, separated as asked |
| `set(source, offset?)` | Copy another array's values in at `offset`; never resizes the destination |
| `fill(value, start?, end?)` | Write one (converted) value across a range; returns the receiver |

Two traps hide here. First, **a `const` view does not freeze the bytes**: `const v = new Uint8Array(...); v[0] = 9;` is perfectly legal — `const` binds the window, not the backing buffer. Second, **overlapping windows share fate**: if two views cover the same bytes, the last writer wins, and write order is logic *you* own.

```ts
const all = new Uint8Array([10, 20, 30, 40]);
const head = all.subarray(0, 2);   // same backing buffer, slots 10, 20
head[0] = 99;                       // writes through to `all`
console.log(all[0]);                // 99
const copy = all.slice(0, 2);       // independent copy: 99, 20
copy[0] = 1;                        // `all` is unaffected
```

Expected output: `99`.

### `ArrayBuffer` and `SharedArrayBuffer`

An `ArrayBuffer` owns its bytes and can be **sliced** into a separate, independent buffer, then viewed as typed arrays or a `DataView`. `SharedArrayBuffer` is the shared-storage sibling: multiple workers can hold windows onto the same bytes. Sharing storage does **not** make accesses atomic or synchronized — if several workers touch the same bytes, coordinate explicitly (locks, ownership rules) and never assume a write is instantly or safely visible elsewhere.

## Step 6: DataView — the precision instrument

Typed arrays assume one slot kind, one after another. Real binary formats (files, protocols) mix widths: a 2-byte count here, a 4-byte decimal there, a flag byte at offset 3. That is `DataView`'s job: byte-exact reads and writes at exact offsets.

### Making a view

```ts
const storage = new ArrayBuffer(16);
const view = new DataView(storage, 4, 8); // covers bytes 4..11 of the backing buffer
```

`byteOffset`/`byteLength` describe the covered range. A DataView access offset is **relative to the view's start**, not the backing buffer's. Every access checks that its *full width* fits inside the view: starting inside but running past the end is still out of range.

### The access verbs

Signed and unsigned integer reads/writes at 8/16/32 bits, plus 32/64-bit floats:

`getInt8`, `getUint8`, `getInt16`, `getUint16`, `getInt32`, `getUint32`, `getFloat32`, `getFloat64` — and the matching `set*` writers.

```ts
const view = new DataView(new ArrayBuffer(8));
view.setUint32(1, 0x12345678, true);   // write 4 bytes starting at view-offset 1
const value = view.getUint32(1, true); // read them back: 305419896 (0x12345678)
```

### Endianness — the one concept that matters here

Multi-byte numbers must be laid into bytes in some order. **Little-endian** writes the least significant byte first (the order x86/ARM machines use natively); **big-endian** writes the most significant byte first (the order network protocols traditionally specify). The optional boolean argument picks: `true` = little-endian, `false` (the **default**) = big-endian. One-byte accesses have no order and take no meaningful flag.

```ts
view.setUint16(0, 0x1234);        // big-endian (default): bytes [0x12, 0x34]
view.setUint16(0, 0x1234, true);  // little-endian:          bytes [0x34, 0x12]
```

Common pitfall: *forgetting the flag* and reading/writing in the default order while the file format specified the other. Rule: **pass endianness explicitly for every multi-byte access**, and write the format down next to the code (offset, width, signedness, byte order per field).

Two DataView gifts typed arrays cannot give: **unaligned offsets work** (accesses are assembled byte-by-byte, so offset 1 with width 4 is fine), and **mixed widths in one record** are natural. Typed arrays, by contrast, use the runtime's native interpretation of the bytes — use DataView whenever a serialized byte order must be honored exactly.

## Step 7: one worked example, end to end

```ts
import console from "std/console";

// A tiny binary record: [flags: u8][count: u16 LE][temp: f32 LE] = 1 + 2 + 4 = 7 bytes
const storage = new ArrayBuffer(7);
const view = new DataView(storage);

view.setUint8(0, 1);                    // flags
view.setUint16(1, 513, true);           // count, little-endian
view.setFloat32(3, 36.5, true);         // temp, little-endian

console.log("flags:", view.getUint8(0));        // 1
console.log("count:", view.getUint16(1, true)); // 513
console.log("temp:", view.getFloat32(3, true)); // 36.5

const bytes = new Uint8Array(storage);  // same backing buffer as a byte window
console.log("first byte:", bytes[0]);   // 1
console.log("byteLength:", bytes.byteLength); // 7
```

Expected output:

```text
flags: 1
count: 513
temp: 36.5
first byte: 1
byteLength: 7
```

## How it works underneath

A typed array is a typed window over an `ArrayBuffer`'s bytes: slot reads interpret the raw bytes at `byteOffset + index × width` as that slot kind, and writes convert-then-overwrite those bytes. That one picture explains everything: why windows share fate (same backing buffer), why `slice` differs from `subarray` (new backing buffer), why `DataView` allows unaligned offsets (it assembles bytes manually instead of trusting a native load), and why typed-array interpretation follows the machine's byte order (it *is* a native load) while DataView honors your explicit flag. Integer wrapping/clamping and float rounding are the conversion step on the way into the bytes.

## Races, alignment, and precision ceilings

1. **Alignment is real for typed views.** A `Float64Array` window starting at byte 3 is diagnosed at construction. DataView has no such rule — another reason format-parsing code prefers it.
2. **Shared ≠ safe.** `SharedArrayBuffer` windows in multiple workers race like any shared memory. No atomicity is implied; coordinate by design (single-writer fields, message passing) rather than by hope.
3. **Precision ceilings.** `Float32Array` slots hold single precision; the BigInt-named arrays read back through `double`. If a format demands exact 64-bit integers end-to-end, today's honest answer is: assemble them with DataView integer accesses in your own arithmetic, and know exactly where the blur enters.
4. **Views keep backing buffers reachable.** As long as a view exists, its buffer is reachable. Slicing a huge buffer to keep a tiny window pins the whole backing buffer — copy deliberately when memory matters.

## Recap

1. Typed arrays are fixed-width slots in a shared backing buffer; `ArrayBuffer` is that buffer; `DataView` provides byte-exact access; `Buffer` is a separate API altogether.
2. Three construction forms: by length, by initial values, or as a window into an existing `ArrayBuffer` (aligned, in-range).
3. Writes convert: plain ints wrap, `Uint8ClampedArray` clamps, floats round to slot precision; NaN/infinity → `0` in int slots.
4. Out-of-range reads give `undefined`; out-of-range writes are ignored. Length never grows.
5. `subarray` shares, `slice` copies; `const` binds the window, not the bytes.
6. DataView: view-relative offsets, full-width bounds checks, big-endian by default — pass the flag, document the layout.

Next: [Regular expressions](./17-regular-expressions.md) — pattern searching in text.
