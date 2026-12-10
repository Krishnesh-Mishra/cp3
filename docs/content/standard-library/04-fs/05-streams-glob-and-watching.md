---
title: Streams, globbing, watching, and volume facts
---
## Definition

Four remaining tools, gathered because they are the cabinet's "power accessories":

1. **Streams** — instead of reading a whole file into memory at once, process it in **chunks** (bounded pieces): one chunk arrives, you handle it, the next arrives. Memory stays flat no matter how big the file. This is the professional answer to "the file is bigger than RAM-friendly".
2. **Glob** — find paths by *pattern* ("every `.txt` under `src/`"), the way shells do.
3. **Watch** — be notified when a file or folder changes, instead of checking repeatedly.
4. **statfs + constants** — volume facts ("how full is this disk?") and the cabinet's dials of magic numbers (`fs.constants`), named once here so every chapter's references resolve.

## Step 1: reading streams — `readFileStream(path, chunkSize?)` and `createReadStream`

```ts
import { Buffer } from "std/data";

const reader = fs.readFileStream("large.log", 64 * 1024);
reader.on("data", (chunk: Buffer): undefined => {
  // chunk is a std/data Buffer holding this piece's file bytes
  return undefined;
});
reader.on("end", (): undefined => undefined);
reader.on("error", (message: string): undefined => undefined);
```

Step by step:

1. `readFileStream(path, chunkSize?)` returns a `ReadStream`. `chunkSize` defaults to **64 KiB** when omitted or `0`.
2. The pump starts at the **first `on` registration** and posts one read per microtask — so register your `"data"` listener before expecting chunks, and keep the event loop driven.
3. Events: `"data"` (a `Buffer` chunk of file bytes — exact bytes, never decoded text), `"end"` (EOF reached), `"error"` (message string; see the warning below).

`createReadStream(path, chunkSize?)` is the exact Node-spelling alias of `readFileStream`. A `FileHandle`'s `createReadStream()` (chapter 04) returns the same kind of stream over the already-open file, sharing its offset.

**The error warning, in bold because it bites:** for `ReadStream`, a read failure with **no `"error"` listener throws from its microtask and terminates the program**. Always register an `"error"` handler on streams you cannot afford to lose — or accept the termination as your error policy, knowingly.

## Step 2: writing streams — `writeFileStream(path)` and `createWriteStream`

```ts
const writer = fs.writeFileStream("out.bin");
writer.write("piece one ");
writer.write(bufferChunk); // string | Buffer both accepted
writer.on("error", (message: string): undefined => undefined);
writer.end(); // closes the file
```

1. `writeFileStream(path)` returns a `WriteStream`. The destination is opened (truncated) **lazily at the first `write`/`end`** — creating the stream object alone touches nothing.
2. `write(chunk)` accepts `string | Buffer` and appends bytes.
3. `end()` closes the file. Failures surface on `"error"` listeners; with no listener, a failure throws from the call site.

`createWriteStream(path)` is the exact alias. Handle-created `createWriteStream()` (chapter 04) streams over the open file at its offset.

Stream sizing guidance: a larger `chunkSize` trades fewer callbacks for more memory per chunk. 64 KiB is the sane default; raise it only on measured evidence.

## Step 3: finding paths by pattern — `glob(patterns, options?)` / `globSync`

```ts
const texts = fs.globSync("src/**/*.txt");
const many = await fs.glob(["a/*.json", "b/*.json"], { cwd: "project" });
```

Step by step:

1. `patterns` is one pattern string or a list of them; matching paths come back as `string[]`.
2. Pattern alphabet: `*` and `?` and `[...]` match *within* one path segment; `**` spans segments (any depth). A leading-dot name (hidden file) matches only a pattern segment that itself starts with `.` — dotfiles stay hidden unless you ask.
3. `options.cwd` roots relative patterns. Results are **sorted**, duplicates removed, and spelled from the search root — with a `cwd` given, results carry that prefix (they do not come back cwd-relative-stripped).

Common pitfall: expecting glob to *create* or *read* anything. It only finds path spellings; open them with the chapter 01–04 verbs.

## Step 4: being told about change — `watch(path, callback)`

```ts
const watcher = fs.watch("config.json", (eventType, filename) => {
  console.log("changed:", eventType, filename);
});
// ... later:
watcher.close();
```

1. `watch` observes a file or directory and calls `callback(eventType, filename)` on every change; `eventType` is `"change"` or `"rename"` (rename covers moves/replacements — e.g. editors that save by replacing the file).
2. It returns an `FsWatcher`; `watcher.close()` stops delivery. **The watcher keeps the program alive until closed** — an unclosed watcher is a reason a process refuses to exit. Always close watchers you no longer need (or accept the lingering knowingly for daemons).

Honest limits: watch events are *hints*, delivered with OS timing and coalescing; contents may change again before you read them. Re-read the file when woken (do not trust that you know what changed), and debounce rapid-fire events in your own code when reacting expensively.

## Step 5: volume facts — `statfs(path)` / `statfsSync`

```ts
const volume = await fs.statfs("data"); // for the volume holding this path
console.log(volume.bsize, volume.bfree, volume.files);
```

Returns a `Statfs` for the filesystem volume containing `path`:

