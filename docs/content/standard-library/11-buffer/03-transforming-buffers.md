---
title: "Transforming buffers"
---
In the previous chapters you created a row of byte boxes, read one box, changed one box, and searched the row. Now we take the next step: **reshaping and rewriting whole stretches at once**. By the end of this chapter one will be able to cut out a view, join buffers end to end, stamp a pattern over a range, copy a range into another buffer, compare two buffers, and store a whole number spread across several boxes.

## Definitions

Three plain words carry this whole chapter. Get them now and nothing later will confuse you.

1. **A view** is a window over part of a row of boxes. The window has a start position and an end position. Looking through the window shows you only some boxes — but the boxes behind the window are the *same* boxes. If you write through the window, you are writing on the original row. In other words, a view is not a photocopy. It is a frame.
2. **To compare** two buffers means to ask how their bytes stand against each other: are they identical, or does one come earlier? Comparing is how programs sort things and check "did this arrive unchanged?".
3. **Byte order** (you may hear the fancier word **endianness**) answers a simple question: when one number is spread across several boxes, which box holds the most important part? Little-endian means the smallest, least important part comes first, like writing a number's units digit first. Big-endian means the most important part comes first, like normal writing. CP3 names these with the suffixes `LE` (little-endian) and `BE` (big-endian) in the method names below.

## Cutting a view: `slice` and `subarray`

**Why this exists.** Very often you need "just this stretch" — the header bytes of a message, the middle of a record — without disturbing the rest. `slice` and `subarray` both cut out a stretch. In CP3 they behave identically: both return a **view** (a window) over the same boxes, not a copy.

Think of the row for `"hello"`:

| Box position | 0 | 1 | 2 | 3 | 4 |
| --- | --- | --- | --- | --- | --- |
| Byte | `h` | `e` | `l` | `l` | `o` |

`slice(1, 3)` means: start at position `1`, stop *before* position `3`. The result shows `e` and `l`. Notice the end position is **exclusive** — it is the first position *not* included. Ranges are written in this form consistently: **start inclusive, end exclusive.**

```ts
import console from "std/console";
import { Buffer } from "std/data";

const bytes = Buffer.from("hello");
const middle = bytes.slice(1, 3);
console.log(middle.toString()); // prints: el
console.log(middle.length); // prints: 2
middle[0] = 72; // write 'H' through the view, into box 1 of the original
console.log(bytes.toString()); // prints: hHllo
console.log(middle.toString()); // prints: Hl
```

Step by step:

1. `bytes.slice(1, 3)` frames positions `1` and `2`: the letters `e` and `l`.
2. `middle[0] = 72` writes into the *first box of the view*, which is physically box `1` of the original row. There is only one set of boxes. Box `1` of `bytes` and box `0` of `middle` are the same box wearing two name tags.
3. Both names now show the change: `bytes` reads `hHllo`, `middle` reads `Hl`.

`subarray` is the same window with slightly friendlier arguments: both its start and end are optional, so `bytes.subarray()` frames everything, and `bytes.subarray(2)` frames from position `2` to the end. (For `slice`, the start is required; only the end is optional.) Use whichever reads better in your code; they cut the same kind of view.

```ts
const head = bytes.subarray(0, 2);
console.log(head.toString()); // prints: hH
head[0] = 74; // 'J', written through the head view
console.log(bytes.toString()); // prints: JHllo
```

### Range rules: negatives, fractions, and clamping

Range positions follow one shared set of rules, the same family of rules you met for search offsets in the previous chapter:

1. **Fractions truncate toward zero.** `slice(1.9, 3.9)` behaves exactly like `slice(1, 3)`.
2. **Negative positions count from the end.** Position `-1` means one box before the end. For a five-box Buffer, `-1` is position `4`, `-2` is position `3`, and so on.
3. **Positions clamp into range.** A start before the first box becomes the first box. An end past the last box becomes the end. Clamping means "pulled back to the nearest valid edge", like a curtain that stops at the rail's end.
4. **An omitted end means the end of the Buffer.** `slice(2)` frames from position `2` to the last box.
5. **Selecting past the end, or a start at or after the end, gives an empty Buffer** with length `0`. This is not an error.

