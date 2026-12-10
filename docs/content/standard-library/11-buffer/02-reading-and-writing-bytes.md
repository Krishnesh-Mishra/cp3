---
title: "Reading and writing bytes"
---
You can now create a Buffer four ways, from the previous chapter, [Creating a buffer](./01-creating-a-buffer.md). A Buffer you cannot look into is just a sealed mystery, so this chapter teaches the daily skills: how many boxes there are, how to read one box, how to change one box, how to list every box, and how to search for bytes inside the row.

## First, a picture to keep in your head

Imagine this row of boxes, made by `Buffer.from("ABC")`:

| Box position | 0 | 1 | 2 |
| --- | --- | --- | --- |
| Byte value inside | `65` | `66` | `67` |
| As a letter | `A` | `B` | `C` |

Three ideas are packed into that small table:

1. **Positions start at `0`.** The first box is position `0`. Programmers call this **indexing**, meaning "reaching a box by its position number". The position number is called the **index**.
2. **The byte value and the letter are two views of the same box.** Box `0` holds the number `65`, which is also the code for the letter `A`. Reading the box as a number gives you `65`. Reading the whole row as text gives you `A`.
3. **Length is the count of boxes.** This Buffer has `3` boxes, so its length is `3`, and its valid positions are exactly `0`, `1`, and `2`.

Every operation in this chapter is one of these questions: *how many boxes?*, *what number is in box N?*, *put a new number in box N*, or *find a pattern among the boxes*.

## `length` — how many boxes are there?

`buf.length` (a property, so no parentheses) reports the number of byte boxes. It is a byte count, never a letter count.

```ts
import console from "std/console";
import { Buffer } from "std/data";

console.log(Buffer.from("hello").length); // prints: 5
console.log(Buffer.from("héllo").length); // prints: 6
console.log(Buffer.from("héllo").toString().length); // prints: 5
```

Why the surprise on the second line? The text `"héllo"` has five letters, but the letter `é` needs two UTF-8 bytes, so the Buffer has six boxes. The third line converts the Buffer back to text first, and the text `"héllo"` has five letters, so that length is `5`. Same content, two different questions: *how many bytes?* versus *how many letters?*

Common pitfall: using a Buffer's `length` as if it were a text length, then wondering why the numbers disagree on accented text. Decide which question you are asking — bytes or letters — and use the matching length.

`length` is read-only. You cannot assign to it to grow or shrink a Buffer. If you need a different size, create a new Buffer with `Buffer.alloc`, `Buffer.concat`, or one of the other creation tools from the previous chapter.

## Reading one box: `buf[i]`

To read the number inside box `i`, write `buf[i]`:

```ts
import console from "std/console";
import { Buffer } from "std/data";

const b = Buffer.from("ABC");
console.log(b[0]); // prints: 65
console.log(b[1]); // prints: 66
console.log(b[2]); // prints: 67

let i = 1;
console.log(b[i]); // prints: 66
b[i] = 120; // put 120 ('x') into box 1
console.log(b.toString()); // prints: AxC
console.log(b[i]); // prints: 120
```

Step by step through the changing part:

1. `let i = 1;` makes a variable holding the position `1`. A **variable** is a named box in your program that holds a value you can change. The word `let` announces "this name may change later".
2. `b[i]` reads whichever box position `i` currently names. Change `i` and the same code reads a different box. This is why loops that walk a Buffer work: the loop variable steps `0, 1, 2, ...` and `b[i]` follows it.
3. `b[i] = 120;` writes the number `120` into box `1`. The letter `B` (`66`) is replaced by `x` (`120`).
4. `b.toString()` shows the whole row as text again: `AxC`.

In other words, reading is "look into box i", and writing is "replace the number in box i". There is no insert or delete operation for a single middle box — a Buffer is a fixed row. To change the shape of the row, you build a new Buffer, which is the next chapter's subject.

### What happens at the edges of the row?

Edge positions require care, so the following rules should be applied consistently. First, **fractional positions are cut down toward zero, not rounded**: `b[1.9]` reads box `1`, exactly like `b[1]`.

Second, **reading outside the row gives `NaN`**. `NaN` means "not a number", the special value that says "there is no sensible numeric answer here". It is what CP3 gives you because Buffer reads are typed as `number`, and a number type has no room for a polite "nothing". (Node, the JavaScript runtime CP3 follows, gives `undefined` here instead. CP3 gives `NaN`. Remember which world you are in.)

```ts
const b = Buffer.from("ABC");
console.log(b[5]); // prints: NaN
console.log(b[-1]); // prints: NaN
console.log(b[1.9]); // prints: 66
```

