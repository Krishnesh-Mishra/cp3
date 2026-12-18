---
title: Buffers, Blobs, and Files
---
## What this chapter covers

Working with raw bytes in CP3: creating buffers, reading and changing them, converting them to and from text, mixing them with typed arrays, and packing bytes into a `Blob` or a `File`, in sequence.

## Four definitions

1. **A byte** is one box holding one whole number from `0` to `255`, and nothing else. A byte value of `65` is the letter `A` in the most common text code, but a byte can also be a raw number that is not a letter at all.
2. **Binary data** means data stored as bytes, not as readable text. A photo file, a sound file, and a network message are all binary data. Binary data cannot be read as a sentence, because most of its bytes are not letters.
3. **A Buffer** is a row of byte boxes whose contents a program can read and change. A box can be read, a new number can be written into a box, and a range of the row can be examined.
4. **Text and a Buffer are different types of value.** Text in CP3 (a `string`) is intended to be read by people. It is stored underneath as UTF-8 bytes, but programs work with letters and code points. A Buffer is intended for machines. It preserves the exact bytes, even when those bytes would not constitute valid text. Use a `string` when the value is read by people, and a `Buffer` when the exact byte values matter.

One further term is used in almost every example: **to print** means to show a value on the screen, with `console.log(...)` after `import console from "std/console";`.

## Why are `Buffer`, `Blob`, and `File` built in?

Programs constantly need to handle bytes. A file on disk is bytes. A message from the network is bytes. A picture is bytes. If CP3 only gave you text strings, you would have no safe place to hold bytes that are not valid text.

`Buffer`, `Blob`, and `File` are language builtins — always available, with no import needed:

- `Buffer` — the changeable row of byte boxes, described above.
- `Blob` — a sealed, unchangeable packet of bytes with a label saying what kind of content it is, such as `"text/plain"`. Imagine a sealed envelope with a label on it. You can read the contents, but you cannot rewrite a letter inside the envelope.
- `File` — the same sealed packet as a `Blob`, plus two extra facts: a `name`, such as `"notes.txt"`, and a `lastModified` time.

### No import needed — read this first

You get these three tools with no import line at all — only `console` still needs its import:

```ts
import console from "std/console";
```

There is no `std/data` module, and no `std/buffer` module either. Common pitfall: writing `import { Buffer } from "std/data"` (or `"std/buffer"`). Do not. There is no such module — importing either one is the same unknown-module error as importing `std/randomlib`. Just use `Buffer` directly.

## Buffer, Blob, or File — which one do I pick?

Ask yourself one question first: **do I need to change the bytes after I make them?**

| Your situation | Pick this | Why, in plain words |
| --- | --- | --- |
| You will read and rewrite bytes, build a message, or cut a chunk out to change it | `Buffer` | A Buffer is the only one of the three you can change in place. |
| You have a finished packet of bytes that should not change, and you only need its size, its type label, or its contents as text or bytes | `Blob` | A Blob is sealed. Nobody can accidentally rewrite a box inside it. |
| Same as a Blob, but you also need a file name or a last-changed time | `File` | A File is a Blob with a name and a time attached. |
| You are handed a Blob or File and need changeable bytes from it | `Buffer.from(blob)` | This copies the sealed bytes into a fresh, changeable Buffer. See [Blobs and Files](/language/14-buffers-and-binary-data/04-blobs-and-files). |

A second common error is expecting a Blob to behave like a Buffer. It will not. Blobs have no `fill`, no index writing like `blob[0] = 65`, and no way to change a byte. If you try, the compiler will complain. That is deliberate: sealed means sealed.

## What a Buffer looks like when printed

```ts
import console from "std/console";

const greeting = Buffer.from("hi");
console.log(greeting); // prints: <Buffer 68 69>
console.log(greeting.length); // prints: 2
console.log(greeting.toString()); // prints: hi
```

Printing the Buffer itself shows `<Buffer 68 69>` — the same two bytes (`104`, `105`) written in hex. To see text, call `.toString()`. To see the raw bytes for debugging, print the Buffer itself and read the hex.

## Sharing and copying

Buffers share their boxes in a way that requires care:

- If you make a shortcut name that points at the same Buffer, changing boxes through the shortcut changes them for everyone.
- Cutting a view with `slice` or `subarray` does not photocopy the page — it puts a window over part of the same page.
- The one everyday operation that truly photocopies is `Buffer.from(otherBuffer)`.

The rule to retain is: **assignment aliases, `from` copies, views share.**

## The map of this chapter

1. [Creating Buffers](/language/14-buffers-and-binary-data/01-creating-buffers) — make your first Buffer four different ways, and learn the two helper checks `Buffer.byteLength` and `Buffer.isBuffer`.
2. [Reading and Writing Bytes](/language/14-buffers-and-binary-data/02-reading-and-writing-bytes) — look inside the row of boxes with `length` and `buf[i]`, change one box, and search for bytes.
3. [Transforming Buffers](/language/14-buffers-and-binary-data/03-transforming-buffers) — cut views, join buffers, fill and copy bytes, compare two buffers, and read and write whole numbers stored inside bytes.
4. [Blobs and Files](/language/14-buffers-and-binary-data/04-blobs-and-files) — seal bytes into a Blob, read a Blob back as text or bytes, and add a name and a date with File.
5. [Encoding and Conversion](/language/14-buffers-and-binary-data/05-encoding-and-conversion) — the complete treatment of turning text into bytes and bytes back into text, including hex and base64, plus the errors that break round trips.

## Recap

1. A byte is one box holding a number from `0` to `255`.
2. A Buffer is a changeable row of byte boxes. A string is text for people. They are not the same tool.
3. A Blob is a sealed packet of bytes with a type label. A File is a Blob with a name and a last-changed time.
4. `Buffer`, `Blob`, and `File` are builtins — no import line, ever. Importing `std/data` or `std/buffer` is an unknown-module error.
5. To see text, call `.toString()`. To see raw bytes, print the Buffer itself.

Next lesson: [Creating Buffers](/language/14-buffers-and-binary-data/01-creating-buffers).
