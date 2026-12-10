---
title: Checksums
---
## Definition

Imagine you seal a letter in an envelope and write a tiny code on the flap: "this letter, as sent, adds up to 731." Later, anyone can re-add the letter's contents and compare. If the number changed, *something* about the letter changed — a typo introduced in copying, bytes lost in transit, a file corrupted on disk.

That little code is a **checksum**: a fast, small number computed from data, used to detect whether the data changed. The computing recipe is called a **hash function** here (a mathematical recipe that squashes any input into one fixed-size number), and the result is the **digest**.

`std/hash` offers five such recipes, all of them *fast* and *honest about their limits*:

1. **They are deterministic** — the same bytes always give the same number, on every machine, every run. That is what makes them useful as cache keys and change detectors.
2. **They are forgeable.** Anyone can recompute a checksum for a doctored letter. A checksum catches *accidents*, never *attackers*.
3. **They are not encryption and not passwords.** Storing a checksum where a secret belongs provides no protection.

Plain rule to carry through this chapter: **checksums answer "did this change?", never "who sent this?" and never "what was the secret?"** For anything an adversary might attack, use [cryptography](./10-crypto/) instead.

## Step 1: bring in the recipes

```ts
import hash from "std/hash";
```

Default import, closed surface of five functions. Every one accepts **text or bytes**: a CP3 `string` (hashed as its UTF-8 bytes) or a `Buffer` (hashed as raw bytes — see [buffer chapter](/standard-library/11-buffer/)). In other words, `hash.crc32("abc")` and `hash.crc32(bufferOfAbc)` hash exactly the same byte sequence.

## Step 2: the five recipes, in plain words

1. **`crc32(input)`** — the classic **CRC-32** (IEEE 802.3): the checksum zip files and networks have trusted for decades. 32-bit result.
2. **`crc32c(input)`** — **CRC-32C** (Castagnoli), CRC-32's faster cousin used by storage systems. Same 32-bit size, different recipe, different numbers.
3. **`fnv1a32(input)`** — **FNV-1a, 32-bit**: a famously simple recipe from 1995 — multiply, xor, repeat. 32-bit result.
4. **`fnv1a64(input)`** — the same FNV-1a idea at **64 bits**: wider gutter, far fewer collisions (two different inputs landing on the same checksum by accident).
5. **`xxhash64(input)`** — **XXH64**, a modern speed champion (vendored xxHash), 64-bit, with its **seed fixed to 0**. A *seed* is a starting value you could vary to get different numberings; fixing it at 0 means the result is identical everywhere, forever. There is deliberately no seed parameter — persisted cache keys stay valid across runs and machines. If you ever *want* keyed hashing, that is cryptography's job, not this module's.

## Step 3: read the numbers honestly

Widths follow your project mode (see the [overview](./00-overview.md)):

- In a `"typescript"` package every result is a plain `number`. The two 32-bit results fit exactly (they never exceed 2^32). The two 64-bit results are floats: values above 2^53 lose their low digits, so **compare 64-bit results for equality books-apart** — two computations of the same input still compare equal, but do not expect the printed digits to be the exact integer.
- In a `"native"` package the results are exact: `u32` for the three 32-bit recipes, `u64` for the two 64-bit ones.

### Known check values (memorize the shape, not the digits)

These let you verify any implementation — including your future self's port — in one line:

```ts
hash.crc32("123456789");   // 3421780262   (0xCBF43926)
hash.crc32c("123456789");  // 3808858755   (0xE3069283)
hash.crc32("");            // 0
hash.fnv1a32("");          // 2166136261   (the 32-bit FNV starting value)
hash.fnv1a64("abc");       // 16654208175385433931
hash.xxhash64("");         // 17241709254077376921  (0xEF46DB3751D8E999)
```

Empty input is not an error: it has well-defined answers (`crc32("")` and `crc32c("")` are both `0`).

## Step 4: put it together — a change detector

```ts
import console from "std/console";
import hash from "std/hash";

const configText = "host=localhost\nport=8080\n";
const cacheKey = hash.crc32(configText);

const sameAsBefore: boolean = hash.crc32(configText) === cacheKey;
console.log("unchanged since cache time:", sameAsBefore);

// Append one byte and the fingerprint moves:
console.log("after a one-byte edit, same key?",
  hash.crc32(configText + "!") === cacheKey);
```

Expected output:

```text
unchanged since cache time: true
after a one-byte edit, same key? false
```

That is the whole legitimate use case in miniature: cache keys, "did this file/config/payload change?" checks, corruption spotting after a copy. Neither value above proves *who* wrote the text — and nothing in this module ever will.

## How it works underneath

`crc32`, `crc32c`, `fnv1a32`, and `fnv1a64` are small dependency-free loops over the input bytes. `xxhash64` links the vendored XXHash static archive (windows-x64, windows-arm64, linux-x64, linux-arm64), which is selected automatically when a program imports `std/hash`. Note the deliberate contrast with [crypto](./10-crypto/): importing `std/hash` pulls in **no** cryptographic dependency. There is no streaming or incremental mode — each call hashes one complete `string | Buffer` value, from first byte to last.

## Collisions and the 2^53 limit

Three honest limits for later:

1. **Collisions exist.** A 32-bit checksum has only ~4 billion possible answers, so among millions of different inputs, accidental collisions ("different data, same number") become likely — statistically, the birthday paradox arrives fast. For 64-bit recipes the accident rate plummets, but *deliberate* forgery remains trivial for all five. Choose width by accident-tolerance; choose crypto when an adversary is in the room.
2. **The float cliff (typescript mode).** A 64-bit answer crammed into a `number` keeps only ~15–16 decimal digits of truth. Equal-input comparisons still work; arithmetic on the value (adding, hashing the hash) slowly smears. Persist 64-bit checksums as exact integers (native mode) or accept the blur knowingly.
3. **No rendering helpers.** These functions return numbers, not hex text. If you need a textual fingerprint for a filename or log line, format it yourself at the call site — deliberately, so the format choice is yours and visible.

## API summary

| Function | Input | Result (native / typescript) | Known check value |
| --- | --- | --- | --- |
| `crc32` | `string \| Buffer` | `u32` / `number` | `crc32("123456789") = 3421780262` |
| `crc32c` | `string \| Buffer` | `u32` / `number` | `crc32c("123456789") = 3808858755` |
| `fnv1a32` | `string \| Buffer` | `u32` / `number` | `fnv1a32("") = 2166136261` |
| `fnv1a64` | `string \| Buffer` | `u64` / `number` (blurry past 2^53) | `fnv1a64("abc") = 16654208175385433931` |
| `xxhash64` | `string \| Buffer` | `u64` / `number` (blurry past 2^53) | `xxhash64("") = 17241709254077376921` |

All five are deterministic, stateless, non-cryptographic, and seedless. None of them encrypts, signs, or protects anything.

## Recap

1. A checksum answers "did this change?" — fast, deterministic, and trivially forgeable.
2. `crc32`/`crc32c`/`fnv1a32` give 32-bit answers; `fnv1a64`/`xxhash64` give 64-bit ones. `xxhash64`'s seed is fixed at 0 on purpose.
3. Text inputs hash as UTF-8 bytes; `Buffer` inputs hash as raw bytes.
4. In typescript mode the 64-bit answers are float-blurred past 2^53; in native mode they are exact `u64`.
5. Cache keys and change detection: yes. Passwords, signatures, tokens, adversarial integrity: never — that is [crypto](./10-crypto/).

Next: [URL extensions](./24-url-extensions.md) — or jump back to the [overview](./00-overview.md) for the full course map.
