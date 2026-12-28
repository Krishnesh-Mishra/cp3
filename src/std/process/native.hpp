// =============================================================================
// src/std/process/native.hpp - `std/process` native backend row (D72).
//
// OWNERSHIP: the std/process family (src/std/process/**). One row of the D68
// native-package table; the rest of the table never needs to change for this
// module. exec/spawn do need real runtime TUs: child.cpp (the platform child
// primitives) and runtime.cpp (the exec/spawn
// orchestration). The include tree also carries std/collections (D44) and the
// vendored libuv (D68) for the process-information probes - plus
// std/buffer's include root, because cp3/std/process.hpp includes
// cp3/std/buffer.hpp (`Buffer` writes/reads). Buffer is header-only here:
// process.hpp uses only its `view()`/`size()` accessors and this row does
// NOT define CP3_BUFFER_SIMDUTF, so the scalar paths compile and no simdutf
// archive is linked (a program that also imports std/data gets that row's
// SIMD define for its own TU).
// =============================================================================
#pragma once

#include "detail/native/native_packages.hpp"

namespace cp3::cli::detail {

inline const NativePackage kProcessNativePackage{
    "std/process",
    {"src/std/process/include", "src/std/collections/include",
     "src/std/buffer/include",
     "vendor/third_party/libuv/include", "vendor/third_party/unordered_dense/include",
     "vendor/third_party/moodycamel/include",
     "vendor/third_party/libsodium/include", "vendor/third_party/xxhash/include"},
    {},
    {"src/std/process/child.cpp", "src/std/process/runtime.cpp",
     // cp3/std/process.hpp includes cp3/std/collections.hpp (process.env is
     // a Map); instantiating it references bucketHashBytes, so the seeded
     // bucket-hash TU and its sodium/xxhash link ride along (the collections
     // row's backend).
     "src/runtime/src/core/bucket_hash.cpp", "src/std/process/runtime_output.cpp",
     "src/std/process/runtime_info.cpp"},
    {},
    {"-lsodium", "-lxxhash"},
    // Full process operations pull in the child and environment
    // backends together. Synchronous streams need only their output unit.
    {"cp3/std/process.hpp", "cp3/std/process.hpp", "cp3/std/process.hpp",
     "::cp3::runtime::process::processStdout(|::cp3::runtime::process::processStderr(",
     "::cp3::runtime::process::cwd(|::cp3::runtime::process::chdir(|"
     "::cp3::runtime::process::pid(|::cp3::runtime::process::ppid(|"
     "::cp3::runtime::process::uptime(|::cp3::runtime::process::hrtime(|"
     "::cp3::runtime::process::memoryUsage("},
    {{"windows-x64",
      {"vendor/third_party/libuv/lib/windows-x64",
       "vendor/third_party/libsodium/lib/windows-x64",
       "vendor/third_party/xxhash/lib/windows-x64"},
      {"-luv", "-lsodium", "-lxxhash", "-lws2_32", "-luserenv", "-liphlpapi",
       "-lole32", "-ldbghelp", "-lsynchronization"}},
     {"windows-arm64",
      {"vendor/third_party/libuv/lib/windows-arm64",
       "vendor/third_party/libsodium/lib/windows-arm64",
       "vendor/third_party/xxhash/lib/windows-arm64"},
      {"-luv", "-lsodium", "-lxxhash", "-lws2_32", "-luserenv", "-liphlpapi",
       "-lole32", "-ldbghelp", "-lsynchronization"}},
     {"linux-x64",
      {"vendor/third_party/libuv/lib/linux-x64",
       "vendor/third_party/libsodium/lib/linux-x64",
       "vendor/third_party/xxhash/lib/linux-x64"},
      {"-luv", "-lsodium", "-lxxhash", "-pthread", "-ldl", "-lrt"}},
     {"linux-arm64",
      {"vendor/third_party/libuv/lib/linux-arm64",
       "vendor/third_party/libsodium/lib/linux-arm64",
       "vendor/third_party/xxhash/lib/linux-arm64"},
      {"-luv", "-lsodium", "-lxxhash", "-pthread", "-ldl", "-lrt"}}},
};

}  // namespace cp3::cli::detail
