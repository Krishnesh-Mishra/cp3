---
title: Blobs and Files
---
In the previous chapters a Buffer was your workbench: a changeable row of byte boxes you could read, rewrite, slice, and join. Now we learn the opposite tool on purpose: the parcel nobody may rewrite.

By the end of this chapter one will be able to seal bytes into a `Blob`, read a Blob back as text or as a Buffer, cut a piece off a Blob, stream a Blob's contents, and add a name and a date with a `File`.

## Definitions

1. **Immutable** means "cannot be changed after creation". An immutable thing can be shared, passed around, and stored without anyone secretly altering it. A Blob is immutable by design.
2. **A part** is one ingredient you hand to the Blob constructor: a piece of text, a Buffer, another Blob, or a File. The Blob joins its parts end to end, in order, into one sealed byte sequence. Like packing items into a parcel: part one goes in first, then part two, and so on.
3. **A type label** (the `type` property) is a short text label saying what kind of content the parcel holds, such as `"text/plain"` or `"text/html"`. It is a label, not a lock. It promises nothing is enforced; it simply tells the next reader what to expect. CP3 always stores this label in lower case.
4. **A promise** is a value that stands for a result arriving later. When you ask a Blob for its contents, the answer comes back as a `Promise<...>` — a placeholder for text or bytes — and you collect the real result with `await`. In other words, `await blob.text()` means "wait for the parcel to be opened and hand me the text inside". Because a Blob's bytes are already in memory, these promises resolve immediately, but the `await` spelling is still how you ask.

## Building a Blob: `new Blob(parts, options?)`

**Why this exists.** You have pieces — a greeting here, some bytes there, a whole other parcel — and you need one finished, sealed packet to store, send, or hand to another part of your program.

**How it works, step by step:**

1. The first argument is a **list of parts**. Each part must be a string, a Buffer, a Blob, or a File. The parts are joined in list order.
2. The second argument is optional **options**: a small object that may carry a `type` label. You may omit it, or pass `{ type: "..." }`.
3. The result is a new Blob whose bytes are the concatenation of its parts, sealed at birth.

```ts
import console from "std/console";

const blob = new Blob(["hello", Buffer.from(" "), "world"], { type: "Text/Plain" });
console.log(blob.size); // prints: 11
console.log(blob.type); // prints: text/plain
console.log(await blob.text()); // prints: hello world
```

Consider the following:

1. The parts are `"hello"`, a one-byte Buffer holding a space, and `"world"`. Joined, they make `hello world` — `5 + 1 + 5 = 11` bytes.
2. `blob.size` is that byte count, `11`. Note the spelling: `size` here, while a Buffer's count is called `length`. Same idea ("how many bytes?"), different name on each tool. Do not mix them up.
3. `blob.type` reads `text/plain`, all lower case, even though we wrote `"Text/Plain"`. CP3 lowercases the label at construction, per the web standard. `"TEXT/HTML"` becomes `"text/html"`. With no options at all, the type is the empty string `""`.
4. `await blob.text()` opens the parcel and decodes its bytes as UTF-8 text: `hello world`.

A variable holding a parts list works exactly like a literal list:

```ts
const parts: string[] = ["a", "b", "c"];
const joined = new Blob(parts);
console.log(joined.size); // prints: 3
console.log(await joined.text()); // prints: abc
```

**What a part may not be.** Typed arrays and plain number lists are refused as parts — note this is stricter than `Buffer.from`, which *does* accept typed arrays and views (see [Creating Buffers](/language/14-buffers-and-binary-data/01-creating-buffers)). If you have numbers, first make a Buffer from them with `Buffer.from([72, 105])`, then use that Buffer as the part. The compiler will tell you when a part has the wrong kind.

Common pitfall: expecting to change a Blob after making it. There is no `blob[0] = 65`, no `fill`, no way to append. Sealed means sealed. If you need different bytes, build a new Blob — usually by slicing the old one, which is coming up shortly.

## Reading a Blob back: `text()`, `arrayBuffer()`, and `bytes()`

A sealed parcel is useless if you cannot open it. Three readers open it in three shapes. All three return promises, so all three are collected with `await`.

