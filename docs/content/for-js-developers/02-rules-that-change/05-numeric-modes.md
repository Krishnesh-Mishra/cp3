---
title: Numeric types
---

JavaScript uses a double for ordinary numbers. In CP3, use `f64` for those calculations and `bool` for logical values.

```ts
const count = 5;            // i32
const total: f64 = 5;
const average = total / 2;  // 2.5
const ids: u64[] = [9007199254740993];
const size = ids.length;    // usize
```

Integer division truncates toward zero. Arithmetic overflow raises an error. An import preserves the declared width, so a package can return an exact `u64` identifier.

Use `parseTo<i64>(text)` or `parseTo<f64>(text)` for checked conversion. Handle invalid syntax and out-of-range values explicitly. A parser that previously accepted a numeric prefix may need separate input validation.

See the [migration guide](/language/07-native-types/01-project-type-system/) and [numeric rules](/language/07-native-types/03-numeric-rules/).

Continue to [Data, errors, and finding APIs](../03-data-errors-and-apis/index.md).
