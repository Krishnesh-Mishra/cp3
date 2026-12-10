---
title: Text encoding
---
## Definition

A computer only stores numbers. When your program holds the text `"héllo"`, somewhere underneath is a list of bytes (numbers from 0 to 255) that *stands for* those characters. The agreed translation table between characters and bytes is called an **encoding**.

CP3 uses exactly one translation table everywhere: **UTF-8**. In UTF-8, ordinary English letters are one byte each (`a` = 97), and accented or wide characters use two, three, or four bytes in a pattern whose lead bytes announce "a multi-byte character starts here". You rarely need the pattern itself. You need to know two things:

1. **Text and bytes are different currencies, and converting between them is a real operation with real failure modes.** Malformed byte sequences exist. Text handed to the wrong converter breaks.
2. **In CP3, a `string` already *is* UTF-8 bytes.** So "encoding" a CP3 string is copying its bytes into a fresh byte array, and "decoding" is checking that a byte array is well-formed UTF-8 and handing it back as text.

`TextEncoder` converts text into bytes; `TextDecoder` validates bytes and reconstructs text. The decoder never *rejects* its input: invalid sequences are replaced with a visible replacement marker rather than causing an error. That marker is defined in Step 3.

`Uint8Array` — mentioned constantly below — is a **typed array**: an array of single bytes living in raw memory. It is taught in the [typed arrays chapter](./16-typed-arrays.md); here, treat it as "a neat row of bytes".

## Step 1: bring in the exchangers

```ts
import { TextEncoder, TextDecoder } from "std/text";
```

Named imports (curly braces): you ask for the two classes by name. Each name doubles as its type for annotations (`let enc: TextEncoder`). Nothing is global — no import, no names. The surface is closed: unknown members are compile-time errors naming the documented members as candidates.

## Step 2: text into bytes — `TextEncoder`

```ts
const enc = new TextEncoder();
const bytes = enc.encode("hello"); // Uint8Array holding [104, 101, 108, 108, 111]
```

Step by step:

1. `new TextEncoder()` — build an exchanger. (The optional label argument is Step 4.)
2. `enc.encode("hello")` — returns a **fresh** `Uint8Array` with the text's UTF-8 bytes. "Fresh" matters: every call allocates a new array, so mutating one result never corrupts another.
3. Because CP3 strings are already UTF-8, encoding is a faithful copy: no transcoding, no normalization (no rewriting of `é` into different-but-equivalent byte spellings), and **no byte-order mark added**. BOM — the three bytes `EF BB BF` some systems prepend to announce encoding — is never emitted by the encoder.

Common pitfall: expecting `encode` to *validate* or *clean* the string. It does neither; it copies. If your string holds bytes that are not valid UTF-8 (possible only if they arrived that way), the copy faithfully carries the damage through.

## Step 3: bytes into text — `TextDecoder`

```ts
const dec = new TextDecoder();
const text = dec.decode(bytes); // "hello"
```

The decoder's contract is the heart of this chapter, so learn it as three rules:

1. **Well-formed UTF-8 decodes to exactly that text.** Round trips are lossless: `decode(encode(s))` is `s`.
2. **Malformed bytes are *replaced*, never thrown.** Each invalid maximal subpart — an overlong form (a character encoded with more bytes than necessary), an encoded surrogate (a code unit out of place), a code point above U+10FFFF (past the end of the Unicode map), a stray continuation byte (a "middle" byte with no start), or a sequence truncated at the end of input — becomes one **U+FFFD REPLACEMENT CHARACTER** (�, the famous black-diamond-with-question-mark glyph).
3. **A leading byte-order mark is stripped**, so a BOM-prefixed file decodes to clean first-character text instead of an invisible three-byte hitchhiker on the first key or letter.

In other words: the decoder never aborts on invalid input. It substitutes � for each invalid sequence and continues with the remaining bytes. If an application cannot tolerate � — a protocol parser, for example — it must check for the replacement character itself after decoding. Absence of an error does not indicate that the input was valid.

## Step 4: the encoding label — and its hard edge

Both constructors accept an optional label, defaulting to `"utf-8"`:

```ts
const a = new TextEncoder("utf-8"); // fine
const b = new TextDecoder("utf8");  // also fine — same encoding, shorter spelling
```

The rules are strict, and deliberately so:

- Accepted: `"utf-8"` and `"utf8"`, in any letter case, ignoring surrounding whitespace. That is all. UTF-8 is the only encoding this module speaks.
- A wrong label written as a **string literal** (spelled out in your code) is rejected at **compile time**.
- A wrong label computed at **run time** (stored in a variable) throws a catchable `Error` from the constructor.
- There is **no silent fallback**. Asking for `"latin1"` never quietly gives you UTF-8. This is a kindness: a fallback would let wrong-encoding data flow through looking healthy.

