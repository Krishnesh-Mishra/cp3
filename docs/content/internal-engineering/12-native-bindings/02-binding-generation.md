---
title: Binding generation
---

## Header namespaces

The installer reads inclusion directives from the detailed preprocessing record. A graph node describes a header, an include directory or the namespace of a file's direct includes. The graph begins at the import. Repeated includes share a physical header node, so a cycle needs no recursive expansion. The metadata reader validates edge indices and rejects duplicate property names within a scope.

The binder processes public declarations first and gives dependency declarations separate internal names. A header member holds an alias to a bound declaration. The analyzer, editor and code generator resolve the path from the imported symbol and follow the same edges. The generated call names the target declaration directly. The header path creates no runtime objects.

The installer reports public counts separately from dependency functions. Bindings written without a header graph retain their original root namespace.

`src/cli/src/native/bindgen/bindgen.cpp` builds an unsaved translation unit that includes the selected headers and gives it to libclang. The binder picks C or C++ mode for the input and retries the other language after a parse error. If the selected headers parse successfully, the declaration walk determines which parts of that translation unit enter the public binding.

## Collect declarations, then signatures

The first walk indexes candidate functions, records, enums, and their names. The second, implemented in `src/cli/src/native/bindgen/bindgen_members.cpp`, gathers function signatures and recorded fields and methods. The binder traverses namespaces and linkage blocks and filters declarations against the binding's public roots. If a header parsed as C cannot be included in C++, `c_header.cpp` reconstructs supported external prototypes in a generated header. It preserves the target data model through size and signedness assertions and forward-declares struct tags used behind pointers.

`src/cli/src/native/bindgen/bindgen_types.cpp` maps canonical Clang types into CP3 types. The scalar table preserves integer widths and signedness, and uses IEEE binary128 for extended floating-point values on supported toolchains. Pointer rules recognize `const char*` as a string and `const char *const *` parameters as string arrays. Supported numeric or byte pointers can be grouped with a following integral length. Returned numeric pointers and compatible pointer slots retain their native pointee spelling and carry an element type and a known-length marker. This distinction lets sema reject `.length` on an unbounded pointer and resolve `.asArray()` and `.cast<T>()` into another native view.

Records preserve C field layout. Supported nested records and fixed scalar arrays are checked for compatible native alignment before their fields become borrowed views. Flexible array members are available through a borrowed record handle, while a simple untagged union records all its supported scalar fields and requires a single-field initializer. The SDK determines the active union member.

`--pointer-args FUNCTION:PARAM` selects a writable `void **` parameter by its original qualified function name and parameter name. The binder records which parameters use typed argument slots. It rejects a selector that does not identify a supported declaration. The header supplies the pointer type, and the SDK contract determines the slot count and types.

For a complete C++ class with an accessible destructor, the binder can expose owned results and public constructors, static methods, and instance methods. Overload alternatives and trailing defaults remain in the metadata. For supported parameters passed by value or const reference, it records the source object types accepted by public, single-argument converting constructors. Supported `std::vector` and `std::array` signatures map to CP3 arrays with element types preserved.

## Emit the index and metadata

The binder reads external scalar variable declarations alongside function declarations. It also requests libclang's detailed preprocessing record and tokenizes macros from public headers. It recognizes scalar literal constants and a bounded grammar for scalar expressions whose inputs are macro parameters and numeric literals. Bound function templates can carry multiple named type parameters and integral value parameters. Sema records the selected template arguments at each call for codegen to instantiate the C++ definition. Signatures whose types depend on unsupported template expressions require an adapter.

Header annotations supply lifetime and status contracts the C signature leaves out. `@cp3 synchronous_callback` enables call-scoped callbacks on the calling thread. `@cp3 queued_callback` identifies the unregister function for a retained listener. `@cp3 tagged_union` pairs the final union output parameter with the enum returned by the same call. The binder requires distinct tag values and matches each tag to a field name before emitting the cases. The pointer annotations describe checked output status, byte copies, returned view lengths, and buffer registrations. Named scalar output slots can produce a record even when interleaved with input parameters. See [Header annotations](/package-management/03-native-libraries/06-binding-authors/02-annotations/) for the public forms.

`bindgen_index.cpp` renders `index.cp3` with signatures and rejection comments. `src/cli/src/native/libclang/metadata.cpp` renders `native.json` with the import model, original C/C++ declarations and names, type and argument mappings, include and link settings, target, and a SHA-256 hash of the exact index contents. Native hover reads the original declarations from the metadata along with each resolved CP3 type.

The installer compares the index, metadata, and any generated header with the existing binding before writing. An identical binding stays in place. Replacing a different binding requires `--force`. A dry run reports discovery and declaration results without writing files.
