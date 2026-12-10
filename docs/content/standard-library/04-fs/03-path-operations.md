---
title: Moving, copying, linking, and timing
---
## Definition

Chapter 02 asked questions about entries and removed them. This chapter *acts* on paths: rename, resize, retime, re-permission, link, canonicalize — and the two big movers, `copyFile` (one file) and `cp` (files or whole trees). Every operation again has a sync twin (throws) and a promise twin (rejects).

Two vocabulary words, defined once:

- A **hard link** is a second name for the *same* file data — two directory entries, one body. Deleting one name leaves the data alive under the other.
- A **symbolic link** (symlink) is a special small entry whose *contents* are directions to another path — a forwarding address. It can dangle (point at nothing), cross filesystems, and point anywhere.

And one contrast to keep forever: **`rename` moves; `copyFile`/`cp` duplicate.** Renaming changes the nameplate; copying makes a second pile.

## Step 1: rename — `rename(oldPath, newPath)` / `renameSync`

```ts
await fs.rename("draft.txt", "final.txt");
fs.renameSync("build/app.tmp", "build/app");
```

Renames a file or a directory (same volume). This is also the professional "publish safely" move: write a temp file completely, then `rename` it over the destination (see [chapter 01](./01-reading-and-writing.md) on torn writes). Caveat: across filesystems a rename may fail (the operating system cannot rename across volumes) — keep temp and destination in the same directory when atomicity matters.

## Step 2: resize — `truncate(path, len?)` / `truncateSync`

```ts
fs.truncateSync("log.txt", 0); // empty the file (len defaults to 0)
```

Truncates (or extends, with zero-fill) the file at `path` to `len` bytes; omitted `len` means `0` — the classic "clear the log" verb. There is also a handle-scoped `truncate` in [chapter 04](./04-file-handles.md) for open files.

## Step 3: retime — `utimes(path, atime, mtime)` / `utimesSync`

```ts
const when = Date.fromISOString("2026-01-15T08:00:00Z");
await fs.utimes("file.txt", when, when);
```

