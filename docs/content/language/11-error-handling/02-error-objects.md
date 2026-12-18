---
title: Error Objects
---
## What this lesson covers

The throwable classes: **`Error`** and its subclasses, their fields (`message`, `name`, `stack`, `cause`), and the one static, `Error.captureStackTrace`. [Throwing and Catching Errors](/language/11-error-handling/01-throwing-and-catching-errors) teaches `throw`, `try`, `catch`, and `finally`; this page is the reference for the error values themselves. All of these names are ambient — no import is needed.

## The `Error` family

Ambient classes: `Error` and its subclasses `TypeError`, `RangeError`, `SyntaxError`, `ReferenceError`, `EvalError`, `URIError`, and `AggregateError` (which additionally carries an `errors: Error[]` field). Every one offers the fields `message: string`, `name: string`, `stack: string`, and `cause`, a `toString()` method, and constructors taking an optional message. These are the only values `throw` accepts — see [Throwing and Catching Errors](/language/11-error-handling/01-throwing-and-catching-errors).

One static belongs here:

```ts
Error.captureStackTrace(error, fn?)
```

Refreshes `error.stack` from its current representation. CP3 captures no JavaScript stack: `stack` is `name: message` from construction, and the captured text gains one `at <fn>` frame when the optional `fn` argument is given. The first argument must be an `Error` (kind-checked); the call returns nothing.

Pick the subclass that names the failure, and handlers can read `name` and `message` off whatever arrives:

```ts
import console from "std/console";

try {
  throw new RangeError("port out of range");
} catch (reason) {
  console.log(`${reason.name}: ${reason.message}`);
}
```

Expected output:

```text
RangeError: port out of range
```

## Choosing a subclass

| Class | Raised when |
| --- | --- |
| `Error` | A general failure with no more specific name |
| `TypeError` | A value of the wrong kind was used for an operation (also raised by the runtime for bad calls) |
| `RangeError` | A value fell outside its allowed range (a parse that overflows its target kind, an index or size out of bounds) |
| `SyntaxError` | Text could not be parsed as the requested kind (see [Parsing and Formatting Numbers](/language/04-numbers/06-parsing-and-formatting-numbers)) |
| `ReferenceError` | A failure naming a missing reference in the runtime's own reporting |
| `EvalError`, `URIError` | Reserved members of the family, named for compatibility; construct them like the others |
| `AggregateError` | Several failures arrived together — `Promise.any` rejects with one when every input rejects, and its `errors` field lists them all |

## Recap

- Errors are ambient classes with `message`/`name`/`stack`/`cause`; `AggregateError` also carries `errors: Error[]`.
- Constructors take an optional message. `Error.captureStackTrace` refreshes `stack` cosmetically — `stack` is `name: message` plus, when a function is given, one `at <fn>` frame.
- Handlers discriminate failures with `reason.name` or with `instanceof` checks against the subclasses.
