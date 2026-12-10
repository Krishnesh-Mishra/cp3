---
title: "Verifying and validating"
---
## `JSON.verify<T>(text)`

`verify<T>(text)` runs the exact same checker as `JSON.parse<T>` — same inline-`T` and interface rules, same required/optional and extra-key semantics, duplicate keys and malformed text included — but never throws: it returns `boolean`. A missing or mistyped required field is a `false`, not an exception; keys match case-sensitively and every duplicate key in the text makes the check fail.

## Validate application constraints

After parsing, validate invariants that are not captured by the type:

```ts
if (settings.retries < 0) {
  throw new Error("retries must not be negative");
}
```

Treat external JSON as untrusted input. A successful parse only establishes syntactic validity and the supported requested shape.

## Failure handling

Malformed text and a typed-shape mismatch are runtime failures, not compile-time diagnostics. Catch them where external input enters the program, attach context that helps identify the source, and do not silently replace invalid input with a plausible default. After parsing, validate constraints that are not part of structural typing.
