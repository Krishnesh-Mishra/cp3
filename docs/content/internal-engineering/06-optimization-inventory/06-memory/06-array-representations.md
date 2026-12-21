---
title: "Array representations"
---

The storage representation determines allocation count, element size and traversal locality.

## Contiguous class values

A proven array that only receives freshly constructed, stack-safe class instances can store the values contiguously. Its indexed accesses may read scalar fields or call a non-virtual method with no parameters and a single return expression built from the object's scalar fields and literals. Detached methods, calls that can mutate or expose the receiver, and virtual dispatch retain the ordinary representation. The array still owns its backing storage.

A local `const entry = items[i]` can stay on the same value path when the class has only plain numeric, boolean, or enum fields and the binding is used only to read those fields. The compiler copies the value at the checked index into a local, so later pushes cannot invalidate it. Captures, writes, and any use that exposes object identity keep the shared representation.

An interface array can also store concrete values when every push constructs one of a small, known set of scalar-only implementations. This path requires every indexed use to call a verified read-only method. The generated union records the concrete class of each element and dispatches the original method after a bounds check.

When indexed accesses are field reads and the class has one plain numeric, boolean, or enum field, the array can store only that field. The constructor still runs for every pushed element. A later `items[i].value` reads the scalar at that index with the normal bounds behavior.

## Fixed-size local arrays on the stack

A proven fixed-size local array can use zero-allocation `std::array<E, N>` stack storage instead of a heap-backed array object, with the supported operations overloaded for that spelling; small-array inline capacity is budgeted by bytes rather than element count. The discipline is the same as for stack class objects — unproven shapes keep the ordinary array representation. On `template-format` this spelling halved the median, from 52 ms to 26 ms.

## Inline and private byte storage

Eligible numeric arrays keep a small inline capacity in the managed storage object and grow into a contiguous buffer when needed. The capacity uses a 64-byte budget with a four-element minimum.

A private `i64[]` or `f64[]` whose writes are proved integral and in 0–255 can use `Array<std::uint8_t>`. The whole-unit proof classifies initialization, pushes, plain indexed writes, reads and lengths. Constants, unsigned byte types, bounded counters and restricted interval arithmetic supply the value facts. Aliases, escapes, captures and unsupported methods retain the original representation. Stores narrow with checked conversion and reads widen to the source type.

Source: `src/codegen/src/support/core/narrow_arrays.cpp` (`analyzeNarrowU8Arrays`), `escape_analysis.cpp`, `src/language/typed-arrays/codegen_methods.cpp` and `src/runtime/include/cp3/core/array_storage.hpp`.
