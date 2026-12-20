---
title: "Completion with io.fromCallback"
---

## Definition

`io.fromCallback<T>` produces a promise for one result. The **executor** is the function you supply to start the work. It receives two functions, `resolve` for success and `reject` for failure.

```ts
import io from "std/io";

const value: i32 = await io.fromCallback<i32>((resolve, reject) => {
  setTimeout((): undefined => {
    resolve(42);
    return undefined;
  }, 10);
});
console.log(value); // 42
```

The executor runs once on the calling thread. In this example the timer supplies the value later. The first successful attempt to complete the promise determines its outcome. A later callback cannot change it. If the executor throws before completion, the promise rejects.

## Waiting for a native notification

Suppose an SDK lets one listener wait for a measurement. A negative measurement indicates failure. The binding author has verified that `stop_measurement` stops the operation and waits for any current callback before returning.

```c
/** @cp3 retain_callback measurement */
void start_measurement(void (*notify)(int value));
/** @cp3 release_callback measurement */
void stop_measurement(void);
```

```ts
import io from "std/io";
import native "meter" as sdk;

try {
  const value: i32 = await io.fromCallback<i32>((resolve, reject) => {
    sdk.start_measurement((reading: i32): undefined => {
      if (reading < 0) reject("Measurement failed");
      else resolve(reading);
      return undefined;
    });
  }, { timeout: 5000 });
  console.log(value);
} finally {
  sdk.stop_measurement();
}
```

Here the SDK allows `stop_measurement` even if startup failed. The [paired operations](../03-callbacks/03-paired-operations.md) let CP3 release the listener when the stop call returns. For a library with a separate cancel operation, consider using `onTimeout` and `onAbort` to request cancellation. Keep the registration until the SDK guarantees that it has finished.

## Which thread delivers the callback?

A retained listener receiving a supported notification from a foreign thread runs on the [registering CP3 loop](../03-callbacks/05-native-threads.md). The handler can then resolve or reject the promise. A [queued subscription](../03-callbacks/06-queued-subscriptions.md) requires the application to call `dispatch()` on that loop. Wrapping it in `fromCallback` alone leaves those events queued. If you control the queue, schedule dispatch while the subscription is open and call `close()` when finished.

## Ending the wait

A pre-aborted `signal` prevents the executor from running. Otherwise the first completion, failure, timeout or abort ends the wait. Late calls to `resolve` or `reject` are ignored. This rule protects the promise. Safety of the native callback still depends on its registration and release rules.

## Next step

[Status checks with io.waitUntil](./04-wait-until.md) — Poll for completion with a fixed or increasing interval.
