---
title: Decimal String
---

# Decimal String

A `DecimalString` is a string that carries all the digits of a native integer
into a TypeScript package. CP3 uses it for `i64`, `u64`, `isize`, `usize`,
`i128`, and `u128`. TypeScript's `number` cannot represent every value of those
types. A negative integer keeps its minus sign.

The editor shows the original width, for example `DecimalString (i128)`.
In source code the value has type `string`. You can compare it with text, send
it to another service, or pass it back to a native package without losing digits.

```ts
import { nextId, findById } from "id-store";

const id = nextId();                 // DecimalString (i128)
const text: string = id;
findById(text);                      // native i128 parameter, checked at the boundary
const approximate = parseInt(id, 10); // deliberately allows precision loss
```

Passing decimal text to an integer parameter checks the syntax and the range
of the native type. Invalid text throws `SyntaxError`. A value outside that
type's range throws `RangeError`. To preserve an ID exactly, keep it as text
until it returns to a native integer parameter.

Native C and C++ bindings use their mapped fixed-width types directly in a
native package. For example, a C++ `long long` is `i64` and an `unsigned long
long` is `u64`. If that package exports a value with either declared type to
a TypeScript package, the TypeScript side receives a `DecimalString`.

See [package boundary conversions](../../cli-and-compiler/07-native-interop.md#package-boundary-conversions)
for the full table.
