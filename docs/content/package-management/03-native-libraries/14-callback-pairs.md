---
title: Describe a registration and its release
---

A binding author can link two C declarations with the same group name when one call ends all registrations in that group.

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

If registration returns a status or each listener needs its own key, use [manual registration](./15-manual-registration.md). A key-specific removal cannot safely release a whole group.
