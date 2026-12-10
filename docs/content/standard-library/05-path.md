---
title: Paths
---
## Definition

Imagine the files on a computer are houses on a street. A **path** is the written directions to one house: *"third door on the left, past the blue fence."*

Paths have two natural flavors:

- **Absolute path** — directions from the very start of town: `/home/ada/notes.txt` on Linux/macOS, or `C:\Users\ada\notes.txt` on Windows. It names exactly one place, no matter where you are standing.
- **Relative path** — directions from where you are standing *right now*: `notes.txt` or `../shared/notes.txt`. Handy, but it only means something if you know where "right now" is. That spot is called the **working directory**, and the [process chapter](./03-process/) teaches it properly.

Why does CP3 need a whole module just for text like this? Because the separator between parts differs by system: `/` on Linux/macOS, `\` on Windows. If you glue paths together by hand with the wrong character, your program breaks on the other system. `std/path` is the post office of paths: you hand it the parts, it writes the directions correctly for wherever the program runs.

One sentence to remember before anything else: **`std/path` only rearranges text.** It never checks whether a file exists, whether you may open it, or where a shortcut (a **symbolic link** — a path that secretly points at another path) really leads. It is a spelling tool, not a detective.

## Step 1: bring in the module

```ts
import path from "std/path";

const config = path.join("config", "local.json"); // "config/local.json" on Linux, "config\\local.json" on Windows
```

`path` is a default import: one namespace object. The closed member list is exactly eight names: `sep`, `join`, `resolve`, `extname`, `dirname`, `normalize`, `basename`, and `isAbsolute`. A misspelled member is a compile-time error with these names offered as suggestions.

## Step 2: the separator — `path.sep`

`sep` is not a function. It is a **property**: a piece of text holding the platform's separator character.

```ts
path.sep; // "/" on macOS/Linux, "\\" on Windows
```

In other words: `sep` answers "how does *this* system separate the parts?" Prefer `join` (next step) over building strings with `sep` yourself — `join` also tidies up double separators for free.

## Step 3: build a path — `path.join(...parts)`

`join` takes any number of text parts and stitches them together with the platform separator:

```ts
const output = path.join("build", "generated", "index.cpp");
// "build/generated/index.cpp" on Linux/macOS
// "build\\generated\\index.cpp" on Windows
```

Step by step: `join` walks the parts left to right, adding one separator between neighbors, and skipping empty parts and redundant separators at the joints. That tidying is exactly why you should use it instead of `part1 + "/" + part2` by hand.

Common pitfall: passing a part that *starts* with a separator, like `path.join("build", "/generated")`. On most systems a leading separator means "start my directions over from town center" — in plain words, an absolute part resets the path. Treat every part after the first as relative text. If a part must be absolute, that is `resolve`'s job, next.

## Step 4: make a path absolute — `path.resolve(...parts)`

`resolve` answers a stronger question: *"where is this, really, counted from the start of town?"* It walks the parts, and whenever a part is absolute it throws away everything before it and starts fresh from that part. If no part is absolute, it starts from your working directory. Finally it cleans up `.` ("this folder") and `..` ("go up one folder") segments.

```ts
const absolute = path.resolve("build", "generated");
// e.g. "/home/ada/project/build/generated" — the working directory filled the front

const reset = path.resolve("old", "/etc", "app.conf");
// "/etc/app.conf" — the absolute part discarded "old"
```

Two ways to think about it:

- `join` = *write the directions down neatly.*
- `resolve` = *write the directions down neatly, starting from town center.*

## Step 5: tidy a path without moving it — `path.normalize(p)`

`normalize` cleans one path's spelling: it collapses `.` segments, resolves `..` segment-by-segment where it safely can, and removes duplicate separators. The path stays relative if it was relative. Crucially, it does **not** promise the path exists, and two different spellings that normalize to the same text might still be different files through shortcuts — normalization is spelling-deep only.

```ts
path.normalize("src/./lib/../main.cp3"); // "src/main.cp3"
path.normalize("a//b///c");              // "a/b/c" on Linux/macOS
```

## Step 6: take a path apart

These four functions inspect a path's text. None of them touch the disk.

1. **`path.basename(p, ext?)`** — "the last word": the final component.
2. **`path.dirname(p)`** — "everything before the last word": the directory part.
3. **`path.extname(p)`** — "the file type tag": the extension *including its dot*, or `""` when there is none.
4. **`path.isAbsolute(p)`** — "does this start from town center?": `true` or `false`.

```ts
path.basename("src/main.cp3"); // "main.cp3"
path.extname("src/main.cp3");  // ".cp3"
path.dirname("src/main.cp3");  // "src"
path.isAbsolute("src/main.cp3"); // false
path.isAbsolute("/src/main.cp3"); // true (on Windows: "C:\\src\\main.cp3")
```

### The optional cleanup in `basename`

Give `basename` a second text — an extension — and it removes that extension from the answer if the name ends with it:

```ts
path.basename("archive.tar.gz", ".gz"); // "archive.tar"
path.basename("archive.tar.gz", ".zip"); // "archive.tar.gz" — no match, nothing removed
```

Common pitfall: expecting the extension argument to be *required* to match, or expecting it to strip any extension. It strips exactly the text you gave, only when the name ends with it.

## Step 7: put it together

```ts
import path from "std/path";

const projectDir = path.join("projects", "demo");
const file = path.join(projectDir, "src", "main.cp3");
const absolute = path.resolve(file);

console.log("relative:", file);
console.log("name:    ", path.basename(file));
console.log("folder:  ", path.dirname(file));
console.log("type:    ", path.extname(file));
console.log("from cwd:", path.isAbsolute(absolute));
```

Expected output (on Linux/macOS, run from `/home/ada`):

```text
relative: projects/demo/src/main.cp3
name:     main.cp3
folder:   projects/demo/src
type:     .cp3
from cwd: true
```

## How it works underneath

Each function is a small, pure text algorithm: split on the platform separator, walk the segments, handle `.` and `..` as instructions to the walker, then rejoin. `resolve` additionally consults the process working directory (owned by [process](./03-process/)) when no absolute part appears. Nothing here calls the operating system's file APIs — which is precisely why it is fast, deterministic, and unable to tell you anything about the real disk.

## Spelling is not identity

Here is the trap that bites real projects. Normalizing text (`a/../b` → `b`) says nothing about the filesystem. A folder named `link` might be a symbolic link pointing outside your project, so `link/../secret.txt` may resolve, on disk, to somewhere entirely different from `secret.txt` next to `link`. Security-sensitive code therefore cannot trust string checks like "the normalized path starts with my folder". The safe pattern is: resolve through the filesystem (`fs.realpath` in the [file system chapter](./04-fs/)) and *then* compare. Path text is for building and displaying directions; identity must be asked of the disk itself.

## Recap

1. A path is written directions. Absolute means "from town center"; relative means "from where I stand".
2. `sep` is the platform's separator character — a property, not a call.
3. `join` builds paths from parts; `resolve` builds them *and* makes them absolute from the working directory.
4. `normalize` tidies spelling only — it never touches the disk and knows nothing of shortcuts.
5. `basename`, `dirname`, `extname`, `isAbsolute` take one path apart from four angles.
6. Never use spelling checks alone to guard sensitive files.

Next: [Operating system](./06-os.md) — facts about the machine itself.
