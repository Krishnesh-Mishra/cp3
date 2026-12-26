---
title: "Open files: handles and directory readers"
---
## Definition

Until now, operations named a file by its path each time — open, work, close, all inside one call. Sometimes you need to keep a file *open*: read a piece here, write a piece there, check the size in between, flush at the end. An open file in your program is represented by a **handle** — think of it as a claim ticket for the file: while you hold the ticket, the file stays open and remembers your current reading/writing position.

A second object in this chapter, the **Dir**, is the same idea for folders: an open directory ticket you can read entries from and eventually hand back.

Two vocabulary words:

- **Offset** (or position) — how far into the file you currently are, in bytes. Reading advances it; an explicit position in some calls does not.
- **Flags** — the mode you open with: read-only, write-truncate, append, and friends, spelled as Node flag strings (`"r"`, `"w"`, ...) or built numerically from `fs.constants` (chapter 05).

## Step 1: opening — `open(path, flags?, mode?)` / `openSync`

```ts
const handle = await fs.open("data.bin", "w");        // create/truncate, write-only
const readHandle = fs.openSync("data.bin", "r");      // read-only
await handle.close();
```

Step by step:

1. `open` (promise) / `openSync` (throws) return a `FileHandle`.
2. `flags` accepts a Node flag string. The supported spellings:
   - `"r"` read-only; `"r+"` read+write.
   - `"w"` write-only, truncate/create; `"w+"` read+write, truncate/create.
   - `"a"` append-only (writes always go to the end); `"a+"` append + read.
   - `"wx"`/`"x"` create exclusively (fail if exists); `"ax"` append-exclusive variants.
   - `"rs"`/`"sr"` synchronous-read spellings; `"as"` append-sync (maps to append-update; durability then relies on `sync()`).
   In words: the base letter says read/write/append, `+` adds the other direction, `x` says "only if new", `s` says "synchronous flavor". The `+` variants open for reading and writing together.
3. `flags` may instead be a **numeric flag word** built from `fs.constants` `O_*` bits (`O_RDONLY`, `O_WRONLY`, ...) — same meaning, arithmetic spelling.
4. `mode` is the numeric creation mode for newly created files (permission flavor at birth).

Common pitfall: `"w"` truncates *immediately* on open. Reopening with `"w"` to "append a bit more" erases the file first. Match the flag to the intention table above.

## Step 2: the handle's verbs (all promise-based)

Every `FileHandle` method returns a promise (the handle itself is already open; its operations are the async surface):

