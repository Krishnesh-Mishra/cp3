---
title: "Native call lowering"
---

Native binding calls can introduce temporary strings, arrays or pointer tables even when the foreign signature needs only a contiguous range.

## Static and borrowed arguments

A matching C character-pointer parameter receiving a UTF-8 string literal can point directly at the emitted static literal. Compatible native array views and typed storage can pass their existing data pointers through admitted adapters. Element representation and mutability determine the selected path.

## Small pointer tables

A string or handle array literal with at most 32 elements and no holes or spreads can build its C pointer table in stack storage. Nonliteral elements evaluate once in source order and their values remain alive through the call. Other shapes use the ordinary table path. Native pointer-view tables have their own adapter and length checks.

Source: `src/codegen/src/emit/call/native_call.cpp` (`NativeParamKind::CStr`, `StringArray`, `HandleArray`).
