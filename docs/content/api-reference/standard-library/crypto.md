---
title: Cryptography
---
`std/crypto` provides cryptographic primitives: secure random bytes, hash functions (SHA-256, SHA-512, BLAKE2b), HMAC, UUID generation and parsing, and AES-256-GCM authenticated encryption. `math.random()` is not a substitute for any of these functions; it is predictable by design.

Bring it in with a default import:

```ts
import crypto from "std/crypto";
```

Hash functions accept text or a `Buffer` (bytes from [`std/data`](./buffer.md)); a `Buffer` is hashed as its raw bytes, not as printed text. The namespace is closed — unsupported members are compile-time errors. Importing the module pulls in the bundled libsodium crypto library. Widths: `randomBytes`/`getRandomValues` take a `usize` length in `"native"` projects (`number` in `"typescript"`), and `uuidVersion` returns a `u8` in `"native"` (`number` in `"typescript"`). The full treatment is in the [crypto guide](/standard-library/10-crypto/); this page is a lookup table.

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `randomUUID` | `randomUUID(): string` | — | `string` | A fresh random identifier in the standard 36-character text form (`8-4-4-4-12` hex groups, version 4). |
| `randomBytes` | `randomBytes(length: number): Buffer` | How many bytes (a whole number from 0 to 2,147,483,647) | `Buffer` | That many cryptographically random bytes. `0` gives an empty buffer; anything invalid throws. |
| `getRandomValues` | `getRandomValues(length: number): Buffer` | How many bytes (same limits) | `Buffer` | A second name for `randomBytes`, with identical rules. |
| `sha256` | `sha256(data: string \| Buffer): string` | Text or bytes | `string` | The SHA-256 fingerprint as 64 lowercase hex characters. Same input always gives the same fingerprint. |
| `sha512` | `sha512(data: string \| Buffer): string` | Text or bytes | `string` | The stronger SHA-512 fingerprint, 128 hex characters. |
| `sha256Raw` | `sha256Raw(data: string \| Buffer): Buffer` | Text or bytes | `Buffer` | The raw 32 bytes of the SHA-256 fingerprint, for consumers that want bytes rather than hex text. |
| `hmacSha256` | `hmacSha256(key: string \| Buffer, data: string \| Buffer): string` | A secret key (any length) and the data | `string` | A keyed fingerprint: hex HMAC-SHA-256. Only someone with the key can produce or verify it — the classic way to sign a message. |
| `hmacSha512` | `hmacSha512(key: string \| Buffer, data: string \| Buffer): string` | A secret key and the data | `string` | The SHA-512 version of the above. |
| `blake2b` | `blake2b(data: string \| Buffer): string` | Text or bytes | `string` | A fast modern fingerprint (BLAKE2b, 32-byte output) as lowercase hex. |
| `AES256` | `AES256(key: string, data: string): string` | A key text and the text to protect | `string` | Encrypts the text and hands back a base64 envelope (a fresh random nonce, the ciphertext, and a tamper-check tag). Encrypting the same text twice gives different envelopes — that is correct and desired. |
| `AES256Decrypt` | `AES256Decrypt(key: string, encrypted: string): string` | The key text and an envelope from `AES256` | `string` | Decrypts and verifies the tamper tag. A wrong key, modified envelope, malformed base64 or too-short envelope all throw a catchable error — a wrong key never returns the plaintext. |
| `uuidParse` | `uuidParse(uuid: string): Buffer` | A UUID in the standard text form | `Buffer` | Its 16 raw bytes. Throws on malformed input. |
| `uuidValidate` | `uuidValidate(uuid: string): boolean` | A candidate UUID text | `boolean` | Yes if it has the canonical `8-4-4-4-12` hex shape (letter case ignored). It checks shape only — any version nibble passes. |
| `uuidVersion` | `uuidVersion(uuid: string): number` | A UUID text | `number` | The version digit (0–15) from a canonical UUID; `0` when the text is not canonical. |

## Limits

- Hashes are one-way digests, **not** encryption, and none of these functions is password hashing; no password-derivation function is provided. Passwords must not be stored using `sha256`.
- `AES256` derives the key from the key text by BLAKE2b-256 hashing, a fixed procedure that is not a salted password-stretching KDF; a long random key must be supplied rather than a memorable password. Empty plaintext is supported; there is no associated-data option, no `Buffer` plaintext, and no caller-supplied nonce.
- HMAC results must be compared in full; comparison of a truncated prefix is not a safe check. Any decryption or authentication failure must be treated as invalid data.

Behavior details: [crypto guide](/standard-library/10-crypto/)
