---
title: "Streaming parser"
---
`JSON.parser<T>(...)` creates a push parser for input that arrives in chunks — NDJSON over a socket, a large array read from disk, or any text too big (or simply too incremental) to hold in one string. Feed chunks with `write(chunk)`; each value matching the parser's path is validated against `T` and delivered to the callback **synchronously, the moment it completes** — before the rest of the input has even arrived:

```ts
import JSON from "std/json";

interface Row { id: number; name: string; }

const parser = JSON.parser<Row>((row) => { console.log(row.name); });       // default path "$"
const byElement = JSON.parser<Row>("$.*", (row) => { console.log(row.id); }); // array elements
const nested = JSON.parser<Row>("$.data.*", (row) => { /* ... */ });          // array under key "data"

parser.write('{"id":1,"name":"Ada"}\n{"id":2,"na');  // chunks may split anywhere, incl. mid-token
parser.write('me":"Bo"}\n');
parser.end();   // flushes a trailing scalar; throws if the input is truncated
```

Chunk splits may fall anywhere — mid-string, mid-escape, mid-number. The second form takes a JSON-path first argument selecting which values are delivered; the one-argument form defaults to `"$"`:

- `"$"` — each top-level value (e.g. one `Row` per line of NDJSON)
- `"$.*"` — the elements of a top-level array
- `"$.data"` — the value of the top-level key `data`
- `"$.data.*"` — the elements of the array under key `data`
- general dotted segments with `*` wildcards, e.g. `"$.*.id"` selects the `id` member of every element of a top-level array

`write(chunk)` also accepts `Buffer` chunks, so files and sockets can be forwarded straight through:

```ts
const parser = JSON.parser<Row>("$.*", (row) => { console.log(row.id); });
const reader = fs.readFileStream("./rows.json");
reader.on("data", (chunk) => { parser.write(chunk); });
reader.on("end", () => { parser.end(); });
```

| Handle | Method | Input | Notes |
| --- | --- | --- | --- |
| `StreamParser` | `write(chunk)` | `string \| Buffer` | Feeds one chunk synchronously; matching values are delivered to the callback before `write` returns |
| `StreamParser` | `end()` | — | Flushes a trailing number/literal (which otherwise completes only at a delimiter), throws if the input ended mid-value, and returns nothing |

Error behavior matches `JSON.parse<T>`: per-value typed validation is identical (extra fields in a target value are ignored), and a failure throws a catchable `ParseError` **synchronously from the `write()`/`end()` call that completes the bad value** — the callback is not called for that value, but values already delivered stay delivered. The input syntax must be valid throughout, including regions the path skips (their shape is not checked), and duplicate keys anywhere throw. The parser is dead after any throw; do not reuse it.

Under the hood, an incremental scanner finds value boundaries as bytes arrive and hands each completed value's text to the existing simdjson-backed conversion used by `JSON.parse<T>`.
