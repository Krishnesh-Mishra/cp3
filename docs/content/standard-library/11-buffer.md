---
title: Byte buffers
---
`Buffer`, `Blob` and `File` are named exports from `std/data`:

```ts
import { Buffer, Blob, File } from "std/data";
```

A Buffer represents a byte sequence. It is different from a CP3 string: strings are text, while buffers preserve bytes that may not form valid UTF-8. `Blob` and `File` are immutable byte containers (the Web `Blob` family) that live in the same module.

## Mutability: shared storage (Node semantics)

A Buffer is **mutable**, and views share storage:

- `slice(start, end?)` and `subarray(start, end?)` return a **view of the same bytes** — writing through the view (`view[0] = 65`, `view.fill(0)`) is visible in the original, and vice versa.
- Assigning a Buffer to another binding aliases the same storage; there is no implicit copy.
- `Buffer.from(buffer)` is the copying form: the new Buffer owns fresh bytes, so later mutations of either side are invisible to the other.
- `buf[i] = value` stores the byte `(uint8)(int64)trunc(value)`; an out-of-range write is silently ignored (Node semantics). Reading `buf[i]` yields the byte value; an out-of-range read yields `NaN` in CP3's `number` world (Node returns `undefined`).

Equality (`==`, `equals`) compares the current byte contents, not identity.

## Creating a buffer

### `Buffer.from(text, encoding?)`

Encodes a string into bytes. Supported encodings are `"utf8"` (default), `"hex"`, `"base64"`, `"base64url"`, `"ascii"`, `"latin1"`/`"binary"` and `"utf16le"`/`"ucs2"`:

```ts
const greeting = Buffer.from("Hello", "utf8");
const digest = Buffer.from("4869", "hex");
```

Hex, base64 and base64url inputs must use valid encodings; malformed input is a catchable runtime error, not silently accepted. A literal naming an unsupported encoding is rejected at compile time.

### `Buffer.from(buffer)` / `Buffer.from(number[])` / `Buffer.from(blob)`

`Buffer.from(otherBuffer)` copies the other buffer's bytes. `Buffer.from([72, 105])` takes one byte per array element (`(uint8)(int64)trunc(v)`). `Buffer.from(blob)` (or a `File`) copies the blob's bytes. The typed-array form (`Buffer.from(uint8Array)`) is not supported.

### `Buffer.alloc(size)` / `Buffer.allocUnsafe(size)`

Allocates a buffer of the requested byte length. Both forms are zero-filled in CP3 — `allocUnsafe` does **not** leak uninitialised memory (a documented deviation from Node). The size must be a non-negative integer within the runtime's 2,147,483,647-byte cap; a negative literal is rejected during semantic checking, other invalid sizes with a catchable error.

### `Buffer.concat(list, totalLength?)`

Joins a list of Buffers into a fresh one. A `totalLength` below the summed length truncates the result; one above zero-pads the tail.

## Reading, slicing and searching

`length` is the number of bytes, not the number of Unicode characters. `slice(start, end?)` and `subarray(start, end?)` select a byte range as a shared view:

```ts
const bytes = Buffer.from("hello");
const first = bytes.slice(0, 2);
first[0] = 72; // bytes is now "Hello"
```

Index normalization follows JS: fractional indices truncate toward zero, negative indices count from the end, out-of-range indices clamp. An omitted end means the buffer length; selecting past the end yields an empty buffer.

Search methods take a `number` (single byte), a `string` (encoded with the optional encoding) or a `Buffer` needle:

| Member | Signature | Notes |
| --- | --- | --- |
| `includes` | `includes(value, byteOffset?, encoding?): boolean` | Is the needle present at or after `byteOffset`? |
| `indexOf` | `indexOf(value, byteOffset?, encoding?): number` | First index, or `-1` |
| `lastIndexOf` | `lastIndexOf(value, byteOffset?, encoding?): number` | Last index at or before `byteOffset` (default: from the end), or `-1` |

`equals(other)` compares byte contents. `compare(other)` and the static `Buffer.compare(a, b)` return `-1`/`0`/`1` by lexicographic unsigned-byte order (a strict prefix is the smaller buffer).