| Reader | What you get | Use it when |
| --- | --- | --- |
| `blob.text()` | `Promise<string>` — the bytes decoded as UTF-8 text | The contents are text you want to read. |
| `blob.arrayBuffer()` | `Promise<Buffer>` — a fresh, changeable Buffer copy of the bytes | You need changeable bytes (the name is borrowed from the web platform; in CP3 the result is a Buffer). |
| `blob.bytes()` | `Promise<Buffer>` — exactly the same as `arrayBuffer()` | Same as above; the shorter name. |

```ts
import console from "std/console";

const blob = new Blob(["hello world"]);
console.log(await blob.text()); // prints: hello world
console.log((await blob.arrayBuffer()).toString()); // prints: hello world
console.log((await blob.bytes()).toString("hex")); // prints: 68656c6c6f20776f726c64
```

Notice the parentheses in the last two lines: `(await blob.bytes())` first collects the Buffer out of the promise, and only then may you call `.toString(...)` on it. Common pitfall: writing `await blob.bytes().toString()` — that tries to call `toString` on the promise placeholder itself, before the parcel is opened. Open first, then use.

**Copy or share?** The Buffer you receive is a **fresh copy**. Changing it never changes the Blob (nothing can change a Blob anyway), and two calls to `bytes()` give two independent Buffers. This matches the rule from Chapter 1: `Buffer.from` copies, assignment aliases, and here the reader copies for you.

There is also the direct unsealing form you met in Chapter 1, with no `await` needed:

```ts
const opened = Buffer.from(blob);
console.log(opened.toString()); // prints: hello world
```

`Buffer.from(blob)` copies the Blob's bytes into a fresh Buffer synchronously. Use it when you already hold the Blob in hand and want changeable bytes right now. Use the promise readers when your surrounding code is already written in the `await` style, or when you specifically want the text decoding of `text()`.

## Cutting a piece off: `Blob.slice(start?, end?, contentType?)`

**Why this exists.** You have a big sealed parcel but only need part of it — the first lines, the tail, a header. `slice` cuts a new, smaller Blob out of the range you name. The original parcel is untouched (it is sealed, so it could not be touched anyway).

**How it works.** `blob.slice(start, end, contentType)` follows the same range rules as Buffer slices: start inclusive, end exclusive, negatives count from the end, fractions truncate, everything clamps, an omitted end means the parcel's end, and an empty selection gives an empty Blob. All three arguments are optional; a bare `blob.slice()` copies the whole parcel.

One rule is different from Buffers and surprises everyone once: **the slice's type label is empty by default.** It does not inherit the parent Blob's type. If you want a label on the slice, pass it as the third argument.

```ts
import console from "std/console";

const blob = new Blob(["hello world"], { type: "text/plain" });
const tail = blob.slice(6, 11);
console.log(tail.size); // prints: 5
console.log(await tail.text()); // prints: world
console.log(tail.type); // prints: (empty string)
const lastFive = blob.slice(-5);
console.log(await lastFive.text()); // prints: world
const typed = blob.slice(0, 5, "Text/HTML");
console.log(typed.type); // prints: text/html
console.log(await typed.text()); // prints: hello
```

Consider the type lines, because they define the behaviour:

1. `tail.type` is empty, even though the parent's type is `"text/plain"`. The slice starts unlabelled unless you label it.
2. `blob.slice(-5)` — one negative start — frames the last five boxes: `world`.
3. `typed` passes `"Text/HTML"` explicitly, and CP3 lowercases it to `text/html`, exactly as at construction.

`size`, `type` (and on a File, `name` and `lastModified`) are read-only properties. Assigning to them is rejected. A sliced Blob is a brand-new parcel; the parent keeps its own label and bytes.

## Streaming a Blob: `stream()`, `on(...)`, and `cancel()`

**Why this exists.** Some consumers do not want the whole parcel at once. They want to be notified: "here is the content" (a `data` event), then "that is all" (an `end` event). `blob.stream()` returns a handle for that style of listening. An **event** is a named happening ("data arrived", "finished") that your code reacts to by supplying a **listener** — a function that runs when the happening occurs.

**The CP3 quirk — learn it now, not at midnight.** In CP3, Blob streaming delivery is **synchronous** and arrives in **one chunk**. This is a documented deviation from the web's asynchronous streaming. Concretely:

1. The first time you register a `"data"` listener with `on("data", ...)`, delivery happens immediately, right there on that line: your listener is called once with the whole content as a Buffer.
2. Any `"end"` listeners registered before that moment are then called.
3. An `"end"` listener registered *after* delivery fires immediately upon registration.
4. Errors never occur; an `"error"` listener may be accepted but is never called.
5. Calling `cancel()` before any delivery suppresses everything: listeners registered afterwards never fire.

