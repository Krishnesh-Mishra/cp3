// =============================================================================
// src/std/concurrency/native.hpp - `std/concurrency` native backend row (P0).
//
// OWNERSHIP: the std/concurrency family (src/std/concurrency/**). One row of
// the D68 native-package table; the rest of the table never needs to change
// for this module.
//
// This row is deliberately empty (header-only family, the std/time shape):
// the module adds no implementation of its own. Its two surfaces keep the
// backends they already had, and both are selected by construct/generated
// text, never by this import:
//   * `new Worker(...)` generated code includes cp3/parallel/worker.hpp;
//     the worker runtime (eventloop.cpp) is content-selected on the
//     `cp3/parallel/` marker in toolchain/runtime/util.cpp.
//   * `parallel.*` generated code includes cp3/parallel/parallel.hpp;
//     parallel.cpp is content-selected on that marker and the oneTBB
//     include/link lines come from the core/parallel row
//     (src/cli/src/detail/native/native_parallel.hpp).
//   * `SharedResource` generated code includes
//     cp3/parallel/shared_resource.hpp; shared_resource.cpp is
//     content-selected on that marker in toolchain/runtime/util.cpp.
// So a program that imports "std/concurrency" but uses neither construct
// compiles and links exactly what it did before, and a program that uses a
// construct without the import is unchanged. The row supplies only the
// generated-code include root for cp3/std/concurrency.hpp (the module
// entry header), selected when a program imports "std/concurrency".
//
// "std/worker" (the compatibility alias specifier registered alongside
// this module) intentionally has no row of its own: specifiers without a
// row are ignored by selectNativePackages, and the worker backend needs
// nothing import-driven.
// =============================================================================
#pragma once

#include "detail/native/native_packages.hpp"

namespace cp3::cli::detail {

inline const NativePackage kConcurrencyNativePackage{
    "std/concurrency",
    {"src/std/concurrency/include"},
    {},
    {},
    {},
    {},
};

}  // namespace cp3::cli::detail
