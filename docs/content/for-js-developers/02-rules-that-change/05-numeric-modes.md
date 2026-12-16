---
title: Numeric types
---

JavaScript uses a double for ordinary numbers. In CP3, integer literals infer native integer types and fractional literals use `f64`. Use `f64` when a calculation needs fractional values, and use integer types when values must remain exact.

```ts
const count = 5;            // i32
const total: f64 = 5;
const average = total / 2;  // 2.5
const ids: u64[] = [9007199254740993];
const size = ids.length;    // usize
```

Integer division truncates toward zero, and integer overflow raises an error. Packages preserve the declared width of exported values, so a `u64` identifier remains exact across imports.

Use `parseTo<i64>(text)` or `parseTo<f64>(text)` for checked parsing. The entire input is parsed. Invalid syntax and out-of-range values raise errors.

See [Native Fixed-Width Types](/language/04-numbers/02-native-fixed-width-types/) and [Numeric rules](/language/04-numbers/03-numeric-rules/).

Continue to [Data, errors, and finding APIs](../03-data-errors-and-apis/index.md).
