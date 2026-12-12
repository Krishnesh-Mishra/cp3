---
title: File system
---
`std/fs` provides file and directory operations: reading and writing files, listing folders, copying and renaming, metadata queries, streams, file handles, and watching for changes.

Bring it in with a default import:

```ts
import fs from "std/fs";
```

Most operations exist in two forms: a synchronous form (name suffixed `Sync`) that completes immediately and throws on failure, and a promise-based form that resolves or rejects asynchronously. Paths are text; construct them with [`std/path`](./path.md). The full treatment is in the [fs guide](/standard-library/04-fs/); this page is a lookup table.

General rules:

- Reading functions hand back text (`string`). The `encoding` argument on read calls is accepted for familiarity but ignored.
- In a `"native"` project, byte lengths (`truncate` `len`, stream `chunkSize`, `FileHandle` read/truncate lengths) are `usize` and file sizes and volume counts are `u64`; in a `"typescript"` project they are `number`.
- `unlink` removes files only; `rmdir`/`rm` remove folders.
- There is no `fs.promises` namespace and no callback form of the file operations — the promise API is right here on the default import (the one callback-shaped member is `watch`, below).
- A `FileHandle`'s `readFile()` is the exception to "text": it returns raw bytes (`Buffer` from [`std/data`](./buffer.md)).

## Synchronous operations

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `readFileSync` | `readFileSync(path: string, encoding?: string): string` | A file path; optional ignored `encoding` | `string` | Reads the whole file as text. Throws when it cannot. |
| `writeFileSync` | `writeFileSync(path: string, data: string): void` | A path and the text to write | `void` | Writes the text, replacing any existing file. |
| `appendFileSync` | `appendFileSync(path: string, data: string): void` | A path and the text to add | `void` | Adds text to the end of the file (creating it if needed). |
| `existsSync` | `existsSync(path: string): boolean` | A path | `boolean` | Yes if a file or folder exists there. |
| `mkdirSync` | `mkdirSync(path: string, recursive?: boolean): void` | A folder path; `recursive: true` also creates missing parents | `void` | Creates the folder. Without `recursive`, an existing folder is an error; with `recursive: true`, missing parents are created and an existing folder is accepted. |
| `readdirSync` | `readdirSync(path: string, options?: { withFileTypes?: boolean } \| string): string[] \| Dirent[]` | A folder path; optionally `{ withFileTypes: true }` | `string[]` normally, `Dirent[]` with a literal `{ withFileTypes: true }`, otherwise the union `string[] \| Dirent[]` | The names inside a folder — or, with a literal `withFileTypes: true`, richer `Dirent` records describing each entry (see below). A literal `false`, no options, or an encoding string types as `string[]`; a variable options object or a non-literal `withFileTypes` value falls back to the union. |
| `statSync` | `statSync(path: string): FileStats` | A path | `FileStats` | Facts about the file/folder at that moment (size, kind, times — see below). |
| `unlinkSync` | `unlinkSync(path: string): void` | A file path | `void` | Deletes the file (files only — folders need `rmdirSync`/`rmSync`). |
| `renameSync` | `renameSync(oldPath: string, newPath: string): void` | Current and new paths | `void` | Renames or moves a file or folder. |
| `truncateSync` | `truncateSync(path: string, len?: number): void` | A path; optional new length in bytes (default 0) | `void` | Cuts the file down (or extends it) to exactly that many bytes. |
| `utimesSync` | `utimesSync(path: string, atime: Date \| number, mtime: Date \| number): void` | A path, and access/modification times as `Date`s or epoch seconds | `void` | Sets a file's last-accessed and last-modified times. |
| `chmodSync` | `chmodSync(path: string, mode: number): void` | A path and permission bits | `void` | Sets permission bits where the platform honours them. |
| `linkSync` | `linkSync(existingPath: string, newPath: string): void` | The existing file and the new link's path | `void` | Creates a hard link — a second name for the same file. |
| `symlinkSync` | `symlinkSync(target: string, path: string): void` | What the link points at, and where the link goes | `void` | Creates a symbolic link (a pointer file) at `path` aiming at `target`. |
| `readlinkSync` | `readlinkSync(path: string): string` | A link's path | `string` | The text the link points at. |
| `realpathSync` | `realpathSync(path: string): string` | A path | `string` | The canonical absolute path, with links and detours settled. |
| `mkdtempSync` | `mkdtempSync(prefix: string): string` | A name prefix | `string` | Creates a uniquely-named folder beginning with that prefix and returns its path. |
| `copyFileSync` | `copyFileSync(src: string, dest: string, mode?: number): void` | Source, destination, optional copy mode bits | `void` | Copies one file. |
| `cpSync` | `cpSync(src: string, dest: string, options?: { recursive?: boolean, force?: boolean, dereference?: boolean, verbatimSymlinks?: boolean }): void` | Source, destination, and options (`recursive` copies whole trees) | `void` | Copies a file, or a whole folder tree with `recursive: true`. `force` allows overwriting, `dereference` follows links instead of copying them, and `verbatimSymlinks` keeps relative link targets exactly as written. |
| `rmSync` | `rmSync(path: string, options?: { recursive?: boolean, force?: boolean }): void` | A path; `recursive` for whole trees, `force` to ignore a missing path | `void` | Deletes a file or (with `recursive`) a whole tree. A missing path is an error unless `force` is set. |
| `rmdirSync` | `rmdirSync(path: string): void` | An (empty) folder path | `void` | Removes an empty folder. |
| `accessSync` | `accessSync(path: string, mode?: number): void` | A path; optional permission check (default: existence) | `void` | Throws unless the path passes the check. Returns nothing on success. |
| `lstatSync` | `lstatSync(path: string): FileStats` | A path | `FileStats` | Like `statSync`, but describes the entry itself — a link is described as a link, not followed. |
| `statfsSync` | `statfsSync(path: string): Statfs` | Any path on the filesystem | `Statfs` | Facts about the whole volume holding that path (space, file counts — see below). |
| `globSync` | `globSync(patterns: string \| string[], options?: { cwd?: string }): string[]` | One pattern or a list (like `"src/*.ts"`); optional starting folder | `string[]` | All paths matching the pattern(s), sorted and de-duplicated. |
| `fsyncSync` | `fsyncSync(path: string): void` | A file path | `void` | Opens the file, flushes it to stable storage, and closes it — for "this must survive a crash" moments. |
| `fdatasyncSync` | `fdatasyncSync(path: string): void` | A file path | `void` | Like `fsyncSync`, but only the file's data (not its metadata) is flushed. |
| `openSync` | `openSync(path: string, flags?: string \| number, mode?: number): FileHandle` | A path; how to open it (a flag word like `"r"`/`"w"`, or a numeric `O_*` value); optional creation mode | `FileHandle` | Opens a file directly and gives you a handle for fine-grained reading and writing (see below). |
| `opendirSync` | `opendirSync(path: string): Dir` | A folder path | `Dir` | Opens a folder handle for reading its entries in batches. |

