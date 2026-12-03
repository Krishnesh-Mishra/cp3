// =============================================================================
// src/std/buffer/native.hpp - `std/buffer` native backend row (D72).
//
// OWNERSHIP: the std/buffer family (src/std/buffer/**). One row of the D68
// native-package table; the rest of the table never needs to change for this
// module. Header-only wrappers use the same pinned simdutf archives as std/text
// for bulk Base64 conversion.
// =============================================================================
#pragma once

#include "detail/native/native_packages.hpp"
#include "../text/native.hpp"

namespace cp3::cli::detail {

inline const NativePackage kBufferNativePackage{
    "std/buffer",
    {"src/std/buffer/include", "vendor/third_party/simdutf/include"},
    {"-DCP3_BUFFER_SIMDUTF"},
    {},
    {},
    {},
    {},
    kTextNativePackage.platforms,
};

}  // namespace cp3::cli::detail
