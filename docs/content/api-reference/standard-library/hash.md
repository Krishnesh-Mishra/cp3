---
title: Hash
---
`std/hash` computes fast non-cryptographic *checksums*: short fingerprint values for data. Checksums detect accidental changes and provide cache keys; they can be forged and must never be used for passwords, signatures, tokens, or integrity against an adversary. For those purposes, [`std/crypto`](./crypto.md) must be used.

Bring it in with a default import:

```ts
import hash from "std/hash";
```

The full treatment is in the [hash guide](/standard-library/23-hash); this page is a lookup table.

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `crc32` | `crc32(input: string \| Buffer): u32` | Text or bytes | `u32` (`number` in `"typescript"` projects) | The standard CRC-32 checksum (IEEE 802.3), as used in zip files. |
| `crc32c` | `crc32c(input: string \| Buffer): u32` | Text or bytes | `u32` (`number` in `"typescript"` projects) | The Castagnoli variant of CRC-32, as used by filesystems. |
| `fnv1a32` | `fnv1a32(input: string \| Buffer): u32` | Text or bytes | `u32` (`number` in `"typescript"` projects) | The 32-bit FNV-1a hash, a small fast hash function. |
| `fnv1a64` | `fnv1a64(input: string \| Buffer): u64` | Text or bytes | `u64` (`number` in `"typescript"` projects) | The 64-bit FNV-1a hash. In `"typescript"` projects the answer is a `number`, which loses precision past 2^53 — compare values for equality rather than expecting exact text. |
| `xxhash64` | `xxhash64(input: string \| Buffer): u64` | Text or bytes | `u64` (`number` in `"typescript"` projects) | The XXH64 hash with its seed fixed at 0, so results are identical in every run and safe to persist as cache keys (same `number` precision note as `fnv1a64`). Streaming is not supported; each call hashes one complete input. |

All five functions are deterministic and stateless: the same bytes give the same fingerprint in every process. `Buffer` inputs are hashed as their raw bytes; CP3 strings are UTF-8.

Reference check values: `crc32("")` and `crc32c("")` are `0`; `crc32("123456789")` is `3421780262` (`0xCBF43926`); `crc32c("123456789")` is `3808858755` (`0xE3069283`); `fnv1a32("")` is `2166136261`; `fnv1a64("abc")` is `16654208175385433931`; `xxhash64("")` is `0xEF46DB3751D8E999`.

There is no seeded/keyed hashing, no streaming form, and no hex rendering of results — format at the call site. `xxhash64` links the vendored XXH64 archive when a program imports `std/hash` (windows-x64/arm64, linux-x64/arm64); the rest are dependency-free, and the module carries no native crypto dependency.

Behavior details: [hash guide](/standard-library/23-hash)