## Promise-based operations

Same operations, same arguments — they hand back a `Promise` instead of throwing right away, and the work runs inline (no thread-pool hop). There is no promise-based `exists`; use `existsSync` or handle the operation's own error.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `readFile` | `readFile(path: string, encoding?: string): Promise<string>` | A file path; optional ignored `encoding` | `Promise<string>` | Reads the whole file as text. |
| `writeFile` | `writeFile(path: string, data: string): Promise<void>` | A path and the text to write | `Promise<void>` | Writes, replacing any existing file. |
| `appendFile` | `appendFile(path: string, data: string): Promise<void>` | A path and the text to add | `Promise<void>` | Adds text to the end of the file. |
| `mkdir` | `mkdir(path: string, recursive?: boolean): Promise<void>` | A folder path; `recursive` also creates parents | `Promise<void>` | Creates the folder (existing folder is an error unless `recursive: true`). |
| `readdir` | `readdir(path: string, options?: { withFileTypes?: boolean } \| string): Promise<string[] \| Dirent[]>` | A folder path; optionally `{ withFileTypes: true }` | `Promise<string[]>` normally, `Promise<Dirent[]>` with a literal `{ withFileTypes: true }`, otherwise `Promise<string[] \| Dirent[]>` | Entry names, or `Dirent` records with a literal `withFileTypes: true` (call-site typing as for `readdirSync`). |
| `stat` | `stat(path: string): Promise<FileStats>` | A path | `Promise<FileStats>` | Facts about the file/folder (links followed). |
| `unlink` | `unlink(path: string): Promise<void>` | A file path | `Promise<void>` | Deletes the file (files only). |
| `rename` | `rename(oldPath: string, newPath: string): Promise<void>` | Current and new paths | `Promise<void>` | Renames or moves a file or folder. |
| `truncate` | `truncate(path: string, len?: number): Promise<void>` | A path; optional new length in bytes (default 0) | `Promise<void>` | Sets the file's exact size in bytes. |
| `utimes` | `utimes(path: string, atime: Date \| number, mtime: Date \| number): Promise<void>` | A path, and the two times as `Date`s or epoch seconds | `Promise<void>` | Sets access/modification times. |
| `chmod` | `chmod(path: string, mode: number): Promise<void>` | A path and permission bits | `Promise<void>` | Sets permission bits where honoured. |
| `link` | `link(existingPath: string, newPath: string): Promise<void>` | The existing file and the new link's path | `Promise<void>` | Creates a hard link. |
| `symlink` | `symlink(target: string, path: string): Promise<void>` | What the link points at, and where the link goes | `Promise<void>` | Creates a symbolic link. |
| `readlink` | `readlink(path: string): Promise<string>` | A link's path | `Promise<string>` | The text the link points at. |
| `realpath` | `realpath(path: string): Promise<string>` | A path | `Promise<string>` | The canonical absolute path. |
| `mkdtemp` | `mkdtemp(prefix: string): Promise<string>` | A name prefix | `Promise<string>` | Creates a uniquely-named folder and returns its path. |
| `copyFile` | `copyFile(src: string, dest: string, mode?: number): Promise<void>` | Source, destination, optional mode bits | `Promise<void>` | Copies one file. |
| `cp` | `cp(src: string, dest: string, options?: { recursive?: boolean, force?: boolean, dereference?: boolean, verbatimSymlinks?: boolean }): Promise<void>` | Source, destination, options | `Promise<void>` | Copies a file or (with `recursive`) a whole tree. |
| `rm` | `rm(path: string, options?: { recursive?: boolean, force?: boolean }): Promise<void>` | A path; `recursive`/`force` as above | `Promise<void>` | Deletes a file or tree. |
| `rmdir` | `rmdir(path: string): Promise<void>` | An (empty) folder path | `Promise<void>` | Removes an empty folder. |
| `access` | `access(path: string, mode?: number): Promise<void>` | A path; optional permission check | `Promise<void>` | Rejects unless the path passes the check. |
| `lstat` | `lstat(path: string): Promise<FileStats>` | A path | `Promise<FileStats>` | Facts about the entry itself (links not followed). |
| `statfs` | `statfs(path: string): Promise<Statfs>` | Any path on the filesystem | `Promise<Statfs>` | Volume facts (space, counts). |
| `glob` | `glob(patterns: string \| string[], options?: { cwd?: string }): Promise<string[]>` | Pattern(s); optional starting folder | `Promise<string[]>` | All matching paths, sorted and de-duplicated. |
| `fsync` | `fsync(path: string): Promise<void>` | A file path | `Promise<void>` | Flushes the file to stable storage. |
| `fdatasync` | `fdatasync(path: string): Promise<void>` | A file path | `Promise<void>` | Flushes only the file's data. |
| `open` | `open(path: string, flags?: string \| number, mode?: number): Promise<FileHandle>` | A path; opening flags; optional creation mode | `Promise<FileHandle>` | Opens a file and gives you a handle. |
| `opendir` | `opendir(path: string): Promise<Dir>` | A folder path | `Promise<Dir>` | Opens a folder handle. |

