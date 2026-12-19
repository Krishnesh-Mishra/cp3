---
title: Native imports, call lowering, and linking
---

## Load and check a native import

The module loader resolves `import native "id" as alias` to binding metadata under `.cp3/native/<id>/`. It looks in the importing package first, then at the consuming project root if the metadata is missing. The module graph records which packages imported each binding, and compiler stages filter the models by package. Recorded relative asset paths resolve from the directory tree that holds the binding. `src/common/src/native/native_bindings_read.cpp` validates the schema and verifies `index.cp3` against the recorded content hash.

`src/sema/src/checks/type/native_check.cpp` registers the import alias, checks the imported declarations, and checks argument count and types against the stored signatures. When several signatures are available, the analyzer ranks viable arguments by their mapped type and records the chosen alternative for codegen. Native enum members are registered in the semantic enum table. The metadata carries rejected declarations so a reference can report the reason a binding omitted a function.

## Emit the call

`src/codegen/src/emit/call/native_call.cpp` takes a checked alias call and emits the original qualified C++ function name. It expands a paired `Buffer` or numeric array into a data pointer and length. It evaluates a nontrivial paired argument once before using the resulting value for both arguments. A C-string input receives a string data pointer, and a C-string result is copied to a CP3 string. The generated translation unit includes the SDK headers recorded by the binding.

`Buffer` lowering uses the current view's address and size directly, including writable views. It keeps a temporary buffer expression alive across the call and checks that the capacity fits the native length parameter. Plain records use reference-counted storage containing a real C record. Opaque handles pass the native pointer through unchanged, leaving cleanup to explicit library calls.

Numeric arrays borrow contiguous storage for identical C and CP3 element types and use temporary native elements with write-back when the C type differs. Typed arrays use a temporary of the required C element type because their underlying storage consists of bytes. Native pointer views carry the original address. Bounded views additionally carry a checked length. Embedded array and nested struct aliases retain the CP3 record's owner, and SDK allocations retain their documented external lifetime.

For string arrays, codegen holds a copy of the strings and passes a contiguous table of their C-string pointers. For a selected `void **` parameter, it evaluates each typed entry into its own native slot and passes a table of slot addresses. Both tables have call-scoped storage.

`makeNativeRef` in `src/runtime/include/cp3/core/value.hpp` constructs a returned C++ class value in its final storage and shares ownership of the value between CP3 aliases. Codegen invokes instance methods on that object and dereferences it when the SDK takes an object argument. The C++ compiler applies supported implicit conversions at the call site.

Smart pointer results preserve their native ownership through `Ref`, including conversion from a returned `unique_ptr`. C++ lvalue reference results become borrowed handles by taking the address of the actual returned object. Borrowed method calls check for a null address and restrict const handles to const methods. Their external lifetime stays with the SDK.

Global reads and writes emit references to the original variable, and constant macros are evaluated through their C++ expansion. Generic native calls declare typed argument temporaries. The emitted C++ either instantiates the template with the selected type or invokes the original macro. For tagged union outputs, codegen compares the tag before loading the matching field and constructs a CP3 variant. Multiple scalar output slots become fields of a CP3 record after the call and any required status check. The synchronous callback bridge in `src/runtime/include/cp3/core/runtime.hpp` allocates a thread-local trampoline slot per active function and stores any exception until the native call finishes. The retained callback bridge in `src/runtime/include/cp3/core/native_callback.hpp` carries scalar values and copied C strings in a bounded queue, delivers them during dispatch on the creating thread, and keeps its context alive through the native unregister call.

## Supply native build inputs

`src/cli/src/commands/build/build_native.cpp` checks the recorded target against the selected toolchain for known ABI mismatches. It then applies include directories, definitions, search paths, and library inputs for resolved bindings. When enabled, runtime DLL bundling copies recorded DLLs beside the produced executable. Package archives can carry the metadata and native assets needed to resolve an imported binding in the consumer project.

When diagnosing a failure, identify the stage first. A discovery failure happens while producing the binding. A rejected signature or invalid CP3 argument fails during checking or lowering. A missing implementation or ABI mismatch surfaces when compiling or linking the native application, and unavailable runtime dependencies may surface when loading it.
