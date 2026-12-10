---
title: "Rules that change"
---
## Know which rules change

| If your JavaScript uses | Write this in CP3 |
| --- | --- |
| `if (count)` or `if (left - right)` | Write the boolean test explicitly, such as `if (count > 0)` or `if (left > right)`. |
| `values.sort((a, b) => a - b)` | Use `values.sort((a, b) => a < b)`. Both `sort` and `parallelSort` are stable and mutate the array. Use `toSorted` for a copy. |
| `JSON.parse(text)` | Use `JSON.parse<Model>(text)` with `std/json`. The parser checks the shape at runtime. |
| `any` or arbitrary object keys | Declare a shape, use a union where appropriate, or use `Map<string, Value>` from `std/collections` for dynamic keys. |
| `function f(): void` | Use `undefined` for an explicit no-result annotation. |
| `text.length` to count characters | Length measures UTF-8 bytes. Iterate with `for (const ch of text)` for code points. |
| `text[i]` to get a character | Use `text.charAt(i)` for a code point. Indexing returns a UTF-8 byte. |
| `require(...)` or Node globals | Use ES-style imports. For example, import `console` from `std/console`. |

A `const` binding can still reference a mutable array or object. Array assignment shares that object, so the example calls `slice()` before sorting. Use `parallelSort` for large arrays and a direct numeric or string comparison. Small arrays and general comparators use the serial path. See [arrays](../language/04-values-and-objects/04-arrays.md), [strings](../language/04-values-and-objects/05-strings.md), and [conditions and loops](../language/03-control-flow/01-conditions-and-loops/index.md).

## Choose a numeric mode

Start with the default `"typeSystem": "typescript"` if you are porting JavaScript. `number` is a 64-bit float and `boolean` is the logical type. Choose `"typeSystem": "native"` in `package.json` when you need fixed-width integers, distinct `f32` and `f64` values, or direct native imports. Native code uses `bool`. Use explicit conversions where widths differ. `cp3 init project --yes --type-system native` selects this mode at scaffolding time.

An imported CP3 package keeps its own type mode. When a native package returns an exact wide integer such as `i128` or `u64` to a TypeScript caller, the caller receives a [DecimalString](../language/07-native-types/05-decimal-string.md). Keep the value as text to preserve every digit or pass the text back to the native integer parameter. Use `parseInt(value, 10)` when a rounded `number` is acceptable. Out-of-range or malformed text fails at the package boundary. Direct `import native` belongs in a native-mode package. C++ `long long` maps to `i64` there.

See [project type settings](../language/07-native-types/01-project-type-system.md), [numeric rules](../language/07-native-types/03-numeric-rules.md), and [native interop](../cli-and-compiler/07-native-interop.md).