```ts
const b = Buffer.from("hello");
console.log(b.slice(-2).toString()); // prints: lo
console.log(b.slice(0, 99).toString()); // prints: hello
console.log(b.slice(4, 2).length); // prints: 0
console.log(b.subarray().toString()); // prints: hello
```

Common pitfall: expecting `slice` to photocopy, then being shocked when a write through the view changes the original. Remember the picture: **a view is a frame over the same boxes.** If you truly want independence, photocopy first with `Buffer.from(b)` (Chapter 1), then cut your view from the copy.

Common pitfall: expecting `slice(0, 5)` on a five-box Buffer to fail because "position 5 does not exist". It does not fail. The end position is exclusive and clamps to the length, so `slice(0, 5)` frames all five boxes. An end equal to `length` is the normal way to say "to the end".

## Joining buffers: `Buffer.concat(list, totalLength?)`

**Why this exists.** Real data arrives in pieces. A message header is one Buffer, a body is another, a footer is a third. `Buffer.concat` glues a list of Buffers end to end into one fresh Buffer.

**How it works.** Pass a list of Buffers. The result is a new row of boxes (a true copy — the pieces themselves are untouched, and later changes to a piece do not affect the joined result).

There is an optional second argument, `totalLength`, which fixes the exact size of the result. If it is smaller than the pieces combined, the result is cut short (truncated, like a sentence stopped mid-word). If it is larger, the extra boxes at the tail are filled with `0`.

```ts
import console from "std/console";
import { Buffer } from "std/data";

const a = Buffer.from("ab");
const b = Buffer.from("cd");
console.log(Buffer.concat([a, b]).toString()); // prints: abcd
console.log(Buffer.concat([a, b], 3).toString()); // prints: abc
console.log(Buffer.concat([a, b], 6).toString("hex")); // prints: 616263640000
console.log(Buffer.concat([]).length); // prints: 0
```

Consider the example:

1. `Buffer.concat([a, b])` joins `ab` and `cd` into `abcd`, four boxes.
2. With total length `3`, the result is cut to three boxes: `abc`.
3. With total length `6`, the result is `abcd` plus two zero boxes. The hex view `616263640000` proves it: `61 62 63 64` are the letters `a b c d`, then `00 00` are the padded zeros.
4. Joining an empty list gives an empty Buffer, length `0`. Not an error.

**When to use `totalLength`.** Use it when a protocol or file format demands an exact size — a fixed-size record, for instance — and you would rather truncate or zero-pad deliberately than check sizes yourself. Most of the time, omit it and let the pieces decide the size. Common pitfall: passing a `totalLength` by habit and quietly truncating real data. If you did not mean to cut anything, do not pass the argument.

## Stamping a pattern: `fill`

**Why this exists.** You often need to overwrite a stretch with a repeating pattern: zero out a region, mark a range with one byte, or tile a small pattern. `fill` does exactly that, in place, and returns the same Buffer so calls can chain.

**How it works.** `buf.fill(value, start?, end?, encoding?)`:

- `value` is a number (one byte), a string (encoded with the optional encoding, default UTF-8), or a Buffer. Its bytes become the repeating pattern.
- `start` and `end` select the stretch, with the same inclusive-start, exclusive-end, negative-counts-from-the-end, clamping rules as `slice`.
- With no `start` and `end`, the whole Buffer is filled.

```ts
import console from "std/console";
import { Buffer } from "std/data";

const b = Buffer.alloc(5);
b.fill(65);
console.log(b.toString()); // prints: AAAAA
b.fill("xy", 1, 3);
console.log(b.toString()); // prints: AxxyA
```

Step by step:

1. `b.fill(65)` stamps byte `65` (`A`) into all five boxes: `AAAAA`.
2. `b.fill("xy", 1, 3)` stamps the two-byte pattern `x`, `y` over positions `1` and `2` only (end exclusive), giving `A` then `xy` then the untouched final `A`: `AxxyA`.

An empty pattern is an error. Filling with `""` or with an empty Buffer raises a catchable error, because "repeat nothing" has no sensible meaning. Guard against empty patterns when the pattern comes from outside your program.

## Writing text into a range: `write(string, offset?, length?, encoding?)`

**Why this exists.** Sometimes your Buffer already exists with the right size, and you want to pour text into a chosen stretch of it — overwriting whatever was there — without making a new Buffer.

**How it works.** `buf.write(text, offset?, length?, encoding?)` encodes the text, then copies its bytes into the Buffer starting at `offset`. It returns how many bytes it actually wrote. The optional `length` caps how many bytes may be written; the Buffer's own end is also a cap. The encoding defaults to UTF-8.

```ts
import console from "std/console";
import { Buffer } from "std/data";

const b = Buffer.from("hello world");
const written = b.write("zz", 0);
console.log(written); // prints: 2
console.log(b.toString()); // prints: zzllo world
const capped = b.write("LONGTEXT", 0, 3);
console.log(capped); // prints: 3
console.log(b.toString()); // prints: LONlo world
```

1. `b.write("zz", 0)` pours two bytes at position `0`, overwriting `he`. It returns `2`.
2. `b.write("LONGTEXT", 0, 3)` pours at most `3` bytes, so only `LON` lands, overwriting `zzl`. It returns `3`. The argument `3` is `length` — the cap — not a position. Confusing `offset` and `length` is the classic mistake with this method; the parameter order is *(text, offset, length, encoding)*.

An offset outside the Buffer (negative, `NaN`, or beyond the end) is a catchable error — unlike single-box writes, which are silently ignored. Remember: `write` shouts, `buf[i] = v` stays silent. Choose deliberately.

## Copying a range into another Buffer: `copy`

**Why this exists.** `slice` views a stretch; `copy` physically moves bytes. You need `copy` when two Buffers must hold the same bytes in separate boxes — for example, assembling a record in a destination Buffer from several source ranges.

**How it works.** `source.copy(target, targetStart?, srcStart?, srcEnd?)` copies bytes from the source range into the target starting at `targetStart`, and returns how many bytes were copied. Defaults: `targetStart` is `0`, `srcStart` is `0`, `srcEnd` is the end of the source. The copy never writes past the target's end — if the target is too small, only what fits is copied, and the return value tells you how much that was.

```ts
import console from "std/console";
import { Buffer } from "std/data";

const source = Buffer.from("zzhello");
const target = Buffer.alloc(4);
const copied = source.copy(target, 0, 1, 4);
console.log(copied); // prints: 3
console.log(target.toString("hex")); // prints: 7a656c00
console.log(source.toString()); // prints: zzhello
```

Consider it carefully, because this example contains several off-by-one traps:

1. The source range is positions `1` to `4` (end exclusive): the bytes at positions `1, 2, 3` are the letters `z`, `e`, `l` — three bytes, because `4 - 1 = 3`.
2. So `copied` is `3`, not `4`. The `end` argument is a position, not a count. This inclusive-start, exclusive-end rule is the same one from `slice`, and it is the single most common source of "why did I get one byte fewer than I expected?" in all of programming.
3. The target receives `z`, `e`, `l` and keeps its fourth box at `0`: hex `7a 65 6c 00`.
4. The source is unchanged. `copy` reads the source; it never modifies it.

Two more rules. A `targetStart` or `srcStart` outside its Buffer is a catchable error. And if source and target are the same Buffer with overlapping ranges, the copy is still well defined — CP3 stages the bytes through a temporary copy first, so an overlapping self-copy behaves as if you copied via a photocopy. You never see smeared half-overwritten results.

## Reversing each group: `swap16`, `swap32`, `swap64`

**Why this exists.** Binary formats often store multi-box numbers in one byte order, while your program needs the other. Reversing each small group of boxes converts between the two orders, as one will see in the numeric section below.