So the practical pattern is: register your `"end"` listener first if you care about order, then your `"data"` listener to trigger delivery — or simply register `"data"` and know the content lands before the next line runs. Because delivery is synchronous, you may read a variable your listener set on the very next line. In a real asynchronous stream you could not. Do not carry habits from web streaming into CP3 Blob streams.

```ts
import console from "std/console";

const blob = new Blob(["streamed"]);
const stream = blob.stream();
stream.on("end", () => {
  console.log("end");
});
stream.on("data", (chunk) => {
  console.log(chunk.toString()); // the whole content, as a Buffer
});
// prints: streamed
// prints: end
```

Step by step: the `"end"` listener is registered first, so it waits in a list. The `"data"` registration then triggers delivery in that same instant: the data listener prints `streamed`, and then the waiting end listener prints `end`. Both lines appear before any code following the registrations would run.

```ts
const other = blob.stream();
other.cancel();
other.on("data", (chunk) => {
  console.log("never");
});
console.log("after-cancel"); // prints: after-cancel
```

Cancel first, and the data listener above is simply never called. Only `after-cancel` prints.

Things to watch out for with streams:

1. **Expecting chunks.** There is exactly one chunk: everything. If you write code that processes many small pieces, it will still work, but it will see one big piece.
2. **Forgetting `cancel`.** A stream you no longer want should be cancelled before delivery; afterwards, delivery has already happened synchronously, so there is nothing left to cancel.
3. **Trying to import the stream type.** The handle's type (`BlobStream`) is reached only by calling `blob.stream()` and letting inference name it. It is not a name you import — and neither are `Buffer`, `Blob`, and `File`, which are builtins. Just hold the handle in a variable and call `on` / `cancel` on it.

**When to use `stream()` at all.** The promise readers (`text()`, `bytes()`) are more direct for in-memory content and are what most programs should reach for. Use `stream()` when the surrounding API expects the listen-for-events style, or when you are mirroring code written for streaming sources. Choosing promise readers by default is not a compromise; for data already in memory, they are the honest tool.

## File: a Blob with a name and a date

**Why this exists.** A parcel on a desk usually has two extra facts written on it: what it is called, and when it was packed. A File carries exactly those two facts on top of everything a Blob already does.

**How it works.** `new File(parts, name, options?)`:

