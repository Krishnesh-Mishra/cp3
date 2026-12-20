---
title: "Registration and release pairs"
---

## Establishing the relationship

Suppose the SDK manual states that `on_audit` saves an event handler and `stop_audit` stops **all** audit callbacks. Both calls return `void`. A binding author can record this relationship once in the header.

```c
/** @cp3 retain_callback audit */
void on_audit(void (*handler)(int));
/** @cp3 release_callback audit */
void stop_audit(void);
void audit(int value);
```

```ts
const prefix = "audit";
sdk.on_audit((n: i32) => { console.log(prefix, n); });
try {
    sdk.audit(23);
} finally {
    sdk.stop_audit();
}
```

The first call keeps the captured prefix alive. After `stop_audit()` returns, CP3 releases the callbacks held for `audit` in this binding on the registering thread. The caller still decides when to stop the SDK.

## Verify the relationship

Use one non-overloaded registration and one non-overloaded release function per group. Both return `void`. The release takes no arguments. Use the same identifier in both annotations and install a header that exposes both declarations. Check the installer's rejection report if either name is missing.

The SDK must guarantee that release prevents future calls and waits for every active invocation to finish. Each registration stays live until that release, even when C silently replaces its current listener. Stop the previous registration before starting a replacement when the SDK supports that sequence.

If registration returns a status or each listener needs its own key, use [manual registration](./02-manual-registrations.md). A key-specific removal cannot safely release a whole group.

## Choosing the group name

`audit` in the two comments is an identifier chosen by the binding author. A separate group, for example `warnings`, needs its own corresponding release operation. Keep the same group name on both declarations and install the header again after editing it.

## Where the information comes from

A library can copy a function pointer into several internal variables. CP3 cannot observe assignments to those variables inside a compiled library. Names such as `register` and `unregister` alone give no assurance that the last copy was removed. Use the SDK's documented behavior or verify its source. If neither establishes a safe endpoint, an adapter may need to own the listener until the SDK shuts down.

## Next step

[Transferring ownership](./04-ownership.md) — Return a registration from one function and clean up in another.
