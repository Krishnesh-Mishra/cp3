---
title: Check a native status code
---

C APIs often name a group of related status codes with an enum. An enum value can tell you why an operation failed.

```c
enum DeviceStatus { DeviceSuccess = 0, DeviceFailure = 1 };
int device_status_code(const enum DeviceStatus *status);
```

```ts
const allocation = sdk.device_allocate(0);
if (allocation.status === sdk.DeviceFailure) {
    console.log(sdk.device_status_code(allocation.status));
}
```

The status is a value of the SDK's enum type. The example compares it with a named constant and passes it to another SDK function. The more explicit spelling `sdk.DeviceStatus.DeviceFailure` selects the same member.

## Avoid ambiguous names

Use the qualified spelling when several enums export the same constant or another declaration has that name. Look at the enum's original C declaration in hover to see which values belong to it.

Check every status before using any accompanying output. Never infer that a nonzero value indicates failure simply because a different library used that convention. Some APIs use positive results for counts, warnings or commands to repeat a step.
