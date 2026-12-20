---
title: Pass a function supplied by C
---

An SDK can return a function to call later. Some APIs let you pass that function back as a callback.

```c
typedef int (*Transform)(int);
Transform get_transform(void);
int register_transform(Transform transform);
void unregister_transform(void);
```

```ts
const transform = sdk.get_transform();
const answer = transform(6);
const status = sdk.register_transform(transform);
sdk.unregister_transform();
```

Here `transform` comes from C. Passing that compatible function pointer back to C leaves its lifetime with the SDK. The registering call returns its usual C status. The same applies when you pass `null` to a callback parameter whose documented protocol accepts it.

## Pass a CP3 function instead

```ts
const factor: i32 = 7;
const registration = sdk.register_transform(x => x * factor);
const status = registration.result;
sdk.unregister_transform();
registration.release();
```

The CP3 function captures a value. Without an explicit lifetime contract the result now includes a registration. The [manual release guide](./15-manual-registration.md) explains the order of cleanup. Passing an arrow that calls a C function also creates a CP3 callback.
