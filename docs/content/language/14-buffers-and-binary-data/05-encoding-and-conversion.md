---
title: Encoding and Conversion
---
Every previous chapter touched encodings and hurried past. This final chapter slows down and does the whole subject properly, because encodings are where most confusion — and most quiet data corruption — arises.

You already know the one-sentence version: **an encoding is a rule for turning text into bytes, or bytes back into text.** UTF-8, the default, is the rule CP3 uses for ordinary strings. This chapter teaches the full set of rules CP3 supports, which ones are safe for arbitrary bytes, which ones lose information, and how to check and convert without surprises.

## Definitions

1. **Encode** means text goes in, bytes come out — following a rule. `Buffer.from("héllo")` encodes text into UTF-8 bytes.
2. **Decode** means bytes go in, text comes out — following a rule (possibly the same one). `buffer.toString()` decodes UTF-8 bytes into text.
3. **Reversible** (also called **round-trip safe**) means encode-then-decode gives you back exactly what you started with, byte for byte. Hex and base64 are reversible for arbitrary bytes. Treating arbitrary bytes as UTF-8 text is **not** a reversible transport: the bytes pass through as a CP3 string, but that string is not valid text, and anything that displays, stores, or re-interprets it as text may substitute replacement characters and destroy the original numbers.
4. **Hex** means writing each byte as two base-16 digits: the digits `0` to `9`, then the letters `a` to `f`. One byte needs exactly two hex digits, so `255` is `ff` and `65` is `41`. Hex is verbose (twice as many characters as bytes) but perfectly transparent: you can read the exact bytes straight off it.
5. **Base64** means writing bytes using only 64 safe text characters — the letters `A`–`Z` and `a`–`z`, the digits `0`–`9`, plus `+` and `/`, padded with `=` signs to a multiple of four characters. Base64 grows data by about a third, and it is the standard way to carry binary data inside text-only systems like JSON or email. **Base64url** is the travelling-friendly cousin: same idea, but `-` and `_` replace `+` and `/`, and padding is omitted, so the result is safe inside web addresses.

## The two doors: `Buffer.from(text, encoding)` and `buffer.toString(encoding)`

Every encoding in CP3 is reached through the same two doors you have already used:

- **Encoding** (text to bytes): `Buffer.from(text, encoding)` — the second argument chooses the rule. Omit it and the rule is UTF-8.
- **Decoding** (bytes to text): `buffer.toString(encoding)` — again, omit it for UTF-8.

```ts
import console from "std/console";

console.log(Buffer.from("hello").toString()); // prints: hello
console.log(Buffer.from("hello").toString("hex")); // prints: 68656c6c6f
console.log(Buffer.from("68656c6c6f", "hex").toString()); // prints: hello
console.log(Buffer.from("hello").toString("base64")); // prints: aGVsbG8=
console.log(Buffer.from("aGVsbG8=", "base64").toString()); // prints: hello
```

Notice the symmetry, and its limits. The first line is a UTF-8 round trip: text to bytes to the same text. The hex pair shows a reversible detour: bytes rendered as hex text, then hex text parsed back to the identical bytes. The base64 pair does the same job more compactly. None of these lines loses anything, because each encoding was used in the direction it is designed for, on data it can represent exactly.

The supported encoding names, in full, are: `"utf8"` and `"utf-8"` (the same rule, two spellings), `"hex"`, `"base64"`, `"base64url"` (with `"base64Url"` accepted as an alias spelling), `"ascii"`, `"latin1"` and `"binary"` (two spellings, one rule), and `"utf16le"`, `"ucs2"`, and `"utf-16le"` (one rule, three spellings). Two helpers police this list: `Buffer.isEncoding(name)` answers whether a name is on it (Chapter 1), and — as you are about to learn — the compiler and the runtime enforce it at two different moments.

## When bad encodings are caught: compile time versus run time

This distinction matters enough to learn as its own skill, because it decides *when* your program fails.

1. **A literal encoding name written directly in your code** is checked by the compiler. Write `buf.toString("bogus")` or `Buffer.from("x", "klingon")` and the program never runs: the compiler reports a type error naming the supported set. Failing early, before anything ships, is the friendliest failure there is.
2. **An encoding name that only exists while the program runs** — read from a file, received from a user, built by concatenation — cannot be checked by the compiler, because there is no literal to inspect. CP3 therefore checks it at run time: an unsupported name raises a catchable error at the moment of use.

