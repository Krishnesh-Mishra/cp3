---
title: Numbers, text, and conversions
---

`parseTo<T>(value)` performs checked conversions between native scalars. Pass a string to parse its entire contents. Invalid text throws `SyntaxError`. An out-of-range or inexact integer conversion throws `RangeError`. A literal that fails conversion can be reported at compile time.

```ts
const port: u16 = parseTo<u16>("8080");
const price: f64 = parseTo<f64>("12.50");
const text: string = parseTo<string>(port);
```

`String(value)` converts a value to text. `Boolean(value)` applies truthiness. For checked parsing of the text `"true"` or `"false"`, use `parseTo<bool>(text)`.

`isNaN(value: f64): bool` identifies the floating-point `NaN` value. `isFinite(value: f64): bool` identifies finite values. `NaN` and `Infinity` are predefined `f64` constants.

On an `f64`, use `.toFixed()`, `.toPrecision()`, `.toExponential()`, `.toString()`, or `.toLocaleString()` for formatting. `atob(text)` decodes base64 to byte text and `btoa(text)` encodes byte text as base64.

See [Numeric rules](../07-native-types/03-numeric-rules.md) and [Numeric types in every CP3 project](../07-native-types/01-project-type-system.md).
