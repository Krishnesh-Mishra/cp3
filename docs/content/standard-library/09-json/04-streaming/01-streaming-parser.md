---
title: "Streaming parser"
---
## Definition

All previous chapters assume the whole JSON text exists at once in one string. Real systems often violate that assumption: **NDJSON** (one JSON value per line) pouring off a socket, a giant array read from disk, a log tail that never ends. Holding all of it in memory to parse it once is either impossible or wasteful.

The **streaming parser** inverts control: *you push chunks in; the parser hands you each completed value the moment it finishes.* Chunk boundaries may fall **anywhere** — mid-string, mid-escape, mid-number. A lightweight incremental scanner tracks value boundaries as bytes arrive; each completed value's text goes through the *same simdjson-backed conversion and typed validation* as `JSON.parse<T>`, and the validated value is delivered to your callback **synchronously, inside the `write()` call that completed it** — before the rest of the input has even arrived.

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

## Step 1: create — `JSON.parser<T>(onValue)` and `JSON.parser<T>(path, onValue)`

Step by step:

1. The type argument `<T>` is **mandatory** (`CP3208` without it), exactly as for `parse<T>` — every delivered value is validated against `T` before your callback sees it.
2. The one-argument form takes only the callback; its path defaults to `"$"` (each top-level value — one `Row` per line of NDJSON).
3. The two-argument form takes a **path** first, selecting *which* values are delivered. Path vocabulary:

| Path | Delivers |
| --- | --- |
| `"$"` | Each top-level value (NDJSON default) |
| `"$.*"` | The elements of a top-level array |
| `"$.data"` | The value of the top-level key `data` |
| `"$.data.*"` | The elements of the array under key `data` |
| general dotted segments with `*` wildcards, e.g. `"$.*.id"` | The `id` member of every element of a top-level array |

4. The callback receives the validated `T` value; its return value is ignored.
5. The factory returns a `StreamParser` handle with exactly two methods: `write(chunk)` and `end()`.

Common pitfall: expecting *every* value in skipped regions to be shape-checked. Only **delivered** (path-matching) values are validated against `T`; skipped regions' shapes are not checked (their *syntax* still must be valid JSON throughout — see Step 3).

## Step 2: feed — `parser.write(chunk)`

```ts
parser.write('{"id":1,"name":"Ada"}\n{"id":2,"na');
parser.write('me":"Bo"}\n');
```

1. `chunk` is `string | Buffer`. Feeding is synchronous: any value completed by this chunk is validated and delivered to the callback **before `write` returns**.
2. Splits may fall anywhere, including mid-escape and mid-number — the scanner carries partial-token state between calls.
3. `Buffer` chunks pass straight through, so files and sockets forward directly:

```ts
const parser = JSON.parser<Row>("$.*", (row) => { console.log(row.id); });
const reader = fs.readFileStream("./rows.json");
reader.on("data", (chunk) => { parser.write(chunk); });
reader.on("end", () => { parser.end(); });
```

(Here `fs` is the [file system module](../../04-fs/05-streams-glob-and-watching.md); its `"data"` chunks are `Buffer`s, which `write` accepts natively. Registering the stream's `"error"` listener remains your responsibility, per that chapter.)

## Step 3: finish — `parser.end()`

`end()` flushes a trailing scalar (a final number or literal such as `true`/`null`, which otherwise completes only when a delimiter arrives — at EOF, *you* are the delimiter). It **throws synchronously** (`ParseError`) if the input ended mid-value (truncated), and returns nothing. Calling `end()` is part of the protocol: without it, a trailing scalar is silently un-delivered.

## Step 4: error behavior (identical validation, synchronous throw)

- Per-value typed validation is **identical to `JSON.parse<T>`** (same inline-`T`/interface rules, required/optional semantics, extra fields in a *target* value ignored).
- A failure — malformed completed value, mistyped target, duplicate keys anywhere — throws a catchable `ParseError` **synchronously from the `write()`/`end()` call that completes the bad value**. The callback is **not** called for that value; values already delivered stay delivered.
- Input syntax must be valid **throughout**, including regions the path skips (their *shape* is not checked, but broken JSON anywhere poisons the stream).
- **The parser is dead after any throw.** Do not reuse it; create a fresh parser for a fresh stream. (This is also why calling code wraps the feeding loop in `try`/`catch` at the source boundary, logging the offending stream position context itself.)

## Step 5: one combined example

```ts
import console from "std/console";
import JSON from "std/json";

interface Row { id: number; name: string; }

const seen: string[] = [];
const parser = JSON.parser<Row>("$.*", (row) => {
  seen.push(row.name);
});

parser.write('[{"id":1,"name":"Ada"},{"id":2,"na');
parser.write('me":"Bo"}]');
parser.end();
console.log("delivered:", seen.join(","));

try {
  const bad = JSON.parser<Row>((row) => { console.log("unexpected", row.id); });
  bad.write('{"id":"not-a-number","name":"X"}\n');
} catch (e) {
  console.log("mistyped value refused synchronously");
}
```

Expected output:

```text
delivered: Ada,Bo
mistyped value refused synchronously
```

## How it works underneath

An incremental scanner consumes bytes as they arrive, tracking string/escape state and bracket depth to find value boundaries without holding whole documents. When a path-matching value completes, its exact source text is handed to the same simdjson-backed decode-and-validate pipeline used by `JSON.parse<T>`; success delivers the typed value synchronously into your callback, failure throws `ParseError` out of the enclosing `write`/`end`. Skipped regions are scanned for syntax and depth only. Memory cost is one in-flight value (plus scanner state), independent of total stream size — the property the whole design exists for.

## Streaming discipline

1. **Dead-after-throw is the contract.** A `ParseError` mid-stream means scanner state can no longer be trusted to resynchronize; continuing to feed a dead parser compounds errors. Catch at the feed site, log with source context, discard the handle, start fresh if the source allows.
2. **Delivered-before-error is real.** Values completed *before* the failing chunk were legitimately handed over. Consumers must tolerate "prefix processed, then failure" — design sinks to be idempotent or transactional above the parser if partial application is unacceptable.
3. **Path selection is not filtering-after-parse.** The scanner walks structure to find targets in one pass; there is no materialized document to query later. If you need two paths' values interleaved by position, you need two parsers over two feeds (or one path + value-side projection in the callback).
4. **Backpressure is the caller's loop.** `write` is synchronous and unbounded by itself: a fast source feeding a slow callback blocks in the callback. Throttle at the source (stream `"data"` pacing, awaiting between writes) when the sink is the bottleneck.

## API summary

| Handle member | Input | Notes |
| --- | --- | --- |
| `JSON.parser<T>(onValue)` | callback | Path `"$"`: every top-level value delivered |
| `JSON.parser<T>(path, onValue)` | path + callback | `"$.*"`, `"$.data"`, `"$.data.*"`, dotted `*` wildcards |
| `parser.write(chunk)` | `string \| Buffer` | Synchronous; completed matches delivered before return; throws (`ParseError`) on the completing call for bad values; parser dead after any throw |
| `parser.end()` | — | Flushes trailing scalar; throws if truncated; returns nothing |

## Recap

1. Push chunks in (`string | Buffer`, splits anywhere); validated values matching the path arrive synchronously inside `write`.
2. `<T>` mandatory; validation identical to `parse<T>` for delivered values; syntax must be valid everywhere, shape checked only at targets.
3. `end()` flushes trailing scalars and refuses truncated input.
4. Any throw kills the parser permanently — catch at the feed boundary with context, never reuse.

Back to the [JSON landing page](../index.md).
