---
title: Reading and writing whole files
---
## Definition

Five everyday verbs, each with a sync twin (throws on failure) and a promise twin (rejects on failure):

1. **`readFile`** — read a whole file into one string.
2. **`writeFile`** — replace a file's entire contents with one string (creating it if needed).
3. **`appendFile`** — add one string to the *end* of a file (creating it if needed).

That is the whole chapter's cast. `readFileSync`/`writeFileSync`/`appendFileSync` are the same three verbs through the synchronous door (see the [landing page](./index.md) for the two-doors idea).

## Step 1: reading — `readFile(path, encoding?)` / `readFileSync`

```ts
const source = fs.readFileSync("src/main.cp3");   // string, thrown errors on failure
const later = await fs.readFile("src/main.cp3");  // string via promise; rejects on failure
```

Step by step:

1. The whole file is read into memory as one CP3 `string` (bulk read).
2. The optional `encoding` argument is **accepted and ignored** — contents always come back as UTF-8 text. Writing `"utf8"` there changes nothing; writing anything else changes nothing either, because there is only one text encoding for CP3 strings. Common pitfall: passing an encoding expecting Latin-1 conversion. See [text encoding](../20-text.md) for the real conversion door.
3. Missing/unreadable file → sync throws, promise rejects. Catch at your boundary and add context ("while reading config").

Use whole-file reads for configuration, small sources, and JSON text (or use [`JSON.parseFile`](../09-json/) to go straight to checked data). Do **not** treat a text read as a streaming parser for arbitrarily large files — memory holds everything; use the [streams](./05-streams-glob-and-watching.md) when bounded chunks matter, and byte doors (plain [file handles](./04-file-handles.md)) when the cargo is not text.

## Step 2: replacing contents — `writeFile(path, data)` / `writeFileSync`

```ts
await fs.writeFile("out.txt", "Build complete\n");
fs.writeFileSync("out.txt", "Build complete\n");
```

`writeFile` **overwrites**: the file is truncated and the new string becomes its entire contents, creating the file if it does not exist. Both forms take `data: string` only at namespace level.

Common pitfall: overwrite is *not* atomic. If your program dies mid-write, the file may hold a prefix of the new contents — a torn file. The professional pattern for "replace safely" is: write a temporary file *in the same directory*, then rename it over the destination (chapter [03](./03-path-operations.md) teaches `rename`). Even then, the standard library promises no transactional guarantees across crashes — the temp-then-rename idiom narrows the window to where your platform's rename is atomic; know that boundary before depending on it for precious data.

## Step 3: adding to the end — `appendFile(path, data)` / `appendFileSync`

```ts
await fs.appendFile(".log", "one more event\n");
```

`appendFile` adds `data` at the end of the file, creating it if needed, leaving existing contents untouched. It is the log-file verb. Note there is no separator magic: appending `"abc"` to a file ending in `"xyz"` yields `"xyzabc"` — include your own newlines.

## Step 4: one combined example

```ts
import console from "std/console";
import fs from "std/fs";

fs.writeFileSync("notes.txt", "first line\n");
fs.appendFileSync("notes.txt", "second line\n");

const all = await fs.readFile("notes.txt");
console.log(all);
await fs.writeFile("notes.txt", "replaced\n");
console.log("after replace:", await fs.readFile("notes.txt"));
```

Expected output:

```text
first line
second line

after replace: replaced

```

(The trailing blank line after `replaced` is that line's own `\n` plus `console.log`'s newline.)

## How it works underneath

Namespace-level text IO works on whole strings: reads bulk-load the file and decode UTF-8; writes encode the string (a verbatim UTF-8 copy — CP3 strings already are UTF-8 bytes) and replace/append. The promise twins run the same work inline and deliver failure as rejection instead of a throw — the promise is a failure-shape boundary, not a thread pool (see the [landing page](./index.md)).

## When whole-file operations are the wrong tool

1. **Huge files** — memory cost equals file size, twice over if you then process a copy. Stream in bounded chunks (chapter 05) for anything you would not happily fit in RAM twice.
2. **Binary cargo** — text doors will decode/re-encode and mangle non-UTF-8 bytes. Byte doors: `FileHandle.readFile()` → `Buffer` (chapter 04), stream `"data"` chunks as `Buffer` values (chapter 05).
3. **Concurrent writers** — nothing here locks. Two processes appending simultaneously can interleave at byte level; coordinate by design (single writer, per-writer files merged later, or OS locking outside this module's surface).
4. **Durability** — a completed `writeFile` means the OS accepted the bytes, not that they survived a power cut. `fs.fsync`-family flushes (chapter 03) exist for the stronger promise; use them where the data is precious.

## API summary

| Pair | Signature | In one sentence |
| --- | --- | --- |
| `readFileSync` / `readFile` | `(path: string, encoding?: string): string` (promise twin: `Promise<string>`) | Whole file as UTF-8 text; encoding arg accepted and ignored |
| `writeFileSync` / `writeFile` | `(path: string, data: string): undefined` (`Promise<undefined>`) | Replace entire contents; creates if missing; not atomic |
| `appendFileSync` / `appendFile` | `(path: string, data: string): undefined` (`Promise<undefined>`) | Add at end; creates if missing; no separator added |

## Recap

1. Three verbs, two doors each: read whole, replace whole, append.
2. Namespace reads always return `string`; `encoding` is ignored. Bytes need handles/streams.
3. Overwrite is not atomic — temp-file-then-rename is the professional replacement pattern.
4. Sync throws; promise rejects. Catch with context at your boundary.

Next: [Folders and facts about entries](./02-directories-and-metadata.md).
