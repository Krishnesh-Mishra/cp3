---
title: "Variable argument lists"
---

## Arguments after an ellipsis

An **ellipsis**, written `...`, lets a C function accept additional arguments after its fixed parameters. In a formatter, the format string determines the number and types of those arguments.

```c
int format(char *dst, size_t capacity, const char *pattern, ...);
```

```ts
const output = Buffer.alloc(24);
const quantity: i32 = 7;
const price: f32 = 1.5;
const count = sdk.format(output, "%d %s %.1f", quantity, "Ada", price);
console.log(output.subarray(0, 9).toString()); // 7 Ada 1.5
```

The [buffer](../02-native-data/01-text-and-bytes/03-buffers.md) supplies both the destination and its capacity. In the remaining arguments, `%d` expects an integer, `%s` a C string and `%.1f` a floating-point number with one decimal place in the output. The C calling convention promotes `f32` to `double` and narrow integers such as `i8` to `int` for these extra arguments.

This example uses the known length of the formatted text. For variable input, check the formatter's error and truncation rules before using the count. The binding checks which values can pass through `...`. A format string that requests a different type or more arguments than you supplied can still make C read invalid data.

## Typed argument lists

Some SDK functions accept a `void **` argument list. The SDK's documentation tells you the order and exact type of each entry. For example, suppose `check_args` reads an `int` followed by a `float`.

```c
int check_args(void **args);
```

Enable the conversion when installing the binding. Use the exact function and parameter names from the header.

```sh
cp3c native-install ./sdk/include/demo.h --name demo --lib-dir ./sdk/lib --link demo --pointer-args check_args:args
```

Pass the list directly in the call. Use typed CP3 values for scalar arguments, and match the order in the SDK's example. Supported imported enum and handle values can also be entries.

```ts
import native "demo" as sdk;

const count: i32 = 128;
const scale: f32 = 0.5;
const status = sdk.check_args([count, scale]);
```

Use `null` for an absent list if the SDK accepts it. Use this option for an argument list that the SDK uses only during the call. Changes to those argument values in native code do not update the original CP3 variables. CP3 checks the kinds of values it can pass, and the SDK contract still determines which kinds and how many values a particular call requires.

A writable `void **` can also receive [a newly created handle](../02-native-data/04-handles/02-status-and-outputs.md). Read the function's documentation to determine which use applies before choosing an installation option.

## Next step

[Data and resources](../02-native-data/index.md) — Pass text, arrays and records, then manage the resources a call returns.
