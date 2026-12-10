---
title: File system
---
`std/fs` provides local file and directory operations. Import the default namespace:

```ts
import fs from "std/fs";
```

Paths are strings; build them with `std/path`. Synchronous calls throw on failure; the promise-based calls reject (and take no thread-pool hop — the work runs inline). The optional `encoding` argument on read calls is accepted and ignored; namespace-level contents are always returned as `string` (a `FileHandle`'s `readFile()` returns a `Buffer`). `unlink` removes files only; `rmdir`/`rm` remove directories. There is no `fs.promises` namespace and no callback form anywhere; the promise API is directly on the default import.

## Synchronous API

| Member | Signature | Notes |
| --- | --- | --- |
| `readFileSync` | `readFileSync(path: string, encoding?: string): string` | Whole file as text; throws on failure |
| `writeFileSync` | `writeFileSync(path: string, data: string): void` | Writes, replacing any existing file; throws on failure |
| `appendFileSync` | `appendFileSync(path: string, data: string): void` | Appends |
| `existsSync` | `existsSync(path: string): boolean` | True when a file or directory exists at `path` |
| `mkdirSync` | `mkdirSync(path: string, recursive?: boolean): void` | Creates the directory; `recursive` also creates missing parents |
| `readdirSync` | `readdirSync(path: string, options?: { withFileTypes?: boolean } \| string): string[] \| Dirent[]` | Entry names; `Dirent[]` with `{ withFileTypes: true }` (declared as the union - see the guide) |
| `statSync` | `statSync(path: string): FileStats` | Metadata at the time of the call |
| `unlinkSync` | `unlinkSync(path: string): void` | Removes the file at `path` (files only) |
| `renameSync` | `renameSync(oldPath: string, newPath: string): void` | Renames a file or directory |
| `truncateSync` | `truncateSync(path: string, len?: number): void` | Truncates to `len` bytes (default 0) |
| `utimesSync` | `utimesSync(path: string, atime: Date \| number, mtime: Date \| number): void` | Sets access/modification times; a number is seconds since the epoch |
| `chmodSync` | `chmodSync(path: string, mode: number): void` | Sets permission bits where honoured |
| `linkSync` | `linkSync(existingPath: string, newPath: string): void` | Hard link |
| `symlinkSync` | `symlinkSync(target: string, path: string): void` | Symbolic link at `path` pointing to `target` |
| `readlinkSync` | `readlinkSync(path: string): string` | The link target |
| `realpathSync` | `realpathSync(path: string): string` | Canonical absolute path |
| `mkdtempSync` | `mkdtempSync(prefix: string): string` | Unique directory beginning with `prefix`; returns its path |
| `copyFileSync` | `copyFileSync(src: string, dest: string, mode?: number): void` | Copies one file |
| `cpSync` | `cpSync(src: string, dest: string, options?: { recursive?: boolean, force?: boolean, dereference?: boolean, verbatimSymlinks?: boolean }): void` | Copies a file or (with `recursive`) a tree |
| `rmSync` | `rmSync(path: string, options?: { recursive?: boolean, force?: boolean }): void` | Removes files/trees; missing path errors without `force` |
| `rmdirSync` | `rmdirSync(path: string): void` | Removes an empty directory |
| `accessSync` | `accessSync(path: string, mode?: number): void` | Throws unless `path` passes the `mode` check (default: existence) |
| `lstatSync` | `lstatSync(path: string): FileStats` | Like `statSync`, but describes the entry itself (links not followed) |
| `statfsSync` | `statfsSync(path: string): Statfs` | Volume statistics for the filesystem holding `path` |
| `globSync` | `globSync(patterns: string \| string[], options?: { cwd?: string }): string[]` | Sorted matches for the pattern(s) |
| `fsyncSync` | `fsyncSync(path: string): void` | Open + flush to stable storage + close |
| `fdatasyncSync` | `fdatasyncSync(path: string): void` | Like `fsyncSync`, data only |
| `openSync` | `openSync(path: string, flags?: string \| number, mode?: number): FileHandle` | Opens a file handle (flag string or numeric `O_*` word) |
| `opendirSync` | `opendirSync(path: string): Dir` | Opens a directory handle |

## Promise API

| Member | Signature | Notes |
| --- | --- | --- |
| `readFile` | `readFile(path: string, encoding?: string): Promise<string>` | Rejects on failure; `encoding` accepted and ignored |
| `writeFile` | `writeFile(path: string, data: string): Promise<void>` | Writes, replacing any existing file |
| `appendFile` | `appendFile(path: string, data: string): Promise<void>` | Appends |
| `mkdir` | `mkdir(path: string, recursive?: boolean): Promise<void>` | |
| `readdir` | `readdir(path: string, options?: { withFileTypes?: boolean } \| string): Promise<string[] \| Dirent[]>` | Entry names or `Dirent` values |
| `stat` | `stat(path: string): Promise<FileStats>` | |
| `unlink` | `unlink(path: string): Promise<void>` | Files only |
| `rename` | `rename(oldPath: string, newPath: string): Promise<void>` | |
| `truncate` | `truncate(path: string, len?: number): Promise<void>` | |
| `utimes` | `utimes(path: string, atime: Date \| number, mtime: Date \| number): Promise<void>` | |
| `chmod` | `chmod(path: string, mode: number): Promise<void>` | |
| `link` | `link(existingPath: string, newPath: string): Promise<void>` | |
| `symlink` | `symlink(target: string, path: string): Promise<void>` | |
| `readlink` | `readlink(path: string): Promise<string>` | |
| `realpath` | `realpath(path: string): Promise<string>` | |
| `mkdtemp` | `mkdtemp(prefix: string): Promise<string>` | |
| `copyFile` | `copyFile(src: string, dest: string, mode?: number): Promise<void>` | |
| `cp` | `cp(src: string, dest: string, options?: { recursive?: boolean, force?: boolean, dereference?: boolean, verbatimSymlinks?: boolean }): Promise<void>` | |
| `rm` | `rm(path: string, options?: { recursive?: boolean, force?: boolean }): Promise<void>` | |
| `rmdir` | `rmdir(path: string): Promise<void>` | |
| `access` | `access(path: string, mode?: number): Promise<void>` | |
| `lstat` | `lstat(path: string): Promise<FileStats>` | |
| `statfs` | `statfs(path: string): Promise<Statfs>` | |
| `glob` | `glob(patterns: string \| string[], options?: { cwd?: string }): Promise<string[]>` | |
| `fsync` | `fsync(path: string): Promise<void>` | |
| `fdatasync` | `fdatasync(path: string): Promise<void>` | |
| `open` | `open(path: string, flags?: string \| number, mode?: number): Promise<FileHandle>` | |
| `opendir` | `opendir(path: string): Promise<Dir>` | |

There is no promise-based `exists`; use `existsSync` or handle the operation's own error.

`FileStats` fields: `size` (bytes; `u64` in a `native` package, `number` in a `typescript` package), `isFile` (`boolean`), `isDirectory` (`boolean`), `isSymbolicLink` (`boolean`; true only from `lstat`), `modifiedAt` (`Date`), `accessedAt` (`Date`), `createdAt` (`Date`; the epoch where no birth time is reported).

`Dirent` fields: `name` (`string`), `isFile`, `isDirectory`, `isSymbolicLink` (`boolean`s describing the entry itself).

`Statfs` fields: `type` (`string`, the filesystem type code as a decimal string - `"0"` where the platform reports none) and the counts `bsize`, `blocks`, `bfree`, `bavail`, `files`, `ffree` (`u64` in a `native` package, `number` in a `typescript` package).

`fs.constants` is a property, not a call: `fs.constants.F_OK` (0) / `R_OK` (4) / `W_OK` (2) / `X_OK` (1), the core `O_RDONLY`/`O_WRONLY`/`O_RDWR`/`O_CREAT`/`O_EXCL`/`O_TRUNC`/`O_APPEND`/`O_SYNC` open flags (platform values), and `COPYFILE_EXCL`/`COPYFILE_FICLONE`/`COPYFILE_FICLONE_FORCE` (1/2/4). All are `number`s.

## Streams

| Receiver | Member | Signature | Notes |
| --- | --- | --- | --- |
| `readFileStream` | `readFileStream(path, chunkSize?)` | `readFileStream(path: string, chunkSize?: number): ReadStream` | File bytes in chunks; 64 KiB default; chunk size uses the file-size width |
| `ReadStream` | `on("data", listener)` | `(chunk: Buffer) => void` | Nominal `Buffer` chunks; pump starts at the first `on` registration, one read per microtask |
| `ReadStream` | `on("end", listener)` | `() => void` | EOF reached |
| `ReadStream` | `on("error", listener)` | `(message: string) => void` | With no `"error"` listener, the pump throws from its microtask, terminating the program |
| `writeFileStream` | `writeFileStream(path)` | `writeFileStream(path: string): WriteStream` | Incremental output; destination opened (truncated) lazily at first write/`end` |
| `createReadStream` | `createReadStream(path, chunkSize?)` | `createReadStream(path: string, chunkSize?: number): ReadStream` | Alias of `readFileStream` |
| `createWriteStream` | `createWriteStream(path)` | `createWriteStream(path: string): WriteStream` | Alias of `writeFileStream` |
| `WriteStream` | `write(chunk)` | `write(chunk: string \| Buffer): void` | Appends bytes |
| `WriteStream` | `end` | `end(): void` | Closes the file |
| `WriteStream` | `on("error", listener)` | `(message: string) => void` | With no listener, failure throws from the call site |

## FileHandle and Dir

`openSync`/`open` return a `FileHandle`; every method is promise-based.

| Receiver | Member | Signature | Notes |
| --- | --- | --- | --- |
| `FileHandle` | `read` | `read(len?: number, position?: number): Promise<Buffer>` | Up to `len` bytes (default 65536); an explicit position leaves the pointer unchanged |
| `FileHandle` | `write` | `write(data: string \| Buffer, position?: number): Promise<number>` | Resolves with the byte count |
| `FileHandle` | `readFile` | `readFile(): Promise<Buffer>` | From the current offset to EOF (no rewind) |
| `FileHandle` | `writeFile` | `writeFile(data: string \| Buffer): Promise<void>` | At the current offset, without truncating |
| `FileHandle` | `truncate` | `truncate(len?: number): Promise<void>` | Default 0 |
| `FileHandle` | `sync` / `datasync` | `sync(): Promise<void>` / `datasync(): Promise<void>` | Flush to stable storage |
| `FileHandle` | `stat` | `stat(): Promise<FileStats>` | |
| `FileHandle` | `close` | `close(): Promise<void>` | Idempotent; later operations reject |
| `FileHandle` | `createReadStream` / `createWriteStream` | `createReadStream(): ReadStream` / `createWriteStream(): WriteStream` | Streams sharing the handle's position |

| Receiver | Member | Signature | Notes |
| --- | --- | --- | --- |
| `Dir` | `read` | `read(): Promise<Dirent[]>` | All remaining entries on the first call (sorted), then empty arrays |
| `Dir` | `close` | `close(): Promise<void>` | Idempotent; reading a closed `Dir` rejects |

## Watching

| Member | Signature | Notes |
| --- | --- | --- |
| `watch` | `watch(path: string, callback: (eventType: string, filename: string) => void): FsWatcher` | `eventType` is `"change"` or `"rename"`; the returned watcher's `close()` stops delivery; the watcher keeps the program alive until then |

Behavior details: [guide](../../standard-library/04-fs.md)
