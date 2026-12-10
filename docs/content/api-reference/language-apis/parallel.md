---
title: parallel
---
`parallel` distributes CPU-bound work across a pool of native threads. It is not asynchronous: closures passed to `parallel.*` execute on pool threads without an event loop. Ranges are half-open: `0..n` includes 0 and excludes `n`.

No import is required. The checked signatures and safety rules are treated in the [global builtins chapter](/language/99-global-builtins); this page is a lookup table.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `parallel.for` | `parallel.for(range: Range, body: (i: number) => undefined): undefined` | A `start..end` range and a function taking the counter (a plain `number`) | `undefined` | Runs the body once for every counter value in the range, possibly concurrently on different threads. Suitable for independent steps (for example, filling slot `i` without touching shared state). |
| `parallel.reduce` | `parallel.reduce(range: Range, initial: U, body: (acc: U, i: number) => U): U` | A `start..end` range, a starting value, and a combining function | `U` | Folds a whole range into one answer (a sum, a product, …). The body receives the running total and the counter. The first argument must be a `start..end` range. |
| `parallel.run` | `parallel.run(...closures: (() => T)[]): T[]` | Any number of small no-argument functions | `T[]` | Runs each function on the pool and collects their results into a list, in argument order. Every function must return the same kind of value. |

```ts
const sum = parallel.reduce(0..n, 0, (acc: number, i: number) => acc + i * i);
```

## Safety contract

Closures given to `parallel.*` are synchronous by contract — the checker enforces it:

- They cannot be `async` (`CP3912`) — pool threads have no event loop to drive an `await`, so one would wait forever.
- They cannot *write* to variables captured from outside (`CP3902`), nor change shared data unsynchronised (`CP3901`). Results must be returned rather than written to shared state.
- `parallel.run` functions take no parameters and may not be generic. All of them must return the same kind (`CP3904` on a mismatch).
- Unknown members are rejected (`CP3305`), wrong argument counts are `CP3403`, and a missing or wrong-kind range is `CP3401`.

Note: `parallel.reduce` parallelizes only when the combining function has a provably splittable shape: `acc + item` with initial value 0, `acc * item` with initial value 1, or a maximum/minimum conditional. Other bodies (for example, pushing into a shared array) execute sequentially. The result is identical either way.

## Related pages

- [Global builtins chapter](/language/99-global-builtins) — worked examples
- [Async guide](/internal-engineering/04-async-non-blocking-io) — how waiting (async) differs from parallel threads
- [Error codes](../error-codes/00-overview.md) — concurrency codes `CP3901`–`CP3913`