## Writing

Mutators change the shared bytes in place and (where Node returns `this`) return the receiver, so calls chain:

| Member | Signature | Notes |
| --- | --- | --- |
| `fill` | `fill(value, start?, end?, encoding?): Buffer` | Repeats the pattern byte(s) over `[start, end)`; `value` is a number, string or Buffer |
| `write` | `write(string, offset?, length?, encoding?): number` | Writes encoded bytes; returns bytes written |
| `copy` | `copy(target, targetStart?, srcStart?, srcEnd?): number` | Copies into `target`; returns bytes copied |
| `swap16` / `swap32` / `swap64` | `(): Buffer` | Reverses each group in place; throws if the length is not a multiple of the group size |
| `buf[i] = v` | — | Stores `(uint8)(int64)trunc(v)`; out-of-range writes are ignored |

### The numeric read/write family

Writers return the offset just past the written bytes (Node semantics); out-of-range values and offsets are catchable range errors.

| Family | Members |
| --- | --- |
| 8-bit | `writeUInt8` / `writeInt8`, `readUInt8` / `readInt8` |
| 16-bit | `writeUInt16LE` / `writeUInt16BE`, `writeInt16LE` / `writeInt16BE`, `readUInt16LE` / `readUInt16BE`, `readInt16LE` / `readInt16BE` |
| 32-bit | `writeUInt32LE` / `writeUInt32BE`, `writeInt32LE` / `writeInt32BE`, `readUInt32LE` / `readUInt32BE`, `readInt32LE` / `readInt32BE` |
| Float | `writeFloatLE` / `writeFloatBE`, `readFloatLE` / `readFloatBE` |
| Double | `writeDoubleLE` / `writeDoubleBE`, `readDoubleLE` / `readDoubleBE` |
| BigInt | `writeBigInt64LE` / `writeBigInt64BE`, `writeBigUInt64LE` / `writeBigUInt64BE`, `readBigInt64LE` / `readBigInt64BE`, `readBigUInt64LE` / `readBigUInt64BE` |
| Variable width (1–6 bytes) | `writeUIntLE` / `writeUIntBE` / `writeIntLE` / `writeIntBE` `(value, offset, byteLength)`, `readUIntLE` / `readUIntBE` / `readIntLE` / `readIntBE` `(offset, byteLength)` |

Reader offsets default to `0`. In a `"native"` package the BigInt readers return `i64`/`u64` and `readUInt8` returns `u8`; in a `"typescript"` package everything is `number`.

## Converting to text

`toString(encoding?)` decodes bytes using UTF-8 by default, or the selected representation:

```ts
console.log(bytes.toString("hex"));
```