**How it works.** `swap16()` reverses every consecutive pair of boxes, in place, and returns the same Buffer. `swap32()` reverses every group of four. `swap64()` reverses every group of eight. If the Buffer's length is not an exact multiple of the group size, the call raises a catchable error — a leftover partial group cannot be reversed honestly.

```ts
const s16 = Buffer.from([0, 1, 2, 3]);
s16.swap16();
console.log(s16.toString("hex")); // prints: 01000302

const s32 = Buffer.from([0, 1, 2, 3, 4, 5, 6, 7]);
s32.swap32();
console.log(s32.toString("hex")); // prints: 0302010007060504
```

1. `swap16` turns `[0, 1, 2, 3]` into `[1, 0, 3, 2]`: hex `01 00 03 02`.
2. `swap32` turns `[0, 1, 2, 3]` into `[3, 2, 1, 0]` and `[4, 5, 6, 7]` into `[7, 6, 5, 4]`.

Common pitfall: calling `swap16` on a Buffer whose length is odd, such as three boxes, and expecting the odd box to be left alone. It errors instead. Check `length % 2 === 0` (the `%` remainder) first when the length comes from outside your program.

## Are two buffers the same? `equals`, `compare`, and `==`

**Why this exists.** Programs constantly ask "did the bytes arrive unchanged?" and "which of these should come first when sorted?". Two helpers answer those questions — plus the `==` operator, which for Buffers compares contents, not identity.

- `a.equals(b)` answers `true` when both Buffers hold exactly the same bytes in the same order, and `false` otherwise.
- `a.compare(b)` and the static `Buffer.compare(a, b)` answer `-1`, `0`, or `1` by **lexicographic order**: walk both rows from the first box; the first pair of differing boxes decides, by unsigned byte value. If one row is a strict prefix of the other (like `ab` inside `abc`), the shorter one is smaller.

```ts
import console from "std/console";
import { Buffer } from "std/data";

console.log(Buffer.from("abc").equals(Buffer.from("abc"))); // prints: true
console.log(Buffer.from("abc").equals(Buffer.from("abd"))); // prints: false
console.log(Buffer.compare(Buffer.from("abc"), Buffer.from("abd"))); // prints: -1
console.log(Buffer.compare(Buffer.from("abd"), Buffer.from("abc"))); // prints: 1
console.log(Buffer.compare(Buffer.from("abc"), Buffer.from("abc"))); // prints: 0
console.log(Buffer.from("ab").compare(Buffer.from("abc"))); // prints: -1
console.log(Buffer.from("b").compare(Buffer.from("a"))); // prints: 1
console.log(Buffer.from("abc") == Buffer.from("abc")); // prints: true
```

Read the `-1` line slowly: `"abc"` versus `"abd"` agree at boxes `0` and `1` (`a`, `b`), then box `2` differs: `99` (`c`) is less than `100` (`d`), so the first Buffer is smaller, answering `-1`. The `ab` versus `abc` line shows the prefix rule: every box of the shorter matches, so the shorter is smaller. The last line repeats the chapter's key fact: `==` on Buffers compares the numbers inside. Two unrelated Buffers with equal bytes are `==`-equal, even though they are different rows of boxes.

**When to use which.** Use `equals` (or `==`) for yes-or-no sameness checks. Use `compare` when you need ordering, for example to sort a list of Buffers or to binary-search. A **binary search** is the classic "halve the remaining pile each time" lookup; it needs an ordering, and `compare` supplies one.

## Whole numbers inside bytes: the numeric read/write family

Now the deepest skill in this chapter, saved for last on purpose. Everything so far moved single bytes, or copied stretches byte for byte. But binary formats do not usually store one byte at a time. A file header might say "the next field is a 32-bit count" — meaning one whole number spread across **four** boxes. Reading such a format means gathering several boxes and combining them back into one number. Writing it means the reverse: splitting one number across several boxes.

### The idea, in plain words

