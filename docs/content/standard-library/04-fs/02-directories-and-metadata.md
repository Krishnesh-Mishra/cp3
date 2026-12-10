---
title: Folders and facts about entries
---
## Definition

Files live in **directories** (folders). This chapter teaches the folder verbs — make one, list one, remove one — and the *facts* verbs that interrogate any entry: "How big is it? Is it a file or a folder? When was it last touched? May I open it?"

A key word first: **metadata** means "facts about the entry, not its contents" — size, timestamps, kind. `stat` is the metadata question; `lstat` is the same question asked about the entry *itself* rather than what it points to (the difference is taught in Step 3, and it matters).

Every operation here exists in a sync twin (throws) and a promise twin (rejects), per the [landing page](./index.md). Signatures below show the pair once.

## Step 1: making folders — `mkdir(path, recursive?)` / `mkdirSync`

```ts
fs.mkdirSync("build");                  // one folder; throws if it exists
fs.mkdirSync("a/b/c", true);            // recursive: create the whole chain
await fs.mkdir("a/b/c", true);
```

Step by step:

1. Without `recursive`, `mkdir` creates exactly one directory and **throws if the name already exists** (Node semantics — an existing directory is an error, unless you asked for recursive).
2. With `recursive: true` (the second argument, a boolean), missing parents are created along the way, and an already-existing directory is **fine** — idempotent, "ensure this path exists as a folder".

Common pitfall: calling non-recursive `mkdir` at startup on every run ("create my cache folder") and crashing on the second run. For ensure-exists startup logic, pass `true`.

## Step 2: listing a folder — `readdir`

```ts
const names = fs.readdirSync("data");          // string[] — entry names only
const typed = await fs.readdir("data", { withFileTypes: true }); // Dirent[]
```

Step by step:

