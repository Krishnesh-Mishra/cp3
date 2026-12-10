---
title: Buffer, Blob and File
---
`Buffer`, `Blob` and `File` are nominal types, exported as named exports:

```ts
import { Buffer, Blob, File } from "std/data";
```

A Buffer is not a CP3 string: strings are UTF-8 text, buffers preserve bytes that may not be valid UTF-8. `length` counts bytes. A Buffer is **mutable, Node-style**: `slice`/`subarray` share the receiver's storage, assignment aliases, and `Buffer.from(buffer)` is the copying form. Equality compares byte contents. Supported encodings: `"utf8"`/`"utf-8"` (default), `"hex"`, `"base64"`, `"base64url"` (`"base64Url"` alias), `"ascii"`, `"latin1"`/`"binary"`, `"utf16le"`/`"ucs2"` — other literal encodings are compile-time errors (a runtime encoding value is validated then, throwing a catchable error).

Numeric widths follow the package mode: in a `"native"` package `Buffer.length` is `usize`, indexed access uses `isize` offsets, and byte reads are `u8`; a `"typescript"` package keeps `number`.

`std/data` itself publishes `Buffer`/`Blob`/`File` for annotation positions (there is no separate types facade).

## Buffer statics

| Member | Signature | Notes |
| --- | --- | --- |
| `Buffer.from` | `Buffer.from(text: string, encoding?: string): Buffer` | Encodes text; default `"utf8"`; `hex` needs an even digit count (upper/lowercase); `base64`/`base64url` decode on invalid input → catchable error |
| `Buffer.from` | `Buffer.from(buffer: Buffer): Buffer` | A **copy** — later mutations of either side are invisible to the other |
| `Buffer.from` | `Buffer.from(bytes: number[]): Buffer` | One byte per element, `(uint8)(int64)trunc(v)` |
| `Buffer.from` | `Buffer.from(blob: Blob \| File): Buffer` | A copy of the blob's bytes |
| `Buffer.alloc` | `Buffer.alloc(size: number): Buffer` | Zero-filled buffer; size must be a non-negative integer ≤ 2,147,483,647; negative literal rejected at compile time, other invalid sizes throw |
| `Buffer.allocUnsafe` | `Buffer.allocUnsafe(size: number): Buffer` | Same as `alloc` (deviation: zero-filled, never uninitialised memory) |
| `Buffer.concat` | `Buffer.concat(list: Buffer[], totalLength?: number): Buffer` | `totalLength` below the sum truncates; above zero-pads |
| `Buffer.byteLength` | `Buffer.byteLength(string, encoding?): number` / `Buffer.byteLength(buffer): number` | Byte count |
| `Buffer.isBuffer` | `Buffer.isBuffer(value): boolean` | True exactly for Buffers |
| `Buffer.isEncoding` | `Buffer.isEncoding(encoding: string): boolean` | True for the supported encoding names |
| `Buffer.compare` | `Buffer.compare(a: Buffer, b: Buffer): number` | Lexicographic byte order (`-1`/`0`/`1`) |

## Buffer instance — reading