1. Position `5` does not exist — valid positions are `0`, `1`, `2` — so the read is `NaN`.
2. Negative positions do not count from the end for single-box reads. `b[-1]` is also `NaN`. (Counting from the end *does* exist, but for ranges in `slice`, `subarray`, and search offsets, in the next chapter. Do not mix the two rules.)
3. `1.9` is cut down to `1`, so you read box `1`, the value `66`.

Third, **writing outside the row is silently ignored**:

```ts
b[9] = 65; // box 9 does not exist: nothing happens, no error
console.log(b.toString()); // prints: ABC
b[-1] = 65; // also ignored
console.log(b.toString()); // prints: ABC
```

No error, no crash, no change. This silence is convenient and dangerous in equal measure. It is convenient because stray writes cannot corrupt memory. It is dangerous because an error in position arithmetic fails silently instead of being reported. The defence is direct: when a write "should have worked but the text did not change", check that your position was really inside `0` to `length - 1`.

Fourth, **written values are cut down to one byte**, by the same wrapping rule you met in the previous chapter: the value is cut to a whole number toward zero, then only the lowest 8 bits are kept. Writing `321` stores `65`, because `321` wraps around past `255` and lands on `65`. Writing `65.9` stores `65`.

Common pitfall: reading past the end and testing the result against a byte value, expecting `undefined` the way Node code does. In CP3 the out-of-range read is `NaN`, so comparisons like `b[i] === 65` are simply `false` out there — plan your checks around `length`, not around hoping for a sentinel.

## Listing every box: `values()`, `keys()`, and `entries()`

Sometimes you do not want one box. You want the whole row, as ordinary lists you can loop over, count, or pass around. Three helpers give you three list shapes:

- `buf.values()` — a list of the byte values, in order. For `"ABC"`, that is `[65, 66, 67]`.
- `buf.keys()` — a list of the positions, in order. For any three-box Buffer, that is `[0, 1, 2]`.
- `buf.entries()` — a list of pairs, each pair being `[position, byteValue]`. For `"ABC"`, that is `[[0, 65], [1, 66], [2, 67]]`.

A **pair** here is just a two-item list: first the position, then the value at that position. When you loop over entries, you unpack each pair into two variables.

```ts
import console from "std/console";
import { Buffer } from "std/data";

const b = Buffer.from("AB");
console.log(b.values().join(",")); // prints: 65,66
console.log(b.keys().join(",")); // prints: 0,1
console.log(b.entries().length); // prints: 2

for (const v of b.values()) {
  console.log(v); // prints: 65, then 66
}

for (const [pos, v] of b.entries()) {
  console.log(pos + ":" + v); // prints: 0:65, then 1:66
}
```

Why three helpers instead of one? Because they answer three different needs. Use `values()` when you only care about the bytes. Use `keys()` when you need pure positions, for example to build a reverse lookup. Use `entries()` when you need both at once, which is the common case when walking a Buffer and reporting where each byte lives.

Two honest warnings about these lists:

1. They are **snapshots** — a fresh list built at the moment you call. Later changes to the Buffer do not rewrite a list you already took. That is usually what you want in a loop, and it is also why "mutation during iteration" is safe here as long as you walk the snapshot list, not the live Buffer. More on that in the pitfalls below.
2. They are ordinary arrays, so all your normal array skills apply: `.length`, `.join(",")`, indexing, and `for...of` loops. Nothing new to learn.

## Turning the whole row into text: `toString()`

`buf.toString()` decodes the bytes as UTF-8 text. When the bytes really are UTF-8 text, this is exactly right. When they are arbitrary binary bytes, the result is a string holding byte values that are not valid text at all. That string may survive inside CP3 as raw bytes, but the moment anything displays it, stores it as text, or re-interprets it as UTF-8 text, the invalid sequences are substituted or dropped and the original numbers are effectively lost. Treating arbitrary bytes as text is therefore **lossy**: the meaning does not survive the conversion, even if the bytes happen to remain inside the program.

```ts
const raw = Buffer.from([255, 254, 65]);
console.log(raw.toString("hex")); // prints: fffe41
console.log(raw[0]); // prints: 255
console.log(raw[1]); // prints: 254
```

The safe habit is the first line: render suspicious bytes as **hex** (base-16 digits, two per byte) when you need to look at them or send them somewhere. Hex shows you the exact bytes, reversibly, in text that every tool can carry without interpreting it. The last two lines make the central point: the numbers `255` and `254` are still perfectly available *as bytes* in the Buffer. It is only the text interpretation that is untrustworthy for them. Keep raw bytes in Buffers, and use hex or base64 when they must travel as text.