Take the number `4660` in hex: `0x1234`. It needs two bytes: `0x12` and `0x34`. Now, which box comes first in the row?

- **Little-endian (`LE`)**: the least important byte first. The row holds `0x34`, then `0x12`.
- **Big-endian (`BE`)**: the most important byte first, the way humans write numbers. The row holds `0x12`, then `0x34`.

That is the entire mystery of byte order. Every method name in this section ends in `LE` or `BE` (except the single-byte ones, which need no order), and the only question each one answers is: *when I split or gather, which end of the number lands in the earlier box?*

### The method families

Writers follow the pattern `write<Kind><Order>(value, offset?)` and return the **offset just past the written bytes** — that is, where the next write should begin if you are laying fields down one after another. Readers follow `read<Kind><Order>(offset?)`, defaulting to offset `0`, and return the number.

| Width | Kinds one will meet | Byte-order forms |
| --- | --- | --- |
| 1 byte | `UInt8`, `Int8` | no order needed (one box has no direction) |
| 2 bytes | `UInt16`, `Int16` | `LE`, `BE` |
| 4 bytes | `UInt32`, `Int32`, `Float` | `LE`, `BE` |
| 8 bytes | `Double`, `BigInt64`, `BigUInt64` | `LE`, `BE` |
| 1–6 bytes, your choice | `UInt`, `Int` with an explicit `byteLength` argument | `LE`, `BE` |

The prefixes also matter, slowly:

1. **`U` means unsigned**: the number cannot be negative. `UInt8` covers `0` to `255`.
2. **No `U` in `Int` means signed**: negative numbers are allowed, using the standard two's-complement trick underneath. `Int8` covers `-128` to `127`. You do not need the trick's details to use the methods; you only need the ranges.
3. **`Float` is a 4-byte fractional number** (like `1.5`); **`Double` is the 8-byte version**, which is what an ordinary CP3 `number` is underneath.
4. **`BigInt64` / `BigUInt64` are 8-byte integers for very large whole numbers**, beyond what a plain `number` holds exactly. Their names remember Node's bigint family, even though in a `"typescript"` package you pass ordinary numbers, and in a `"native"` package the readers return exact 64-bit integer types.

### A complete worked example

This is adapted from a real CP3 test program, so every printed value is one the test suite itself asserts. Lay out a small record field by field, then read it back:

```ts
import console from "std/console";
import { Buffer } from "std/data";

const b = Buffer.alloc(48);
console.log(b.writeUInt8(255, 0)); // prints: 1
console.log(b.writeInt8(-1, 1)); // prints: 2
console.log(b.writeUInt16LE(4660, 2)); // prints: 4
console.log(b.writeUInt16BE(4660, 4)); // prints: 6
console.log(b.writeInt32LE(-2, 6)); // prints: 10
console.log(b.writeFloatLE(1.5, 10)); // prints: 14
console.log(b.writeDoubleBE(2.5, 14)); // prints: 22
console.log(b.writeUIntLE(11259375, 22, 3)); // prints: 25
console.log(b.writeIntBE(-2, 25, 2)); // prints: 27
console.log(b.writeBigInt64LE(-2, 27)); // prints: 35
console.log(b.writeBigUInt64BE(1234567890123, 35)); // prints: 43
// The bytes are in place; the readers below prove each field round-trips.
```

Pause and verify the first four writes by hand — this is the moment the idea clicks:

1. `writeUInt8(255, 0)` puts `255` (`ff` in hex) in box `0` and returns `1`: the offset just past the write.
2. `writeInt8(-1, 1)` puts the signed byte for `-1` in box `1`. In hex that is also `ff`. Two different meanings (`255` unsigned, `-1` signed), one identical box. **The bytes do not know which reading you intend. The reader you choose decides the meaning.** That sentence is the whole philosophy of this section.
3. `writeUInt16LE(4660, 2)` — `4660` is `0x1234`. Little-endian puts the small end first: boxes `2,3` hold `34 12`, and it returns `4`.
4. `writeUInt16BE(4660, 4)` — same number, big-endian: boxes `4,5` hold `12 34`, returning `6`. Same value, opposite box order. That pair of lines *is* endianness, visible.

