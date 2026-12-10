---
title: "Files and JSON"
---
```ts
import console from "std/console";
import fs from "std/fs";
import JSON from "std/json";

interface Settings {
  service: string;
  enabled: boolean;
}

try {
  const text = await fs.readFile("settings.json");
  const settings = JSON.parse<Settings>(text);
  if (settings.enabled) {
    console.log(settings.service); // reporting
  }
} catch (error) {
  console.log("Could not load settings.json");
}
```

Place `{"service":"reporting","enabled":true}` in `settings.json` and run the program from the project directory, so that the relative path resolves there.

## What differs from Node

| JS / Node | CP3 | Why |
| --- | --- | --- |
| `JSON.parse(text)` | `JSON.parse<Settings>(text)` | The type argument is required; an untyped parse has no runtime representation and is rejected |
| Unchecked parsed shape | The shape is validated at runtime | Malformed JSON or a shape mismatch throws a catchable error |
| `JSON.parse(text, reviver)` | No reviver callback on `parse` | `parse<T>` takes the text only; validation and conversion remain application code |
| `fs.readFile(path)` | `await fs.readFile(path)` returns `Promise<string>` | Same await shape (but see the threading note below) |
| `fs.readFileSync(path)` | `fs.readFileSync(path)` | Whole-file text for startup; throws on failure |
| Large/binary files | `fs.readFileStream(path)` / `fs.writeFileStream(path)` | Streaming reads/writes instead of whole-file text |
| Read + parse a JSON file | `JSON.parseFileSync<T>(path)` / `JSON.parseFile<T>(path)` | One call: read the file, parse as `T`, validate |

Notes:

- `JSON.parseFile` (async) rejects with the same error class on read, parse, or shape failure; handle it with the same `try`/`catch` form shown above.
- Threading: the promise form of `fs.readFile` currently does its whole-file read on the calling thread. It keeps the `await` shape, but it is not background I/O - use streams for large files, or parallel APIs (see the standard-library fs page) when work must run on another core.
- `JSON.stringify(value)` / `JSON.stringify(value, space)` keep the JS names; import `JSON` from `std/json` first.

**Next:** [Errors and async](./02-errors-and-async.md).
