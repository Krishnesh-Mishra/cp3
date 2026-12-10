---
title: "Creating a buffer"
---
In the [introduction](./index.md) you learned that a byte is one box holding a number from `0` to `255`, and a Buffer is a changeable row of those boxes. Now comes the practical question: **how do the boxes get filled in the first place?**

That is what this chapter teaches. There are four everyday ways to create a Buffer. Each way is presented in order, from the most common form to the most exact.

## What you already need

Every example in this chapter starts with the same two import lines:

```ts
import console from "std/console";
import { Buffer } from "std/data";
```

The first line lets you print with `console.log(...)`. The second line brings in the name `Buffer`. Without the second line, the name `Buffer` means nothing to your program. In other words, the import is how you ask `std/data` to hand you the tool.

## Way 1: `Buffer.from(text)` — bytes from text

**Why this exists.** Most of the time, you start with ordinary text and you need its bytes. For example, a network message begins life as a sentence in your code, and must travel as bytes. `Buffer.from(text)` is the bridge from text to bytes.

**How it works, step by step.** When you write `Buffer.from("hi")`, CP3 takes the text `"hi"`, finds the UTF-8 bytes for each letter, and puts one byte in each box:

1. The letter `h` becomes byte value `104`.
2. The letter `i` becomes byte value `105`.
3. Your Buffer is now `[104, 105]`, written in order.

A quick word on **UTF-8**. UTF-8 is the standard code that turns text into bytes. Simple letters like `h` take one byte each. Letters with accents, like `é`, take two bytes each, because one byte in the range `0` to `255` is not enough to name every character humans use. So the byte count of text is often larger than the letter count. Keep that in your head; it explains several surprises later.

### The optional second argument: an encoding

An **encoding** is a rule for turning text into bytes, or bytes back into text. UTF-8 is the default rule, so `Buffer.from("hi")` and `Buffer.from("hi", "utf8")` mean the same thing.

This chapter uses only the default. The full list of encodings — `hex`, `base64`, `base64url`, `ascii`, `latin1`, `binary`, `utf16le`, `ucs2` — is the whole subject of [Encoding and conversion](./05-encoding-and-conversion.md). For now, just know that the second argument exists and that a wrong spelling of an encoding name written directly in your code is caught by the compiler before your program even runs.

## Way 2: `Buffer.from([72, 105])` — bytes from a list of numbers

**Why this exists.** Sometimes you do not have text. You have raw numbers, perhaps read from a machine or built one by one. You want each number to become one byte box.

**How it works.** Pass a list of numbers, and each number fills one box:

```ts
import console from "std/console";
import { Buffer } from "std/data";

const pair = Buffer.from([72, 105]);
console.log(pair.toString()); // prints: Hi
console.log(pair.length); // prints: 2
console.log(pair[0]); // prints: 72
console.log(pair[1]); // prints: 105
```

Read it line by line:

1. `[72, 105]` is a list with two numbers.
2. `Buffer.from` puts `72` in box zero and `105` in box one. Boxes are counted starting at `0`, so the first box is `pair[0]`, not `pair[1]`. This counting-from-zero rule applies everywhere in this course.
3. The bytes `72` and `105` are the letter codes for `H` and `i`, so turning the Buffer back into text prints `Hi`.

**The exact fitting rule.** A box can only hold `0` to `255`. What happens if your number does not fit? CP3 follows the Node rule, which is also the rule your earlier reading described: the number is first cut down to a whole number (any part after the decimal point is thrown away, toward zero), and then only the lowest 8 bits are kept. In plain words, the number wraps around, like an odometer rolling past its highest reading.

```ts
const wrapped = Buffer.from([256, -1, 65.9]);
console.log(wrapped[0]); // prints: 0
console.log(wrapped[1]); // prints: 255
console.log(wrapped[2]); // prints: 65
```

1. `256` does not fit in one box, so it wraps to `0`.
2. `-1` wraps to `255`, the largest value a byte can hold.
3. `65.9` is cut down to `65` before it is stored. The `.9` is discarded, not rounded up.