The full encoding story — hex, base64, ascii, latin1, utf16le, and when each one is reversible — is [Encoding and conversion](./05-encoding-and-conversion.md). For this chapter, keep one rule: **if the bytes might not be text, look at them in hex.**

## Searching for bytes: `includes`, `indexOf`, and `lastIndexOf`

Often you need the opposite of indexing: you know what you are looking for, and you want to know *where* it is. Three search helpers answer this. Each accepts three kinds of needle — the thing you search for:

- a **number**, meaning a single byte value (for example `111`, the code for `o`),
- a **string**, meaning text to encode first (with an optional encoding argument), or
- a **Buffer**, meaning an exact byte sequence to match.

Each also accepts an optional **byte offset**: the position where the search should start. A negative offset counts back from the end of the Buffer, and out-of-range offsets clamp to the edges. The exact clamping behaviour is defined below.

| Helper | Question it answers | Answer when absent |
| --- | --- | --- |
| `buf.includes(needle, byteOffset?, encoding?)` | "Is the needle in here at or after the offset?" | `false` |
| `buf.indexOf(needle, byteOffset?, encoding?)` | "At which position does the needle first occur?" | `-1` |
| `buf.lastIndexOf(needle, byteOffset?, encoding?)` | "At which position does the needle last occur (not starting after the offset)?" | `-1` |

Now the worked example, line by line:

```ts
import console from "std/console";
import { Buffer } from "std/data";

const b = Buffer.from("hello world hello");
console.log(b.includes("world")); // prints: true
console.log(b.includes(111)); // prints: true
console.log(b.includes(Buffer.from("hello"), 1)); // prints: true
console.log(b.includes("z")); // prints: false
console.log(b.indexOf("hello")); // prints: 0
console.log(b.indexOf("hello", 1)); // prints: 12
console.log(b.lastIndexOf("hello")); // prints: 12
console.log(b.lastIndexOf(108)); // prints: 15
console.log(b.indexOf("z")); // prints: -1
console.log(b.indexOf("o", -1)); // prints: 16
```

Consider the positions in `"hello world hello"`. The text has length `17`, so positions run `0` to `16`: `hello` occupies `0`–`4`, a space at `5`, `world` at `6`–`10`, a space at `11`, and the second `hello` at `12`–`16`.

1. `b.includes("world")` — is the text `world` there? Yes, starting at position `6`. Answer `true`.
2. `b.includes(111)` — is the single byte `111` (the letter `o`) there? Yes. Answer `true`.
3. `b.includes(Buffer.from("hello"), 1)` — starting the search at position `1`, is the byte sequence for `hello` there? The first `hello` starts at `0`, which is before the start position, so it does not count; the second `hello` at `12` does. Answer `true`.
4. `b.includes("z")` — no `z` anywhere. Answer `false`.
5. `b.indexOf("hello")` — the first occurrence starts at position `0`.
6. `b.indexOf("hello", 1)` — searching from position `1` onward, the first match is the second `hello` at `12`.
7. `b.lastIndexOf("hello")` — with no offset, search backward from the end: the last match also starts at `12`.
8. `b.lastIndexOf(108)` — byte `108` is `l`. The last `l` in `hello` (second copy) sits at position `15`. Answer `15`.
9. `b.indexOf("z")` — absent, so the answer is `-1`. By convention, `-1` means "not found" for position answers, because real positions are never negative.
10. `b.indexOf("o", -1)` — the offset `-1` counts one back from the end, landing on position `16`. A forward search **includes** its starting position, and position `16` is itself the letter `o`, so the answer is `16`.

That last line teaches the rule that prevents most search mistakes, so say it plainly:

- `indexOf` searches **forward from the offset, including the offset position**, to the end.
- `lastIndexOf` searches **backward from the offset (or from the end, when no offset is given), including the offset position**, down to the start. A match may begin no later than the offset.

In other words, **offsets are inclusive start lines, not "skip past" markers.** When in doubt, count the positions on paper, exactly as we just did, or print one test line and watch what CP3 answers. Recounting on paper is not a weakness; it is the skill.

Negative offsets clamp. An offset more negative than the length lands at position `0`. An offset beyond the end lands at the end, where a forward search finds nothing (except an empty needle, which matches at the start position by convention).