| Member | Signature | Notes |
| --- | --- | --- |
| `buffer.length` | `length: number` | Byte length (`usize` in a `native` package) |
| `buffer[i]` | read: `number` | The byte value; out of range reads `NaN` (deviation from Node's `undefined`) |
| `buffer.toString` | `toString(encoding?: string): string` | Decodes/renders as `"utf8"` (default), `"hex"` (lowercase), `"base64"` (padded), `"base64url"` (unpadded), `"ascii"`, `"latin1"`/`"binary"` or `"utf16le"`/`"ucs2"` |
| `buffer.slice` | `slice(start?: number, end?: number): Buffer` | **Shared-storage view** of the range; JS-style index normalization (fractional truncates, negative counts from the end, out-of-range clamps) |
| `buffer.subarray` | `subarray(start?: number, end?: number): Buffer` | Same view semantics as `slice` |
| `buffer.equals` | `equals(other: Buffer): boolean` | Byte-content equality |
| `buffer.compare` | `compare(other: Buffer): number` | Lexicographic byte order |
| `buffer.includes` | `includes(value: number \| string \| Buffer, byteOffset?: number, encoding?: string): boolean` | Search from `byteOffset` |
| `buffer.indexOf` | `indexOf(value, byteOffset?, encoding?): number` | First match index, or `-1` |
| `buffer.lastIndexOf` | `lastIndexOf(value, byteOffset?, encoding?): number` | Last match at/before `byteOffset` (default: end), or `-1` |
| `buffer.toHex` | `toHex(): string` | Lowercase hex |
| `buffer.toBase64` | `toBase64(options?: { alphabet?: "base64" \| "base64url", omitPadding?: boolean }): string` | Options must be a literal (deviation) |
| `buffer.toJSON` | `toJSON(): { type: string, data: number[] }` | `type` is `"Buffer"` |
| `buffer.values` | `values(): number[]` | Byte values in order |
| `buffer.keys` | `keys(): number[]` | Indices `0..length-1` |
| `buffer.entries` | `entries(): [number, number][]` | `[index, byte]` pairs |

## Buffer instance — writing (mutates the shared storage)

| Member | Signature | Notes |
| --- | --- | --- |
| `buffer[i] = v` | write | Stores `(uint8)(int64)trunc(v)`; out-of-range writes ignored |
| `buffer.fill` | `fill(value: number \| string \| Buffer, start?: number, end?: number, encoding?: string): Buffer` | Repeats the pattern over `[start, end)`; returns `this` |
| `buffer.write` | `write(string: string, offset?: number, length?: number, encoding?: string): number` | Returns bytes written |
| `buffer.copy` | `copy(target: Buffer, targetStart?: number, srcStart?: number, srcEnd?: number): number` | Returns bytes copied |
| `buffer.swap16` / `swap32` / `swap64` | `(): Buffer` | Reverse each group in place; length must be a multiple of the group size, else a catchable error |
| Numeric writers | `writeUInt8`/`writeInt8`, `writeUInt16LE`/`BE`, `writeInt16LE`/`BE`, `writeUInt32LE`/`BE`, `writeInt32LE`/`BE`, `writeFloatLE`/`BE`, `writeDoubleLE`/`BE`, `writeBigInt64LE`/`BE`, `writeBigUInt64LE`/`BE` — each `(value, offset?): number` | Returns the offset just past the write; out-of-range value/offset throws |
| Variable-width writers | `writeUIntLE`/`writeUIntBE`/`writeIntLE`/`writeIntBE` `(value, offset, byteLength): number` | `byteLength` 1–6 |
| Numeric readers | `readUInt8` (`u8` native), `readInt8`, `readUInt16LE`/`BE`, `readInt16LE`/`BE`, `readUInt32LE`/`BE`, `readInt32LE`/`BE`, `readFloatLE`/`BE`, `readDoubleLE`/`BE` — each `(offset?): number` | Offset defaults to `0`; out-of-range reads throw |
| BigInt readers | `readBigInt64LE`/`BE` (`i64` native), `readBigUInt64LE`/`BE` (`u64` native) | Offset optional |
| Variable-width readers | `readUIntLE`/`readUIntBE`/`readIntLE`/`readIntBE` `(offset, byteLength): number` | `byteLength` 1–6 |

## Encoding table

| Encoding | `Buffer.from(text, encoding)` | `buffer.toString(encoding)` |
| --- | --- | --- |
| `utf8` / `utf-8` | UTF-8 bytes of the string | Decodes bytes as UTF-8 text |
| `hex` | Even number of valid hex digits, upper/lowercase | Lowercase hex |
| `base64` | Decodes padded base64; throws on bad alphabet/padding | Padded base64 |
| `base64url` | Unpadded RFC 4648 §5 decoding; `=` only at the end; `+`/`/` rejected | Unpadded base64url |
| `ascii` | Low byte (`code & 0xFF`) of each code point | Byte masked with `& 0x7F` |
| `latin1` / `binary` | `code & 0xFF` per code point | Byte → code point of the same value |
| `utf16le` / `ucs2` | UTF-16LE with surrogate pairs | UTF-16LE decode; lone surrogates → U+FFFD |

## Blob

```ts
const blob = new Blob(["a", Buffer.from("b")], { type: "Text/Plain" });
```

| Member | Signature | Notes |
| --- | --- | --- |
| `new Blob` | `new Blob(parts: (string \| Buffer \| Blob \| File)[], options?: { type?: string })` | Parts are assembled in order; typed-array/number[] parts are rejected (deviation) |
| `blob.size` | `size: number` | Byte length (`usize` in a `native` package) |
| `blob.type` | `type: string` | The options type, lowercased ASCII at construction (`""` by default) |
| `blob.slice` | `slice(start?: number, end?: number, contentType?: string): Blob` | Sub-blob; negative indices count from the end; the type is the given `contentType` (lowercased), default `""` |
| `blob.text` | `text(): Promise<string>` | The bytes decoded as UTF-8 |
| `blob.arrayBuffer` | `arrayBuffer(): Promise<Buffer>` | The bytes as a fresh Buffer |
| `blob.bytes` | `bytes(): Promise<Buffer>` | Same bytes as a fresh Buffer |
| `blob.stream` | `stream(): BlobStream` | `BlobStream.on(event, listener)` / `cancel()`; delivery is synchronous, one whole-content `data` chunk, then `end` (deviation) |

## File

A `File` is a `Blob` with a name and a last-modified time; it is a valid Blob part and satisfies every Blob member above.

```ts
const file = new File(["body"], "notes.txt", { type: "text/plain", lastModified: 1700000000000 });
```

| Member | Signature | Notes |
| --- | --- | --- |
| `new File` | `new File(parts, name: string, options?: { type?: string, lastModified?: number })` | `lastModified` defaults to the construction time |
| `file.name` | `name: string` | The constructor's name argument |
| `file.lastModified` | `lastModified: number` | Milliseconds since the epoch |

## Notes

- Mutations through any alias (`slice`/`subarray` views, plain assignment) are visible through every other alias — there is no immutable Buffer in CP3 anymore. `Buffer.from(buffer)` is the copying form.
- `allocUnsafe` is zero-filled (never uninitialised memory); `Buffer.from(typedArray)` and typed-array Blob parts are not supported; `toBase64` options must be a literal; `Blob.stream()` delivery is synchronous.
- Encodings known only at runtime are validated at the call and throw a catchable error; a literal encoding naming a different value is a compile-time diagnostic.
- For cryptographic random bytes, see [Cryptography](./crypto.md) (`randomBytes`).

Behavior details: [guide](../../standard-library/11-buffer.md)