Common pitfall: expecting `Buffer.from([300])` to store `300` somewhere. There is nowhere to store it. A byte box physically cannot hold `300`. It wraps to `44`. If you need numbers bigger than `255`, you must spread one number across several boxes. Spreading one number across several boxes is taught in [Transforming buffers](./03-transforming-buffers.md).

## Way 3: `Buffer.from(otherBuffer)` — a true photocopy

**Why this exists.** Sometimes you have a Buffer and you want a second, independent Buffer with the same bytes. Perhaps one will change one and must not disturb the other.

**How it works.** `Buffer.from(someBuffer)` copies every byte into brand-new boxes:

```ts
import console from "std/console";
import { Buffer } from "std/data";

const source = Buffer.from("hello");
const copy = Buffer.from(source);
source[0] = 72; // change the first box of the source: 'h' becomes 'H'
console.log(source.toString()); // prints: Hello
console.log(copy.toString()); // prints: hello
```

Step by step:

1. `source` holds the bytes of `"hello"`.
2. `copy` is a fresh row of boxes with the same five numbers written in.
3. We change `source[0]` from `104` (`h`) to `72` (`H`).
4. `source` now reads `Hello`, but `copy` still reads `hello`. The change did not leak across, because the two Buffers own separate boxes.

**Contrast this with plain assignment**, which does not copy at all:

```ts
const alias = source;
alias[1] = 65; // 'e' becomes 'A', through the alias
console.log(source.toString()); // prints: Halllo
```

One caution applies. CP3 compares two Buffers with `==` by their **contents** — the numbers inside — not by which row of boxes they are. Two different copies with equal bytes therefore compare equal, just as two unrelated names for one row do. Buffer equality concerns contents, not identity. Comparisons are treated in [Transforming buffers](./03-transforming-buffers.md). For this chapter, the relevant distinction is physical:

- `const alias = source;` — one row of boxes, two names. In other words, aliasing.
- `const copy = Buffer.from(source);` — two rows of boxes, two names. In other words, copying.

Common pitfall: assuming `Buffer.from(source)` is a shortcut name for the same thing. It is not. It is a photocopy. If you want a shortcut, use plain assignment. If you want independence, use `Buffer.from`.

## Way 4: `Buffer.from(blob)` — unsealing a Blob into bytes

**Why this exists.** A Blob is a sealed packet of bytes (you met it in the introduction, and one will build one in [Blob and File](./04-blob-and-file.md)). When you finally need changeable bytes from a sealed packet, you unseal it with this form.

**How it works.** `Buffer.from(aBlob)` copies the Blob's bytes into a fresh Buffer. The same works for a `File`, because a File is a kind of Blob. This chapter does not teach you to build Blobs yet, so here is the smallest honest taste, using a Blob made from plain text:

```ts
import console from "std/console";
import { Buffer, Blob } from "std/data";

const parcel = new Blob(["packed bytes"]);
const opened = Buffer.from(parcel);
console.log(opened.toString()); // prints: packed bytes
console.log(opened.length); // prints: 13
```

The Blob itself does not change. `opened` is a new, changeable Buffer holding a copy of the same 13 bytes. From here on, you may rewrite `opened` freely, safely sealed parcel untouched.

**What `Buffer.from` refuses.** `Buffer.from` accepts exactly these kinds of input: a string, a Buffer, a list of numbers, a Blob, or a File. It does **not** accept a typed array (a fixed-width numeric array from the typed-array family). If you hand one in, the compiler reports a type mismatch explaining what it expected. That is a deliberate boundary in CP3, not an oversight. If you have numbers in a typed array and need them as bytes, first turn them into a plain list of numbers, then use the list form above.

## Way 5: empty space with `Buffer.alloc(size)` and `Buffer.allocUnsafe(size)`

**Why this exists.** Sometimes you know how much room you need before you know what will fill it. You want a row of empty boxes of a chosen length, ready to fill later.

**How it works.** Pass the number of boxes you want:

```ts
import console from "std/console";
import { Buffer } from "std/data";

const blank = Buffer.alloc(4);
console.log(blank.length); // prints: 4
console.log(blank[0]); // prints: 0
console.log(blank.toString("hex")); // prints: 00000000
```

Two facts should be noted:

