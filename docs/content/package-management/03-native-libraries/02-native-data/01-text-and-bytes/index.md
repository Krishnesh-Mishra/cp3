---
title: "Text and bytes"
---

## Definition

**Text** consists of characters. A **byte sequence** is a series of values from 0 to 255. Encoding text produces a byte sequence, and the encoding determines how many bytes each character occupies.

For example, the string `"CP3"` occupies three bytes in UTF-8. The three bytes `65, 0, 66` require a different treatment. A C function that reads a zero-terminated string stops at the second byte. A function that accepts a pointer and a count of three bytes can read all three.

```ts
const message = "CP3";
const packet = Buffer.from([65, 0, 66]);
console.log(packet.length); // 3
```

Use the declaration and the SDK's encoding rules together. An input file name, a destination for a file read and an array of file names can each involve `char` in the C header.

## Contents of this section

1. [Strings and wide characters](./01-strings.md) — Read text, handle nulls and identify the encoding.
2. [Tables of strings](./02-string-tables.md) — Supply several names or read a list the library owns.
3. [Reading and writing buffers](./03-buffers.md) — Choose a capacity, limit a call to a slice and use the byte count.
4. [Buffers kept across calls](./04-retained-buffers.md) — Keep a view valid until the library finishes using it.
