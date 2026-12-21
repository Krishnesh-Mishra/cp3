---
title: "Escape analysis and stack storage"
---

A value escapes when its identity or storage becomes observable outside the region in which it is created, for example through a return, an enclosing binding or a capture. Escape analysis identifies allocations whose uses remain local and whose construction and access patterns permit direct storage. For an eligible class instance, this removes its separately allocated object and owning-handle traffic.

## Proof procedure

The pass is `analyzeEscapeAllocations` in `src/codegen/src/support/core/escape_analysis.cpp`, run during code generation *after* semantic analysis resolves bindings and *before* any C++ is emitted. It does not reason about source names; it walks the checked AST and binds every use to a resolved binding identity (an unresolved binding disqualifies the candidate).

The analysis tracks, per binding:

- every read and write, and the statement frame it occurs in;
- member reads and writes (`obj.prop`, including writes to full field paths);
- index reads (`obj[i]`, `arr[i]`);
- calls — including method calls, which are classified by shape;
- whether the binding escapes a frame boundary (returned, stored longer-lived, captured, passed to an unknown caller).

The generator uses those facts to choose storage. The emitted code for a proven class candidate is a plain local plus a non-owning pointer:

```cpp
// proven candidate `new Cell(1)` in frame
auto stack_object_3 = Cell(1);
auto* const cell = &stack_object_3;
```

[Array representations](./06-array-representations.md) describes when an array can store its class instances directly.

## Recognized candidate shapes

The compiler admits local class and array allocation sites under the following conditions.

### Stack class objects

`const c = new C(...)` becomes a direct local when **all** of the following hold:

- `C` is a known user class with no base class and no field initializers;
- at most one constructor, and if one exists its body is only assignments of the form `this.<scalar field> = <pure expression>`;
- field accesses are statically known scalar fields (number, string, boolean, enum, native scalar, scalar literal types), or narrowly accepted getter forms that return a known scalar field;
- every use of the candidate stays in the defining frame and is a supported read/write pattern;
- nothing returns, exports, stores into outer state, passes to an unknown callee, or captures it in an escaping closure.

### Stack local arrays

`const a: T[] = []` with only supported uses stays on CP3's array ABI. The proof accepts `.length` in both type modes, including the native `usize` result.

## Disqualifying conditions

Every one of these keeps the ordinary `Ref<T>` path:

- a base class, a field initializer, or an unsupported constructor shape;
- a reference-valued or optional field used in a way the analysis does not understand;
- an unknown or effectful call on the object or its array;
- an alias the walk cannot trace through resolved bindings;
- a use from another frame, or a capture by a closure whose lifetime escapes;
- returning the object, exporting it, storing it into longer-lived state, or inserting it into an escaping collection;
- any member index/access pattern outside the structural analysis;
- any unresolved binding identity.

An unsupported use such as a foreign call can send the candidate back to shared storage.

## Verification procedure

1. Build or run with `--show-runtime` and read the generated module function.
2. A direct local appears as `auto stack_object_<n> = ...; auto* const name = &stack_object_<n>;`.
3. A value array appears as `Array<ElementStruct>` or `Array<Scalar>`. A borrowed parameter appears as `T&` in the callee's signature and a dereference at the call site.
4. A non-stack object in a clean unit appears as `makeLocalRef`/`LocalRef<…>`; in an ineligible unit, as `makeRef`/`Ref<…>`.
5. Add an escaping use such as a return or export to exercise the ordinary shared path.
6. Verify observable behavior first, using the relevant tests, then measure with sufficient repetitions to report variation. Use the generated spelling to verify which lowering the compiler selected.

Source: `src/codegen/src/support/core/escape_analysis.cpp` (`analyzeEscapeAllocations`) and `src/codegen/src/emit/decl/stmt.cpp`.
