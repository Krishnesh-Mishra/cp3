---
title: File system
---
## Definition

A **file** is a named sequence of bytes stored on disk. A **directory** (folder) is a named container holding files and other directories. A **path** identifies a file or directory as text (`"data/logs/today.txt"`; path syntax is documented in the [path chapter](../05-path.md)).

`std/fs` performs the corresponding operations: reading files into the program, writing files, listing directories, renaming, copying, deleting, and querying metadata such as size and modification time.

Three ideas carry the whole folder. Learn them once; every chapter uses them.

### Idea 1: every operation has two doors — sync and async

Most operations come in two spellings:

- **Synchronous** (`readFileSync`, `existsSync`, ...): the call does the work *right now*, blocking your thread, and either returns the answer or **throws** on failure.
- **Promise-based** (`readFile`, `stat`, ...): the call returns a **promise**; you `await` it for the answer, and failures **reject** the promise instead of throwing. No callback forms exist.

Use sync forms in short startup code where blocking is harmless and simpler to reason about; use promise forms when the surrounding program is already asynchronous, or when you want failures delivered as rejections (`try`-`await`/`catch`, or `.catch(...)`). Honest implementation note: the promise form does the work inline today — the promise boundary exists so failures reject rather than throw; it does not move work to a background pool. For latency-sensitive large reads, prefer the stream forms (chapter 05).

### Idea 2: text doors return strings; byte doors return Buffers

Whole-file namespace reads (`readFile`/`readFileSync`) **always return a CP3 `string`** (UTF-8 text). An optional `encoding` argument is accepted and ignored — UTF-8 is the only meaningful value for a CP3 string. When content must remain exact **bytes** (images, archives, anything non-text), use the byte doors: `FileHandle.readFile()` (chapter 04), or the streams (chapter 05). Choosing text doors for binary data corrupts it through decoding; choosing byte doors for text forces manual decoding. Match the door to the cargo.

### Idea 3: paths are measured from where you stand

Relative paths mean "from the process working directory" — the folder your program woke up in (see the [process chapter](../03-process/)). Build paths with [`std/path`](../05-path.md)'s `join` rather than hand-gluing separators, and the same code works on every platform.

## Step 0: Import

```ts
import fs from "std/fs";
```

Default import. File operations run with your process's permissions — the module never grants rights the OS would deny.

## The five chapters

1. [Reading and writing whole files](./01-reading-and-writing.md) — `readFile`/`writeFile`/`appendFile` and their sync twins.
2. [Folders and facts about entries](./02-directories-and-metadata.md) — `mkdir`, `readdir`, `stat`/`lstat`, `existsSync`, `access`, `unlink`/`rm`/`rmdir`.
3. [Moving, copying, linking, and timing](./03-path-operations.md) — `rename`, `truncate`, `utimes`, `chmod`, `link`/`symlink`/`readlink`/`realpath`, `mkdtemp`, `copyFile`, `cp`, `fsync`/`fdatasync`.
4. [Open files: handles and directory readers](./04-file-handles.md) — `open`/`openSync` → `FileHandle`, and `opendir` → `Dir`.
5. [Streams, globbing, watching, and volume facts](./05-streams-glob-and-watching.md) — `readFileStream`/`writeFileStream`, `glob`, `watch`, `statfs`, `fs.constants`.

## Combined example

```ts
import console from "std/console";
import fs from "std/fs";

const text = fs.readFileSync("config.json");
fs.writeFileSync("backup.json", text);

const names = await fs.readdir(".");
console.log("entries in this folder:", names.length);

const stats = await fs.stat("config.json");
if (stats.isFile) {
  console.log("bytes:", stats.size);
}
```

Expected shape (counts are yours to produce):

```text
entries in this folder: 12
bytes: 348
```

## Recap and next step

1. Two doors per operation: sync (throws) and promise (rejects). Pick by context, not habit.
2. Namespace reads are text doors (`string`); byte-perfect cargo uses handles or streams.
3. Relative paths start at the working directory; build them with `path.join`.
4. Errors (missing files, permissions, wrong kinds) are normal outcomes — catch them at your boundary with context.

Next: [Reading and writing whole files](./01-reading-and-writing.md).
