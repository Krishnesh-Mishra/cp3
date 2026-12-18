---
title: Hashes and keyed digests
---
## Definition

A **hash** (digest) squashes any input — a short word or a huge file — into a fixed-size fingerprint. Two properties define the tool:

1. **One-way**: from the fingerprint you cannot reconstruct the input. It is a shredder with a receipt, not a safe.
2. **Sensitive**: flip one input bit and the fingerprint changes completely (the "avalanche" property). That is how hashes detect *accidental* corruption and *change*.

What a plain hash cannot do: prove *who* produced the data — anyone can recompute a fingerprint. For proof-of-origin you need a **keyed** digest: an **HMAC** (Hash-based Message Authentication Code) mixes a secret **key** into the hash, so only a key holder could have produced a valid digest for that data. Anyone holding the key can verify; nobody without it can forge.

This chapter's cast:

- Plain digests: `sha256`, `sha512` (hex text), `sha256Raw` (raw bytes), `blake2b` (hex text).
- Keyed digests: `hmacSha256(key, data)`, `hmacSha512(key, data)` (hex text).

All inputs are **exact bytes**: a CP3 `string` hashes as its UTF-8 encoding; a `Buffer` hashes as its raw bytes (never as a printed representation). Outputs (hex forms) are lowercase hex with fixed lengths: SHA-256-family 64 characters, SHA-512-family 128 characters, BLAKE2b here 64 characters (32-byte output).

## Step 1: plain digests — `sha256`, `sha512`, `blake2b`

```ts
crypto.sha256("abc"); // 64 lowercase hex chars
crypto.sha512("abc"); // 128 lowercase hex chars
crypto.blake2b("abc"); // 64 lowercase hex chars (libsodium generic hash, unkeyed)
```

1. `sha256(data)` / `sha512(data)` — the SHA-2 family workhorses. Deterministic: same bytes, same digest, everywhere, forever.
2. `blake2b(data)` — memo of honesty: this is libsodium's `crypto_generichash` in **unkeyed** mode with a 32-byte output. Same story as SHA: a strong fingerprint, zero proof-of-origin.

Legitimate uses: change detection ("did this file/config actually change?"), content addressing (name a blob by its digest), integrity against *accidents* (corrupted downloads, torn writes). Illegitimate use, the famous one: **storing passwords as `sha256(password)`**. Fast hashes are exactly what GPU cracking rigs eat; this module offers no password-derivation function, deliberately. Plain digests compress *data*, they do not protect *secrets*.

## Step 2: raw bytes — `sha256Raw(data)`

```ts
const raw = crypto.sha256Raw("abc"); // Buffer: the raw 32 SHA-256 digest bytes
```

`sha256Raw` is `sha256` without the hex clothing: the 32 digest bytes themselves as a `Buffer`. Use it when the consumer wants bytes (binary protocols, key material plumbing, concatenating into larger structures); use hex `sha256` when humans/systems exchange text. Same digest, two renderings — converting between them belongs to the builtin `Buffer`'s encodings (see [Buffer, Blob, and File](/language/14-buffers-and-binary-data/)), not to this module.

## Step 3: keyed digests — `hmacSha256(key, data)` and `hmacSha512(key, data)`

```ts
const mac = crypto.hmacSha256("shared-secret", "payload");
// verify later: recompute with the same key and compare against mac, in full.
```

Step by step:

1. The **key** may be text or a `Buffer`, of **any length** — the underlying libsodium HMAC (`crypto_auth_hmacsha256` / `crypto_auth_hmacsha512`) handles key sizing for you; SHA-512 keys need no special treatment from your code.
2. The **data** likewise may be text or bytes, hashed exactly.
3. The result proves: *someone holding this key chose to MAC this data*. Change one data bit or use a wrong key and verification (recompute-and-compare) fails.

Rules for comparing, learned the hard way by every generation of programmers:

- **Compare in full, or not at all.** Verifying only a prefix of a MAC throws away the security (an attacker needs only the checked part to collide with).
- **Compare without shortcuts.** Where timing side-channels matter, use a constant-time comparison from your crypto toolkit — this module computes digests; equality policy is yours. A truncated or early-exit string compare is not a substitute.