1. `alloc` fills every box with `0`. The hex view `00000000` proves it: four zero boxes.
2. `allocUnsafe` sounds dangerous, and in Node (the JavaScript runtime CP3's Buffer closely follows) it really can hand you memory containing leftover junk from earlier work. **In CP3 it does not.** CP3's `allocUnsafe` also zero-fills, exactly like `alloc`. The name differs, the behaviour is the same, and that is a deliberate safety choice in CP3. No uninitialised bytes are ever exposed.

**Size rules, stated plainly.** The size must be a whole number, zero or more, and no larger than `2147483647` (about two billion boxes — far more than any normal program needs). What happens with bad sizes:

- A negative size written directly in your code, such as `Buffer.alloc(-1)`, is rejected by the compiler before the program runs.
- A size that only turns out bad while the program runs — a fraction, a negative value computed from input, or a number beyond the cap — stops the program with a catchable error. A **catchable error** means an error your code can handle with a `try` / `catch` block, the way you would handle a locked door with a key you already hold. Later chapters show the same pattern for bad encodings and bad offsets.

Common pitfall: treating `alloc` size as a text length. It is a byte count. `Buffer.alloc(2)` always gives you two boxes, even if you planned to store text that needs more boxes per letter. When in doubt, measure with `Buffer.byteLength`, which is next.

## Two helper questions: `Buffer.byteLength` and `Buffer.isBuffer`

Before you create anything, you often need to ask two questions. These are called **statics** — helpers that belong to the `Buffer` name itself, rather than to one particular Buffer.

### `Buffer.byteLength(x)` — how many boxes will this need?

`Buffer.byteLength` answers: **if I made bytes from this, how many boxes would it take?** It accepts a string, or a string plus an encoding, or a Buffer (for a Buffer it simply reports that Buffer's length).

```ts
import console from "std/console";
import { Buffer } from "std/data";

console.log(Buffer.byteLength("hello")); // prints: 5
console.log(Buffer.byteLength("héllo")); // prints: 6
console.log(Buffer.byteLength("abc", "utf16le")); // prints: 6
console.log(Buffer.byteLength(Buffer.from("hello"))); // prints: 5
```

Consider the results:

1. `"hello"` is five letters, one byte each, so the answer is `5`.
2. `"héllo"` is also five letters, but `é` needs two UTF-8 bytes, so the answer is `6`. This is exactly the UTF-8 fact from Way 1, now measurable.
3. `"abc"` in UTF-16LE (a text code where every simple letter takes two bytes) needs `6` boxes. The second argument, `"utf16le"`, chooses the measuring rule. One will learn UTF-16LE properly in [Encoding and conversion](./05-encoding-and-conversion.md).
4. For a Buffer input, the answer is just its current length.

In other words, `byteLength` lets you reserve exactly the right amount of space with `alloc`, instead of guessing.

### `Buffer.isBuffer(x)` and `Buffer.isEncoding(name)` — yes-or-no checks

- `Buffer.isBuffer(value)` answers `true` only when the value really is a Buffer, and `false` for everything else, including strings and numbers.
- `Buffer.isEncoding(name)` answers `true` only for the encoding names CP3 supports: `"utf8"`, `"utf-8"`, `"ascii"`, `"latin1"`, `"binary"`, `"base64"`, `"base64url"`, `"base64Url"`, `"hex"`, `"utf16le"`, `"utf-16le"`, and `"ucs2"`.

```ts
const buf = Buffer.from("x");
console.log(Buffer.isBuffer(buf)); // prints: true
console.log(Buffer.isBuffer("x")); // prints: false
console.log(Buffer.isBuffer(42)); // prints: false
console.log(Buffer.isEncoding("utf16le")); // prints: true
console.log(Buffer.isEncoding("bogus")); // prints: false
```

**When to use these.** Use `isBuffer` at a boundary where values of many kinds arrive and you must sort out which ones are Buffers before treating them as Buffers. Use `isEncoding` before passing an encoding name that arrived from outside your program, so you can reject nonsense politely instead of crashing mid-conversion. Guessing, by contrast, is how programs fail at 2 a.m.

## One combined example: all five ways together

Everything in this chapter in a single program. Read it top to bottom, then cover the expected-output comments with your hand and predict each line before you peek.

```ts
import console from "std/console";
import { Buffer, Blob } from "std/data";

const fromText = Buffer.from("Hi");
console.log(fromText.toString()); // prints: Hi
console.log(fromText.length); // prints: 2

const fromList = Buffer.from([72, 105]);
console.log(fromList.toString()); // prints: Hi

const source = Buffer.from("hello");
const copy = Buffer.from(source);
source[0] = 72;
console.log(source.toString()); // prints: Hello
console.log(copy.toString()); // prints: hello

const parcel = new Blob(["sealed"]);
const opened = Buffer.from(parcel);
console.log(opened.toString()); // prints: sealed

const blank = Buffer.alloc(3);
blank[0] = 65;
blank[1] = 66;
blank[2] = 67;
console.log(blank.toString()); // prints: ABC

console.log(Buffer.byteLength("héllo")); // prints: 6
console.log(Buffer.isBuffer(blank)); // prints: true
console.log(Buffer.isEncoding("hex")); // prints: true
```

Notice the pattern: no matter which door you entered by — text, list, copy, parcel, or empty space — you end up holding the same kind of thing, a row of byte boxes. That uniformity is the whole point. Downstream code never needs to ask how a Buffer was born.

## Edge cases, collected

1. **Empty text and empty lists are accepted.** `Buffer.from("")` and `Buffer.from([])` each give you a Buffer with `0` boxes. This is not an error.
2. **Out-of-range list numbers wrap**, as shown in Way 2. `256` becomes `0`, `-1` becomes `255`.
3. **A `NaN` in a number list becomes `0`.** `NaN` means "not a number" — the special value a computation produces when it has no sensible numeric answer, such as `0 / 0`. Since `NaN` is not a byte value, CP3 stores `0` instead of guessing.
4. **Bad alloc sizes fail safely.** Negative literals are caught by the compiler. Fractional, negative-at-runtime, or over-cap sizes raise a catchable error.
5. **A typed array is refused** by `Buffer.from`. Use a plain number list instead.

## How creation works

A Buffer in CP3 is a shared owner of bytes plus a window (an offset and a length) into them. When you write `const alias = source;`, both names point at the same owner and the same window, which is why every change shows through both names.

When you write `Buffer.from(source)`, CP3 copies the bytes into a fresh owner. That is the entire difference between aliasing and copying, physically. There is no hidden second copy, and there is no lazy trick where the copy secretly still shares boxes. A photocopy is a photocopy.

`alloc` and `allocUnsafe` both allocate a fresh owner full of zero boxes in CP3. The "unsafe" name is kept for compatibility with Node-shaped code, but the danger it advertises in Node does not exist here.

## Memory reuse and count widths

Two implementation facts complete the picture.

First, CP3 buffers are built on a pooled byte-block allocator: freed byte storage is cached per thread and reused for same-size allocations. This is invisible in your programs — it only means creation and destruction in tight loops reuse memory instead of asking the operating system every time. You never call it, configure it, or observe it directly.

Second, the size helpers (`length`, `byteLength`) speak the project's **count width**: in a `"typescript"` package that width is the familiar `number`; in a `"native"` package it is an exact unsigned integer width (`usize`), so counts never pass through floating point. The practical consequence for you is only this: lengths are always whole numbers, and you should never need to round them yourself.

## Recap

1. `Buffer.from(text)` — UTF-8 bytes from text; an optional second encoding argument exists.
2. `Buffer.from([numbers])` — one byte per number, wrapping into the range `0` to `255`.
3. `Buffer.from(buffer)` — a true copy. Plain assignment aliases instead.
4. `Buffer.from(blob)` — copies a Blob's or File's bytes into a fresh Buffer.
5. `Buffer.alloc(size)` / `Buffer.allocUnsafe(size)` — empty zero-filled space; both are safe and zeroed in CP3.
6. `Buffer.byteLength(x)` measures boxes needed. `Buffer.isBuffer(x)` and `Buffer.isEncoding(name)` answer yes-or-no checks.

## Next step

You can create Buffers, but a row of boxes is only useful if you can look into it and change individual boxes. In [Reading and writing bytes](./02-reading-and-writing-bytes.md) one will learn `length`, single-box reading and writing with `buf[i]`, what happens at the edges of the row, and how to search for bytes inside a Buffer.
