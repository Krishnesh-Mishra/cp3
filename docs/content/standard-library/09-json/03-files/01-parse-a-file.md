---
title: "Parsing a file"
---
## Definition

Most JSON does not arrive as a string variable — it sits in a **file** (a config, a fixture, a stored payload). The file entry points are the text parser with a door attached: read the file, then run the *identical* typed validation as `JSON.parse<T>`. Two doors, matching the [file system chapter](../../04-fs/) pattern:

- `JSON.parseFileSync<T>(path)` — synchronous; throws on any failure.
- `JSON.parseFile<T>(path)` — promise-based; rejects on the same failures.

## Step 1: the calls

```ts
interface Settings {
  retries: number;
  endpoint: string;
}

const settings = JSON.parseFileSync<Settings>("./settings.json");
const settingsAsync = await JSON.parseFile<Settings>("./settings.json");
```

Step by step:

1. The path is a filesystem path (relative to the working directory unless absolute — see [fs](../../04-fs/)).
2. The file is read as text, then parsed and shape-validated against `<T>` with the **same rules as `parse<T>`**: the type argument is required (`CP3208` when omitted), inline objects/interfaces/primitives/primitive arrays are all supported shapes, required members must be present and correctly typed, extras ignored, keys case-sensitive, duplicate keys rejected.

## Step 2: failure behavior (one error class to catch)

All of these land in the same catchable error family that `JSON.parse<T>` uses:

- The file is **missing or unreadable** — the `fs` read error is boxed into the parse error class, so one `catch` handles "could not read it" and "could not parse/check it" uniformly.
- The content is **malformed JSON**.
- The shape mismatches `T`, including a **missing required field**.

`parseFile` (promise) **rejects** with that same class of error instead of throwing — `await` inside `try`/`catch`, as usual. (That is the deliberate contrast with `fs.readFile` + manual `JSON.parse`: two failure sources, two catches, and a decode step in between that you own. The file twins exist so the common case is one call with one failure shape.)

## Step 3: one combined example

```ts
import console from "std/console";
import JSON from "std/json";

interface Settings {
  retries: number;
  endpoint: string;
}

// settings.json contains: {"retries":3,"endpoint":"https://api.example.com"}
const settings = JSON.parseFileSync<Settings>("./settings.json");
console.log(settings.endpoint, settings.retries);

try {
  JSON.parseFileSync<Settings>("./missing.json");
} catch (e) {
  console.log("missing file refused at the boundary");
}

const again = await JSON.parseFile<Settings>("./settings.json");
console.log("async door, same value:", again.retries === settings.retries);
```

Expected output:

```text
https://api.example.com 3
missing file refused at the boundary
async door, same value: true
```

## How it works underneath

`parseFileSync` reads the whole file as UTF-8 text (the [fs](../../04-fs/) text door) and runs the standard decode-plus-shape-walk; read failures are boxed into the parse error class so callers catch one shape. `parseFile` is the same pipeline on the promise door. There is no streaming or partial-file mode here — for inputs too large (or arriving incrementally), that is the [streaming parser](../04-streaming/01-streaming-parser.md)'s job.

## File doors vs manual composition

1. **One catch vs two.** Composing `fs.readFileSync` + `JSON.parse<T>` gives you file errors and parse errors at two sites; the twins unify them. Unified is better for configuration loading (one boundary, one context message); composed is better only when you genuinely need raw text too (hashing the file bytes, migration tooling).
2. **Whole-file semantics.** These twins always read the complete text — there is no "parse the first object from a huge file" mode. Reach for the streaming parser when whole-file fits neither memory nor latency.
3. **Path trust is yours.** A path argument is a capability: validate it at your boundary exactly as with any `fs` call (see the [path chapter](../../05-path.md) on normalization vs filesystem identity). The JSON layer adds no path policy.

## API summary

| Call | In one sentence |
| --- | --- |
| `JSON.parseFileSync<T>(path)` | Read + typed-parse a file now; throws the parse error class on read/parse/shape failure |
| `JSON.parseFile<T>(path)` | Same pipeline, promise door; rejects with the same class |

## Recap

1. File twins = read the file, then `parse<T>` with identical rules and the mandatory type argument.
2. Missing file, malformed JSON, duplicate keys, and shape mismatch (incl. missing required fields) all arrive as one catchable error class.
3. Sync throws; promise rejects. Reach for streaming when whole-file does not fit.

Next: [Stringifying to a file](./02-stringify-to-files.md).
