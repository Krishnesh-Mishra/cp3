---
title: "Manual registrations"
---

## Registering a function

In this SDK, `register_transform` saves a function, returns the number 17 and leaves the function available for later calls. `trigger_transform` invokes it on the calling thread. `unregister_transform` removes it and waits for any invocation in progress.

```c
typedef int (*Transform)(int);
int register_transform(Transform transform);
int trigger_transform(int input);
void unregister_transform(void);
```

```ts
const factor: i32 = 7;
const callback = sdk.register_transform(x => x * factor);
try {
    console.log(callback.result); // 17
    console.log(sdk.trigger_transform(6)); // 42
} finally {
    sdk.unregister_transform();
    callback.release();
}
```

The result of `sdk.register_transform` is a **registration**. Its `result` property holds the integer returned by C. A function returning `void` has no result field. The registration keeps the callback and its captured `factor` available after the registering call finishes.

## Why cleanup has two steps

1. `sdk.unregister_transform()` stops the SDK from using the callback. The SDK defines this operation and may require an identifier or another argument.
2. `callback.release()` releases the registration on the CP3 thread that created it. C must have finished with every copy of the function pointer by then.

Calling `release()` too early can leave C with an invalid pointer. A repeated `release()` on the same registration is harmless. The SDK's own unregister operation follows its own rules. A listener error may reach your code during `release()` after the registration has been detached.

## When registration fails

Check the library's documented failure value in `callback.result`. If failure guarantees the library saved no pointer, release the registration immediately. Otherwise, complete the SDK's recovery procedure first. If an unregister operation can fail, keep the registration available until you know that no calls are outstanding.

## Many listeners

Up to 128 retained CP3 callbacks of the same C signature can be active at once. Releasing a registration makes its places available again. An application with many listeners can register a single SDK callback and deliver each event to a collection of CP3 listeners.

## Next step

[Registration and release pairs](./03-paired-operations.md) — Describe an SDK operation that stops a whole group of listeners.