| Field | Meaning |
| --- | --- |
| `type` | Filesystem type code as a decimal string (`"0"` where the platform reports none) |
| `bsize` | Fundamental block size, bytes |
| `blocks` | Total blocks on the volume |
| `bfree` | Free blocks |
| `bavail` | Blocks free for unprivileged use |
| `files` | Total inodes (file slots) |
| `ffree` | Free inodes |

The six counts are `u64` in a native package (exact; `number` in typescript mode), like `FileStats.size`. Free space in bytes ≈ `bsize × bfree` (or `bavail` for what *you* may use). Use for "is there room?" prechecks and diagnostics — remembering that between check and write, other processes share the same volume (the check-then-use warning of chapter 02 applies here too).

## Step 6: the magic numbers, named — `fs.constants`

`fs.constants` is a **property**, not a call: `fs.constants.F_OK` reads a field of the runtime's constants struct. Never write `fs.constants()`.

Three families live there:

1. **Access bits** for chapter 02's `access`: `F_OK` (0, existence), `R_OK` (4), `W_OK` (2), `X_OK` (1). Combine with bitwise-or.
2. **Open flags** (`O_*`) for chapter 04's numeric `open` flags: `O_RDONLY`, `O_WRONLY`, and the rest of the core set at *platform values* — `0` where the platform lacks that flag. Never hard-code raw numbers from another OS's headers; read them from here.
3. **Copy bits** for `copyFile` modes: `COPYFILE_*` at 1/2/4 (including `COPYFILE_EXCL`, chapter 03).

In other words: `constants` is where the cabinet keeps its labeled dials so your code speaks in names (`fs.constants.R_OK`) instead of superstition (the number 4, whose meaning dies on the next platform).

## Step 7: one combined example

```ts
import console from "std/console";
import fs from "std/fs";

const reader = fs.readFileStream("large.log");
let total = 0;
reader.on("data", (chunk): undefined => {
  total += chunk.length;
  return undefined;
});
reader.on("end", (): undefined => {
  console.log("total bytes streamed:", total);
  return undefined;
});
reader.on("error", (message: string): undefined => {
  console.error("stream failed:", message);
  return undefined;
});

const matches = fs.globSync("src/**/*.cp3");
console.log("source files found:", matches.length);
```

Expected output shape:

```text
total bytes streamed: <file size>
source files found: <count>
```

## How it works underneath

Streams pump one chunk per microtask from a reader thread posting to the event loop — bounded memory, exact bytes (`Buffer` chunks), first-`on` starts the pump. `glob` walks the tree from the search root applying segment rules (`**` crossing segments, dotfiles gated on literal leading dots), then sorts and de-duplicates. `watch` registers with the OS's change-notification facility (libuv-backed) and forwards events; the watcher object pins the loop until closed. `statfs` asks the OS about the containing volume. `constants` is a struct of platform-valued integers mirroring the OS's own headers.

## Streams, watches, and their sharp edges

1. **Unhandled stream `"error"` is fatal by design** (read side: throws from the pump microtask; write side: throws at the call site). This is deliberate loud failure — but only if you agree to it. Register handlers wherever termination would surprise you.
2. **Lazy open means late errors.** A `WriteStream`'s open failure surfaces at first `write`/`end`, not at creation. Code that creates-then-checks-then-writes-later must keep the `"error"` listener attached from creation.
3. **Watch semantics are OS-flavored.** Event names (`"change"`/`"rename"`), coalescing, and recursive-directory behavior differ by platform. Treat events as "something may have changed; look again", never as a precise diff.
4. **Glob spelling is root-relative.** With `options.cwd`, returned paths carry the cwd prefix. Feeding them straight back into `readFile` works *because* of that prefix; stripping it "for cleanliness" breaks the round trip unless you also chdir.

## API summary

| Member | In one sentence |
| --- | --- |
| `readFileStream(path, chunkSize?)` / `createReadStream` | `ReadStream`; 64 KiB default chunks as `Buffer`; pump starts at first `on`; unhandled `"error"` is fatal |
| `writeFileStream(path)` / `createWriteStream(path)` | `WriteStream`; lazy truncating open; `write(string\|Buffer)`, `end()`, `"error"` throws at call site if unhandled |
| `glob(patterns, options?)` / `globSync` | Sorted, de-duplicated matches; `*`/`?`/`[]` in-segment, `**` across, dotfiles need literal dot; `options.cwd` roots relative patterns |
| `watch(path, callback)` → `FsWatcher` | `callback(eventType, filename)`; `eventType` is `"change"`/`"rename"`; `close()` stops and releases the loop pin |
| `statfsSync` / `statfs` | `Statfs`: `type` string + `bsize`/`blocks`/`bfree`/`bavail`/`files`/`ffree` counts |
| `fs.constants` (property) | `F_OK`/`R_OK`/`W_OK`/`X_OK`, `O_*` open flags (platform values), `COPYFILE_*` bits (1/2/4) |

## Recap

1. Streams bound your memory: `Buffer` chunks in, `string | Buffer` out; 64 KiB default; pump starts at first listener; unhandled `"error"` kills — register handlers.
2. `glob` finds sorted, de-duplicated path spellings; `**` crosses segments; dotfiles need a literal dot; `cwd` prefixes results.
3. `watch` delivers `"change"`/`"rename"` hints and pins the loop until `close()` — re-read contents when woken.
4. `statfs` reports the containing volume; `fs.constants` names every magic number (property, never a call).

Back to the [file system landing page](./index.md).