## The fact records

| Record | Fields | Description |
| --- | --- | --- |
| `FileStats` | `size` (bytes; exact `u64` in `"native"` projects, `number` in `"typescript"`), `isFile`, `isDirectory`, `isSymbolicLink` (true only via `lstat`), `modifiedAt`, `accessedAt`, `createdAt` (all `Date`; created is the epoch where no birth time is reported) | Everything `stat`/`lstat` know about one entry. |
| `Dirent` | `name` (`string`), `isFile`, `isDirectory`, `isSymbolicLink` (booleans describing the entry itself) | One entry inside a folder, from `readdir` with `withFileTypes` or a `Dir` handle. |
| `Statfs` | `type` (the filesystem type code as decimal text — `"0"` where the platform reports none) and the counts `bsize`, `blocks`, `bfree`, `bavail`, `files`, `ffree` (exact `u64` in `"native"`, `number` in `"typescript"`) | Volume-level facts: block size, total/free blocks, total/free files. |

`fs.constants` is a property bag of ready-made numbers, not a function: access checks `F_OK` (0) / `R_OK` (4) / `W_OK` (2) / `X_OK` (1), the core open flags `O_RDONLY`/`O_WRONLY`/`O_RDWR`/`O_CREAT`/`O_EXCL`/`O_TRUNC`/`O_APPEND`/`O_SYNC` (platform values), and copy modes `COPYFILE_EXCL`/`COPYFILE_FICLONE`/`COPYFILE_FICLONE_FORCE` (1/2/4). All are plain `number`s.

## Streams (reading/writing in chunks)

