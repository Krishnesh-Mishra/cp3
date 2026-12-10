---
title: "Parsing typed JSON"
---
## `JSON.parse<T>(text)`

Parses JSON text and validates the decoded shape against the requested type:

```ts
interface Settings {
  retries: number;
  endpoint: string;
}

const settings = JSON.parse<Settings>(text);
```

Parsing malformed JSON fails. The type argument is enforced at runtime, not merely trusted as a compile-time assertion. Shape validation is structural: it checks expected members and value types, not application rules such as whether a URL is reachable or a number is within a business limit.

## Typed parsing is runtime validation

`parse<T>` does more than tell the static checker what type you hope to receive: CP3 validates the parsed value against the requested structural shape and throws if the shape does not match. It does not validate business constraints such as numeric ranges, authorization, allowed URLs, or relationships between fields.

A type argument is required: bare `JSON.parse(text)` is a compile error (`CP3208`). Parse against a declared interface or an inline object annotation and then perform domain validation.

```ts
interface Job {
  id: string;
  priority: number;
}

const job = JSON.parse<Job>(input);
if (job.priority < 0) {
  throw new Error("priority cannot be negative");
}
```

Use a type shape that matches the actual payload. Avoid casting an unknown document to an expansive type just to suppress checks; a shape mismatch is an input error and should be handled intentionally.
