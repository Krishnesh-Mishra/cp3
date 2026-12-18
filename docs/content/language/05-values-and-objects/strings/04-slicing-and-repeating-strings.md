---
title: Slicing and Repeating Strings
---
## What this lesson covers

Four building operations: cutting a piece out of a string (`slice`, `substring`), repeating text (`repeat`), and padding text out to a width (`padStart`, `padEnd`). All of them return **new** strings; the original never changes.

## The words in plain language

- To **slice** is to cut out the piece from position `start` up to position `end` — *end excluded*. Programmers write this range `[start, end)`.
- **Negative positions count from the end**: `-1` is one byte before the end, so `slice(-3)` gives the last three units.
- Positions in this lesson are **byte positions**, because `slice`/`substring` cut the stored bytes. For English text, bytes and characters coincide; for accented text a cut can land *inside* a multi-byte character and produce invalid bytes (see the warning below). Character-safe cutting means walking with `charAt`/`for...of` instead.

## Cutting pieces: `slice(start?, end?)`

`slice` is forgiving: missing arguments default (start `0`, end "to the end"), negatives count from the end, and out-of-range positions clamp to the edges. If the computed end is not after the start, the result is the empty string.

```ts
import console from "std/console";

const value = "abcdef";
console.log(value.slice(1, 4)); // bcd — positions 1,2,3
console.log(value.slice(2)); // cdef — to the end
console.log(value.slice(-2)); // ef — last two
console.log(value.slice(1, -1)); // bcde — up to one before the end
console.log(value.slice()); // abcdef — everything
console.log(`[${value.slice(4, 2)}]`); // [] — end before start: empty
console.log(value.slice(-99, 99)); // abcdef — clamped to the string
```

## Cutting with swapped ends allowed: `substring(start, end?)`

`substring` differs from `slice` in exactly two ways: negative positions clamp to `0` (they do *not* count from the end), and if `start` ends up larger than `end`, the two are swapped. Its `start` argument is required.

```ts
import console from "std/console";

const value = "abcdef";
console.log(value.substring(4, 1)); // bcd — swapped to (1, 4)
console.log(value.substring(-2, 4)); // abcd — negative clamped to 0
console.log(value.substring(2)); // cdef — end defaults to the end
console.log(value.slice(-2, 4)); // [] — slice does not swap: start past end is empty
```

| | `slice` | `substring` |
| --- | --- | --- |
| Negative position | counts from the end | clamps to `0` |
| `start > end` | empty result | positions swap |
| Arguments | both optional | `start` required, `end` optional |

Rule of thumb: reach for `slice` — its negative counting matches array `slice`. Use `substring` only when you deliberately want the swapping behaviour.

> **Warning — byte cuts can split a character.** `"hé😀".slice(0, 2)` cuts after the *first byte* of `é`, producing invalid UTF-8 bytes. This is by design for byte-protocol work, and a bug factory for display text. If the cut points come from human text positions, cut by code points instead: build the piece with `charAt` in a loop, or iterate with `for...of` and accumulate.

## Repeating: `repeat(count)`

`repeat` returns the string concatenated to itself `count` times. The count is **truncated** to a whole number (fractional parts are dropped), and — unlike JavaScript, which throws — a count of `0`, negative, or `NaN` simply yields the **empty string** in CP3.

```ts
import console from "std/console";

console.log("ab".repeat(3)); // ababab
console.log("ab".repeat(0)); // (empty line)
console.log("x".repeat(2.9)); // xx — truncated to 2
console.log(`[${"x".repeat(-5)}]`); // [] — negative clamps to empty (no throw)
console.log("=".repeat(60).length); // 60 — a separator line, the classic use
```

> **Common pitfall:** `repeat` with a huge or attacker-controlled count requests a huge allocation. Validate counts that come from outside input before repeating.

## Padding to a width: `padStart(targetLength, fill?)` and `padEnd(targetLength, fill?)`

`padStart` adds filler at the **front** until the string reaches `targetLength`; `padEnd` adds it at the back. The default filler is a single space. If the string is already at least `targetLength` long, or the filler is empty, the string is returned unchanged. The length unit here is the stored **byte length**, and a multi-byte filler is added whole then trimmed byte-wise to fit the width.

```ts
import console from "std/console";

console.log("5".padStart(3, "0")); // 005 — zero-padded f64, the classic use
console.log("7".padEnd(4, ".")); // 7...
console.log("hi".padStart(6)); //     hi — default filler is one space
console.log("hello".padStart(3, "0")); // hello — already long enough: unchanged
console.log("ab".padEnd(7, "xy")); // abxyxyx — filler repeats, then is cut to fit
```

## One combined example

```ts
import console from "std/console";

const code = " 42 ";
const cleaned = code.trim(); // (full trim family is next lesson)
console.log(cleaned.padStart(4, "0")); // 0042
console.log(`[${"Hello, world!".slice(0, 5)}]`); // [Hello]
console.log("*-".repeat(5)); // *-*-*-*-
console.log("abc".substring(3, 0)); // abc — swapped ends
console.log("Target".slice(-2)); // et
```

## The older spelling: `substr(start, length?)`

`substr` is the legacy companion to `slice`/`substring`: it counts **bytes** from the start, then takes a stated **length in bytes** — where `slice` and `substring` state an *end position* instead. A negative start counts back from the end. Prefer `slice`/`substring` in new code (they state the job in end positions); reach for `substr` when reading older JavaScript-shaped code.

```ts
import console from "std/console";

console.log("hello world".substr(6));    // world — start, to the end
console.log("hello".substr(1, 3));       // ell — start 1, length 3
console.log("hello world".substr(-5, 2)); // wo — start counts back from the end
```

## How it works underneath

- `slice`/`substring` normalise their arguments the way JavaScript does (truncation, `NaN` meaning "use the default"), then copy the byte range into a fresh string. The byte-range choice is deliberate: slicing is the low-level operation CP3's own string machinery is built on.
- `padStart`/`padEnd` build exactly `targetLength − currentLength` filler bytes by repeating the filler string and cutting the padding to width, so a filler of repeated text can be trimmed mid-character at the byte level — again, byte semantics, visible only with multibyte fillers.
- `repeat` reserves the full result size up front and appends copies; cost is proportional to the output size, always.

## Recap

1. `slice(start?, end?)` — negatives from the end, clamping, empty when end ≤ start.
2. `substring(start, end?)` — negatives clamp to `0`, ends swap when reversed.
3. Both cut **bytes**; multibyte-safe cuts need code-point walking.
4. `repeat(count)` truncates the count and gives `""` for zero/negative/`NaN` — no throw.
5. `padStart`/`padEnd` pad with filler (default space) to a target byte length; no padding if already long enough.

Next lesson: [String Case and Whitespace](/language/05-values-and-objects/strings/05-string-case-and-whitespace) — trimming stray spaces and changing letter case, including exactly which characters CP3 understands.
