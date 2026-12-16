---
title: "Turning values into JSON text"
---
## What this lesson covers

This chapter is the way out for `std/json`: taking a CP3 value and producing the JSON text you can send, store, or log. Every example binds the import as `import JSON from "std/json";`.

This chapter covers values already in hand; writing the resulting text to a file is the next chapter's door, with the same translation underneath.

In plain words:

- **Stringify** is translation, not an object dump: `JSON.stringify(value)` spells a value in the six-value JSON model -- objects with string keys, arrays, strings, numbers, booleans, and `null`.
- **Compact** is the default spelling: one line, no added spaces or newlines. Pretty printing is an option, not the default.
- **Convert-first** is the discipline: functions, class instances with behaviour, maps, sets, buffers, and date objects have no automatic JSON spelling, so you build a plain record or array tree first, then stringify that.
- **Replacer** is the optional gatekeeper consulted per member: it can rewrite a value, omit a member by returning `undefined`, or -- as a `string[]` -- allow only listed member names.
- **`space`** is the optional indentation for human-readable output: a number of spaces per level, or a string such as a tab.

The value carries its own type here -- you do not supply a `<T>` to `stringify`. Field order in the text follows the order you construct, so converting deliberately also keeps stored files stable and keeps secrets out of the output.

Use default compact output for wires and storage; reach for a replacer or `space` only when a member must be rewritten, hidden, or read by a person.

A round trip -- stringify, then `parse<T>` back to the declared shape -- is a test worth adding at your protocol boundary. It holds for JSON-compatible trees you converted deliberately, and it catches accidental shape drift.

## The map of this chapter

1. [Stringifying a value](./01-stringify-a-value.md) -- the basic `JSON.stringify(value)` call, what does not translate automatically, and the convert-first idiom.
2. [Replacer and spacing options](./02-replacer-and-space-options.md) -- callback replacer, `string[]` allowlist, `space` indentation, and the legacy number form; no reviver is exposed.

## Recap

1. `stringify` translates JSON-model values to compact text; it is not an object dump, so convert functions, class internals, maps, buffers, and dates deliberately first.
2. A callback replacer rewrites or omits per member and a `string[]` replacer allowlists names; `space` pretty-prints, and the legacy two-argument number form should give way to the explicit three-argument spelling.
3. You supply no type argument to `stringify`, and there is no reviver on the way in -- parsing-side conversion stays in explicit code after `parse<T>`.

Next: [Stringifying a value](./01-stringify-a-value.md).