Common pitfall: testing only with literal encodings, then shipping code that accepts an encoding from input and assuming it was "already checked". It was not. The run-time check provides the protection; keep a `try` / `catch` around conversions of outside-supplied encoding names, or pre-check with `Buffer.isEncoding(name)` and reject politely yourself.

The same two-moment pattern applies to malformed *content*: hex text with an odd number of digits, or a `z` where a hex digit belongs, is a catchable run-time error, never silently accepted. Base64 with broken padding or stray characters likewise errors. CP3 refuses to guess at damaged data. That refusal is a feature: silent guessing is how corrupted files become corrupted databases.

## Encoding by encoding, round trips and traps

We now walk the whole list. For each encoding: what the rule is in one plain sentence, a reversible example where one exists, and the trap to watch out for.

### UTF-8 (`"utf8"`, `"utf-8"`) — the default text rule

**The rule.** Each character of text becomes one to four bytes, in the standard UTF-8 layout CP3 strings already use internally. Decoding reverses it for valid UTF-8 text.

```ts
console.log(Buffer.from("héllo").length); // prints: 6
console.log(Buffer.from("héllo").toString("utf8")); // prints: héllo
console.log(Buffer.byteLength("héllo", "utf8")); // prints: 6
```

**The trap.** UTF-8 is only a faithful round trip for bytes that *are* valid UTF-8 text. For arbitrary binary bytes, `toString()` hands you a string holding invalid byte values. Inside CP3 that string still carries the bytes, but it is not text: display it, save it as a text file, or send it to a tool that reads UTF-8 text, and the invalid sequences are substituted or dropped, and the original values are gone. The following rule should be applied consistently: **if the bytes might not be text, never use UTF-8 as the transport. Use hex or base64.**

### Hex (`"hex"`) — the exact-bytes rule

**The rule.** Each byte becomes exactly two hex digits on the way out (`255` becomes `ff`); on the way in, each pair of hex digits becomes one byte. Decoding accepts upper-case and lower-case digits. Encoding always produces lower case.

```ts
console.log(Buffer.from([255, 0, 16]).toString("hex")); // prints: ff0010
console.log(Buffer.from("FF0010", "hex").toString("hex")); // prints: ff0010
```

**The traps.** The input must have an even number of digits, and every digit must be a hex digit. `"abc"` (odd) or `"zz"` (not hex) raises a catchable error. Hex is also twice as long as the data — wonderful for debugging and short values, wasteful for large payloads. For bulk transport, base64 below is the compact choice.

### Base64 (`"base64"`) — the compact transport rule

**The rule.** Bytes are packed three-at-a-time into four characters from the 64-character alphabet (`A`–`Z`, `a`–`z`, `0`–`9`, `+`, `/`), with `=` padding the final group when the byte count is not a multiple of three. Decoding accepts padded or unpadded input and ignores whitespace (spaces, tabs, line breaks), so wrapped, PEM-style text still parses.

```ts
console.log(Buffer.from("hello").toString("base64")); // prints: aGVsbG8=
console.log(Buffer.from("aGVsbG8", "base64").toString()); // prints: hello
console.log(Buffer.from("aGVs\nbG8=", "base64").toString()); // prints: hello
```

**The traps.** `=` padding may appear only at the very end; characters after padding, characters outside the alphabet, or a dangling final group that cannot form a whole byte, all raise catchable errors. Base64 text is *text* — safe to store in JSON and send through text channels — but it is not encrypted, not compressed, and not shorter than the data. It provides no confidentiality whatsoever.

### Base64url (`"base64url"`, alias `"base64Url"`) — the address-safe cousin

**The rule.** Identical packing to base64, but `-` and `_` stand in for `+` and `/`, and the encoder omits `=` padding, following RFC 4648 section 5. Decoding accepts padded or unpadded input, but **rejects** `+` and `/` outright — that rejection is what tells you the input is truly url-flavoured.

```ts
console.log(Buffer.from([251, 255]).toString("base64")); // prints: +/8=
console.log(Buffer.from([251, 255]).toString("base64url")); // prints: -_8
console.log(Buffer.from("-_8", "base64url").toString("hex")); // prints: fbff
```

**The trap.** Feeding base64url text (with `-` or `_`) to the `"base64"` decoder fails, and vice versa for `+`/`/`. The two alphabets are deliberately incompatible; CP3 will not silently translate between them for you. Pick the flavour your format specifies, and do not mix spellings casually — even though `"base64url"` and `"base64Url"` are the same flavour, chosen by taste in spelling only.

