---
title: Binding generation
---

`src/cli/src/native/bindgen/bindgen.cpp` builds an unsaved translation unit that includes the selected headers and gives it to libclang. The binder picks C or C++ mode for the input and retries the other language after a parse error. If the selected headers parse successfully, the declaration walk determines which parts of that translation unit enter the public binding.

## Collect declarations, then signatures

The first walk indexes candidate functions, records, enums, and their names. The second, implemented in `src/cli/src/native/bindgen/bindgen_members.cpp`, gathers function signatures and recorded fields and methods. The binder traverses namespaces and linkage blocks and filters declarations against the binding's public roots. C-only declarations still require care because the consuming application includes headers from generated C++.

`src/cli/src/native/bindgen/bindgen_types.cpp` maps canonical Clang types into CP3 types. The scalar table preserves widths and signedness for mapped types. Pointer rules recognize `const char*` as a string and group supported numeric or byte pointers with a following integral length. The grouping uses the argument types. It does not infer whether a pointer is retained or how the library interprets the length. Plain records have a separate typed representation from manual opaque handles. Other recorded native class shapes remain descriptive.

## Emit the index and metadata

The binder reads external scalar variable declarations alongside function declarations. It also requests libclang's detailed preprocessing record and tokenizes function-like macros from public headers. Only a two-argument, parenthesized binary expression with one occurrence of each parameter is mapped. Bound function templates use one type parameter shared by their value arguments and return type.

Two explicit contracts cover information the C signature leaves out. `@cp3 synchronous_callback` enables one scalar C callback with calling-thread lifetime. `@cp3 tagged_union` pairs the final union output parameter with the enum returned by the same call. The binder requires distinct tag values and matches each tag to a field name before emitting the cases. See [Adapt native APIs](/package-management/03-native-libraries/03-adapt-native-apis/) for the public forms.

`bindgen_index.cpp` renders `index.cp3` with signatures and rejection comments. `src/cli/src/native/libclang/metadata.cpp` renders `native.json` with the import model, original C++ names, type and argument mappings, include and link settings, target, and a SHA-256 hash of the exact index contents.

The installer compares the pair with an existing binding before writing. An identical binding stays in place. Replacing a different binding requires `--force`. A dry run reports discovery and declaration results without writing either file.
