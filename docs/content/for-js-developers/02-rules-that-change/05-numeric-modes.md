---
title: "Numeric modes"
---
`package.json` chooses the numeric vocabulary for the whole package. A ported JS project should stay on the default.

| | `"typeSystem": "typescript"` (default) | `"typeSystem": "native"` |
| --- | --- | --- |
| Numbers | `number` - one 64-bit float | Fixed widths: `i8`…`i128`, `u8`…`u128`, `f32`, `f64`, `usize`/`isize` |
| Flag | `boolean` | `bool` |
| JS globals | `parseInt`, `parseFloat`, `isNaN`, `isFinite` available | `parseInt`/`parseFloat` not declared; use `parseTo<T>` |
| Mixed widths | Not applicable | No implicit numeric conversions; convert explicitly |

- Only `"typescript"` and `"native"` are accepted in `package.json`; the old `"rust"` / `"cpp"` values are hard errors with migration text.
- An imported package keeps its own mode. When a native package returns a wide integer (more than 32 bits) to a typescript caller, the caller receives the exact digits as a `DecimalString` (a string that preserves every digit). Keep it as text, or call `parseInt(value)` when a rounded `number` is acceptable.
- `import native "..."` (binding a C library) requires a native-mode package; it is rejected in a typescript package.

See [Project type system](/language/07-native-types/01-project-type-system/) and [Numeric rules](/language/07-native-types/03-numeric-rules/).

**Recap:** port in `"typescript"` mode unless fixed-width integers or native bindings are required. **Next:** [Data, errors, and finding APIs](../03-data-errors-and-apis/index.md).