**When to use which.** Use `includes` when you only need yes-or-no. Use `indexOf` when you need the position to then read or cut from there. Use `lastIndexOf` when order matters and you want the final occurrence, for example finding the last separator in a message.

## One combined example: read, change, list, search

Everything from this chapter in one program. Predict each printed line before reading its comment.

```ts
import console from "std/console";
import { Buffer } from "std/data";

const b = Buffer.from("ABC");
console.log(b.length); // prints: 3
console.log(b[0]); // prints: 65
b[1] = 120;
console.log(b.toString()); // prints: AxC
console.log(b.values().join(",")); // prints: 65,120,67
console.log(b.keys().join(",")); // prints: 0,1,2
console.log(b.entries().length); // prints: 3
console.log(b.includes(120)); // prints: true
console.log(b.indexOf("C")); // prints: 2
console.log(b.lastIndexOf(65)); // prints: 0
console.log(b.indexOf("z")); // prints: -1
console.log(b[9]); // prints: NaN
b[9] = 65; // ignored: position 9 does not exist
console.log(b.toString()); // prints: AxC
console.log(b.toString("hex")); // prints: 417843
```

Notice the last four lines tell the whole edge story in miniature: a missing search answers `-1`, an out-of-range read answers `NaN`, an out-of-range write does nothing, and the hex view `417843` proves the bytes underneath are still exactly `65, 120, 67`. (`41` is hex for `65`, `78` is hex for `120`, `43` is hex for `67`.)

## Common pitfalls

1. **Bytes are not letters.** `length` counts boxes. Text length counts letters. Accented text makes them differ.
2. **Out-of-range reads are `NaN`, out-of-range writes are silent.** Both fail quietly. Guard with `length` when correctness matters.
3. **Negative single-box indexes do not wrap.** `b[-1]` is `NaN`, not the last byte. Wrap-around-by-negative exists only for ranges and search offsets.
4. **Fractional indexes truncate toward zero.** `b[1.9]` is `b[1]`. Do not expect rounding.
5. **Mutating while walking a live Buffer is confusing; walking a snapshot is not.** `values()`, `keys()`, and `entries()` return fresh lists. If your loop changes the Buffer, walk the snapshot list you already took, or collect positions first and apply changes after the loop. The snapshot does not change during the loop; the live row does.
6. **UTF-8 decoding of arbitrary bytes is lossy.** Use hex to inspect or transport raw bytes reversibly.

## Why `NaN` and silent writes?

These behaviours are inherited from Node's Buffer, adapted to CP3's type system. In Node, an out-of-range read gives `undefined` because JavaScript has a value for "nothing there". CP3's Buffer read is typed as `number`, which has no "nothing" value, so `NaN` is the honest numeric answer: a number-shaped hole. An out-of-range write is ignored in Node too, and CP3 keeps that rule so Node-shaped code ports without surprising crashes. Silent, yes — but at least now you know it is a *rule*, not a bug, and you can code around it deliberately.

## The window and the shared range rule

Two implementation facts about the row-of-boxes picture.

First, a Buffer is physically a shared owner of bytes plus a window (offset and length) into it. `values()`, `keys()`, and `entries()` materialise that window into fresh arrays at call time — that is why they are snapshots. The window itself, and what `slice` does to it, is the next chapter.

Second, search offsets and slice bounds share one normalisation idea: fractional values truncate toward zero, `NaN` means "the default" (start for a forward search, end for a backward search), negatives count from the end, and everything clamps into the valid range. Once you learn that one idea here, you already understand the range rules in the next chapter. That is not an accident; it is one helper used everywhere in the implementation.

## Recap

1. `buf.length` counts byte boxes, not letters. It cannot be assigned to.
2. `buf[i]` reads a byte as a number. In-range writes replace a box; fractional positions and values truncate toward zero.
3. Out-of-range reads give `NaN`. Out-of-range writes do nothing. Negative single-box indexes do not wrap.
4. `values()`, `keys()`, and `entries()` return snapshot lists of values, positions, and pairs.
5. `toString()` decodes as UTF-8 and is lossy on arbitrary bytes. Use hex for raw bytes.
6. `includes` answers yes-or-no, `indexOf` and `lastIndexOf` answer a position or `-1`. Needles may be a number, a string, or a Buffer. Offsets are inclusive start lines; negatives count from the end and clamp.

## Next step

You can read one box, list all boxes, and find patterns. The remaining daily skill is reshaping the row itself: cutting views, joining buffers, filling and copying ranges, comparing two buffers, and reading whole numbers that live spread across several boxes. That is [Transforming buffers](./03-transforming-buffers.md).
