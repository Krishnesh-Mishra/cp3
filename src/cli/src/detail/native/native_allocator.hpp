#pragma once

#include "detail/native/native_packages.hpp"

namespace cp3::cli::detail {

// Force the archive member into the executable even when its only allocation
// calls are in a shared library (e.g. libstdc++ on Linux).
inline const NativePackage kAllocatorNativePackage{
    "core/allocator",
    {}, {}, {}, {}, {}, {},
    {{"windows-x64", {"vendor/third_party/mimalloc/lib/windows-x64"},
      {"-Wl,-u,mi_version", "-lmimalloc", "-lpsapi", "-lshell32", "-luser32",
       "-ladvapi32", "-lbcrypt"}},
     {"windows-arm64", {"vendor/third_party/mimalloc/lib/windows-arm64"},
      {"-Wl,-u,mi_version", "-lmimalloc", "-lpsapi", "-lshell32", "-luser32",
       "-ladvapi32", "-lbcrypt"}},
     {"linux-x64", {"vendor/third_party/mimalloc/lib/linux-x64"},
      {"-Wl,-u,mi_version", "-lmimalloc", "-pthread", "-ldl"}},
     {"linux-arm64", {"vendor/third_party/mimalloc/lib/linux-arm64"},
      {"-Wl,-u,mi_version", "-lmimalloc", "-pthread", "-ldl"}}},
};

}  // namespace cp3::cli::detail
