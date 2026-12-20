---
title: Transfer callback ownership
---

An application may start listening in one function and stop in another. Return the registration to make the caller responsible for cleanup.

```ts
function listen(factor: i32) {
    const callback = sdk.register_transform(x => x * factor);
    return callback;
}

const listener = listen(7);
try {
    console.log(sdk.trigger_transform(6));
} finally {
    sdk.unregister_transform();
    listener.release();
}
```

`listener` refers to the same registration created by `listen`. An alias such as `const active = listener` also refers to the same registration. Releasing either alias releases the callback for both.

## Read a lifetime diagnostic

The compiler checks for a discarded registration and for a local registration that reaches the end of its block without a visible release or transfer. A return before cleanup can trigger this diagnostic. A `finally` block can place cleanup on both the success and error paths.

A field or container can keep a registration beyond the current function. A component that takes ownership must arrange cleanup when it stops. The compiler cannot prove when another component or a C library is finished with every alias. Keep the cleanup call close to the SDK operation that makes it safe.

When C stores a callback in several locations, clearing only one location is insufficient. Release after the last location has been cleared and all in-flight calls have finished.