### ASCII (`"ascii"`) — the 7-bit rule with a masked decode

**The rule.** Encoding keeps the low byte of each character's code (`code & 0xFF` — in plain words, the bottom eight bits). Decoding masks each byte with `0x7F`, stripping the top bit, which is Node's 7-bit ASCII decode behaviour that CP3 follows.

A **bit** is one binary digit, a single `0` or `1` inside a byte. Eight bits make one byte. Masking with `0x7F` means: keep the low seven bits, force the top bit to zero.

```ts
console.log(Buffer.from("Aé", "ascii").toString("hex")); // prints: 41e9
console.log(Buffer.from([200, 65]).toString("ascii")); // prints: HA
```

Consider the example:

1. Encoding `"Aé"` as ascii: `A` is `65` and stays `65` (`41` in hex); `é` is code `233` and its low byte is also `233` (`e9`). Result bytes: `41 e9`.
2. Decoding `[200, 65]` as ascii: `200` masks down to `72` (`H`) because the top bit is stripped (`200 & 0x7F = 72`), and `65` stays `A`. Two bytes in, two characters out: `HA`.

The lesson hiding in line 2 deserves emphasis: **ascii decoding can change your bytes.** Byte `200` comes back as the letter `H`. ASCII is a lossy, historical format with a 128-character world. Use it only when a legacy format demands it, and never as a general transport for arbitrary bytes.

### Latin-1 / binary (`"latin1"`, `"binary"`) — one byte, one code point

**The rule.** Encoding stores `code & 0xFF` per character; decoding maps each byte to the character with that same code number. Every byte value `0`–`255` has a character, so latin1 can represent any single byte exactly — but characters beyond code `255` lose their high parts on encoding.

```ts
console.log(Buffer.from("Aé", "latin1").toString("hex")); // prints: 41e9
console.log(Buffer.from([233]).toString("latin1") === "é"); // prints: true
console.log(Buffer.from("A", "binary").toString("hex")); // prints: 41
```

**The trap.** Latin-1 round-trips bytes faithfully, which makes it tempting as a "bytes in a string" trick. Resist generalising it: it is a single-byte legacy encoding, not a text system. Characters like `€` (code well above `255`) cannot survive it. For transporting arbitrary bytes as text, hex and base64 remain the honest, reversible choices.

### UTF-16LE (`"utf16le"`, `"ucs2"`, `"utf-16le"`) — two bytes per simple letter

**The rule.** Each character becomes one or two 16-bit units, stored little-endian (low byte first). Characters outside the basic range — emoji, musical symbols like `𝄞` — become a **surrogate pair**: two special units that together name one character. Decoding combines valid pairs back into one character. A lone, unpaired surrogate, or a trailing odd byte with no partner, decodes to the replacement character `�` (U+FFFD).

```ts
console.log(Buffer.from("hé", "utf16le").toString("hex")); // prints: 6800e900
console.log(Buffer.from("hé", "utf16le").toString("utf16le")); // prints: hé
console.log(Buffer.from("𝄞", "utf16le").toString("hex")); // prints: 34d81edd
console.log(Buffer.from("A", "ucs2").toString("hex")); // prints: 4100
console.log(Buffer.from([0, 216]).toString("utf16le")); // prints: �
```

Verify the first line by hand: `h` is unit `0x68`, stored as bytes `68 00`; `é` is unit `0xE9`, stored as `e9 00`. Concatenated: `6800e900`. The musical symbol `𝄞` needs a surrogate pair, the units `0xD834` and `0xDD1E`, stored `34 d8 1e dd`. And the final line feeds a lone high surrogate (`0xD800`, bytes `00 d8`) which has no valid partner, so the decoder honestly answers with the replacement character.

**The trap.** UTF-16LE doubles the size of simple ASCII text (`"abc"` occupies six boxes, as `Buffer.byteLength("abc", "utf16le")` showed in Chapter 1). Use it when a format — notably Windows-flavoured text — demands it, not as a default. And remember the lone-surrogate rule: damaged UTF-16 does not error, it substitutes `�`. If silent substitution would corrupt your data, validate before decoding.

## The conversion helpers: `toHex`, `toBase64`, and `toJSON`

Three convenience renderings sit on top of the encodings, for the moments when the encoding names feel long-winded:

