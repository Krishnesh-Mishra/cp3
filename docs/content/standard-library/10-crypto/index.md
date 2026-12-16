---
title: Cryptography
---
## Definition

Cryptography is the mathematics of *secrets and proof* on computers. This module offers four kinds of tools, and telling them apart is 90% of using them safely:

1. **Secure randomness** — unpredictable bytes from the operating system. Used for tokens, keys, and identifiers nobody should guess. (`randomBytes`, `getRandomValues`, `randomUUID`.)
2. **Hashes** — one-way fingerprints. Any input squashes to a fixed-size digest; you cannot run a hash backward to recover the input. Used to *detect change* and to *verify* (proof-of-origin comes from keyed digests, next). (`sha256`, `sha512`, `sha256Raw`, `blake2b`.)
3. **Keyed digests (HMAC)** — a hash *plus a secret key*: proof that "someone holding this key produced this digest of this data". Used to authenticate messages. (`hmacSha256`, `hmacSha512`.)
4. **Authenticated encryption** — a locked box: data goes in scramble-locked with a key; only the key holder can open it, and any tampering with the box is *detected* on opening. (`AES256`, `AES256Decrypt`.)

Common pitfalls this folder exists to prevent:

- **Using `hash` for secrets.** A fast hash of a password is crackable by brute force; this module deliberately offers no password-derivation function. If you are storing passwords, stop and use a password-specific scheme from a dedicated facility — none of the functions here is one.
- **Using `math.random()` for secrets.** It is a deterministic generator (see [math](../07-math.md)). Only this module's randomness is cryptographically strong.
- **Inventing formats.** Never concatenate raw outputs by hand ("nonce + hash + ciphertext, glued my way"). `AES256` bundles its envelope correctly; use it whole and let it verify on decrypt.

One vocabulary pair, defined once: a **key** is a secret value that unlocks/authenticates; a **nonce** ("number used once") is a fresh random value mixed into every encryption so the same plaintext never encrypts the same way twice. `AES256` chooses a fresh nonce internally per call — you never manage it.

## Step 0: Import

```ts
import crypto from "std/crypto";
```

Default import, closed surface of fourteen members. The module is backed by the bundled libsodium library (vendored for windows-x64, windows-arm64, linux-x64, linux-arm64), except `randomUUID`, which is dependency-free. `Buffer` values below are the builtin byte type (see [Buffer, Blob, and File](/language/17-buffers-and-binary-data/)) — it needs no import when you annotate them directly.

## The three chapters

1. [Secure randomness and UUIDs](./01-randomness-and-uuid.md) — `randomBytes`, `getRandomValues`, `randomUUID`, `uuidParse`, `uuidValidate`, `uuidVersion`.
2. [Hashes and keyed digests](./02-hashes-and-hmac.md) — `sha256`, `sha512`, `sha256Raw`, `blake2b`, `hmacSha256`, `hmacSha512`.
3. [Authenticated encryption](./03-encryption.md) — `AES256`, `AES256Decrypt`, and the envelope format.

## Combined example

```ts
import console from "std/console";
import crypto from "std/crypto";

const token = crypto.randomBytes(32);
const digest: string = crypto.sha256(token);
console.log("digest hex length:", digest.length); // 64

const sealed = crypto.AES256("correct horse battery staple", "hello vault");
console.log("round trip:", crypto.AES256Decrypt("correct horse battery staple", sealed));
```

Expected output (the sealed text differs every run — fresh nonce):

```text
digest hex length: 64
round trip: hello vault
```

## Recap and next step

1. Four tool kinds: secure randomness, one-way hashes, keyed HMACs, authenticated encryption. Never substitute one for another.
2. `math.random()` is never a secret source; fast hashes are never password storage; formats are never invented by hand.
3. Keys stay secret and out of logs; sources of keys (secret stores, environment injection — see [env](../02-env.md)) are deployment policy, not something this module decides for you.

Next: [Secure randomness and UUIDs](./01-randomness-and-uuid.md).
