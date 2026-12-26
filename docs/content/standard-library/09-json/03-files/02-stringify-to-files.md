---
title: "Stringifying to a file"
---
## Definition

The write-side file twins close the round trip: serialize a value and **store it as a JSON file** in one call, with the same two doors as everywhere in the standard library:

- `JSON.stringifyToFileSync(path, value)` — synchronous; throws on write failure.
- `JSON.stringifyToFile(path, value)` — promise-based; rejects on write failure.

"Serialize then overwrite" is the entire contract. There are no spacing/replacer options on these twins — pretty-printing, if you want it on disk, is `JSON.stringify(value, replacer, space)` followed by `fs.writeFile` (see the [fs chapter](../../04-fs/01-reading-and-writing.md)).

## Step 1: the calls

```ts
const result = { ok: true, count: 3 };

JSON.stringifyToFileSync("./out.json", result);
await JSON.stringifyToFile("./out.json", result);
```

Step by step:

1. `value` is serialized with the **same rules as `stringify(value)`** (previous chapter: JSON-model values; convert-first idiom applies unchanged — class instances, maps, buffers, and date objects do not translate themselves).
2. The resulting text **overwrites** the destination file (raw write, no append), creating it if needed.
3. No type argument is taken — output has no shape to validate against; the *input value's* shape is the author's responsibility (convert deliberately, as in [chapter 02](../02-stringifying/01-stringify-a-value.md)).

## Step 2: failure behavior

- A **write error** (unwritable path, wrong permissions, full disk) throws (sync door) or rejects (promise door) — catch it at your boundary with the path in the message.
- There is no partial-result value: success is `undefined`/`Promise<undefined>`. If your flow needs the serialized text too, call `JSON.stringify` yourself and write via `fs` — owning both texts explicitly.

## Step 3: the overwrite warning (inherited, repeated on purpose)

Overwrite is **not atomic**: dying mid-write can leave a torn file (see the [fs chapter](../../04-fs/01-reading-and-writing.md)). For precious JSON (the only copy of state), write a temp file in the same directory and `rename` it over the destination. The twins are the convenient defaults for caches, fixtures, and regenerable output — know which category your file is in before choosing the convenient door.

## Step 4: one combined example

```ts
import console from "std/console";
import JSON from "std/json";

interface Report {
  ok: bool;
  count: f64;
}

const report: Report = { ok: true, count: 3 };
JSON.stringifyToFileSync("./report.json", report);

const loaded = JSON.parseFileSync<Report>("./report.json");
console.log(loaded.ok, loaded.count);

await JSON.stringifyToFile("./report.json", { ok: false, count: 4 });
console.log("rewritten:", JSON.parseFileSync<Report>("./report.json").count);
```

Expected output:

```text
true 3
rewritten: 4
```

## How it works underneath

Each twin is literally `stringify(value)` followed by the matching `fs` write (`writeFileSync` / promise `writeFile`), with failures propagated in that door's shape (throw vs reject). No replacer/space parameters are threaded through — by design the file door stays a two-argument convenience, and anything fancier composes explicitly from `stringify` + `fs`.

## Choosing the door

1. **Twins for the common case.** Regenerable artifacts (caches, reports, fixtures): twins, one line, one error shape.
2. **Compose for control.** Atomic publish (temp + rename), pretty files, or text-you-also-need: `JSON.stringify(...)` + `fs` verbs, owning every step.
3. **Round-trip tests belong here.** A `stringifyToFile` → `parseFile<T>` equality test at your persistence boundary catches shape drift the day a field is added, renamed, or retyped — cheap insurance, high yield.

## API summary

| Call | In one sentence |
| --- | --- |
| `JSON.stringifyToFileSync(path, value)` | `stringify(value)` then overwrite the file; throws on write error |
| `JSON.stringifyToFile(path, value)` | Same pipeline, promise door; rejects on write error |

## Recap

1. File write twins = `stringify(value)` + overwrite, two doors, no replacer/space options.
2. No type argument on output; convert-first discipline from chapter 02 applies in full.
3. Overwrite is not atomic — temp-then-rename for precious files; compose manually when you need spacing, replacers, or the text itself.

Next: [Streaming parser](../04-streaming/01-streaming-parser.md) — when JSON arrives in pieces.
