---
title: Secure randomness and UUIDs
---
## Definition

Some values must be **unpredictable**: a session token, a password-reset link, a fresh encryption key. If an attacker can guess the next value because it came from a simple sequence, the secret is already lost. **Cryptographically strong randomness** means bytes drawn from the operating system's secure entropy source — effectively unguessable, even in principle.

This chapter teaches the two byte-makers, the UUID maker (a standard-shaped random identifier), and three small UUID inspectors.

A **UUID** (Universally Unique IDentifier) is a 128-bit random identifier written in the canonical text form `8-4-4-4-12` hexadecimal digits, like `3f8a2c1e-9b4d-4e7a-8c5f-1a2b3c4d5e6f`. The version-4 UUIDs here are pure randomness: collisions are astronomically unlikely by construction, which is why databases and distributed systems use them as record ids without a central counter.

## Step 1: random bytes — `randomBytes(length)` and `getRandomValues(length)`

```ts
const token = crypto.randomBytes(32);        // Buffer of 32 strong-random bytes
const iv = crypto.getRandomValues(16);       // Buffer of 16 strong-random bytes
```

Step by step:

1. Both take a **length**: how many bytes you want.
2. Both return a `Buffer` (see [`std/data`](/standard-library/11-buffer/)) of exactly that many cryptographically strong random bytes.
3. `getRandomValues` is a WebCrypto-inspired **alias** of `randomBytes` — same generator (libsodium `randombytes`), same length rules. Two names, one machine; pick whichever reads naturally in your code.

### Length rules (learn them once)

- **Zero is valid**: `randomBytes(0)` returns an empty `Buffer`.
- The length must be a **finite, non-negative integer** no greater than 2,147,483,647. Negative, fractional, infinite, `NaN`, or oversized values **throw a catchable CP3 error**. (The tests pin negative and fractional cases, zero, length correctness, and that two independent draws differ.)
- Widths: the length parameter is `usize` in a `"native"` package, `number` in typescript mode.

16 bytes for salts/ids, 32 bytes for tokens and keys is the conventional sizing — but treat that as folklore to confirm against your protocol, not as a guarantee this module makes. And never print/log the bytes: a token in a log file is a token given away. If an API requires mutable key memory or explicit zeroization, this module does not document that capability — keep secret lifetime short and reachability small by discipline instead.

## Step 2: random UUIDs — `randomUUID()`

```ts
const id = crypto.randomUUID(); // e.g. "3f8a2c1e-9b4d-4e7a-8c5f-1a2b3c4d5e6f" — 36 chars with hyphens
```

`randomUUID()` returns a fresh RFC 4122 **version-4** (pure-random) UUID as canonical text: 36 characters including the four hyphens, every call different. Implementation note worth knowing: this one function is **dependency-free** — it does not need libsodium, unlike the byte generators.

Common pitfall: expecting sequential or sortable ids. v4 UUIDs are random *by definition* — no timestamp, no order, no meaning. If you need time-ordered ids, that is a different scheme (out of scope here), not a flag on this function.

## Step 3: inspecting UUIDs — `uuidValidate`, `uuidVersion`, `uuidParse`

Three small inspectors for UUID text that arrives from elsewhere (files, requests, databases):

```ts
crypto.uuidValidate("3f8a2c1e-9b4d-4e7a-8c5f-1a2b3c4d5e6f"); // true
crypto.uuidValidate("not-a-uuid");                            // false
crypto.uuidVersion("3f8a2c1e-9b4d-4e7a-8c5f-1a2b3c4d5e6f");   // 4
const raw = crypto.uuidParse("3f8a2c1e-9b4d-4e7a-8c5f-1a2b3c4d5e6f"); // Buffer of 16 bytes
```