- `buf.toHex()` — lowercase hex, identical to `buf.toString("hex")`.
- `buf.toBase64()` — base64 text with padding, identical to `buf.toString("base64")`. `buf.toBase64(options)` additionally accepts a literal options object with two optional fields: `alphabet`, either `"base64"` or `"base64url"`, and `omitPadding`, a boolean. With the url alphabet, `+` becomes `-` and `/` becomes `_`; with `omitPadding: true`, trailing `=` signs are stripped.
- `buf.toJSON()` — a plain object `{ type: "Buffer", data: [...byte numbers...] }`, the shape JSON tools expect for Buffers. The `data` list holds one number per byte.

```ts
import console from "std/console";

const b = Buffer.from("hello");
console.log(b.toHex()); // prints: 68656c6c6f
console.log(b.toBase64()); // prints: aGVsbG8=
console.log(b.toBase64({ alphabet: "base64url", omitPadding: true })); // prints: aGVsbG8
console.log(b.toBase64({ alphabet: "base64url" })); // prints: aGVsbG8=
console.log(b.toBase64({ omitPadding: true })); // prints: aGVsbG8

const j = b.toJSON();
console.log(j.type); // prints: Buffer
console.log(j.data.length); // prints: 5
console.log(j.data[0]); // prints: 104
console.log(j.data[4]); // prints: 111
```

Note that `toHex()` and `toString("hex")` are the same answer by two spellings, and likewise `toBase64()` and the `"base64"` encoding. Pick whichever reads better at the call site; do not expect any behavioural difference.

## One combined example: every encoding, honestly labelled

The whole chapter in one program. For each line, the comment tells you not just the output but whether the trip was reversible or lossy.

```ts
import console from "std/console";

const text = "héllo";
console.log(Buffer.from(text).length); // prints: 6 (utf8 bytes)
console.log(Buffer.from(text).toString("hex")); // prints: 68c3a96c6c6f (reversible)
console.log(Buffer.from("68c3a96c6c6f", "hex").toString()); // prints: héllo (reversible)
console.log(Buffer.from(text).toString("base64")); // prints: aMOpbGxv (reversible)
console.log(Buffer.from("aMOpbGxv", "base64").toString()); // prints: héllo (reversible)
console.log(Buffer.from(text, "utf16le").toString("utf16le")); // prints: héllo (reversible for valid text)
console.log(Buffer.from(text, "utf16le").length); // prints: 10 (5 letters, 2 bytes each)
console.log(Buffer.from([255, 254]).toString("hex")); // prints: fffe (reversible)
console.log(Buffer.from([255, 254]).toString("hex")); // prints: fffe (reversible)
console.log(Buffer.from(text).toHex()); // prints: 68c3a96c6c6f
console.log(Buffer.isEncoding("base64url")); // prints: true
console.log(Buffer.isEncoding("bogus")); // prints: false
```

## Common pitfalls

1. **UTF-8 transport of arbitrary bytes corrupts them.** Replacement characters destroy the original values. Transport raw bytes in hex or base64.
2. **Literal encodings are checked at compile time; dynamic ones at run time.** Outside-supplied encoding names need `isEncoding` checks or `try` / `catch`.
3. **Malformed hex and base64 error; they never guess.** Odd-length hex, non-hex digits, misplaced `=` padding, and dangling base64 groups are all catchable errors.
4. **Base64 and base64url alphabets are incompatible.** `+`/`/` are rejected by the url decoder; `-`/`_` are rejected by the standard decoder.
5. **ASCII decode masks the top bit.** Byte `200` becomes `H`. ASCII is lossy for bytes above `127`.
6. **Latin-1 cannot hold characters above code `255`** on encoding. It is a legacy single-byte format, not a universal bytes-in-string trick.
7. **UTF-16LE damaged input substitutes `�`** for lone surrogates and trailing odd bytes instead of erroring. Validate if substitution would corrupt you.
8. **Base64 is encoding, not secrecy and not compression.** Anyone can decode it; it grows data by about a third.

## Choosing an encoding deliberately

Make the choice by asking two questions, in order. First: *is this data really text, in a format someone else specified?* Then use exactly that format's encoding — UTF-16LE for Windows-style text files, latin1 for a legacy Western-European format, ascii for an old protocol — and accept its limits consciously. Second: *is this arbitrary binary data that must survive a text-only trip?* Then choose between hex (simple, double size, human-inspectable; best for short values and debugging) and base64 (compact, standard for payloads; base64url when the payload travels in addresses or filenames). UTF-8 remains the default for genuine text in CP3, always.

