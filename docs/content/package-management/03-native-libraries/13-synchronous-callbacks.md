---
title: Call a function with an immediate callback
---

Use this pattern for a predicate, a comparison, or another operation C finishes during the current call.

```c
/** @cp3 synchronous_callback */
int apply(int value, int (*fn)(int));
```

```ts
const factor: i32 = 7;
const input: i32 = 6;
const answer = sdk.apply(input, x => x * factor);
```

The callback captures `factor`. If C calls it with 6, the callback returns 42. The value of `answer` is the return value of `apply`. You do not need to save or release the callback.

## What the annotation promises

Every invocation must happen on the thread that called `apply`, before `apply` returns. C must discard the function pointer by then. If either rule is uncertain, leave the declaration unannotated.

The parameter types, parameter count and result must match the C signature. When you need to state them explicitly, write `(x: i32): i32 => x * factor`. A pointer received by the callback may be valid only until the callback returns. Copy any data you must keep.

A thrown CP3 error is reported after C returns. C may have completed other work before the error reaches your `catch` block. Use an ordinary return code when C needs a specific failure value.