1. **`uuidValidate(uuid)`** — `true` iff the text is a **canonical** UUID string (8-4-4-4-12 hex, case-insensitive). It checks *format only*: the version and variant nibbles are **not** constrained, so a well-formed but "impossible" UUID still validates. Format ≠ provenance.
2. **`uuidVersion(uuid)`** — the version nibble (`0`–`15`) read from a canonical UUID string; **`0` when the input is not canonical** (never throws). Width: `u8` in native mode, `number` otherwise.
3. **`uuidParse(uuid)`** — canonical text → its **16 raw bytes** as a `Buffer`. Malformed input **throws a catchable error** (the odd one out: validate is boolean, parse is strict — check with `uuidValidate` first if malformed input is expected).

## Step 4: one combined example

```ts
import console from "std/console";
import crypto from "std/crypto";

const id = crypto.randomUUID();
console.log("id:", id);
console.log("valid:", crypto.uuidValidate(id));
console.log("version:", crypto.uuidVersion(id));
console.log("raw bytes:", crypto.uuidParse(id).length); // 16

const a = crypto.randomBytes(16);
const b = crypto.randomBytes(16);
console.log("two draws differ in length terms (both 16):", a.length === 16 && b.length === 16);
console.log("empty draw:", crypto.randomBytes(0).length);

try {
  crypto.randomBytes(-1);
} catch (e) {
  console.log("negative length correctly threw");
}
```

Expected output (the id is fresh each run):

```text
id: <36-char v4 uuid>
valid: true
version: 4
raw bytes: 16
two draws differ in length terms (both 16): true
empty draw: 0
negative length correctly threw
```

## How it works underneath

`randomBytes`/`getRandomValues` call libsodium's `randombytes`, which draws from the operating system's entropy source (the kernel's CSPRNG). `randomUUID` assembles 16 strong-random bytes itself (dependency-free), sets the version-4 and variant bits, and formats the canonical text. `uuidParse` splits on the hyphens and hex-decodes each group into exactly 16 bytes, throwing on any structural deviation; `uuidValidate` reuses the same structural check without converting; `uuidVersion` extracts the version nibble from the canonical shape or returns `0`.

## Randomness hygiene

1. **Draw once, store carefully.** Secure-random bytes are secrets in proportion to their use. Minimize copies, never log them, never convert them to printable text for debugging, and prefer handing the `Buffer` to the consumer that needs it.
2. **Length is policy.** "32 bytes" is a convention for tokens/keys in many protocols, not a mathematical guarantee — your protocol's security analysis chooses sizes. This module enforces only the hard limits (valid integer range).
3. **`uuidValidate` proves shape, nothing else.** A validated UUID may still be attacker-invented, duplicated, or from the wrong namespace entirely. Authorization decisions never rest on shape checks.
4. **No seeding, ever, by design.** There is deliberately no way to seed these generators — reproducibility is the enemy, and the module refuses to offer it. (Deterministic randomness for games/tests belongs to `math.random()`, knowingly insecure.)

## API summary

| Member | Signature | In one sentence |
| --- | --- | --- |
| `randomBytes` | `randomBytes(length: number): Buffer` | Strong-random bytes; length rules in Step 1 |
| `getRandomValues` | `getRandomValues(length: number): Buffer` | Alias of `randomBytes` (WebCrypto-inspired name) |
| `randomUUID` | `randomUUID(): string` | Fresh RFC 4122 v4 UUID text; dependency-free |
| `uuidValidate` | `uuidValidate(uuid: string): boolean` | Canonical-format check only (nibbles unconstrained) |
| `uuidVersion` | `uuidVersion(uuid: string): number` | Version nibble 0–15; `0` if not canonical |
| `uuidParse` | `uuidParse(uuid: string): Buffer` | 16 raw bytes; throws on malformed input |

## Recap

1. `randomBytes`/`getRandomValues` (aliases) mint strong-random `Buffer`s; length must be a valid non-negative integer (`0` allowed, junk throws).
2. `randomUUID()` mints canonical v4 UUID text without libsodium.
3. `uuidValidate` checks shape only; `uuidVersion` reads the nibble (`0` if malformed); `uuidParse` converts strictly and throws on malformed input.
4. Random bytes are secrets: draw deliberately, log never.

Next: [Hashes and keyed digests](./02-hashes-and-hmac.md).
