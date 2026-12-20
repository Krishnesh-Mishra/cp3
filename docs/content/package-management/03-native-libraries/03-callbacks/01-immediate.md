---
title: "Immediate callbacks"
---

## A call in order

Read the implementation of `apply` below. The expression `fn(value)` is the point where control returns to your CP3 function.

```c
/** @cp3 synchronous_callback */
int apply(int value, int (*fn)(int)) {
    return fn(value);
}
```

```ts
const factor: i32 = 7;
const input: i32 = 6;
const answer = sdk.apply(input, (x: i32): i32 => x * factor);
console.log(answer); // 42
```

1. CP3 supplies the number 6 and the callback to `apply`.
2. C invokes `fn(6)` on that same thread.
3. The callback multiplies its input by the captured `factor` and returns 42.
4. `apply` returns 42 to CP3. The library has finished using the callback, so there is no registration to release.

## What the annotation promises

Every invocation must occur on the calling thread before the outer function returns. The library must then discard the pointer. If either condition is uncertain, leave this annotation off and read [manual registrations](./02-manual-registrations.md).

The argument count, argument types and result must match the function pointer. Supported inputs include scalars, strings, handles and numeric pointers. The callback can return a supported scalar, a handle or `void`. A borrowed pointer received by the callback may expire on return. Copy any values needed later while the pointer is valid.

The limit is 32 active immediate callbacks of the same signature per thread, including nested calls. A function accepting two such callbacks occupies two places during that call.

## When the callback throws

A thrown CP3 error reaches the caller after C returns. The library may run further statements before the `catch` block executes. If C requires a particular value to stop processing, return the documented value from the callback.

## Next step

[Manual registrations](./02-manual-registrations.md) — Save the original result and release the callback after the last invocation.
