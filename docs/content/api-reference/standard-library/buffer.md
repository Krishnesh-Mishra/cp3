---
title: Buffer, Blob and File
---
A `Buffer` is a mutable sequence of raw bytes. Unlike a `string`, which is always valid UTF-8 text, a buffer preserves arbitrary bytes (for example image data, network packets and compressed data) without interpretation. `Blob` and `File` are read-only byte bundles; a `File` additionally carries a name and a modification time.

The public module is **`std/data`**; the older spelling of this module name has been retired. This page retains the file name `buffer.md` so that existing links remain valid:

```ts
import { Buffer, Blob, File } from "std/data";
```

`std/data` also publishes `Buffer`, `Blob` and `File` for type positions; there is no separate types module. The full treatment is in the [buffer guide](/standard-library/11-buffer/); this page is a lookup table.

Principal behaviours:

- `length` counts **bytes**, not characters.
- A `Buffer` is mutable and shared: `slice`/`subarray` look through the same bytes, assignment copies the handle (both names see the same bytes), and `Buffer.from(someBuffer)` is the copying form. Two buffers compare by their byte contents.
- Encodings (how bytes become text and back): `"utf8"`/`"utf-8"` (default), `"hex"`, `"base64"`, `"base64url"` (`"base64Url"` also accepted), `"ascii"`, `"latin1"`/`"binary"`, `"utf16le"`/`"ucs2"`/`"utf-16le"`. An unknown encoding *written in source* is a compile-time error; one that only shows up at run time is validated then and throws a catchable error.
- Widths: in a `"native"` project `Buffer.length` is `usize`, indexes are `isize`, and single-byte reads are `u8`; `"typescript"` projects keep `number`.

## Making buffers (`Buffer.` statics)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Buffer.from` | `Buffer.from(text: string, encoding?: string): Buffer` | Text, and optionally how to encode it (default `"utf8"`) | `Buffer` | Turns text into bytes. `hex` needs an even number of hex digits (either case); invalid `base64`/`base64url` text throws a catchable error. |
| `Buffer.from` (copy) | `Buffer.from(buffer: Buffer): Buffer` | Another buffer | `Buffer` | A **copy** — later changes to either side are invisible to the other. This is the copying form. |
| `Buffer.from` (bytes) | `Buffer.from(bytes: number[]): Buffer` | A list of numbers | `Buffer` | One byte per number (fractions drop, values wrap into 0–255). |
| `Buffer.from` (blob) | `Buffer.from(blob: Blob \| File): Buffer` | A `Blob` or `File` | `Buffer` | A copy of the blob's bytes. |
| `Buffer.from` (array buffer) | `Buffer.from(arrayBuffer, byteOffset?, length?): Buffer` | An `ArrayBuffer` (a language builtin, see [Typed arrays](./typed-arrays.md)), with an optional byte offset and length | `Buffer` | A copy of the (sub-)range of bytes. Offset/length are plain numbers, clamped like `slice`. |
| `Buffer.from` (typed view) | `Buffer.from(typedArray \| DataView): Buffer` | A typed array or a `DataView` | `Buffer` | A copy of the viewed bytes, exactly as seen through the view (one argument only). |
| `Buffer.alloc` | `Buffer.alloc(size: number): Buffer` | How many bytes (a whole number from 0 to 2,147,483,647) | `Buffer` | A zero-filled buffer of that size. A negative literal is rejected while compiling; other bad sizes throw. |
| `Buffer.allocUnsafe` | `Buffer.allocUnsafe(size: number): Buffer` | How many bytes | `Buffer` | Same as `alloc` in CP3 — a deliberate deviation: it is zero-filled too, never leftover memory. |
| `Buffer.concat` | `Buffer.concat(list: Buffer[], totalLength?: number): Buffer` | A list of buffers; optionally the exact output size | `Buffer` | Glues buffers end to end. A `totalLength` below the sum cuts the result short; above it, the gap is zero-padded. |
| `Buffer.byteLength` | `Buffer.byteLength(string, encoding?): number` / `Buffer.byteLength(buffer): number` | Text (with optional encoding) or a buffer | `number` | How many bytes the text would take, or the buffer already takes. |
| `Buffer.isBuffer` | `Buffer.isBuffer(value): boolean` | Anything | `boolean` | Yes only for actual buffers. |
| `Buffer.isEncoding` | `Buffer.isEncoding(encoding: string): boolean` | An encoding name | `boolean` | Yes if the name is one of the supported encodings listed above. |
| `Buffer.compare` | `Buffer.compare(a: Buffer, b: Buffer): number` | Two buffers | `number` | Compares byte by byte, like dictionary order: `-1` (a first), `0` (equal), `1` (b first). |

