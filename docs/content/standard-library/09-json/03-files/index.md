---
title: "JSON in files"
---
## What this lesson covers

This chapter is `std/json` with a file door attached: reading a JSON file straight into a checked value, and writing a value straight out to a JSON file. Every example binds the import as `import JSON from "std/json";`.

Both pages here read or write the whole file at once. There is no partial-file mode -- input too large or arriving in pieces belongs to the streaming chapter.

In plain words:

- **A file twin** is a pair of entry points doing the same job through two doors: a synchronous door that throws, and a promise door that rejects.
- **A path** is the filesystem path of the file, relative to the working directory unless absolute. The JSON layer adds no path policy of its own.
- **The same validation** applies on the way in: the file twins run the identical typed check as `JSON.parse<T>`, with the type argument still mandatory (`CP3208` without it).
- **One error class** is what you catch: a missing or unreadable file, malformed JSON, a duplicate key, and a shape mismatch (including a missing required field) all arrive the same way.
- **Overwrite** is the write contract: the destination file is created if needed and replaced whole. It is not atomic, so precious files want a temp file renamed over the destination.

Reach for the twins for the common case -- one call, one error shape. Compose `stringify`/`parse<T>` with `fs` yourself only when you also need the raw text, spacing options, or an atomic temp-then-rename publish.

## The map of this chapter

1. [Parsing a file](./01-parse-a-file.md) -- `JSON.parseFileSync<T>(path)` and `JSON.parseFile<T>(path)`: read the file, then parse and shape-validate it with exactly the rules of `parse<T>`.
2. [Stringifying to a file](./02-stringify-to-files.md) -- `JSON.stringifyToFileSync(path, value)` and `JSON.stringifyToFile(path, value)`: `stringify(value)` followed by a whole-file overwrite, with no type argument and no replacer/`space` options.

## Recap

1. The read twins are read-then-`parse<T>` with identical rules -- mandatory `<T>`, required members checked, extras ignored, duplicate keys rejected.
2. The write twins are `stringify(value)` plus overwrite, in sync and promise doors; failures throw or reject with the path as your context to add.
3. Missing file, malformed JSON, and shape mismatch land in one catchable error class -- but overwrite is not atomic, so guard the only copy of your state yourself.

Next: [Parsing a file](./01-parse-a-file.md).
