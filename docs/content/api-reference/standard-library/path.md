---
title: Path
---
A *path* is the text form of a file or folder location, for example `"docs/report.txt"`. `std/path` manipulates path text: joining components, extracting the directory, file-name and extension parts, normalizing, and testing whether a path is absolute. The functions are purely textual: they do not test existence and do not resolve symbolic links.

Bring it in with a default import:

```ts
import path from "std/path";
```

The namespace is closed: an unsupported or misspelled member is a compile-time diagnostic. The full treatment is in the [path guide](/standard-library/05-path); this page is a lookup table.

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `sep` | `path.sep: string` | — | `string` | The platform's folder separator: `/` on macOS/Linux, `\` on Windows. |
| `join` | `join(...parts: string[]): string` | Any number of path pieces | `string` | Glues the pieces together with the platform separator (tidying doubled separators on the way). |
| `resolve` | `resolve(...parts: string[]): string` | Any number of path pieces | `string` | Builds an absolute path (one starting from the root), settling `.` and `..` segments. Pieces are added until something absolute appears; with none, the current working folder is used as the start. |
| `normalize` | `normalize(p: string): string` | A path | `string` | Tidies a path without touching the disk: repeated separators collapse, and `.` / `..` pieces are settled in the text. |
| `basename` | `basename(p: string, ext?: string): string` | A path, and optionally an ending to strip | `string` | The final piece (the file or folder name itself). With `ext`, a matching ending is removed: `basename("a/b.txt", ".txt")` gives `"b"`. |
| `dirname` | `dirname(p: string): string` | A path | `string` | Everything before the final piece — the containing folder text. |
| `extname` | `extname(p: string): string` | A path | `string` | The ending of the final piece, dot included (`".txt"`), or `""` when there is none. |
| `isAbsolute` | `isAbsolute(p: string): boolean` | A path | `boolean` | Yes if the path is absolute on this platform (starts from the root). |

There is no `parse`, `format` or `delimiter` in this module, and there are no `posix`/`win32` sub-objects — the single surface above is the platform's own flavour. On Windows both `/` and `\` are accepted as separators (with `\` as `sep`), and `isAbsolute("/foo")` is true there too; on POSIX only `/` separates. `basename` strips its optional `ext` only when the final component is longer than the extension, so `basename(".txt", ".txt")` returns `".txt"`. Normalization is lexical; a path must be validated against the filesystem before it is relied upon (see [`std/fs`](./fs.md)).

Behavior details: [path guide](/standard-library/05-path)