Sets the access time (`atime`) and modification time (`mtime`). Each time may be a CP3 `Date` (used as-is) or a **number of seconds since the epoch** (Node's unit — note: *seconds*, while `Date` internally counts milliseconds; the runtime converts). The kinds may be mixed freely. Use case: preserving timestamps when copying by hand, or backdating test fixtures.

## Step 4: permissions — `chmod(path, mode)` / `chmodSync`

```ts
fs.chmodSync("tool.sh", 0o755); // owner all, group/other read+execute (octal literal)
```

Sets permission bits where the platform honors them (`mode` is a number; octal literals like `0o755` spell the classic Unix triplets). Honest platform note: Windows honors only a narrow slice of POSIX modes (read-only bits and the like), so code must not *depend* on client-visible permission enforcement there. Prefer `chmod` for "set the bits the platform understands" and handle errors; do not build security boundaries on chmod alone.

## Step 5: links — `link`, `symlink`, `readlink`, `realpath`

```ts
fs.linkSync("data.bin", "data-hardlink.bin");    // second name, same body (hard link)
fs.symlinkSync("/etc/app/config.json", "cfg");   // forwarding entry: cfg -> /etc/app/config.json
const target = fs.readlinkSync("cfg");           // "/etc/app/config.json" — as written
const canonical = fs.realpathSync("cfg");        // absolute, every link resolved
```

Step by step:

1. **`link(existingPath, newPath)`** — create a hard link: another directory entry naming the same file body. Same filesystem only; directories generally cannot be hard-linked.
2. **`symlink(target, path)`** — create a symbolic link *at* `path` pointing to `target` (order: target first, link second — reversed from `link`'s existing-first order; memorize this asymmetry or test it).
3. **`readlink(path)`** — the target text *as written* in the link. May be relative, may dangle.
4. **`realpath(path)`** — the **canonical absolute path**: every link component resolved, `.`/`..` collapsed by the disk itself. This is the identity question `path.normalize` cannot answer (see [path chapter](../05-path.md)): use `realpath` before any "is this inside my folder?" security comparison.

## Step 6: unique folders — `mkdtemp(prefix)` / `mkdtempSync`

```ts
const dir = await fs.mkdtemp("build-"); // e.g. "build-Ab3x9Q" — freshly created, returned
```

Creates a uniquely-named directory beginning with `prefix` and returns its full path. The OS picks the random suffix, so collisions are not your problem to solve and the returned path is the only reliable handle. Professional use: scratch space that multiple processes/runs will never fight over — unlike a hard-coded `"tmp-work"` name they all trample.

## Step 7: copy one file — `copyFile(src, dest, mode?)` / `copyFileSync`

```ts
await fs.copyFile("in.bin", "out.bin");
await fs.copyFile("in.bin", "out.bin", fs.constants.COPYFILE_EXCL); // fail if dest exists
```

- `mode` is a bitmask such as `fs.constants.COPYFILE_EXCL` (1 = fail if destination exists; see chapter 05 for the `COPYFILE_*` bits 1/2/4). Omitted mode means plain copy (overwrite allowed by platform rules).
- One file only — directories need `cp`.

## Step 8: copy files and trees — `cp(src, dest, options?)` / `cpSync`

```ts
await fs.cp("assets", "dist/assets", { recursive: true });
await fs.cp("link.txt", "copy.txt", { dereference: true });
```

Options are an ambient object read field by field (unknown keys ignored), with these defaults:

| Option | Default | Meaning |
| --- | --- | --- |
| `recursive` | `false` | Copy a whole directory tree (required for directories; without it a directory source fails) |
| `force` | `true` | Overwrite destination files; when false, existing destination behavior follows Node (fail/skip semantics of the runtime) |
| `dereference` | `false` | `false`: copy symlinks *as links*; `true`: copy the link *targets' contents* instead |
| `verbatimSymlinks` | `false` | Keep relative symlink targets exactly as written; `false` resolves them to absolute targets in the copy |

Plain-words reading: by default, `cp` is a faithful photocopier of *structure* — links stay links (targets made absolute unless `verbatimSymlinks`), files copy as files. `dereference: true` instead photocopies *what the links point at*, flattening forwarding addresses into real files. Choose deliberately: flattening is almost always a bug when it surprises you.

## Step 9: flush to disk — `fsync` / `fdatasync` (path forms)

```ts
await fs.fsync("database.bin");     // open, sync everything, close
await fs.fdatasync("database.bin"); // open, sync data only, close
```

Path-form durability verbs: they open the file, flush it to stable storage, and close. `fsync` flushes data *and* metadata (timestamps, size); `fdatasync` flushes data (and only the metadata needed to read it back) — marginally faster, slightly weaker. Both have `*Sync` twins, and both also exist as methods on open handles (chapter 04). Use them when "the bytes survived" must be true, not merely "the bytes were handed to the OS" — databases, ledgers, and precious logs.

## Step 10: one combined example

```ts
import console from "std/console";
import fs from "std/fs";

const scratch = fs.mkdtempSync("work-");
fs.writeFileSync(scratch + "/draft.txt", "payload\n");
fs.renameSync(scratch + "/draft.txt", scratch + "/final.txt");
fs.copyFileSync(scratch + "/final.txt", scratch + "/backup.txt");
console.log("scratch dir:", scratch);
console.log("canonical:", fs.realpathSync(scratch + "/final.txt"));
await fs.rm(scratch, { recursive: true, force: true });
```

Expected output shape (random suffix varies):

```text
scratch dir: work-X7k2Pq
canonical: /home/ada/work-X7k2Pq/final.txt
```

## How it works underneath

`rename` is the OS's atomic-within-a-volume nameplate swap. `truncate`/`utimes`/`chmod` are direct OS metadata operations. `link`/`symlink` create the two link kinds; `readlink` reads the stored target text; `realpath` asks the OS to resolve the full chain against the live filesystem (this is why it can fail on dangling links where `normalize` cannot). `mkdtemp` retries OS-generated random names until one is free. `copyFile` streams a single file; `cp` walks trees, applying the dereference/verbatim rules per entry. Options objects (`cp`, and `rm` in chapter 02) are read field-by-field from the literal or the value's shape — unknown keys are ignored, present fields win over defaults.

## Link and copy traps

1. **Argument order asymmetry:** `link(existing, new)` vs `symlink(target, path)` — both mean "source, destination", but *which* is source differs in meaning (existing body vs target text). Swap them silently and you build a dangling link. Test with `readlink` after creating.
2. **Dangling links are legal residents.** `readlink` happily returns a target that does not exist; `stat` on such a link *fails* (it follows to nothing) while `lstat` describes it fine. Code auditing folders must expect dangling entries.
3. **`cp` defaults preserve structure, including absolute-ized link targets.** A copied tree's symlinks may point at the *original* absolute locations. If you need portable relative links, that is exactly what `verbatimSymlinks: true` is for.
4. **`force` defaults differ per verb:** `cp` defaults `force: true` (overwrite), `rm` defaults `force: false` (missing is an error). Memorizing one default and assuming the other is a classic silent-data-loss-or-crash bug. The tables in chapters 02–03 are the authority.

## API summary

| Pair | Signature | In one sentence |
| --- | --- | --- |
| `renameSync` / `rename` | `(oldPath, newPath)` | Move a nameplate (same volume); the safe-publish move |
| `truncateSync` / `truncate` | `(path, len?)` | Resize to `len` bytes (default 0) |
| `utimesSync` / `utimes` | `(path, atime, mtime)` | Set times; `Date` as-is, number = epoch seconds |
| `chmodSync` / `chmod` | `(path, mode)` | Set permission bits where honored |
| `linkSync` / `link` | `(existingPath, newPath)` | Hard link: second name, same body |
| `symlinkSync` / `symlink` | `(target, path)` | Symbolic link at `path` → `target` |
| `readlinkSync` / `readlink` | `(path): string` | Target text as written |
| `realpathSync` / `realpath` | `(path): string` | Canonical absolute path, all links resolved |
| `mkdtempSync` / `mkdtemp` | `(prefix): string` | Unique new directory; returns its path |
| `copyFileSync` / `copyFile` | `(src, dest, mode?)` | Copy one file; `mode` bitmask (e.g. `COPYFILE_EXCL`) |
| `cpSync` / `cp` | `(src, dest, options?)` | Copy file/tree; `recursive` (default false), `force` (true), `dereference` (false), `verbatimSymlinks` (false) |
| `fsyncSync` / `fsync`, `fdatasyncSync` / `fdatasync` | `(path)` | Open, flush to stable storage, close (data-only for fdatasync) |

## Recap

1. `rename` moves nameplates; `copyFile` duplicates one file; `cp` duplicates trees with explicit link policy.
2. `truncate` resizes (default empty); `utimes` takes `Date`s or epoch *seconds*; `chmod` sets honored bits only.
3. Hard links share a body; symlinks forward. `realpath` is the disk's identity answer — never substitute text normalization for it.
4. `mkdtemp` gives collision-free scratch folders; always use the returned path.
5. `fsync`/`fdatasync` path forms are open-flush-close durability verbs.

Next: [Open files: handles and directory readers](./04-file-handles.md).
