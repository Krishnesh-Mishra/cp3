---
title: Choose a callback lifetime
---

A callback is a function you give to another function. In a native binding, the important question is when the library finishes calling it.

```c
int apply(int value, int (*operation)(int));
void register_handler(void (*handler)(int));
void unregister_handler(void);
```

Both functions accept a function pointer. The first name suggests an immediate calculation. The second suggests a subscription. Neither declaration says when the library discards the pointer.

## Read the API contract

Find the SDK documentation for the function and check three details.

1. Can the SDK call the function after the registering call returns?
2. Which thread calls it, and does C need an immediate answer?
3. Which operation stops all future calls and waits for any call in progress?

Use [a synchronous callback](./13-synchronous-callbacks.md) when the function finishes on the calling thread. For a known registration pair, a package author can [describe the relationship](./14-callback-pairs.md). When the binding has no lifetime information, [keep the registration](./15-manual-registration.md) and release it after the last possible call. A callback that arrives from a C thread also needs a [delivery policy](./17-thread-callbacks.md).

## Where the relationship comes from

The installer reads declarations and supported `@cp3` annotations in the header. For an existing SDK, the author of a CP3 package can use a small adapter header to record the rules from the SDK manual. CP3 cannot observe private assignments to a callback pointer inside an already compiled library. Matching names such as `start` and `stop` alone provide no guarantee.

If the SDK never specifies when it stops using a callback, obtain that contract before you release the registration. A wrapper may need to own the callback until the SDK shuts down.
