---
title: "Functions supplied by C"
---

## Receiving a function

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
const registered = registration.result;
sdk.unregister_transform();
registration.release();
```

The CP3 function captures a value. Without an explicit lifetime contract the result now includes a registration. The [manual release guide](./02-manual-registrations.md) explains the order of cleanup. Passing an arrow that calls a C function also creates a CP3 callback.

## Functions stored in a record

```c
struct Operations {
    Transform increment;
};
const struct Operations *get_operations(void);
```

```ts
const operations = sdk.get_operations();
console.log(operations.increment(10)); // 11
```

A function-pointer field is read-only in CP3. Calling a null function pointer throws. Keep any resource that owns the table available for as long as you use its functions. Supported signatures can take scalars, enums, strings and native pointers, and return those kinds of values or `void`.

## A function as a callback argument

```c
/** @cp3 synchronous_callback */
int visit(int (*handler)(Transform operation, int input));
typedef int (*Apply)(Transform operation, int input);
Apply get_apply(void);
```

```ts
const value = sdk.visit((operation, input) => operation(input));
const apply = sdk.get_apply();
const result = apply(sdk.get_transform(), 6);
```

In the first call C supplies a native function to the CP3 callback. Invoke it while it remains valid. In the second call the returned function itself expects a compatible native function pointer. Pass the SDK's function directly. A CP3 arrow that forwards to the function is a closure and cannot serve as that argument.

## A callback that returns text or a pointer

```c
typedef const char *(*NameProvider)(int id);
NameProvider default_provider(void);
void use_provider(NameProvider provider);
```

```ts
sdk.use_provider(sdk.default_provider());
```

The SDK may keep the returned address after the callback finishes. For a callback parameter that returns native text or a pointer, pass a matching function supplied by C, or `null` when the API permits it. A CP3 closure cannot establish the lifetime C requires for that result. An adapter can provide a function with storage managed according to the SDK contract.

## Next step

[Asynchronous native I/O](../04-async-native-io/index.md) — Wait for sockets, callbacks and status changes or run work on another thread.