The `encoding` property always reports the canonical label:

```ts
enc.encoding; // "utf-8"
dec.encoding; // "utf-8"
```

## Step 5: one worked example, both directions

```ts
import console from "std/console";
import { TextEncoder, TextDecoder } from "std/text";

const enc = new TextEncoder();
const dec = new TextDecoder();

const bytes = enc.encode("héllo");          // 6 bytes: h, é(2 bytes), l, l, o
console.log("byte count:", bytes.length);   // 6

console.log("round trip:", dec.decode(bytes)); // héllo

// Damaged bytes: 0xFF is never valid UTF-8 anywhere.
const damaged = new Uint8Array([0xff, 0x61]);
console.log("damaged input:", dec.decode(damaged)); // "�a" — replacement + 'a'
```

Expected output:

```text
byte count: 6
round trip: héllo
damaged input: �a
```

Two lessons hiding in that output: first, `bytes.length` counts *bytes*, not characters — `é` costs two. (This is CP3 strings' general rule too: `string.length` counts bytes. See [strings](../language/04-values-and-objects/05-strings/index.md).) Second, the damaged byte became exactly one �, and decoding continued with `a` — damage is quarantined, never fatal.

## How it works underneath

Encoding is a verbatim copy: CP3 strings are UTF-8 byte strings internally, so `encode` hands you those bytes in a fresh typed array. Decoding runs a strict UTF-8 validator (a vendored simdutf build on supported targets, with a built-in fallback whose behavior is identical either way) and substitutes U+FFFD per the "maximal subpart" rule — the largest well-formed prefix of each broken sequence is replaced as one unit, so a three-byte broken sequence becomes one �, not three. Both machines are stateless apart from their validated label: build one pair and reuse them for every conversion in your program.

## What is not here

Four absences, stated plainly so you never waste an afternoon hunting for them:

1. **UTF-8 only.** UTF-16, Latin-1, and every other continuous encoding are outside this module. If a foreign encoding genuinely arrives, conversion must happen elsewhere (often via [Buffer](/standard-library/11-buffer/) representations) — these classes will refuse the label at the door.
2. **No streaming decode.** There is no `{ stream: true }` option, no `decodeInto`, and no incremental decoder that holds a half-character across calls. A multi-byte character split across two chunks must be reassembled by *your* code before decoding, or the �s will multiply. (Designs that chunk bytes should cut at character boundaries or buffer bytes first.)
3. **No normalization or grapheme handling.** Encode copies bytes verbatim; decode validates code-point sequences. It will not merge `e` + combining-acute into `é`, and it knows nothing of grapheme clusters ("user-perceived characters"). Byte vs code-point indexing rules live in [strings](../language/04-values-and-objects/05-strings/index.md).
4. **Width note.** In a `"native"` package, `encode`'s `Uint8Array` has a `usize` `.length` and `isize` indexed access; typescript mode keeps `number`. The `string` side is always a UTF-8 byte string.

Choosing between this module and `Buffer`: reach for `TextEncoder`/`TextDecoder` when the border is truly *text ↔ raw UTF-8 bytes* (network payloads, file contents). Reach for `Buffer` when you also need hexadecimal or base64 renderings. Both treat CP3 strings as UTF-8 bytes — prefer the name that matches the job you are actually doing.

## API summary

| Member | Signature | In one sentence |
| --- | --- | --- |
| `new TextEncoder(encoding?)` | `TextEncoder(encoding?: string)` | Build an encoder; only `"utf-8"`/`"utf8"` labels accepted |
| `encoder.encode(text)` | `encode(text: string): Uint8Array` | Fresh array of the text's UTF-8 bytes, copied verbatim, no BOM |
| `encoder.encoding` | `encoding: string` | Always `"utf-8"` |
| `new TextDecoder(encoding?)` | `TextDecoder(encoding?: string)` | Build a decoder; same label rules |
| `decoder.decode(bytes)` | `decode(bytes: Uint8Array): string` | Decode with �-replacement of damage and BOM stripping; never throws on bad bytes |
| `decoder.encoding` | `encoding: string` | Always `"utf-8"` |

## Recap

1. CP3 strings *are* UTF-8 bytes; encoder/decoder convert between text and `Uint8Array` byte rows.
2. Encoding copies verbatim — no transcoding, no normalization, no BOM added.
3. Decoding replaces each invalid maximal subpart with one U+FFFD and strips a leading BOM. It never throws; check for � yourself when validity matters.
4. Labels: `"utf-8"`/`"utf8"` only. Wrong literal → compile error; wrong runtime value → catchable `Error`. No fallback, ever.
5. No streaming decode: reassemble split characters before decoding.

Next: [Time and stopwatches](./21-time.md) — clean, jump-free durations for your programs.
