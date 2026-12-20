---
title: Keep and release a callback
---

When a C function accepts a CP3 callback and the binding has no lifetime annotation, save the returned registration.

```c
typedef int (*Transform)(int);
int register_transform(Transform transform);
int trigger_transform(int input);
void unregister_transform(void);
```

```ts
const factor: i32 = 7;
const callback = sdk.register_transform(x => x * factor);
console.log(callback.result);
try {
    console.log(sdk.trigger_transform(6));
} finally {
    sdk.unregister_transform();
    callback.release();
}
```

Here `callback.result` holds the integer returned by C. A `void` registration has no result field. The SDK in this example guarantees that `unregister_transform` stops all calls before returning.

## Why there are two calls

First tell the SDK to stop using the callback. Then call `.release()` on the CP3 registration. Calling it too early leaves C with an invalid function pointer. Calling it twice on the same registration is harmless, but a second SDK unregister operation follows that SDK's rules.

If registration fails, check whether the SDK still kept a reference. Release immediately only when the failure guarantees that it kept none. If unregister fails to stop active callbacks, preserve the registration and follow the SDK's recovery procedure.

A listener error can be reported by `.release()` after the registration has been detached. Call release on the CP3 thread that created the registration.

Up to 128 retained CP3 callbacks with the same C signature can be active at once. Releasing a registration makes its slots available again. For large numbers of listeners, consider one SDK registration that dispatches events to a collection of CP3 listeners.
