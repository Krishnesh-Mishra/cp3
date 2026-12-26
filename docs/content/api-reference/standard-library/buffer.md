---
title: Buffer, Blob and File
---
A `Buffer` is a mutable sequence of raw bytes. Unlike a `string`, which is always valid UTF-8 text, a buffer preserves arbitrary bytes (for example image data, network packets and compressed data) without interpretation. `Blob` and `File` are read-only byte bundles; a `File` additionally carries a name and a modification time.

`Buffer`, `Blob` and `File` are built-in types. Use them directly in expressions and annotations.

```ts
const bytes: Buffer = Buffer.from("4142", "hex");
const view = bytes.subarray(0, 1);
const copy = Buffer.from(view);
view[0] = 67;
```

The first byte of `bytes` is now `67`. The first byte of `copy` remains `65`. The [binary data chapter](/language/14-buffers-and-binary-data/) covers ownership and encoding in detail.

## Storage and encoding

- `length` counts **bytes**, not characters.
- A `Buffer` is mutable and shared: `slice`/`subarray` look through the same bytes, assignment copies the handle (both names see the same bytes), and `Buffer.from(someBuffer)` is the copying form. Two buffers compare by their byte contents.
- Encodings (how bytes become text and back): `"utf8"`/`"utf-8"` (default), `"hex"`, `"base64"`, `"base64url"` (`"base64Url"` also accepted), `"ascii"`, `"latin1"`/`"binary"`, `"utf16le"`/`"ucs2"`/`"utf-16le"`. An unknown encoding *written in source* is a compile-time error; one that only shows up at run time is validated then and throws a catchable error.
- `Buffer.length` and `Blob.size` are `usize` byte counts. `buffer[i]` produces an `f64` and can return `NaN` outside the buffer. `readUInt8` checks the offset and returns a `u8`.

## Making buffers (`Buffer.` statics)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Buffer.from` | `Buffer.from(text: string, encoding?: string): Buffer` | Text, and optionally how to encode it (default `"utf8"`) | `Buffer` | Turns text into bytes. `hex` needs an even number of hex digits (either case); invalid `base64`/`base64url` text throws a catchable error. |
| `Buffer.from` (copy) | `Buffer.from(buffer: Buffer): Buffer` | Another buffer | `Buffer` | A **copy** — later changes to either side are invisible to the other. This is the copying form. |
| `Buffer.from` (bytes) | `Buffer.from(bytes: f64[]): Buffer` | A list of numbers | `Buffer` | One byte per number (fractions drop, values wrap into 0–255). |
| `Buffer.from` (blob) | `Buffer.from(blob: Blob \| File): Buffer` | A `Blob` or `File` | `Buffer` | A copy of the blob's bytes. |
| `Buffer.from` (array buffer) | `Buffer.from(arrayBuffer, byteOffset?, length?): Buffer` | An `ArrayBuffer` (a language builtin, see [Typed arrays](./typed-arrays.md)), with an optional byte offset and length | `Buffer` | A copy of the (sub-)range of bytes. Offset/length are plain numbers, clamped like `slice`. |
| `Buffer.from` (typed view) | `Buffer.from(typedArray \| DataView): Buffer` | A typed array or a `DataView` | `Buffer` | A copy of the viewed bytes, exactly as seen through the view (one argument only). |
| `Buffer.alloc` | `Buffer.alloc(size: usize): Buffer` | How many bytes (a whole number from 0 to 2,147,483,647) | `Buffer` | A zero-filled buffer of that size. A negative literal is rejected while compiling; other bad sizes throw. |
| `Buffer.allocUnsafe` | `Buffer.allocUnsafe(size: usize): Buffer` | How many bytes | `Buffer` | Same as `alloc` in CP3 — a deliberate deviation: it is zero-filled too, never leftover memory. |
| `Buffer.concat` | `Buffer.concat(list: Buffer[], totalLength?: f64): Buffer` | A list of buffers; optionally the exact output size | `Buffer` | Glues buffers end to end. A `totalLength` below the sum cuts the result short; above it, the gap is zero-padded. |
| `Buffer.byteLength` | `Buffer.byteLength(string, encoding?): usize` / `Buffer.byteLength(buffer): usize` | Text (with optional encoding) or a buffer | `usize` | How many bytes the text would take, or the buffer already takes. |
| `Buffer.isBuffer` | `Buffer.isBuffer(value): bool` | Anything | `bool` | Yes only for actual buffers. |
| `Buffer.isEncoding` | `Buffer.isEncoding(encoding: string): bool` | An encoding name | `bool` | Yes if the name is one of the supported encodings listed above. |
| `Buffer.compare` | `Buffer.compare(a: Buffer, b: Buffer): f64` | Two buffers | `f64` | Compares byte by byte, like dictionary order: `-1` (a first), `0` (equal), `1` (b first). |

