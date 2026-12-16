---
title: "Working with bytes: Buffer, Blob and File"
---
This chapter family covers working with raw bytes in CP3. It treats creating buffers, reading and changing them, converting them to and from text, and packing bytes into a `Blob` or a `File`, in sequence.

## Four definitions

The following four definitions are used throughout.

1. **A byte** is one box holding one whole number from `0` to `255`, and nothing else. Each box holds exactly one number. A byte value of `65` is the letter `A` in the most common text code, but a byte can also be a raw number that is not a letter at all.
2. **Binary data** means data stored as bytes, not as readable text. A photo file, a sound file, and a network message are all binary data. Binary data cannot be read as a sentence, because most of its bytes are not letters.
3. **A Buffer** is a row of byte boxes whose contents a program can read and change. A box can be read, a new number can be written into a box, and a range of the row can be examined. In other words, a Buffer is a row in which every slot holds one byte and slots may be rewritten.
4. **Text and a Buffer are different types of value.** Text in CP3 (a `string`) is intended to be read by people. It is stored underneath as UTF-8 bytes, but programs work with letters and code points. A Buffer is intended for machines. It preserves the exact bytes, even when those bytes would not constitute valid text. The distinction is fundamental and recurs throughout. In other words: use a string when the value is read by people, and use a Buffer when the exact byte values matter.

One further term is used in almost every example:

- **To print** means to show a value on the screen so you can see what happened. In CP3, the real printing idiom used in the tests and examples is `console.log(...)`, after the import `import console from "std/console";`. One will see that pair at the top of every example in this course. When this course shows a comment like `// prints: hello` next to a line, it means that is the exact text that line writes to the screen.

## Why are `Buffer`, `Blob`, and `File` built in?

Programs constantly need to handle bytes. A file on disk is bytes. A message from the network is bytes. A picture is bytes. If CP3 only gave you text strings, you would have no safe place to hold bytes that are not valid text.

`Buffer`, `Blob`, and `File` are language builtins that solve this — they are always available, with no import needed. They give you three tools:

- `Buffer` — the changeable row of byte boxes, described above.
- `Blob` — a sealed, unchangeable packet of bytes with a label saying what kind of content it is, such as `"text/plain"`. Imagine a sealed envelope with a label on it. You can read the contents, but you cannot rewrite a letter inside the envelope.
- `File` — the same sealed packet as a `Blob`, plus two extra facts: a `name`, such as `"notes.txt"`, and a `lastModified` time. Imagine a labelled envelope that also tells you when it was written.

### No import needed — read this first

You get these three tools with no import line at all. `Buffer`, `Blob`, and `File` are built into the language, so their names are always in reach — only `console` still needs its import below:

```ts
import console from "std/console";
```

There is no `std/data` module, and no `std/buffer` module either, even though you may see those paths inside the compiler's own source tree. Those are where the implementation files live, not spellings your program writes.

Common pitfall: writing `import { Buffer } from "std/data"` (or `"std/buffer"`). Do not. There is no such module — importing either one is the same unknown-module error as importing `std/randomlib`, a module that does not exist. Just use `Buffer` directly.

## Buffer, Blob, or File — which one do I pick?

Ask yourself one question first: **do I need to change the bytes after I make them?**

| Your situation | Pick this | Why, in plain words |
| --- | --- | --- |
| One will read and rewrite bytes, build a message, or cut a chunk out to change it | `Buffer` | A Buffer is the only one of the three you can change in place. |
| You have a finished packet of bytes that should not change, and you only need its size, its type label, or its contents as text or bytes | `Blob` | A Blob is sealed. Nobody can accidentally rewrite a box inside it. |
| Same as a Blob, but you also need a file name or a last-changed time | `File` | A File is a Blob with a name and a time attached. |
| You are handed a Blob or File and need changeable bytes from it | `Buffer.from(blob)` | This copies the sealed bytes into a fresh, changeable Buffer. One will learn this in [Blob and File](./04-blob-and-file.md). |

