---
title: Generated C++ inspection
---
The compiler writes C++ source files for the program under `.cp3/build/`. Inspecting those files is the most direct method of determining what the compiler emitted for a given construct. This lesson describes both the inspection procedure and the limits of the conclusions that inspection supports.

**Generated C++ is evidence, not source.** It is regenerated on every build, it does not constitute the language contract, and editing it has no effect. Correct the `.cp3` code, or report the compiler defect with both sources attached.

## Preservation of build output

```sh
cp3c run app.cp3 --show-runtime
cp3c build app.cp3 --show
ls .cp3/build
```

`--show-runtime` (alias `--show`, on `build`/`run`) additionally mirrors the runtime headers and translation units this build used into `.cp3/build/_runtime/`, laid out exactly like the repository. Three properties, all deliberate:

1. **Show-only.** The build never compiles from the mirror; the objects it links are stored in `.cp3/cache/_runtime/`. Editing or deleting mirror files cannot change the resulting binary; a `README.md` in the mirror states that fact.
2. **Created once.** An existing mirror is never re-copied or rewritten by later builds. Delete it (or run `cp3c clean`) and pass `--show-runtime` again to regenerate it from current sources.
3. **Complete or absent.** The copy is all-or-nothing; a failed copy leaves no partial mirror, and the next `--show-runtime` retries.

For application builds, the generated sources may be split across per-module translation units plus the shared header (incremental builds). Begin with the module containing the function in question, then follow includes and helper calls. Searching one file and concluding that a helper does not exist is invalid; helpers often reside in the shared header or runtime units. For release builds the layout is whole-program; the same procedure applies with a different layout.

Retain the exact output together with the compiler version (`cp3c version`), the build profile, and the toolchain (`cp3c toolchain current`) when reporting a code-generation issue. Generated code without its build context is incomplete evidence.

## Mapping CP3 constructs to generated code

Names and spellings change between versions; follow expressions to their call targets rather than memorizing spellings. The following items should be located:

| CP3 construct in the source | Corresponding form in the C++ |
| --- | --- |
| `new ClassName()` | Constructor/allocator call and the resulting handle — or a direct local object if escape analysis proved it local. |
| Array literal / `push` | Vector creation, element type, any capacity-reserve hint before a loop, growth helper calls. |
| Closure | Closure object, captured fields (including mutable capture cells), and the call form. |
| Typed-array / DataView access | Offset calculation, helper call, range check, byte-order conversion. |
| `await` | Promise continuation and the event-loop scheduling path. |
| Standard-module call | The codegen intrinsic or runtime function used, and its error path. |
| Generic instantiation | The concrete emitted form for those type arguments (see [Generics and the build](./04-generics.md)). |

## Verification of optimization

A source-level optimization is effective only if the emitter applied it. Inspect the relevant code for the expected *change*: a removed allocation, one `reserve` before the loop instead of growth calls inside it, a direct local instead of a handle, or eliminated helper calls. If the original checked helper remains, the transformation did not reach that use; the proof failed and the safe path was retained, as designed (see [Compiler optimization and guarantees](./03-optimization-pipeline.md)).

Proof-gated passes require a pair of examples for verification: a positive case (conforming shape → optimized form present) and a negative case (aliasing, mutation, unknown calls → safe fallback retained). A single example proves little; the pair establishes that the gate functions correctly.

## Matching optimiser reports to generated source

Request an optimization report from the native compiler **for the generated file**, and retain the report file name and line. A diagnostic pointing into `shared_ptr` internals, a runtime header, or a support function is not evidence that the loop in question was vectorized. For vectorization, require a report tied to the generated loop and inspect the reported vector width. For escape analysis, inspect the transformed storage. For array reservation, inspect the reserve call and confirm its placement before the loop. The procedure for requesting backend reports is toolchain-specific (Clang `-Rpass`-family remarks); the requirement, same file, same loop, and same build, is not.

## When generated C++ fails to compile or link

Record the full native command (`--verbose` prints it), the first compiler error, the generated source path, and the CP3 source that produced it. Then determine the owning layer:

- **Generated code is incorrect for valid CP3** → compiler defect. Report with the CP3 reproducer and the generated artifact.
- **A header or library cannot be satisfied by the toolchain** → toolchain or target problem (see [Native toolchains](./05-native-toolchains.md)).
- **Link failure (`undefined symbol`)** → inspect library search paths, link order, target architecture, runtime objects, and toolchain selection. A link failure is distinct from a compile failure and requires separate treatment.
- A successful `cp3c check` result distinguishes none of these conditions, because it does not reach this stage (see [Check](./01-cli-commands/02-check.md)).

Do not patch the generated `.cpp` as the correction. The patch is removed at the next build, and the report must be directed at the owning layer.

## Disposability of generated artifacts

Build output may be deleted and regenerated at any time; `cp3c clean` performs that removal. Commit compiler source, tests, and runtime code as required by the workflow. Transient generated application C++, benchmark executables, and temporary optimizer reports should not be committed unless a task explicitly requires them.

## Inspection procedure

The inspection procedure is as follows: (1) state the claim ("this loop should reserve once"); (2) locate the generated loop; (3) verify the expected form (one reserve, before the loop); (4) if absent, determine which proof condition is missing (bound, alias, unknown call) and simplify the CP3 shape until the proof can succeed, or accept the safe path as the correct result. Screenshots of generated code support reports; the procedure above makes them conclusive.

## Related pages

- [How a build flows](./02-compilation-pipeline/index.md)
- [Compiler optimization and guarantees](./03-optimization-pipeline.md)
- [Diagnostics and generated help](./06-diagnostics.md)
- [Tests and verification](./08-tests-and-verification.md)