1. Plain `readdir(path)` returns the entry **names** in the folder.
2. With `{ withFileTypes: true }` (an options object), each entry becomes a **Dirent**: `name`, `isFile`, `isDirectory`, `isSymbolicLink` — describing the entry *itself*, so a shortcut-link to a file is `isSymbolicLink: true` and `isFile: false`.
3. `readdir` also accepts an encoding string where the options object goes (accepted and ignored, like `readFile`'s).

**The type wrinkle you must know:** because the result kind depends on an argument *value*, the declared type is the union `string[] | Dirent[]`. Leave the binding unannotated and use only operations valid on both (`.length`, indexing). Annotating one arm (say `string[]`) is a type error — the union is not assignable to either arm. This surprises everyone once; now it will not surprise you.

`Dirent` has exactly four fields: `name` (entry name, no directory prefix), `isFile`, `isDirectory`, `isSymbolicLink`.

## Step 3: facts — `stat` vs `lstat`, and the `FileStats` answer

```ts
const stats = await fs.stat("data/input.bin");
if (stats.isFile) {
  console.log("bytes:", stats.size);
}
```

`stat(path)` / `statSync(path)` (and `lstat`/`lstatSync`) return a `FileStats`:

| Field | Meaning |
| --- | --- |
| `size` | Size in **bytes** (`u64` in a native package — exact; `number` in typescript mode) |
| `isFile` | `true` when the entry is a regular file |
| `isDirectory` | `true` when it is a directory |
| `isSymbolicLink` | `true` when the entry itself is a symbolic link (see below) |
| `modifiedAt` | Last-modified instant, as a CP3 `Date` |
| `accessedAt` | Last-accessed instant, as a `Date` |
| `createdAt` | Creation instant, as a `Date` (the epoch, 1970, where the platform reports no birth time) |

**`stat` follows links; `lstat` does not.** A **symbolic link** (symlink) is a special entry that points at another path, like a forwarding address. `stat` answers about the *destination* (so following a link to a file: `isFile` true, `isSymbolicLink` **false**). `lstat` answers about the *link entry itself* (`isSymbolicLink` true, size/times are the link's own). Pick by question: "what will I actually open?" → `stat`. "What is sitting at this path?" → `lstat`.

A `stat` answer is a snapshot: another process can change the path a millisecond later. For operations that matter, perform the operation and handle *its* error (see the check-then-use warning in Step 5).

## Step 4: presence and permission — `existsSync` and `access`

```ts
if (fs.existsSync("config.json")) { /* ... */ }

await fs.access("data/input.bin");                 // existence (default mode)
await fs.access("data/input.bin", fs.constants.R_OK); // readable?
```

1. **`existsSync(path)`** — the only existence spelling; there is **no promise-based `exists`**. Use `access` (promise) or handle the operation's own error instead. It answers a point-in-time question: the file can vanish (or appear) immediately after — see the warning below.
2. **`access(path, mode?)` / `accessSync`** — resolves/returns normally only if `path` is accessible under `mode` (default: existence check); otherwise throws/rejects. `mode` is built from `fs.constants` bits: `F_OK` (existence), `R_OK` (readable), `W_OK` (writable), `X_OK` (executable) — combine with bitwise-or when you need several (chapter 05 details `fs.constants`).

## Step 5: removing things — `unlink`, `rmdir`, `rm` (know which removes what)

Three verbs, three scopes — confusing them is a common error:

| Verb | Removes | Notes |
| --- | --- | --- |
| `unlink(path)` / `unlinkSync` | **Files only** | The classic file deleter. Fails on directories. |
| `rmdir(path)` / `rmdirSync` | **One empty directory** | Fails if the directory still has contents |
| `rm(path, options?)` / `rmSync` | Files, and with `{ recursive: true }` whole **trees** | `{ force: true }` makes a missing path *not* an error |

```ts
await fs.unlink("temp.tmp");                       // file gone
await fs.rmdir("empty-dir");                       // empty directory gone
await fs.rm("build-output", { recursive: true });  // whole tree gone
await fs.rm("maybe-cache", { force: true });       // gone, or never existed — either way fine
```

Step by step for `rm` options (read field by field from the options object; unknown keys ignored):

1. `recursive` (default `false`): without it, `rm` on a directory behaves like Node and refuses non-empty trees (see chapter 03's `cp` notes for the same family of rules). With `true`, the tree is removed bottom-up.
2. `force` (default `false`): when `true`, a missing path is silently accepted. This is the "clean up if present" verb — startup cleanup and test teardown live here.

## The check-then-use warning (memorize this)

```ts
// ANTI-PATTERN — shown so you recognize it:
if (fs.existsSync("data.txt")) {
  const text = fs.readFileSync("data.txt"); // can still throw: file deleted in between!
}
```

"Check, then use" has a hole between check and use where the world changes. Professional rule: **perform the operation and handle its error**; use existence checks only for genuinely optional things (choose a default name, skip an optional config) where a stale answer is harmless. For security-sensitive paths this gap is an attack surface, not a style issue — see the [path chapter](../05-path.md) on spelling-vs-identity.

## Step 6: one combined example

```ts
import console from "std/console";
import fs from "std/fs";

fs.mkdirSync("work/out", true); // ensure-exists, safe to re-run

const names = fs.readdirSync("work/out");
console.log("entries:", names.length);

const info = fs.lstatSync("work/out");
console.log("is directory:", info.isDirectory, "size:", info.size);

await fs.rm("work", { recursive: true, force: true });
console.log("cleaned up");
```

Expected output (entry count is yours):

```text
entries: 0
is directory: true size: 0
cleaned up
```

## How it works underneath

`mkdir` non-recursive maps to the OS single-directory create (existing name → error); recursive walks the chain creating missing links and tolerating existing directories. `readdir` reads the directory's raw entry list; `withFileTypes` adds per-entry kind reporting without following links. `stat` resolves links before describing; `lstat` describes the directory entry itself. Timestamps arrive as CP3 `Date` values (see [date](../08-date/)); `createdAt` is the epoch where the platform exposes no birth time. `rm`'s recursive walk removes contents bottom-up; `force` converts the missing-path error into success.

## Races, links, and snapshots

1. **TOCTOU** (time-of-check/time-of-use) is the formal name of the check-then-use hole above. Between any check and its use, the filesystem is shared mutable state. Design operations to *do and handle*, checks only to *advise*.
2. **Link traversal:** `stat` following a symlink means any "is this path inside my folder?" logic built on `stat` results can be led outside by a planted link. Resolve with `fs.realpath` (chapter 03) before comparing locations for anything security-shaped.
3. **Timestamps are platform weather.** `accessedAt` may be relatime-throttled (updated lazily) on Linux; `createdAt` may be epoch. Never build correctness on sub-second timestamp equality; compare with `Date` arithmetic and tolerate platform slack.

## API summary

| Pair | Signature | In one sentence |
| --- | --- | --- |
| `mkdirSync` / `mkdir` | `(path, recursive?: boolean)` | Create folder; existing name throws unless recursive |
| `readdirSync` / `readdir` | `(path): string[]`; with `{withFileTypes:true}` → `Dirent[]` (union type) | List names, optionally typed |
| `statSync` / `stat` | `(path): FileStats` | Facts about the destination (follows links) |
| `lstatSync` / `lstat` | `(path): FileStats` | Facts about the entry itself (links described as links) |
| `existsSync` | `(path): boolean` | Point-in-time existence; no async twin exists |
| `accessSync` / `access` | `(path, mode?): void` | Throws/rejects unless accessible under mode |
| `unlinkSync` / `unlink` | `(path): void` | Remove a file only |
| `rmdirSync` / `rmdir` | `(path): void` | Remove one empty directory |
| `rmSync` / `rm` | `(path, options?: {recursive?, force?}): void` | Files and (recursive) trees; force tolerates missing |

`FileStats` fields: `size`, `isFile`, `isDirectory`, `isSymbolicLink`, `modifiedAt`, `accessedAt`, `createdAt`. `Dirent` fields: `name`, `isFile`, `isDirectory`, `isSymbolicLink`.

## Recap

1. `mkdir` throws on existing names unless `recursive: true` (the ensure-exists form).
2. `readdir` returns `string[]`, or `Dirent[]` with `{ withFileTypes: true }` — declared as a union; leave the binding unannotated.
3. `stat` follows links, `lstat` describes the entry itself; `size` is bytes; times are `Date`s.
4. `existsSync` is sync-only and point-in-time; prefer do-and-handle over check-then-use.
5. Removal scopes: `unlink` files, `rmdir` empty dirs, `rm` everything with `recursive` (+`force` for maybe-missing).

Next: [Moving, copying, linking, and timing](./03-path-operations.md).