## Step 4: one combined example

```ts
import console from "std/console";
import crypto from "std/crypto";

const payload = "transfer 100 credits";
const fingerprint = crypto.sha256(payload);
console.log("sha256 same payload repeats:", fingerprint === crypto.sha256(payload));
console.log("sha256 changed payload differs:", fingerprint !== crypto.sha256(payload + "!"));
console.log("sha256Raw bytes:", crypto.sha256Raw(payload).length); // 32

const mac = crypto.hmacSha256("shared-secret", payload);
const recomputed = crypto.hmacSha256("shared-secret", payload);
console.log("hmac verifies:", mac === recomputed);
console.log("wrong key fails:", mac !== crypto.hmacSha256("wrong-secret", payload));
console.log("blake2b hex length:", crypto.blake2b(payload).length); // 64
```

Expected output:

```text
sha256 same payload repeats: true
sha256 changed payload differs: true
sha256Raw bytes: 32
hmac verifies: true
wrong key fails: true
blake2b hex length: 64
```

## How it works underneath

SHA-256/SHA-512 run the standard SHA-2 compression over the exact input bytes; `blake2b` runs libsodium's generic hash (BLAKE2b, unkeyed, 32-byte output); the HMACs run libsodium's HMAC constructions over SHA-256/SHA-512 with your key (keys of any length are absorbed/hashed per the HMAC definition). Hex forms lowercase-encode the digest bytes. One implementation footnote, stated so nobody relies on it: for repeated short identical SHA-256 inputs the runtime keeps a small per-thread cache — an invisible speed detail, never semantics to depend on.

## Fingerprints vs proof

1. **Integrity against accidents ≠ integrity against attackers.** Plain digests catch corruption; only keyed digests (or signatures, not in this module) resist forgery. Threat-model first, primitive second.
2. **Length is not strength by itself.** SHA-512's 128 hex chars do not make a bad protocol good; key hygiene, nonce discipline ([encryption chapter](./03-encryption.md)), and full-length verification dominate real-world failures.
3. **Deterministic equality leaks.** Two equal digests publicly reveal "same input" — sometimes exactly what content-addressing wants, sometimes an oracle an attacker exploits (e.g. confirming guessed secrets offline when inputs are low-entropy). Hashing low-entropy secrets for public comparison is a design smell no digest size fixes.
4. **No password KDF exists here — on purpose.** If a design reaches for `sha256(password)` storage, the design is wrong, not the module incomplete. Password-specific derivation (salted, work-factored) lives outside this surface; do not approximate it.

## API summary

| Member | Signature | Result |
| --- | --- | --- |
| `sha256` | `sha256(data: string \| Buffer): string` | Lowercase hex SHA-256 (64 chars) |
| `sha512` | `sha512(data: string \| Buffer): string` | Lowercase hex SHA-512 (128 chars) |
| `sha256Raw` | `sha256Raw(data: string \| Buffer): Buffer` | Raw 32 digest bytes |
| `blake2b` | `blake2b(data: string \| Buffer): string` | Lowercase hex BLAKE2b, 32-byte output (64 chars), unkeyed |
| `hmacSha256` | `hmacSha256(key: string \| Buffer, data: string \| Buffer): string` | Hex HMAC-SHA-256 (64 chars); any key length |
| `hmacSha512` | `hmacSha512(key: string \| Buffer, data: string \| Buffer): string` | Hex HMAC-SHA-512 (128 chars); any key length |

## Recap

1. Plain hashes (`sha256`, `sha512`, `blake2b`, raw `sha256Raw`) fingerprint data one-way — for change detection, never password storage, never proof of origin.
2. HMACs add a secret key: proof that a key holder authenticated this exact data. Verify in full, without shortcuts.
3. Strings hash as UTF-8 bytes; `Buffer`s as raw bytes. Hex lengths are fixed (64/128 chars).

Next: [Authenticated encryption](./03-encryption.md).