1. `parts` — the same ingredient list as a Blob: strings, Buffers, Blobs, or Files, joined in order.
2. `name` — a required string, such as `"notes.txt"`. It must be a string; the compiler rejects other kinds.
3. `options` — optional, with two fields: `type` (labelled and lowercased exactly like a Blob's) and `lastModified` (a number of milliseconds since the start of 1970, the standard computer epoch; one will almost always copy such a number from elsewhere rather than invent one).

```ts
import console from "std/console";

const file = new File(["body"], "notes.txt", {
  type: "Text/Plain",
  lastModified: 1700000000000,
});
console.log(file.name); // prints: notes.txt
console.log(file.lastModified); // prints: 1700000000000
console.log(file.size); // prints: 4
console.log(file.type); // prints: text/plain
console.log(await file.text()); // prints: body
console.log((await file.bytes()).toString()); // prints: body
```

Everything else works exactly as on a Blob: `slice`, `text()`, `arrayBuffer()`, `bytes()`, `stream()`. A File is a Blob for all sharing purposes, so a File may be a part inside another Blob or File, and `Buffer.from(file)` unseals a File just like a Blob.

**The default date.** If you omit `lastModified`, CP3 stamps the File with the construction time — the moment your program runs `new File(...)`. (Inside the runtime, a negative `lastModified` value also means "now".) So two Files built at different moments, with no explicit date, carry different `lastModified` values. If your program must be reproducible — same inputs, same outputs, every run — pass `lastModified` explicitly.

Common pitfall: expecting `file.name` or `file.lastModified` to be writable, like ordinary object fields. They are read-only, along with `size` and `type`. A File's label and date are facts about the parcel, fixed when it was packed.

## One combined example: seal, slice, read, name

The whole chapter in one program. Predict each printed line before you peek at its comment.

```ts
import console from "std/console";

const blob = new Blob(["hello", Buffer.from(" "), "world"], { type: "Text/Plain" });
console.log(blob.size); // prints: 11
console.log(blob.type); // prints: text/plain
console.log(await blob.text()); // prints: hello world
console.log((await blob.bytes()).toString()); // prints: hello world

const piece = blob.slice(6, 11, "text/plain");
console.log(await piece.text()); // prints: world
console.log(piece.type); // prints: text/plain

const opened = Buffer.from(blob);
opened[0] = 72;
console.log(opened.toString()); // prints: Hello world
console.log(await blob.text()); // prints: hello world

const file = new File([blob, "!"], "greeting.txt", { lastModified: 1700000000000 });
console.log(file.name); // prints: greeting.txt
console.log(file.size); // prints: 12
console.log(await file.text()); // prints: hello world!

const stream = blob.stream();
stream.on("data", (chunk) => {
  console.log("chunk:" + chunk.toString());
});
// prints: chunk:hello world
```

Trace the middle of that program with care, because it contains the chapter's central lesson. `opened` is a changeable copy made *from* the Blob. Writing `72` (`H`) into `opened[0]` changes only the copy. The Blob still reads `hello world` on the next line, sealed and untouched. Copying out of a parcel never reaches back inside it.

## Common pitfalls

1. **`size` on Blob/File, `length` on Buffer.** Same question, different name per tool.
2. **A slice's type is empty unless you pass one.** Parent labels do not inherit.
3. **Types are lowercased at construction and at slicing.** `"Text/Plain"` is stored as `"text/plain"`.
4. **Parts must be string, Buffer, Blob, or File.** Number lists and typed arrays are rejected; convert numbers with `Buffer.from([...])` first.
5. **Open promises before using them.** `(await blob.bytes()).toString(...)`, with the parentheses in that order.
6. **Stream delivery is synchronous, in one chunk, with no errors.** Register `end` before `data` if order matters to you, and `cancel()` before delivery to suppress it.
7. **`name` and `lastModified` are read-only**, as are `size` and `type`.
8. **Omitted `lastModified` means "now".** Pass it explicitly when reproducibility matters.

## Why sealed packets exist

Immutability is not stubbornness; it is a safety feature. Because a Blob's bytes can never change, you can hand the same Blob to three functions, store it in a cache, or keep it in a log, and no distant mutation can alter recorded contents afterwards. Contrast the Buffer, where aliasing and views are documented and powerful, and must therefore be used deliberately. The rule is: **change bytes in a Buffer, publish them as a Blob, and archive the story as a File.**

## Why Blob streams deliver all at once

Two implementation facts follow.

First, Blob and File contents are held as plain in-memory byte strings in CP3. That is why the promise readers "resolve immediately" and why streaming delivers synchronously: there is no disk, no socket, and no chunking underneath to wait for. The synchronous one-chunk stream is a deliberate, documented deviation from the web's `ReadableStream` model, kept until a unified streaming body lands; code must not assume backpressure, partial reads, or error events from `Blob.stream()`.

Second, `Buffer.from(blob)` and the promise readers copy. A Blob part that is itself a Buffer contributes a copy of that Buffer's bytes at construction time, so later writes to the Buffer do not leak into the Blob. Sealing freezes a snapshot. If you need the Blob to reflect later Buffer changes, that is impossible by design — build a new Blob instead.

## Recap

1. `new Blob(parts, options?)` seals string / Buffer / Blob / File parts, in order, with an optional lowercased `type` label (default empty).
2. `size` and `type` are read-only. `slice(start?, end?, contentType?)` cuts a fresh Blob; its type is empty unless you pass one.
3. Readers: `text()` gives UTF-8 text; `arrayBuffer()` and `bytes()` each give a fresh Buffer copy. All arrive as promises — open with `await`, then use.
4. `Buffer.from(blob)` unseals synchronously into a changeable copy.
5. `stream()` delivers synchronously, once, whole, with `end` after `data`, no errors, and `cancel()` suppressing delivery if called first.
6. `new File(parts, name, options?)` adds read-only `name` and `lastModified` (milliseconds since the epoch, defaulting to construction time). Everything else behaves as a Blob, and a File is a valid part anywhere a Blob is.

## Next step

You can now hold bytes in three forms: changeable, sealed, and named. One large subject remains: **encodings** — the rules that turn text into bytes and back, including the reversible ones (hex, base64) you should use whenever bytes are not really text. That is [Encoding and conversion](/language/14-buffers-and-binary-data/05-encoding-and-conversion), the final chapter of this course.
