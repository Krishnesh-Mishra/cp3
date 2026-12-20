---
title: "Status codes and global variables"
---

## Reading a status code

A **status code** describes the outcome of an operation. An **enumeration**, or `enum`, gives names to related values. In this example the SDK returns the type `DeviceStatus`.

```c
enum DeviceStatus { DeviceSuccess = 0, DeviceFailure = 1 };
enum DeviceStatus device_start(void);
int device_status_code(const enum DeviceStatus *status);
```

```ts
const status = sdk.device_start();
if (status === sdk.DeviceStatus.DeviceFailure) {
  console.log(sdk.device_status_code(status));
}
```

`DeviceStatus` names the type. `DeviceFailure` names one value of that type. If the name is unique, you can also write `sdk.DeviceFailure`. Use the qualified spelling when two declarations would give the same name different meanings.

Check the library's definition of success. Some libraries return zero on success. Others return a count or use a positive code to request another operation. When a function also creates a resource, [check the status before using the handle](../02-native-data/04-handles/02-status-and-outputs.md).

## Changing a library setting

A C **global variable** is a value stored by the library and accessible to callers. In this header the program can change the diagnostic level and read a published limit.

```c
extern int debug_level;
extern const int published_limit;
int read_debug(void);
```

```ts
const previous = sdk.debugLevel;
try {
  sdk.debugLevel = 2;
  console.log(sdk.read_debug());  // 2
  console.log(sdk.publishedLimit);
} finally {
  sdk.debugLevel = previous;
}
```

The binding exposes these globals as properties. Reading `previous` saves one integer. Assigning to `sdk.debugLevel` changes the setting seen by the library and any other users of that variable. Assigning to `sdk.publishedLimit` is a compile-time error because the C declaration contains `const`. Check the library's threading rules before changing a shared setting.

## Next step

[Macros and constants](./05-macros.md) — Call expression macros and follow function aliases.