## Reading a buffer

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `buffer.length` | `length: number` | — | `number` | How many bytes (`usize` in `"native"` projects). |
| `buffer[i]` | read: `number` | A byte position | `number` | The byte value there (0–255). Outside the buffer the result is `NaN` (a CP3 deviation from Node's `undefined`). |
| `buffer.toString` | `toString(encoding?: string): string` | Optional encoding (default `"utf8"`) | `string` | Renders the bytes as text: `hex` gives lowercase hex, `base64` padded base64, `base64url` unpadded, and so on. (See the encoding table below.) |
| `buffer.slice` | `slice(start: number, end?: number): Buffer` | A required start byte position and an optional end (negatives count from the end; fractions drop; out-of-range clamps) | `Buffer` | A **shared-storage window** onto that stretch — writing through it changes the original. (Only `subarray` allows omitting the start.) |
| `buffer.subarray` | `subarray(start?: number, end?: number): Buffer` | Same as `slice` | `Buffer` | The same shared-window behaviour, under the other familiar name. |
| `buffer.equals` | `equals(other: Buffer): boolean` | Another buffer | `boolean` | Yes if the byte contents are identical. |
| `buffer.compare` | `compare(other: Buffer): number` | Another buffer | `number` | Byte-by-byte order (`-1`/`0`/`1`), like the static form. |
| `buffer.includes` | `includes(value: number \| string \| Buffer, byteOffset?: number, encoding?: string): boolean` | A byte, text, or buffer to look for; optional starting position and encoding | `boolean` | Yes if the searched bytes occur. |
| `buffer.indexOf` | `indexOf(value, byteOffset?, encoding?): number` | What to find, optional start and encoding | `number` | Byte position of the first match, or `-1`. |
| `buffer.lastIndexOf` | `lastIndexOf(value, byteOffset?, encoding?): number` | What to find, optional position to search backwards from (default: the end) and encoding | `number` | Byte position of the last match at or before that point, or `-1`. |
| `buffer.toHex` | `toHex(): string` | — | `string` | The bytes as lowercase hex text. |
| `buffer.toBase64` | `toBase64(options?: { alphabet?: "base64" \| "base64url", omitPadding?: boolean }): string` | Optional options — must be written as an object literal directly in the code (a deliberate deviation) | `string` | The bytes as base64 text, with your choice of alphabet and padding. |
| `buffer.toJSON` | `toJSON(): { type: string, data: number[] }` | — | `{ type: string, data: number[] }` | A plain record describing the bytes (`type` is `"Buffer"`), the shape JSON tools expect. |
| `buffer.values` | `values(): number[]` | — | `number[]` | The byte values as a list, in order. |
| `buffer.keys` | `keys(): number[]` | — | `number[]` | The positions `0` to `length-1` as a list. |
| `buffer.entries` | `entries(): [number, number][]` | — | `[number, number][]` | `[position, byte]` pairs as a list. |

## Writing into a buffer (changes the shared bytes)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `buffer[i] = v` | write | A position and a number | — | Stores one byte (fractions drop, values wrap into 0–255). Positions outside the buffer are quietly ignored. |
| `buffer.fill` | `fill(value: number \| string \| Buffer, start?: number, end?: number, encoding?: string): Buffer` | A byte/text/buffer pattern, optional range and encoding | `Buffer` (itself) | Repeats the pattern across the range, overwriting what was there. |
| `buffer.write` | `write(string: string, offset?: number, length?: number, encoding?: string): number` | Text to write, optional starting position, optional byte limit, optional encoding | `number` | Writes text into the buffer at the offset. Hands back how many bytes were written. |
| `buffer.copy` | `copy(target: Buffer, targetStart?: number, srcStart?: number, srcEnd?: number): number` | The destination buffer and optional ranges | `number` | Copies bytes into the other buffer. Hands back how many were copied. |
| `buffer.swap16` / `swap32` / `swap64` | `swap16(): Buffer` / `swap32(): Buffer` / `swap64(): Buffer` | — | `Buffer` (itself) | Reverses the bytes inside each 2/4/8-byte group, in place (endianness flipping). The length must be a whole multiple of the group size, or a catchable error is thrown. |
| Numeric writers (fixed width) | `writeUInt8`/`writeInt8`, `writeUInt16LE`/`BE`, `writeInt16LE`/`BE`, `writeUInt32LE`/`BE`, `writeInt32LE`/`BE`, `writeFloatLE`/`BE`, `writeDoubleLE`/`BE`, `writeBigInt64LE`/`BE`, `writeBigUInt64LE`/`BE` — each `(value, offset?): number` | The value, and an optional byte offset (default 0) | `number` | Writes the value in that exact binary shape (`LE`/`BE` pick the byte order) and returns the offset just past the write. Out-of-range values or offsets throw. |
| Variable-width writers | `writeUIntLE`/`writeUIntBE`/`writeIntLE`/`writeIntBE` `(value, offset, byteLength): number` | The value, offset, and how many bytes to use (1–6) | `number` | Like the fixed writers, but you choose the width. Returns the offset just past the write. |
| Numeric readers (fixed width) | `readUInt8`, `readInt8`, `readUInt16LE`/`BE`, `readInt16LE`/`BE`, `readUInt32LE`/`BE`, `readInt32LE`/`BE`, `readFloatLE`/`BE`, `readDoubleLE`/`BE` — each `(offset?): number` | An optional byte offset (default 0) | `number` | Reads the value stored in that exact binary shape. Reading outside the buffer throws. (`readUInt8` answers a `u8` in `"native"` projects.) |
| Big-int readers | `readBigInt64LE`/`readBigInt64BE`, `readBigUInt64LE`/`readBigUInt64BE` — each `(offset?): number` | An optional byte offset | `number` (exact `i64`/`u64` in `"native"` projects) | Reads a 64-bit whole number in the chosen byte order. |
| Variable-width readers | `readUIntLE`/`readUIntBE`/`readIntLE`/`readIntBE` `(offset, byteLength): number` | An offset and a width in bytes (1–6) | `number` | Reads a whole number stored in that many bytes, in the chosen byte order. |

## Encoding table

| Encoding | `Buffer.from(text, encoding)` (text → bytes) | `buffer.toString(encoding)` (bytes → text) |
| --- | --- | --- |
| `utf8` / `utf-8` | The text's UTF-8 bytes | Bytes decoded as UTF-8 text |
| `hex` | An even count of hex digits (either case) becomes bytes | Lowercase hex text |
| `base64` | Decodes padded base64; bad spelling throws | Padded base64 text |
| `base64url` | Decodes unpadded URL-safe base64; `=` only allowed at the very end; `+` and `/` rejected | Unpadded URL-safe base64 text |
| `ascii` | The low byte of each character (`code & 0xFF`) | Each byte masked with `& 0x7F` (top bit dropped) |
| `latin1` / `binary` | Low byte of each character | Each byte becomes the character with that same number |
| `utf16le` / `ucs2` / `utf-16le` | UTF-16 little-endian bytes, surrogate pairs included | UTF-16LE decoded; lone surrogates become the replacement character (U+FFFD) |

## `Blob` — a read-only byte bundle

```ts
const blob = new Blob(["a", Buffer.from("b")], { type: "Text/Plain" });
```

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new Blob` | `new Blob(parts: (string \| Buffer \| Blob \| File)[], options?: { type?: string }): Blob` | The pieces to glue together (`string`, `Buffer`, `Blob` or `File`), and optionally a content type | `Blob` | Assembles the pieces in order. Typed-array or number-list pieces are rejected (a deviation). |
| `blob.size` | `size: number` | — | `number` | Total byte length (`usize` in `"native"` projects). |
| `blob.type` | `type: string` | — | `string` | The content type supplied at construction, lowercased (`""` by default). |
| `blob.slice` | `slice(start?: number, end?: number, contentType?: string): Blob` | Optional stretch (negatives count from the end) and optional new type | `Blob` | A sub-blob of that stretch. Its type is `contentType` (lowercased), or `""` — it does not inherit the parent's type. |
| `blob.text` | `text(): Promise<string>` | — | `Promise<string>` | The bytes decoded as UTF-8 text. |
| `blob.arrayBuffer` | `arrayBuffer(): Promise<Buffer>` | — | `Promise<Buffer>` | The bytes as a fresh `Buffer`. |
| `blob.bytes` | `bytes(): Promise<Buffer>` | — | `Promise<Buffer>` | The same fresh-copy bytes, under the other familiar name. |
| `blob.stream` | `stream(): BlobStream` | — | `BlobStream` | A tiny stream over the blob: `BlobStream.on(event, listener)` plus `cancel()`. Delivery is synchronous — one whole-content `"data"` chunk, then `"end"` (a deviation from web streams). |

## `File` — a named blob

A `File` is a `Blob` with a name and a last-modified time. It works everywhere a `Blob` does and satisfies every `Blob` member above.

```ts
const file = new File(["body"], "notes.txt", { type: "text/plain", lastModified: 1700000000000 });
```

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new File` | `new File(parts, name: string, options?: { type?: string, lastModified?: number }): File` | The pieces, a file name, and optional type/last-modified (milliseconds; defaults to the moment of construction) | `File` | Builds the file value. |
| `file.name` | `name: string` | — | `string` | The name supplied at construction. |
| `file.lastModified` | `lastModified: number` | — | `number` | Milliseconds since the epoch. |

## Notes

- Mutations through any alias (a `slice`/`subarray` window, a copied name) are visible through every other alias — there is no immutable buffer. `Buffer.from(buffer)` is the copying form.
- `allocUnsafe` is zero-filled (never leftover memory); `Buffer.from` accepts an `ArrayBuffer`, a typed array, or a `DataView` (copies of the viewed bytes), but typed-array or number-list values are still refused as `Blob` parts; `toBase64` options must be written as an object literal in the code; `Blob.stream()` delivery is synchronous.
- For cryptographic random bytes, see [Cryptography](./crypto.md) (`randomBytes`).

Behavior details: [buffer guide](/standard-library/11-buffer/)
