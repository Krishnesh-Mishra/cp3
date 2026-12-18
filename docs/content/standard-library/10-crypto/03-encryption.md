---
title: Authenticated encryption
---
## Definition

**Encryption** scrambles data so only a key holder can read it. Plain encryption alone has a hole: an attacker who cannot read the scrambled data could still *alter* it (flip bits, swap pieces) and the recipient would decrypt garbage without noticing.

**Authenticated encryption** closes that hole: the scrambling *and* a tamper-detection seal travel together. On opening, the seal is verified *first*; if anything was altered — or the key is wrong — opening **fails loudly** and no plaintext is released. That "never returns silently-wrong plaintext" property is the whole point, and this chapter's one function pair provides it.

The pair:

- `AES256(key, data)` — seal with AES-256-GCM. You supply a key string and a plaintext string; you get back base64 text bundling everything needed to open (the nonce, the ciphertext, and the authentication tag).
- `AES256Decrypt(key, encrypted)` — open. Supply the same key and the sealed text; get the plaintext back, or a thrown catchable error.

Vocabulary, defined once: a **nonce** is a fresh random value mixed into each encryption so identical plaintexts seal differently every time. The runtime generates a fresh nonce per `AES256` call — you never supply or store one. The **tag** is the authentication seal. The bundled text format is three parts concatenated, then base64-encoded:

```text
12-byte nonce || ciphertext || 16-byte authentication tag
```

## Step 1: seal — `AES256(key, data)`

```ts
const sealed = crypto.AES256("correct horse battery staple", "hello vault");
// sealed is base64 text; encrypting the same inputs again gives a DIFFERENT sealed text
// (fresh nonce), which still decrypts to "hello vault".
```

Step by step:

1. The runtime derives a 32-byte cipher key by hashing your key string with BLAKE2b-256. (This is a fixed derivation, not a password-hardening scheme — see the final section of this page.)
2. It encrypts the UTF-8 bytes of `data` with AES-256-GCM under a fresh random 12-byte nonce, appending a 16-byte authentication tag.
3. It returns base64 of `nonce || ciphertext || tag` — one self-contained text blob you can store or send.

Empty plaintext is supported (the envelope is then just nonce + tag).

## Step 2: open — `AES256Decrypt(key, encrypted)`

```ts
const plaintext = crypto.AES256Decrypt("correct horse battery staple", sealed);
```

Step by step:

1. The base64 is decoded and the envelope split back into nonce, ciphertext, and tag.
2. The key is derived the same way. The tag is verified **before** any plaintext is released.
3. On success: the original plaintext string. On *any* failure — malformed base64, envelope too short to hold nonce+tag, wrong key, tampered ciphertext — a **catchable error is thrown**. Unauthenticated plaintext is never returned.

Common pitfall: catching that error and "trying the raw bytes anyway" or falling back to treating the sealed text as plaintext. A failed open means *invalid data or wrong key* — full stop. Treat it exactly like a rejected login.

## Step 3: key discipline (the part that is actually yours)

The module handles algorithms; *you* handle keys. The rules that matter:

1. **Keys are secrets.** Never log them, never hard-code production keys in source, never commit them. Source them from a secret store or deployment-injected configuration (see [env](../02-env.md) for supplying configuration values).
2. **Strength of the key string is your responsibility.** The derivation hashes whatever string you pass; a human password like `"hunter2"` produces a key an attacker can brute-force offline against captured ciphertext. Supply **high-entropy secret material** (e.g. `crypto.randomBytes` output managed by your deployment), not memorable passwords. This derivation has no salt and no work factor — it is key *scrambling*, not password *stretching*.
3. **Keep the key separate from the sealed text.** Storing `AES256(key, data)` next to `key` is a locked box with the key taped to it; the envelope design assumes an honest separation.
4. **Decrypted sensitive data** gets the same discipline: do not log it, limit its lifetime in memory, and note again that this API offers no explicit zeroization — CP3 `Buffer`/string material stays reachable while your code holds it.

## Step 4: one combined example

```ts
import console from "std/console";
import crypto from "std/crypto";

const key = "correct horse battery staple"; // demonstration only — real keys come from a secret store
const sealed1 = crypto.AES256(key, "hello vault");
const sealed2 = crypto.AES256(key, "hello vault");

console.log("fresh nonce => different seals:", sealed1 !== sealed2);
console.log("first opens:", crypto.AES256Decrypt(key, sealed1));
console.log("second opens:", crypto.AES256Decrypt(key, sealed2));

try {
  const tampered = sealed1.slice(0, sealed1.length - 2) + "AA";
  crypto.AES256Decrypt(key, tampered);
  console.log("tamper NOT detected (unexpected)");
} catch (e) {
  console.log("tamper detected: decryption refused");
}

try {
  crypto.AES256Decrypt("wrong key", sealed1);
} catch (e) {
  console.log("wrong key refused");
}
```

Expected output:

```text
fresh nonce => different seals: true
first opens: hello vault
second opens: hello vault
tamper detected: decryption refused
wrong key refused
```

## How it works underneath

`AES256` hashes the key string with BLAKE2b-256 to a 32-byte cipher key, generates a fresh random 12-byte nonce, runs AES-256-GCM over the plaintext's UTF-8 bytes producing ciphertext plus a 16-byte authentication tag, and base64-encodes `nonce || ciphertext || tag`. `AES256Decrypt` reverses the packaging, derives the same key, and lets libsodium's authenticated decryption verify nonce+tag before releasing plaintext; every mismatch (bad base64, short envelope, wrong key, altered bytes) throws a catchable error. The API is string-in/string-out: binary payloads must be encoded deliberately before sealing (e.g. via builtin `Buffer` base64 — see [Buffer, Blob, and File](/language/14-buffers-and-binary-data/)), because the plaintext argument is text.

## What this envelope is and is not

1. **Fixed key derivation, no password hardening.** BLAKE2b-256(key-string) is deterministic and fast — by design for high-entropy keys, unsafe for low-entropy passwords. If your secret *is* a human password, this function is the wrong tool, however convenient the signature looks.
2. **No associated data, no caller nonce, no binary plaintext overload.** The format is deliberately fixed (nonce‖ct‖tag, string payloads). Needs beyond that shape are a protocol design decision to make explicitly above this module, not by hand-gluing outputs.
3. **Nonce reuse is structurally impossible from this API** (fresh random per call, bundled automatically) — the classic GCM footgun is designed out. Do not build a parallel format that reintroduces it.
4. **Version your stored seals.** Base64 envelopes in databases outlive code refactors. Wrap them in your own versioned record (`{"v":1,"sealed":"..."}`) so a future format change can migrate old rows instead of bricking them.

## API summary

| Member | Signature | Result |
| --- | --- | --- |
| `AES256` | `AES256(key: string, data: string): string` | Base64 envelope: 12-byte nonce ‖ ciphertext ‖ 16-byte tag; fresh nonce per call |
| `AES256Decrypt` | `AES256Decrypt(key: string, encrypted: string): string` | Authenticated plaintext; throws catchable error on malformed/short/wrong-key/tampered input |

## Recap

1. `AES256` seals (fresh nonce, tag appended, base64 out); `AES256Decrypt` verifies-then-opens, and throws — never returns bad plaintext — on any problem.
2. Same key+plaintext seals differently every time; both seals open to the same text.
3. Key hygiene is yours: high-entropy secrets from a store, never logged, never beside the ciphertext, never human passwords through this derivation.
4. String payloads only; encode binary deliberately first via buffer encodings.

Back to the [cryptography landing page](./index.md).
