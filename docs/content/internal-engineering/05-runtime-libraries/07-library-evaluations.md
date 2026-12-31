---
title: "Library evaluations"
---

The release keeps the integrations in this chapter. The two local comparisons below concern specific workloads. The remaining decisions come from reviewing the code, public behavior and target requirements.

## Allocator comparison

Keep mimalloc. The Windows x64 release trials compared the shipped allocator with MSYS2 jemalloc 5.4.0 through a private MinGW C++ allocation adapter. The results for `memory/cyclic-object-graph`, `compute/worker-transfer`, `memory/async-task-density` and `memory/zero-copy-buffer-slice` did not justify switching allocators.

Google TCMalloc's supported platform list does not include native Windows. That rules it out as a replacement across the release targets. [TCMalloc platforms](https://google.github.io/tcmalloc/platforms.html)

## Vector kernels

**Highway.** Keep the existing optimized loop. A Windows x64 AVX2 trial alternated the native and Highway implementations of an `i32` XOR reduction in A–B–B–A order.

| Implementation | First run | Second run |
| --- | ---: | ---: |
| Native loop | 24.03 ms | 23.90 ms |
| Highway | 24.44 ms | 23.40 ms |

The faster implementation changed between runs. This trial showed no consistent gain from a second vector backend.

**NumKong.** Keep ordinary floating-point evaluation order. A left-to-right `f64` dot product of `[2^53, 1, -2^53]` and `[1, 1, 1]` gives zero because the addition rounds away the unit. Compensated accumulation can return one. A replacement would need to preserve the original rounding. Exact bounded integer-valued `f64` loops already have a vectorization path. [NumKong numerical behavior](https://github.com/ashvardanian/NumKong)

**libdivide.** The inspected hot loops use constant divisors that Clang lowers directly or floating-point division. A runtime integer divider needs enough iterations to repay setup. Hoisting it must also preserve zero-trip loops, division by zero and signed minimum divided by −1. The audit found no qualifying hot site. [libdivide](https://libdivide.com/)

## Formatting and serialization

**Ryu.** Keep Dragonbox for shortest decimal output. It already supplies the digits and exponent at the input width. The integral shortcut and CP3's spelling rules would still be needed with another converter.

The runtime also keeps its existing JSON writer and formatting paths. Adding nlohmann/json, fmt, spdlog or Boost would introduce overlapping facilities without a new operation in this release.

## Data structures

- **phmap** would replace an existing dense index. CP3 would still need the insertion-order bookkeeping and cached key hashes.
- **libart**, **Abseil or TLX B-trees** and **Eytzinger layouts** address prefix or ordered searches. The current map lookup tests equality and iteration follows insertion order. Maintaining a second ordering would add work to mutation.
- **libcuckoo** targets concurrent lookup. The current `ConcurrentMap` copies values under a single lock and exposes no surviving table references. The audit identified no reason to change that synchronization model.
- **W-TinyLFU** changes cache admission. A new entry can be rejected based on frequency, which would change the observable recency and eviction behavior of `LRUCache`.
- **Folly IOBuf** would introduce chained buffers. CP3's Buffer views share contiguous storage and support indexed writes to the same bytes. A chain would need additional handling for shared views and contiguous native calls.

## HTTP and TLS

Keep uWebSockets for the server and CP3's `parseHead` in `src/std/network/runtime/runtime_fetch.cpp` for fetch. The latter scans borrowed views and preserves duplicate headers. **llhttp** has different framing checks and failure behavior. **picohttpparser** needs caller-sized header storage and its chunk decoder rewrites bytes in place. Switching would require adapting CP3's borrowed chunks and preserving existing errors. These are compatibility and maintenance decisions. [llhttp API](https://github.com/nodejs/llhttp#api) · [picohttpparser interface](https://github.com/h2o/picohttpparser/blob/master/picohttpparser.h)

The existing server and client paths also cover the roles considered for http-parser and nghttp. OpenSSL serves both the CP3 TLS transport and uWebSockets. Replacing it with mbedTLS or BoringSSL would require validating both integrations.

## Code layout

The non-Debug build already uses section removal. The driver also supports [profile-guided optimization](/cli-and-compiler/11-build-profiles-and-pgo). The local instrumentation trial lacked Clang's profile runtime, so it provided no performance result.

BOLT targets ELF binaries. The documented Propeller workflow also depends on ELF tooling. Neither was adopted for the Windows executable. [BOLT](https://github.com/llvm/llvm-project/tree/main/bolt) · [Propeller](https://github.com/google/llvm-propeller)
