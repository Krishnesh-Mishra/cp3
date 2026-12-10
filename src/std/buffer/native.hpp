// =============================================================================
// src/std/data/native.hpp - `std/data` native backend row (D72).
//
// OWNERSHIP: the std/data family (implementation in src/std/buffer/**;
// the public specifier is std/data, the header path stays cp3/std/buffer.hpp
// plus the cp3/std/data.hpp shim in the same include root). One row of the D68
// native-package table; the rest of the table never needs to change for this
// module. Header-only wrappers use the same pinned simdutf archives as std/text
// for bulk Base64 conversion.
// =============================================================================
#pragma once

#include "detail/native/native_packages.hpp"
#include "../text/native.hpp"

namespace cp3::cli::detail {

inline const NativePackage kBufferNativePackage{
    "std/data",
    {"src/std/buffer/include", "vendor/third_party/simdutf/include"},
    {"-DCP3_BUFFER_SIMDUTF"},
    {},
    {},
    {},
    {},
    kTextNativePackage.platforms,
};

}  // namespace cp3::cli::detail
