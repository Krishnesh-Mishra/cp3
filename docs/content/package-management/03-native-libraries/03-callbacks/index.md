---
title: "Callbacks"
---

## Definition

A **callback** is a function passed to another function. Consider a calculation that lets its caller choose how to transform a number.

```c
/** @cp3 synchronous_callback */
int apply(int value, int (*operation)(int));
```

```ts
const factor: i32 = 7;
const result = sdk.apply(6, x => x * factor);
console.log(result); // 42
```

In C, `int (*operation)(int)` declares a **function pointer**. Read it from the name outwards. `operation` identifies a function, the parentheses on the right give its single integer input, and the first `int` gives its result type. In CP3 the arrow receives that integer as `x`. If `apply` calls the function once and returns its result, `result` is 42.

## How long can C call the function?

The arrow refers to `factor`. CP3 needs to keep both the function and that captured value available for every invocation. In the example, `@cp3 synchronous_callback` states that the library finishes all invocations on the calling thread before returning.

A library may also store a function to call when an event arrives. Its header can use the same function pointer declaration. To choose how to register and remove a listener, answer three questions from the library manual.

1. Can the SDK call the listener after registration returns?
2. Which thread invokes it, and does the library need an immediate result?
3. Which operation prevents future calls and waits for calls already in progress?

For an imported CP3 listener with no lifetime annotation, save the registration and release it when the library has finished. A package author who knows the relationship between two functions can record it in an adapter header. A listener supplied by C itself remains under the SDK's control.

## Contents of this section

1. [Immediate callbacks](./01-immediate.md) — Return a value during the original call and handle errors.
2. [Manual registrations](./02-manual-registrations.md) — Save the original result and release the callback after the last invocation.
3. [Registration and release pairs](./03-paired-operations.md) — Describe an SDK operation that stops a whole group of listeners.
4. [Transferring ownership](./04-ownership.md) — Return a registration from one function and clean up in another.
5. [Events from native threads](./05-native-threads.md) — Receive notifications on the registering CP3 event loop.
6. [Queued subscriptions](./06-queued-subscriptions.md) — Deliver a batch on demand and close the subscription.
7. [Functions supplied by C](./07-sdk-functions.md) — Call a function pointer from the SDK or pass it back unchanged.