Now read everything back with the matching readers:

```ts
console.log(b.readUInt8(0)); // prints: 255
console.log(b.readInt8(1)); // prints: -1
console.log(b.readUInt16LE(2)); // prints: 4660
console.log(b.readUInt16BE(4)); // prints: 4660
console.log(b.readInt32LE(6)); // prints: -2
console.log(b.readUInt32LE(6)); // prints: 4294967294
console.log(b.readFloatLE(10)); // prints: 1.5
console.log(b.readDoubleBE(14)); // prints: 2.5
console.log(b.readUIntLE(22, 3)); // prints: 11259375
console.log(b.readIntBE(25, 2)); // prints: -2
console.log(b.readBigInt64LE(27)); // prints: -2
console.log(b.readBigUInt64BE(35)); // prints: 1234567890123
```

Study lines `5` and `6` together: the same four boxes, read as signed gives `-2`, read as unsigned gives `4294967294`. Neither reading is "wrong" — they are two interpretations of the same bits. **Choosing the reader is choosing the meaning.** When a format spec says "signed 32-bit, little-endian", your job is to write exactly `readInt32LE`. Guessing the flavour produces plausible-looking incorrect numbers, which is the most damaging kind of bug: silent and confident.

The variable-width family (`writeUIntLE(value, offset, byteLength)` and its three siblings, readers `readUIntLE(offset, byteLength)` and siblings) covers widths from `1` to `6` bytes that you name yourself. A `byteLength` outside `1`–`6` is a catchable error. Use it when a format uses odd widths like 3-byte numbers (`11259375` above, written in 3 boxes).

### Ranges and offsets: the guardrails

Numeric writers and readers are strict where single-box writes were silent:

- A **value out of range** for its kind (for example `300` into a `UInt8`, or `-1` into a `UInt16`) raises a catchable error. Fractional values are cut toward zero first, then range-checked.
- An **offset out of range** — negative, `NaN`, or so near the end that the field would spill past the last box — raises a catchable error. Offsets truncate toward zero like everywhere else.
- Reader offsets default to `0`, so `b.readUInt16LE()` reads the first two boxes.

In a `"native"` package, the BigInt readers return exact 64-bit integers and `readUInt8` returns an exact byte type; in a `"typescript"` package everything is an ordinary `number`, as in the examples above. You rarely need to think about this unless you mix `std/data` with exact-width native code.

Common pitfall: writing fields at hand-counted offsets and drifting by one. The return value exists precisely to prevent this: each writer hands you the next free offset. Chain them — `let at = b.writeUInt8(x, 0); at = b.writeUInt16LE(y, at);` — and let the methods keep count for you.

## One combined example: transform everything

The whole chapter in one program. Predict before you peek.

```ts
import console from "std/console";
import { Buffer } from "std/data";

const bytes = Buffer.from("hello");
const view = bytes.slice(1, 3);
view[0] = 72;
console.log(bytes.toString()); // prints: hHllo
console.log(Buffer.concat([Buffer.from("ab"), Buffer.from("cd")]).toString()); // prints: abcd

const stamp = Buffer.alloc(5);
stamp.fill(65);
stamp.fill("xy", 1, 3);
console.log(stamp.toString()); // prints: AxxyA

const target = Buffer.alloc(3);
const copied = Buffer.from("zzhello").copy(target, 0, 1, 4);
console.log(copied); // prints: 3
console.log(target.toString()); // prints: zel

console.log(Buffer.from("abc").equals(Buffer.from("abc"))); // prints: true
console.log(Buffer.from("ab").compare(Buffer.from("abc"))); // prints: -1

const rec = Buffer.alloc(6);
let at = rec.writeUInt16LE(4660, 0);
at = rec.writeUInt32BE(7, at);
console.log(at); // prints: 6
console.log(rec.readUInt16LE(0)); // prints: 4660
console.log(rec.readUInt32BE(2)); // prints: 7
console.log(rec.toString("hex")); // prints: 341200000007
```