| Method | Signature | Plain-words meaning |
| --- | --- | --- |
| `read` | `(len?, position?): Promise<Buffer>` | Read up to `len` bytes (default 65536; **negative length reads to EOF**). Resolves with a `Buffer` of the bytes actually read (fewer at EOF). |
| `write` | `(data: string \| Buffer, position?): Promise<f64>` | Write text or bytes; resolves with the byte count written. |
| `readFile` | `(): Promise<Buffer>` | Read from the **current offset** to EOF — the handle is *not* rewound first. |
| `writeFile` | `(data: string \| Buffer): Promise<undefined>` | Write at the current offset **without truncating** — bytes past what you write survive untouched. |
| `truncate` | `(len?): Promise<undefined>` | Resize the open file (default 0). |
| `sync` / `datasync` | `(): Promise<undefined>` | Flush to stable storage (data-only for `datasync`). |
| `stat` | `(): Promise<FileStats>` | Metadata of the open file (chapter 02's `FileStats`). |
| `close` | `(): Promise<undefined>` | Close the handle. **Idempotent** (closing twice is fine); later operations reject. |
| `createReadStream` / `createWriteStream` | `(): ReadStream / WriteStream` | Streams over *this* open file (chapter 05) — do not close the handle while a stream is live. |

### The position rule (the one subtlety)

Both `read` and `write` accept an optional explicit `position`:

- **Omitted**: work happens at the current offset, and the offset **advances** past the bytes touched.
- **Given (`>= 0`)**: work happens at that absolute byte position, and the current offset is **left unchanged** — a peek without moving your bookmark.

```ts
const handle = await fs.open("data.bin", "w");
await handle.write("hello");            // offset now 5
const peek = await handle.read(3, 0);   // "hel", offset still 5
await handle.close();
```

### Current-offset file verbs (no rewind surprises)

- `handle.readFile()` reads from *here* to EOF. After a `read(3)`, it returns the remainder — deliberate. To re-read from the start, read_file with explicit positions or reopen. (Contrast namespace `fs.readFile`, which always reads the whole file from byte 0.)
- `handle.writeFile(data)` writes at the current offset and does **not** truncate: writing `"x"` over byte 5 of a 10-byte file leaves bytes 6–9 intact. If you want replacement semantics, `truncate(0)` first or use `"w"` flags at open.

## Step 3: directory readers — `opendir(path)` / `opendirSync` → `Dir`

```ts
const dir = await fs.opendir("data");
const entries = await dir.read();  // Dirent[]
await dir.close();
```

Step by step:

1. `Dir.read()` resolves with **all remaining entries** on the first call (sorted), and empty arrays afterwards. This is a documented simplification of Node's paged reading: one call drains the directory in CP3. Plan loops accordingly — read once, use the array.
2. Each entry is a `Dirent` (`name`, `isFile`, `isDirectory`, `isSymbolicLink` — describing the entry itself, chapter 02).
3. `Dir.close()` releases the directory ticket. Reading a closed `Dir` **rejects**.

When is `opendir` better than `readdir(path, { withFileTypes: true })` (chapter 02)? They return the same facts; the handle form exists for code structured around open/close lifetimes and for parity with handle-based file workflows. For a one-shot listing, `readdir` is simpler.

## Step 4: one combined example

```ts
import console from "std/console";
import fs from "std/fs";

const handle = await fs.open("data.bin", "w");
await handle.write("hello world");
const head = await handle.read(5, 0);
console.log("first five bytes:", head.length); // 5
await handle.sync();
await handle.close();
```

Expected output:

```text
first five bytes: 5
```

(The `head` buffer holds the bytes `h e l l o`; its text rendering looks different from a string — see [buffer chapter](/language/14-buffers-and-binary-data/) for byte-to-text doors.)

## How it works underneath

Opening asks the OS for a descriptor with the requested access mode; the handle wraps that descriptor plus the OS file offset. Explicit-position reads/writes use pread/pwrite-style positioned IO (offset untouched); omitted-position calls use the shared offset (advanced). `sync`/`datasync` issue the OS flush operations. Closing releases the descriptor; the handle then refuses work (operations reject) but closing again is harmless. Streams built from a handle share its descriptor and offset — closing the handle under a live stream is a programming error the runtime surfaces as stream/handle failures; keep ownership order explicit in your code.

## Handle discipline

1. **Always close, even on error.** Wrap handle work in `try`/`finally` (or an ensured cleanup path) so failures do not leak descriptors. The OS reclaims them at exit, but long-running programs exhaust limits first.
2. **Position is shared state.** Two handles, one file: each has its *own* offset (open twice, two independent bookmarks) — but the file bytes are shared. Coordinating writers through offsets alone is a race; single-writer discipline or external locking owns that problem.
3. **`writeFile` ≠ namespace `writeFile`.** The handle verb preserves the tail; the namespace verb replaces everything. Same name, different contract — the namespace table in chapter 01 vs this chapter's table is the disambiguation.
4. **Streams-over-handles share the offset.** A handle-created stream advances the same position your explicit reads use. Interleaving stream consumption with positioned reads is legal but subtle; pick one reading style per file region.

## API summary

| Member | In one sentence |
| --- | --- |
| `openSync(path, flags?, mode?)` / `open(path, flags?, mode?)` | Open a file → `FileHandle`; string flags (`r`,`w`,`a`,`+`,`x`,`s` families) or numeric `O_*` word |
| `handle.read(len?, position?)` | `Promise<Buffer>`; default 65536; negative = to EOF; explicit position leaves offset |
| `handle.write(data, position?)` | `Promise<f64>` byte count; same position rule |
| `handle.readFile()` | `Promise<Buffer>` from current offset to EOF (no rewind) |
| `handle.writeFile(data)` | Write at current offset, no truncation |
| `handle.truncate(len?)` / `sync()` / `datasync()` / `stat()` | Resize / flush / metadata of the open file |
| `handle.close()` | Idempotent; later operations reject |
| `handle.createReadStream()` / `createWriteStream()` | Streams over this file (chapter 05); do not close handle under a live stream |
| `opendirSync(path)` / `opendir(path)` → `Dir` | `dir.read()` → all `Dirent[]` once (sorted), then empty; `dir.close()` releases; reading closed rejects |

## Recap

1. `open` with the right flag string (`r`/`w`/`a` plus `+`/`x`/`s`) or a numeric `O_*` word; `"w"` truncates at open.
2. Positioned reads/writes (explicit `position >= 0`) leave the bookmark; omitted positions use and advance it.
3. Handle `readFile` starts at the current offset; handle `writeFile` never truncates. Both differ from namespace verbs with the same names.
4. `close()` is idempotent and final; operations afterwards reject.
5. `Dir.read()` drains once (sorted `Dirent[]`); closed dirs reject on read.

Next: [Streams, globbing, watching, and volume facts](./05-streams-glob-and-watching.md).
