---
title: "Errors and async"
---
The `try`/`catch`, `throw new Error(...)`, and `async`/`await` forms are the same as in JS. The differences concern annotations and built-in functions.

| JS / TS | CP3 |
| --- | --- |
| `async function f(): Promise<void>` | `async function f(): Promise<undefined>` - `void` is banned |
| `await sleep(ms)` | Same; `sleep` is a builtin, no import |
| `setTimeout` / `setInterval` / `clearTimeout` / `clearInterval` | Same names, builtins, no import |
| `Promise.all` / `race` / `resolve` / `reject`, `.then`, `.catch` | Same names and shape |
| `catch (e) { ... }` around an `await` | Same; a rejected await is handled by the catch block |

```ts
import console from "std/console";

async function one(): Promise<number> {
  await sleep(1);
  return 1;
}

const values = await Promise.all([one(), Promise.resolve(2)]);
console.log(values.join(",")); // 1,2
```

Common pitfalls:

- An async function runs synchronously until its first await, then suspends - same as JS. The process stays alive while the event loop still has pending timer work.
- An unhandled rejection terminates the process. Always attach `.catch` or `await` inside `try` for work that can fail.
- `finally` behaves as in JS.

**Next:** [Node APIs to std map](./03-node-to-cp3-map.md).
