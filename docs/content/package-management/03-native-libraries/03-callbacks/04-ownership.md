---
title: "Transferring ownership"
---

## A listener returned to the caller

The [transform example](./02-manual-registrations.md) uses a single function to register and release a listener. A package may want a separate function for starting a listener.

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

## A discarded registration

For the same unannotated declaration, the following call discards the value needed for cleanup.

```ts
sdk.register_transform((x: i32): i32 => x); // Compile-time error
```

Save the result in a variable and place the release after unregister, as in `listen` and its caller above. If the SDK provides a group release operation with the required guarantees, the binding author can also [pair the two calls](./03-paired-operations.md).

## Next step

[Events from native threads](./05-native-threads.md) — Receive notifications on the registering CP3 event loop.
