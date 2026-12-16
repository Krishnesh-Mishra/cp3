---
title: "Streaming large JSON"
---
## What this lesson covers

This chapter drops the assumption that the whole JSON text exists at once in one string. Instead you push pieces in as they arrive, and the parser hands you each completed value the moment it finishes. It is part of the [JSON chapter](../index.md).

This chapter covers input that arrives in pieces or is too large to hold whole; whole strings and whole files stay with the earlier chapters, which use the same checking underneath.

In plain words:

- **A chunk** is one piece of input handed to `parser.write(chunk)`. It is a `string` or a `Buffer`, and boundaries may fall anywhere -- mid-string, mid-escape, or mid-number.
- **NDJSON** is one complete JSON value per line, arriving continuously -- the shape a socket, a log tail, or a file stream naturally produces.
- **A path** selects which values are delivered: `"$"` for each top-level value, `"$.*"` for the elements of a top-level array, `"$.data.*"` for the array under a key.
- **Delivered vs skipped**: only values matching the path are shape-checked against `<T>`, but the syntax must be valid JSON everywhere, including regions the path skips.
- **A dead parser** is one that has thrown. The `ParseError` comes synchronously out of the `write()` or `end()` call that completed the bad value, and that parser must never be reused.

Control is inverted from the earlier chapters: validated values arrive synchronously inside `write()`, before the rest of the input has arrived, and memory cost is one in-flight value rather than the whole stream.

Design the receiving side to tolerate a valid prefix followed by a failure -- values delivered before the error stay delivered, so sinks above the parser may need to be idempotent or transactional.

## The map of this chapter

1. [Streaming parser](./01-streaming-parser.md) -- `JSON.parser<T>(onValue)` and `JSON.parser<T>(path, onValue)`, then `parser.write(chunk)` and `parser.end()`: incremental parsing with the same typed validation as `parse<T>`, delivered the moment each value completes.

## Recap

1. Push chunks in (`string | Buffer`, splits anywhere); validated values matching the path arrive synchronously inside `write`, in memory independent of total stream size.
2. The `<T>` is mandatory, delivery checks shape only at path targets while syntax is checked throughout, and `end()` flushes a trailing scalar while refusing truncated input.
3. Any throw kills the parser permanently -- catch at the feed boundary with source context, and never reuse the handle.

Next: [Streaming parser](./01-streaming-parser.md).

Back to the [JSON landing page](../index.md).