## Codec details worth knowing

CP3's base64 and hex codecs validate strictly where it matters: the scalar decoders ignore the four whitespace characters (space, tab, line feed, carriage return), treat `=` strictly as trailing padding (at most two), and reject a final group that leaves a dangling 6-bit unit incapable of forming a byte. Above a few hundred characters, a SIMD-accelerated path (simdutf, the same library the text module uses) takes over bulk conversion; results are identical either way, so performance never changes semantics. Hex decoding likewise rejects odd lengths and non-hex digits outright.

The single-byte codecs share one code-point walk over the input's UTF-8: ascii and latin1/binary both store `code & 0xFF` on the way in, differing only on the way out (ascii masks `& 0x7F`, latin1 keeps the full byte). Invalid UTF-8 in such an input decodes leniently, one replacement character per bad byte — CP3 does not pin Node's exact replacement policy for malformed UTF-8, so do not build logic that depends on the precise count of replacement characters.

Finally, the `toBase64` options object is typed as an object literal shape with optional `alphabet` (a string) and `omitPadding` (a boolean). The proven, tested spellings pass the options inline as a literal, as in the examples above; write options that way.

## Base64 without a Buffer: `btoa` and `atob`

Two ambient globals work at the text level only: `btoa(text: string): string` encodes byte text as base64 (the letters-and-numbers code used in links and pasted data), and `atob(text: string): string` decodes base64 back into byte text. The pair round-trips:

```ts
import console from "std/console";

const encoded: string = btoa("hello");
const decoded: string = atob(encoded);
console.log(`${encoded} ${decoded}`);
```

Expected output: `aGVsbG8= hello`

- `btoa("hello")` encodes the byte text `"hello"` as the base64 text `"aGVsbG8="`.
- `atob(encoded)` decodes that base64 text back to the original byte text `"hello"`.
- Malformed input to `atob` is a catchable error, so decode untrusted text inside `try`/`catch`:

```ts
import console from "std/console";

try {
  const bad: string = atob("not valid base64!!");
  console.log(`decoded:${bad}`);
} catch (e) {
  console.log("bad input rejected");
}
```

Expected output: `bad input rejected`

- The text is not valid base64, so `atob` throws instead of returning a string, and the catch branch runs.
- CP3 text is UTF-8, and `atob`/`btoa` work at the byte-text level only. For richer byte encodings — base64url, hex, options, streaming — use the `Buffer` codecs taught in this chapter.

## Recap

1. Encodings are rules between text and bytes. `Buffer.from(text, encoding)` encodes; `buffer.toString(encoding)` decodes. UTF-8 is the default.
2. Supported names: `"utf8"`/`"utf-8"`, `"hex"`, `"base64"`, `"base64url"`/`"base64Url"`, `"ascii"`, `"latin1"`/`"binary"`, `"utf16le"`/`"ucs2"`/`"utf-16le"`.
3. Literal encoding names are compiler-checked; dynamic names are run-time-checked with catchable errors. Malformed hex/base64 content errors catchably.
4. Hex is exact and reversible but double-sized. Base64 is compact and reversible (base64url drops padding and swaps `+`/`/` for `-`/`_`, rejecting the other's alphabet).
5. ASCII masks on decode; latin1 keeps `code & 0xFF` both ways; UTF-16LE doubles simple text and substitutes `�` for lone surrogates.
6. `toHex()`, `toBase64(options?)`, and `toJSON()` are convenience renderings of hex, base64, and the JSON buffer shape.
7. Never transport arbitrary bytes as UTF-8 text. Hex or base64, every time.
8. `btoa`/`atob` are the text-level base64 pair; malformed input to `atob` is a catchable error. Richer codecs live on `Buffer`, above.

## Where to go next

You finished the Buffers, Blobs, and Files chapter: bytes, buffers, blobs, files, and encodings. Two neighbouring chapters pair naturally with what you now know. [Arrays and Collections](/language/05-values-and-objects/arrays) teaches labelled boxes and no-duplicate lists for organising values at scale. And when you need fixed-width numeric arrays over shared memory rather than a byte row, [Typed Arrays](/language/05-values-and-objects/arrays/08-typed-arrays) is the place to look. Happy sealing, copying, and converting — deliberately, every time.