| Encoding | `Buffer.from(text, encoding)` | `buffer.toString(encoding)` |
| --- | --- | --- |
| `utf8` / `utf-8` | Stores the CP3 string's UTF-8 bytes | Decodes bytes as UTF-8 text |
| `hex` | Requires an even number of valid hex digits; accepts upper/lowercase | Returns lowercase hex text |
| `base64` | Decodes padded or unpadded Base64 text; invalid input throws | Returns Base64 text with padding |
| `base64url` | RFC 4648 §5 unpadded decoding; `-`/`_` alphabet; `=` only at the end; `+`/`/` rejected | Returns base64url text with no padding (unless requested via `toBase64`) |
| `ascii` | Stores the low byte (`code & 0xFF`) of each code point | Masks each byte with `& 0x7F` (Node's 7-bit ASCII decode) |
| `latin1` / `binary` | Stores `code & 0xFF` per code point | Maps each byte to the code point of the same value |
| `utf16le` / `ucs2` | Encodes UTF-16LE, with surrogate pairs for astral code points | Decodes UTF-16LE, combining valid pairs; a lone surrogate becomes U+FFFD |

`"base64Url"` is accepted as an alias spelling for both `from` and `toString`. A string literal naming a different encoding is rejected at compile time; an encoding value known only at runtime is validated then and throws a catchable error if unsupported.

Additional renderings:

| Member | Notes |
| --- | --- |
| `toHex()` | Lowercase hex (same as `toString("hex")`) |
| `toBase64(options?)` | Base64 text. `options` is a literal `{ alphabet?: "base64" \| "base64url", omitPadding?: boolean }` — a variable options object is a documented deviation and is rejected |
| `toJSON()` | `{ type: "Buffer", data: number[] }` |
| `values()` / `keys()` / `entries()` | `number[]`, `number[]`, `[number, number][]` (byte values, indices, pairs) |

For binary values that are not valid text, do not use UTF-8 decoding as a reversible representation. Use hex or base64 to render them for logs or interchange.

## Static helpers

| Member | Signature | Notes |
| --- | --- | --- |
| `Buffer.byteLength` | `byteLength(string, encoding?)` / `byteLength(buffer)` | Byte count the string would occupy (or the buffer's length) |
| `Buffer.isBuffer` | `isBuffer(value): boolean` | True exactly for Buffer values |
| `Buffer.isEncoding` | `isEncoding(encoding): boolean` | True for the supported encoding names above |
| `Buffer.compare` | `compare(a, b): number` | Lexicographic byte order (`-1`/`0`/`1`) |

## `Blob`

A Blob is an immutable byte container with a MIME-ish type:

```ts
const blob = new Blob(["hello", Buffer.from(" world")], { type: "Text/Plain" });
```

- **Parts** are `string | Buffer | Blob | File` values (literal or a variable array of one of those). Typed-array and number-array parts are a documented deviation and are rejected.
- **`size`** is the byte length; **`type`** is the options' `type`, lowercased ASCII at construction (default `""`).
- **`slice(start?, end?, contentType?)`** returns a new Blob over the selected bytes (negative indices count from the end, clamped); the slice's type is the given `contentType` (lowercased), default `""`.
- **Readers** resolve immediately with the in-memory content:
  - `text(): Promise<string>` — the bytes decoded as UTF-8
  - `arrayBuffer(): Promise<Buffer>` / `bytes(): Promise<Buffer>` — the bytes as a fresh Buffer
- **`stream()`** returns a `BlobStream` handle with `on(event, listener)` and `cancel()`. Delivery is **synchronous** (a documented deviation): the first `on("data", cb)` registration invokes `cb` once with the whole content as a Buffer, then any `end` handlers; an `end` handler registered afterwards fires immediately; errors never occur. `cancel()` before delivery suppresses it.

## `File`

A File is a Blob with a name and a last-modified timestamp:

```ts
const file = new File(["body"], "notes.txt", { type: "text/plain", lastModified: 1700000000000 });
```

- **`name`** is the second constructor argument; **`lastModified`** is `options.lastModified` (milliseconds since the epoch), defaulting to the construction time.
- Everything else — `size`, `type`, `slice`, the promise readers, `stream()` — works exactly as on a Blob, and a File is a valid Blob part.

## API summary

### `Buffer` statics

| Member | Role |
| --- | --- |
| `Buffer.from(text, encoding?)` | Encode text as bytes |
| `Buffer.from(buffer)` | Copy a buffer's bytes |
| `Buffer.from(number[])` | One byte per element |
| `Buffer.from(blob)` | Copy a Blob/File's bytes |
| `Buffer.alloc(size)` / `Buffer.allocUnsafe(size)` | Allocate a (zero-filled) byte buffer |
| `Buffer.concat(list, totalLength?)` | Join buffers |
| `Buffer.byteLength(x, encoding?)` | Byte length of a string or buffer |
| `Buffer.isBuffer(x)` / `Buffer.isEncoding(enc)` | Type/encoding guards |
| `Buffer.compare(a, b)` | Lexicographic byte order |

### `Buffer` instance

| Member | Role |
| --- | --- |
| `length` | Byte length |
| `toString(encoding?)` / `toHex()` / `toBase64(options?)` / `toJSON()` | Renderings |
| `slice(start, end?)` / `subarray(start?, end?)` | Shared-storage views |
| `buf[i]` read / `buf[i] = v` write | Byte access (read OOB → `NaN`; write OOB ignored) |
| `equals` / `compare` | Byte-content comparisons |
| `includes` / `indexOf` / `lastIndexOf` | Search |
| `fill` / `write` / `copy` / `swap16` / `swap32` / `swap64` | In-place mutation |
| `read*` / `write*` numeric family | Fixed-width and 1–6-byte numeric access (see table above) |
| `values()` / `keys()` / `entries()` | Byte values, indices, pairs |

### `Blob` / `File`

| Member | Role |
| --- | --- |
| `new Blob(parts, options?)` | Assemble string/Buffer/Blob/File parts |
| `new File(parts, name, options?)` | A Blob with `name` and `lastModified` |
| `size` / `type` | Byte length / lowercased content type |
| `slice(start?, end?, contentType?)` | A sub-Blob |
| `text()` / `arrayBuffer()` / `bytes()` | Promise readers |
| `stream()` | A `BlobStream` (`on`/`cancel`, synchronous delivery) |

## Validation and failures

| Operation | Invalid input | Behavior |
| --- | --- | --- |
| `Buffer.from(text, "hex")` | Odd digit count or non-hex character | Catchable runtime error |
| `Buffer.from(text, "base64")` | Invalid alphabet, padding, or dangling bits | Catchable runtime error |
| `Buffer.from(text, "base64url")` | Invalid alphabet, `=` not at the end, or dangling bits | Catchable runtime error |
| `Buffer.from(text, encoding)` | Unsupported literal encoding | Compile-time type diagnostic |
| `Buffer.from(text, dynamicEncoding)` | Unsupported run-time encoding | Catchable runtime error |
| `Buffer.alloc(size)` | Negative, fractional, non-finite, or excessive size | Compile-time rejection for negative literals where recognized; otherwise catchable runtime error |
| `buffer.toString(encoding)` | Unsupported encoding | Compile-time check for a literal, runtime check for a dynamic value |
| Numeric readers/writers | Offset or value out of range | Catchable runtime error |
| `swap16/32/64` | Length not a multiple of the group size | Catchable runtime error |

Catch errors at the boundary where malformed external data is handled. Do not use a catch that silently returns empty bytes unless that is the documented application policy.

## Import and type behavior

Import `Buffer`, `Blob` and `File` as named exports. Each is both the constructor-like name used for construction/statics and the nominal type used in annotations. The compiler makes the ambient types available with the module binding; programs that do not import them do not gain implicit globals.

```ts
import { Buffer, Blob } from "std/data";

function encodeRecord(text: string): Buffer {
  return Buffer.from(text);
}
```

Numeric widths follow the package mode: in a `"native"` package `Buffer.length` is `usize`, indexed access uses `isize` offsets, and byte reads are `u8`; a `"typescript"` package keeps `number`.

## Deviations from Node

- `allocUnsafe` is zero-filled (Node leaves the bytes uninitialised).
- `Buffer.from(typedArray)` and Blob parts of typed arrays / number arrays are not supported; copy typed-array bytes with `Buffer.from(arrayBuffer)`-style code or `Buffer.from([...])` where applicable.
- `toBase64` options must be an object literal.
- `Blob.stream()` delivers synchronously, in one chunk, with no error events.
- An out-of-range Buffer index read is `NaN` (Node: `undefined`).
- `ascii` decode masks the high bit; encode keeps the low byte of each code point.

## Choosing Buffer or a typed array

Use Buffer when the main abstraction is a mutable byte string converted with text encodings, binary protocols, or Blob assembly. Use a typed array when you need indexed fixed-width numeric values over an ArrayBuffer. Use DataView when fields have byte offsets, mixed widths, or explicit endian interpretation without adopting Buffer's storage sharing.

## Related pages

- [Typed arrays](./16-typed-arrays.md) — the `ArrayBuffer`/`DataView` family for indexed numeric storage
- [Text encoding](./20-text.md) — `TextEncoder` / `TextDecoder` for UTF-8 text
- [Cryptography](./10-crypto.md) — hashing and encryption that consume `Buffer` inputs
