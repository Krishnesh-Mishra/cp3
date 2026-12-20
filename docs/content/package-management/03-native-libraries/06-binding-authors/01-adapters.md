---
title: "Adapter headers"
---

## Definition

An **adapter** is a function between your package and the SDK. It can choose a particular overload, supply fixed arguments or express an ownership rule missing from a declaration. Keep the adapter in the package so that an SDK update leaves its source available for review.

## A complete adapter

Suppose a C library offers `int process(int value, int (*fn)(int))` in `sensor.h`. Its manual guarantees it invokes `fn` on the calling thread and finishes with it before returning. The implementation of `process` applies `fn` once. Save this adapter as `sensor_adapter.hpp`.

```cpp
#pragma once
#include "sensor.h"

/** @cp3 synchronous_callback */
inline int apply_reading(int value, int (*fn)(int)) {
    return process(value, fn);
}
```

```sh
cp3c native-install ./sensor_adapter.hpp --name sensor --include ./sdk/include --lib-dir ./sdk/lib --link sensor
```

```ts
import native "sensor" as sensor;

const factor: i32 = 7;
const reading = sensor.apply_reading(6, x => x * factor);
console.log(reading); // 42
```

The annotation applies to `apply_reading`. The SDK implementation still determines when the function pointer is used. Verify the guarantee each time you change the underlying operation. If the SDK keeps the pointer, use a [retained registration](../03-callbacks/02-manual-registrations.md).

## When an operation needs a different declaration

| SDK surface | Wrapper approach |
| --- | --- |
| Retained buffer without a compatible unregister function | Own the storage in native code until the library releases it, then expose the data through a supported interface. |
| Flexible array members with unsupported element types | Use the SDK's allocation and copy functions through an opaque handle. |
| Variadic arguments needing custom conversion | Provide a fixed function for the argument types your package uses. |
| An unsupported macro, global, template or C++ method | Expose the operation as a free function with supported parameter and result types. |

Document the wrapper's ownership, status, and thread rules in the package's public API. Consumers need the rules that affect how they use the package, such as when to close a connection or whether they can call an operation concurrently.

For a C-only header that cannot be included from C++, compile the adapter as C and expose its declarations through a public header. Follow the [compiled library example](../01-install-and-call/01-compiled-libraries.md) to create the archive and link it.

## Next step

[Header annotations](./02-annotations.md) — Find the rule for an output, a borrowed buffer or a callback.
