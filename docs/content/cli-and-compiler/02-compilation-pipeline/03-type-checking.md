---
title: "Step 3: Type-checking"
---
**Input:** the module graph. **Output:** approval, or diagnostics with `CP3xxxx` codes. **Inspected by:** `cp3c check`, which stops here (plus an internal pass of step 4 without file output).

## Definition of type-checking

A **type** specifies the kind of value a variable holds: a number, a piece of text, a list of numbers, or a result value. Type-checking, the **semantic analysis** stage, verifies that every type declaration can be satisfied: values flow only to compatible locations, functions receive arguments of acceptable types, names resolve, and the language rules, including cycle safety, hold.

No values exist at this stage; nothing has executed. Type-checking examines declared intentions only.

```ts
const count: number = "three";  // type error: text where a number was promised
```

## The two project modes

Each package compiles in the mode its own `package.json` declares:

- `"typescript"` (default): `number`, `string`, `boolean`, and the familiar TypeScript-style object world.
- `"native"`: fixed-width numeric types — `i32`, `u64`, `f64`, and friends — with **no implicit numeric conversions**. Mixing widths is an error naming both types; convert explicitly.

The mode changes checking and the numeric vocabulary, never the destination: output is always C++. Values crossing a package boundary convert by a fixed table (see [Native interop](../07-native-interop.md)). Old spellings (`"cpp"`, `"rust"`) and the removed `strictNumericCasts` field are hard errors at load time; the error message states the replacement.

Note the boundary of responsibility: the flag `--type-system` on `cp3c init` writes this field, but with the older three-word vocabulary. The mismatch is documented in [Init](../01-cli-commands/05-init.md); the field rules are given in [Manifest fields](../09-project-settings-and-cache/01-manifest-fields.md).

## Failure modes

Most `CP3xxxx` diagnostics originate at this stage: type mismatches, unknown names, arity errors (wrong argument count), constraint violations on generics, unsafe reference cycles, and uses of APIs that a module does not provide. Each diagnostic carries the code, the file, and the span, and often notes naming the conflicting declaration and suggestions for correction. Diagnostic reading is treated in [Diagnostics and generated help](../06-diagnostics.md).

## Scope of `check`

`cp3c check` executes steps 1–3 for the whole graph, then internally lowers the program (a rehearsal of step 4) so that code-generation-level diagnostics, including invalid declarations and members in *dependencies*, appear in check output exactly as in a build. It writes no files and invokes no C++ compiler. A successful `check` result therefore means "steps 1–3 verified", never "the native build will succeed".

Worker units (spawned helper programs) are loaded, checked, and lowered in their own graphs during both `check` and builds; their errors are compile errors.

## Cycles and collection

Classes whose instances can reference one another in a loop are analysed for cycle safety: strong edges that can form an unreclaimable cycle are errors, while provably acyclic classes incur no runtime cost. `cp3c check --report` prints this analysis in full: capable classes, escape sites, cycle groups with field paths, and the unresolved share. Use it when a cycle diagnostic appears.