## Common pitfalls

1. **Views share boxes.** `slice` and `subarray` are windows, not photocopies. Photocopy with `Buffer.from(b)` first if you need independence.
2. **End positions are exclusive.** `slice(1, 4)` covers positions `1, 2, 3` — three boxes, not four. Most off-by-one bugs live here.
3. **`copy`'s third argument is a position, not a count.** `copy(t, 0, 1, 4)` copies 3 bytes.
4. **`write` parameter order is (text, offset, length, encoding).** Swapping offset and length silently writes the wrong amount at the wrong place.
5. **Empty `fill` patterns error.** An empty string or Buffer pattern has nothing to repeat.
6. **`swap` demands an exact multiple.** Odd lengths error instead of guessing.
7. **The reader chooses the meaning.** Same bytes, signed versus unsigned or LE versus BE, give different numbers. Match the format spec exactly.
8. **`concat` with `totalLength` truncates or zero-pads.** Omit it unless exact size is the requirement.
9. **`length` arguments to the variable-width numeric family must be `1` to `6`.**

## One normalisation idea everywhere

Notice how the same small rule kept reappearing: truncate fractions toward zero, count negatives from the end, clamp into range, treat `NaN` as "use the default". That single idea drives slice bounds, search offsets, fill ranges, and copy ranges alike. When you learn a new Buffer method, you already know its range rules. That uniformity is deliberate design, and it is why Buffer code stays short once the idea clicks.

## How numeric writes and joins work

Underneath, a numeric write validates the value (`checkedInteger`: truncate, then range-check) and the placement (`checkedOffset`: truncate, then prove the whole field fits), then stores the value's bit pattern byte by byte — little-endian walks the shifts upward, big-endian downward. Floats and doubles are stored by copying their IEEE-754 bit patterns (the standard binary layout for fractional numbers) through the integer paths, so `writeFloatLE(1.5)` stores the four bytes of the float `1.5`, least significant first. The variable-width writers sensibly refuse widths above 6 because that is what Node's family allows; wider values belong to the fixed 8-byte kinds.

One more depth note: `copy` stages overlapping self-copies through a temporary string, so `b.copy(b, 1, 0, 4)` cannot smear. And `Buffer.concat` without `totalLength` pre-sizes its result to the summed length before copying, so joining is a single allocation rather than repeated growth.

## Recap

1. `slice(start, end?)` and `subarray(start?, end?)` cut **views** over shared boxes. Ranges: start inclusive, end exclusive, negatives from the end, fractions truncate, everything clamps.
2. `Buffer.concat(list, totalLength?)` joins Buffers into a fresh one; `totalLength` truncates or zero-pads.
3. `fill` stamps a repeating pattern in place and returns the receiver. Empty patterns error.
4. `write(text, offset?, length?, encoding?)` pours text into a range and returns bytes written. Bad offsets error.
5. `copy(target, targetStart?, srcStart?, srcEnd?)` moves bytes physically, returns the count, never modifies the source, and handles overlap safely.
6. `swap16/32/64` reverse each group in place; lengths must be exact multiples.
7. `equals` and `==` compare contents. `compare` gives lexicographic `-1/0/1` ordering, shorter prefix first.
8. The numeric family reads and writes whole numbers across 1, 2, 4, or 8 boxes (or your chosen 1–6) in little- or big-endian order. Writers return the next offset; out-of-range values and offsets error. The reader you pick decides the meaning of the bytes.

## Next step

Buffers are your workbench. But many programs need the opposite: a finished packet of bytes that nobody may change afterwards, handed around whole. That is a Blob — and with a name and a date, a File. In [Blob and File](./04-blob-and-file.md) one will seal bytes into a parcel, read the parcel back as text or bytes, and learn the one synchronous-stream behaviour that must not be assumed from web streaming.
