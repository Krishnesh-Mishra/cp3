---
title: Receive events from C threads
---

A library may create a native thread and call a saved listener from that thread.

```c
void watch_text(void (*notify)(const char *));
int post_text(void);
void unwatch_text(void);
```

```ts
const listener = sdk.watch_text((text: string) => {
    console.log(text);
});
sdk.post_text();
await sleep(20);
sdk.unwatch_text();
listener.release();
```

In this example SDK, `post_text` starts a thread and joins it before returning. The pause lets the event loop process messages. A real application should use its completion signal to decide when to stop. A timer cannot prove that the library has finished.

## Where the function runs

A retained listener called on its registering thread runs immediately. For a foreign thread, a `void` callback with supported scalar or read-only C string arguments can post an event to the registering CP3 loop. Text is copied before C resumes. The CP3 loop delivers events one at a time. Independent producers can race to post the next event.

Allow the loop to run before releasing a listener whose pending events you want to receive. Release detaches the handler, so later delivery can discard pending work. For explicit draining, use [a queued subscription](./18-queued-subscriptions.md).

A callback that must return a value to another thread needs a native adapter. Blocking that thread until the CP3 loop replies can deadlock when the CP3 thread is waiting for C to return. The same restriction applies to temporary pointers that expire before the loop can read them.