## Reading a buffer

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `buffer.length` | `length: usize` | — | `usize` | How many bytes. |
| `buffer[i]` | read: `f64` | A byte position | `f64` | The byte value there (0–255). Outside the buffer the result is `NaN` (a CP3 deviation from Node's `undefined`). |
| `buffer.toString` | `toString(encoding?: string): string` | Optional encoding (default `"utf8"`) | `string` | Renders the bytes as text: `hex` gives lowercase hex, `base64` padded base64, `base64url` unpadded, and so on. (See the encoding table below.) |
| `buffer.slice` | `slice(start: isize, end?: isize): Buffer` | A required start byte position and an optional end (negatives count from the end; fractions drop; out-of-range clamps) | `Buffer` | A **shared-storage window** onto that stretch — writing through it changes the original. (Only `subarray` allows omitting the start.) |
| `buffer.subarray` | `subarray(start?: isize, end?: isize): Buffer` | Same as `slice` | `Buffer` | The same shared-window behaviour, under the other familiar name. |
| `buffer.equals` | `equals(other: Buffer): bool` | Another buffer | `bool` | Yes if the byte contents are identical. |
| `buffer.compare` | `compare(other: Buffer): f64` | Another buffer | `f64` | Byte-by-byte order (`-1`/`0`/`1`), like the static form. |
| `buffer.includes` | `includes(value: f64 \| string \| Buffer, byteOffset?: isize, encoding?: string): bool` | A byte, text, or buffer to look for; optional starting position and encoding | `bool` | Yes if the searched bytes occur. |
| `buffer.indexOf` | `indexOf(value, byteOffset?, encoding?): f64` | What to find, optional start and encoding | `f64` | Byte position of the first match, or `-1`. |
| `buffer.lastIndexOf` | `lastIndexOf(value, byteOffset?, encoding?): f64` | What to find, optional position to search backwards from (default: the end) and encoding | `f64` | Byte position of the last match at or before that point, or `-1`. |
| `buffer.toHex` | `toHex(): string` | — | `string` | The bytes as lowercase hex text. |
| `buffer.toBase64` | `toBase64(options?: { alphabet?: "base64" \| "base64url", omitPadding?: bool }): string` | Optional options — must be written as an object literal directly in the code (a deliberate deviation) | `string` | The bytes as base64 text, with your choice of alphabet and padding. |
| `buffer.toJSON` | `toJSON(): { type: string, data: f64[] }` | — | `{ type: string, data: f64[] }` | A plain record describing the bytes (`type` is `"Buffer"`), the shape JSON tools expect. |
| `buffer.values` | `values(): f64[]` | — | `f64[]` | The byte values as a list, in order. |
| `buffer.keys` | `keys(): f64[]` | — | `f64[]` | The positions `0` to `length-1` as a list. |
| `buffer.entries` | `entries(): [f64, f64][]` | — | `[f64, f64][]` | `[position, byte]` pairs as a list. |

## Writing into a buffer (changes the shared bytes)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `buffer[i] = v` | write | A position and a number | — | Stores one byte (fractions drop, values wrap into 0–255). Positions outside the buffer are quietly ignored. |
| `buffer.fill` | `fill(value: f64 \| string \| Buffer, start?: isize, end?: isize, encoding?: string): Buffer` | A byte/text/buffer pattern, optional range and encoding | `Buffer` (itself) | Repeats the pattern across the range, overwriting what was there. |
| `buffer.write` | `write(string: string, offset?: isize, length?: usize, encoding?: string): f64` | Text to write, optional starting position, optional byte limit, optional encoding | `f64` | Writes text into the buffer at the offset. Hands back how many bytes were written. |
| `buffer.copy` | `copy(target: Buffer, targetStart?: isize, srcStart?: isize, srcEnd?: isize): f64` | The destination buffer and optional ranges | `f64` | Copies bytes into the other buffer. Hands back how many were copied. |
| `buffer.swap16` / `swap32` / `swap64` | `swap16(): Buffer` / `swap32(): Buffer` / `swap64(): Buffer` | — | `Buffer` (itself) | Reverses the bytes inside each 2/4/8-byte group, in place (endianness flipping). The length must be a whole multiple of the group size, or a catchable error is thrown. |
| Numeric writers (fixed width) | `writeUInt8`/`writeInt8`, `writeUInt16LE`/`BE`, `writeInt16LE`/`BE`, `writeUInt32LE`/`BE`, `writeInt32LE`/`BE`, `writeFloatLE`/`BE`, `writeDoubleLE`/`BE`, `writeBigInt64LE`/`BE`, `writeBigUInt64LE`/`BE` — each `(value, offset?): f64` | The value, and an optional byte offset (default 0) | `f64` | Writes the value in that exact binary shape (`LE`/`BE` pick the byte order) and returns the offset just past the write. Out-of-range values or offsets throw. |
| Variable-width writers | `writeUIntLE`/`writeUIntBE`/`writeIntLE`/`writeIntBE` `(value: f64, offset: isize, byteLength: usize): f64` | The value, offset, and how many bytes to use (1–6) | `f64` | Like the fixed writers, but you choose the width. Returns the offset just past the write. |
| Unsigned byte | `readUInt8(offset?: isize): u8` | Byte offset, default 0 | `u8` | Throws for an offset outside the buffer. |
| Numeric readers (fixed width) | `readInt8`, `readUInt16LE`/`BE`, `readInt16LE`/`BE`, `readUInt32LE`/`BE`, `readInt32LE`/`BE`, `readFloatLE`/`BE`, `readDoubleLE`/`BE` — each `(offset?: isize): f64` | An optional byte offset (default 0) | `f64` | Reads the value stored in that exact binary shape. Reading outside the buffer throws. |
| Signed 64-bit | `readBigInt64LE(offset?: isize)`, `readBigInt64BE(offset?: isize)` | Byte offset, default 0 | `i64` | Reads eight bytes as a signed integer. |
| Unsigned 64-bit | `readBigUInt64LE(offset?: isize)`, `readBigUInt64BE(offset?: isize)` | Byte offset, default 0 | `u64` | Reads eight bytes as an unsigned integer. |
| Variable-width readers | `readUIntLE`/`readUIntBE`/`readIntLE`/`readIntBE` `(offset: isize, byteLength: usize): f64` | An offset and a width in bytes (1–6) | `f64` | Reads a whole number stored in that many bytes, in the chosen byte order. |

The `writeBigInt64` methods take `i64` values and the `writeBigUInt64` methods take `u64` values. The other numeric writers accept `f64`. Offsets use `isize`. `LE` selects little-endian byte order and `BE` selects big-endian byte order.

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
| `blob.size` | `size: usize` | — | `usize` | Total byte length. |
| `blob.type` | `type: string` | — | `string` | The content type supplied at construction, lowercased (`""` by default). |
| `blob.slice` | `slice(start?: isize, end?: isize, contentType?: string): Blob` | Optional stretch (negatives count from the end) and optional new type | `Blob` | A sub-blob of that stretch. Its type is `contentType` (lowercased), or `""` — it does not inherit the parent's type. |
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
| `new File` | `new File(parts, name: string, options?: { type?: string, lastModified?: f64 }): File` | The pieces, a file name, and optional type/last-modified (milliseconds; defaults to the moment of construction) | `File` | Builds the file value. |
| `file.name` | `name: string` | — | `string` | The name supplied at construction. |
| `file.lastModified` | `lastModified: f64` | — | `f64` | Milliseconds since the epoch. |

## Notes

- Mutations through any alias (a `slice`/`subarray` window, a copied name) are visible through every other alias — there is no immutable buffer. `Buffer.from(buffer)` is the copying form.
- `allocUnsafe` is zero-filled (never leftover memory); `Buffer.from` accepts an `ArrayBuffer`, a typed array, or a `DataView` (copies of the viewed bytes), but typed-array or number-list values are still refused as `Blob` parts; `toBase64` options must be written as an object literal in the code; `Blob.stream()` delivery is synchronous.
- For cryptographic random bytes, see [Cryptography](./crypto.md) (`randomBytes`).

Behavior details: [buffer guide](/language/14-buffers-and-binary-data/)