In other words: Buffer is your workbench, where you cut and paste. Blob is a sealed parcel you hand around. File is a sealed parcel with a name tag and a date stamp.

A second common error is expecting a Blob to behave like a Buffer. It will not. Blobs have no `fill`, no index writing like `blob[0] = 65`, and no way to change a byte. If you try, the compiler will complain. That is deliberate: sealed means sealed.

## The learning map for this course

Read the chapters in order. Each chapter assumes you understood the one before it, and each one builds one new skill.

1. [Creating a buffer](./01-creating-a-buffer.md) — make your first Buffer four different ways, and learn the two helper checks `Buffer.byteLength` and `Buffer.isBuffer`.
2. [Reading and writing bytes](./02-reading-and-writing-bytes.md) — look inside the row of boxes with `length` and `buf[i]`, change one box, and search for bytes.
3. [Transforming buffers](./03-transforming-buffers.md) — cut views, join buffers, fill and copy bytes, compare two buffers, and read and write whole numbers stored inside bytes.
4. [Blob and File](./04-blob-and-file.md) — seal bytes into a Blob, read a Blob back as text or bytes, and add a name and a date with File.
5. [Encoding and conversion](./05-encoding-and-conversion.md) — the complete treatment of turning text into bytes and bytes back into text, including hex and base64, plus the errors that break round trips.

## What a Buffer looks like when printed

One small fact now, so later examples never confuse you. If you print a Buffer directly, CP3 shows its bytes as hex numbers, one after another:

```ts
import console from "std/console";

const greeting = Buffer.from("hi");
console.log(greeting); // prints: <Buffer 68 69>
console.log(greeting.length); // prints: 2
console.log(greeting.toString()); // prints: hi
```

Consider those three lines:

1. `Buffer.from("hi")` makes a Buffer with two boxes: `104` and `105`, the byte values of the letters `h` and `i`.
2. Printing the Buffer itself shows `<Buffer 68 69>`. The numbers `68` and `69` are those same two bytes written in hex (base 16). Hex is just a compact way to write byte values, using the digits `0` to `9` and then `a` to `f`. One will meet hex properly in [Encoding and conversion](./05-encoding-and-conversion.md). For now, only remember: printing a Buffer shows you its raw bytes, not its text.
3. `greeting.length` is `2`, because there are two boxes.
4. `greeting.toString()` turns the bytes back into text, so it prints `hi`.

Common pitfall: printing a Buffer and expecting to see text. If you want text, call `.toString()`. If you want to see the raw bytes for debugging, print the Buffer itself and read the hex.

## Sharing and copying

Buffers share their boxes in a way that requires care, so the rule is stated here and treated in detail in later chapters.

If you make a shortcut name that points at the same Buffer, changing boxes through the shortcut changes them for everyone. This is like two paper notes taped to the same notebook page. And cutting a view with `slice` or `subarray` does not photocopy the page — it puts a window over part of the same page.

The one everyday operation that truly photocopies is `Buffer.from(otherBuffer)`. That makes a brand-new page with the same numbers written on it. From then on, the two pages live separate lives.

Each point is demonstrated with runnable examples in [Creating a buffer](./01-creating-a-buffer.md) and [Transforming buffers](./03-transforming-buffers.md). The rule to retain is: **assignment aliases, `from` copies, views share.**

## Recap

1. A byte is one box holding a number from `0` to `255`.
2. A Buffer is a changeable row of byte boxes. A string is text for people. They are not the same tool.
3. A Blob is a sealed packet of bytes with a type label. A File is a Blob with a name and a last-changed time.
4. `Buffer`, `Blob`, and `File` are builtins — no import line, ever. Importing `std/data` or `std/buffer` is an unknown-module error.
5. To see text, call `.toString()`. To see raw bytes, print the Buffer itself.

## Next step

The definitions are now established. Creation is treated in [Creating a buffer](./01-creating-a-buffer.md): making a Buffer from text, from a list of numbers, from another Buffer, and from empty space, with the contents of each box shown exactly.
