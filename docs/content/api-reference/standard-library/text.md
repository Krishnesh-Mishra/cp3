---
title: Text encoding
---
`TextEncoder` and `TextDecoder` convert between `string` values and `Uint8Array` byte sequences. Only UTF-8 is supported.

Import both as named exports:

```ts
import { TextEncoder, TextDecoder } from "std/text";
```

`std/text/types` publishes both class names for type positions. Instances are stateless apart from the validated encoding label and may be reused. The full treatment is in the [text guide](/standard-library/20-text); this page is a lookup table.

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new TextEncoder` | `new TextEncoder(encoding?): TextEncoder` | An optional encoding label (default `"utf-8"`) | `TextEncoder` | Makes an encoder. Only UTF-8 labels pass (`"utf-8"`/`"utf8"`, any case, surrounding ASCII blanks ignored); a wrong label written in the code is a compile error, one computed at run time throws from the constructor. |
| `encoder.encode` | `encode(text: string): Uint8Array` | The text | `Uint8Array` | The text's UTF-8 bytes as a fresh byte list — a verbatim copy: no transcoding, no tidying, no byte-order mark added. |
| `encoder.encoding` | `encoding: string` | — | `string` | Always `"utf-8"`. |
| `new TextDecoder` | `new TextDecoder(encoding?): TextDecoder` | An optional encoding label (same rules as above) | `TextDecoder` | Makes a decoder. |
| `decoder.decode` | `decode(bytes: Uint8Array): string` | Bytes (a `Uint8Array`) | `string` | The text those bytes spell. Broken sequences are replaced with the replacement character (U+FFFD) — one per broken piece — a leading byte-order mark is dropped, and malformed input never throws. |
| `decoder.encoding` | `encoding: string` | — | `string` | Always `"utf-8"`. |

## Limits

- UTF-8 only — no UTF-16 or Latin-1. No streaming decode (`{ stream: true }` options or `decodeInto`), and no normalisation or grapheme handling.
- These two names own the text↔bytes boundary. For hex/base64 rendering use [`Buffer`](./buffer.md); for numeric byte layout use typed arrays/`DataView` ([typed arrays](./typed-arrays.md)).
- Validation runs on a vendored simdutf build with a built-in fallback on supported targets — behaviour is identical either way.

Behavior details: [text guide](/standard-library/20-text)
