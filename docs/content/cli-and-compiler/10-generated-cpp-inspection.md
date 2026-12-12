---
title: Generated C++ inspection
---
The compiler writes C++ source files for the program under `.cp3/build/`. Inspecting those files is the most direct method of determining what the compiler emitted for a given construct. This lesson describes the inspection procedure.

**Generated C++ is evidence, not source.** It is regenerated on every build, it does not constitute the language contract, and editing it has no effect. Correct the `.cp3` code, or report the compiler defect with both sources attached.

## Preservation of build output

```sh
cp3c run app.cp3 --show-runtime
cp3c build app.cp3 --show
ls .cp3/build
```

`--show-runtime` (alias `--show`, on `build`/`run`) additionally copies the runtime headers and source files this build used into `.cp3/build/_runtime/`. Two properties matter when inspecting the copy:

1. **Show-only.** The mirror is for inspection only. Editing or deleting mirror files cannot change the resulting binary; a `README.md` in the mirror states that fact.
2. **Created once.** An existing mirror is not rewritten by later builds. Delete it (or run `cp3c clean`) and pass `--show-runtime` again to regenerate it from the current build.

The generated sources may be split across several files. Begin with the file containing the function in question, then follow includes and helper calls. Searching one file and concluding that a helper does not exist is invalid; helpers often reside in another generated file.

Retain the exact output together with the compiler version (`cp3c version`), the build profile, and the toolchain (`cp3c toolchain current`) when reporting a code-generation issue. Generated code without its build context is incomplete evidence.

## Mapping CP3 constructs to generated code

Names and spellings change between versions; follow expressions to their call targets rather than memorizing spellings. The following items should be located:

| CP3 construct in the source | Corresponding form in the C++ |
| --- | --- |
| `new ClassName()` | Constructor or allocator call and the resulting handle, or a direct local object. |
| Array literal / `push` | Vector creation, element type, any capacity reserve before a loop, and growth helper calls. |
| Closure | Closure object, captured fields, and the call form. |
| Typed-array / DataView access | Offset calculation, helper call, range check, and byte-order conversion. |
| `await` | Promise continuation and the event-loop scheduling call. |
| Standard-module call | The runtime function used, and its error path. |
| Generic instantiation | The concrete emitted form for those type arguments (see [Generics and the build](/internal-engineering/10-generics-and-the-build/)). |

## Verification of optimization

An optimisation is effective only if it appears in the generated code. Inspect the relevant code for the expected *change*: a removed allocation, one `reserve` before the loop instead of growth calls inside it, a direct local instead of a handle, or eliminated helper calls. If the original form remains, the optimisation did not reach that use. Which optimisations CP3 may apply, and under what conditions, is described in [Compiler optimization and guarantees](/internal-engineering/06-optimization-inventory//).

An optimisation report from the native compiler counts as evidence only when it refers to the same generated file, the same loop, and the same build. A report entry pointing into a runtime header or a support function is not evidence that the loop in question was optimised.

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

The inspection procedure is as follows: (1) state the claim ("this loop should reserve once"); (2) locate the generated loop; (3) verify the expected form (one reserve, before the loop); (4) if the expected form is absent, simplify the CP3 source shape and inspect again, or accept the unoptimised form as the result. Including the generated code together with the claim makes a defect report conclusive.

## Related pages

- [How a build flows](/internal-engineering/08-compilation-pipeline/)
- [Compiler optimization and guarantees](/internal-engineering/06-optimization-inventory//)
- [Diagnostics](./06-diagnostics.md)
- [Tests and verification](./08-tests-and-verification.md)