For large files, data can be processed in chunks. The following helpers return stream objects that emit chunks as they arrive:

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `readFileStream` | `readFileStream(path: string, chunkSize?: number): ReadStream` | A file path; optional chunk size (64 KiB by default) | `ReadStream` | Starts delivering the file's bytes in chunks when the first listener is registered (below). |
| `createReadStream` | `createReadStream(path: string, chunkSize?: number): ReadStream` | A file path; optional chunk size | `ReadStream` | A second name for `readFileStream`. |
| `ReadStream.on("data")` | `on("data", listener: (chunk: Buffer) => void)` | The announcement name and a function | — | Calls the function with each chunk of file bytes as a `Buffer`. Reading starts at the first `on` registration, one read per microtask. |
| `ReadStream.on("end")` | `on("end", listener: () => void)` | The name and a function | — | Calls the function once the whole file has been delivered. |
| `ReadStream.on("error")` | `on("error", listener: (message: string) => void)` | The name and a function | — | Calls the function with the failure's text. With **no** `"error"` listener registered, the failure is thrown from the reading turn and ends the program. |
| `writeFileStream` | `writeFileStream(path: string): WriteStream` | A file path | `WriteStream` | A sink for writing a file piece by piece. The file is opened (and truncated) lazily at the first write or `end`. |
| `createWriteStream` | `createWriteStream(path: string): WriteStream` | A file path | `WriteStream` | A second name for `writeFileStream`. |
| `WriteStream.write` | `write(chunk: string \| Buffer): void` | A piece of text or bytes | `void` | Appends the piece to the file. |
| `WriteStream.end` | `end(): void` | — | `void` | Finishes and closes the file. |
| `WriteStream.on("error")` | `on("error", listener: (message: string) => void)` | The name and a function | — | Failure announcements; with no listener, a failure throws from the call site. |

## `FileHandle` and `Dir` (opened files and folders)

`openSync`/`open` return a `FileHandle`; its methods are promise-based, apart from the synchronous `writeSync`/`fsyncSync`/`datasyncSync`/`closeSync` forms, which return plain values on the calling thread.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `FileHandle.read` | `read(len: number, position?: number): Promise<Buffer>` | A byte count and an optional starting position | `Promise<Buffer>` | Reads up to that many bytes (a negative length reads to the end of the file). Giving a position reads there and leaves the handle's own pointer where it was. |
| `FileHandle.write` | `write(data: string \| Buffer, position?: number): Promise<number>` | Text or bytes, optional position | `Promise<number>` | Writes the data (at the position if given) and resolves with how many bytes were written. |
| `FileHandle.readFile` | `readFile(): Promise<Buffer>` | — | `Promise<Buffer>` | Reads from the current position to the end — no rewinding. |
| `FileHandle.writeFile` | `writeFile(data: string \| Buffer): Promise<void>` | Text or bytes | `Promise<void>` | Writes at the current position, without truncating the rest of the file. |
| `FileHandle.truncate` | `truncate(len?: number): Promise<void>` | Optional new length in bytes (default 0) | `Promise<void>` | Sets the file's exact size. |
| `FileHandle.sync` | `sync(): Promise<void>` | — | `Promise<void>` | Flushes the file (data and metadata) to stable storage. |
| `FileHandle.datasync` | `datasync(): Promise<void>` | — | `Promise<void>` | Flushes only the file's data. |
| `FileHandle.stat` | `stat(): Promise<FileStats>` | — | `Promise<FileStats>` | Facts about the open file. |
| `FileHandle.close` | `close(): Promise<void>` | — | `Promise<void>` | Closes the file. Safe to call twice; later operations reject. |
| `FileHandle.writeSync` | `writeSync(data: string \| Buffer, position?: number): number` | Text or bytes, optional position | `number` | Synchronous `write` on the calling thread; returns the byte count written directly (same position rule as `write`). |
| `FileHandle.fsyncSync` | `fsyncSync(): void` | — | `void` | Synchronous `sync` on the calling thread. |
| `FileHandle.datasyncSync` | `datasyncSync(): void` | — | `void` | Synchronous `datasync` on the calling thread. |
| `FileHandle.closeSync` | `closeSync(): void` | — | `void` | Synchronous `close` on the calling thread. |
| `FileHandle.createReadStream` | `createReadStream(): ReadStream` | — | `ReadStream` | A reading stream sharing this handle's position. |
| `FileHandle.createWriteStream` | `createWriteStream(): WriteStream` | — | `WriteStream` | A writing stream sharing this handle's position. |
| `Dir.read` | `read(): Promise<Dirent[]>` | — | `Promise<Dirent[]>` | The folder's remaining entries (all of them, sorted, on the first call; empty lists after that). |
| `Dir.close` | `close(): Promise<void>` | — | `Promise<void>` | Closes the folder handle. Safe to call twice; reading a closed `Dir` rejects. |

## Watching a folder for changes

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `watch` | `watch(path: string, callback: (eventType: string, filename: string) => void): FsWatcher` | A path to watch, and a function called per change | `FsWatcher` | Announces filesystem changes: the function receives the kind (`"change"` or `"rename"`) and the file's name. The returned watcher's `close()` stops delivery — and until then, the watcher keeps your program alive. |

Behavior details: [fs guide](/standard-library/04-fs/)
