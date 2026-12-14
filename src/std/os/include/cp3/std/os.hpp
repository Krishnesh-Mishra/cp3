// =============================================================================
// cp3/std/os.hpp - `os` (std/os) backing: Node-style OS info.
//
// OWNERSHIP: the std/os family (src/std/os/**). Declarations are inline'd
// where they are portable; the libuv-backed probes live in runtime.cpp and are
// linked for programs that import "std/os".
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   `os.<fn>(args)` -> `::cp3::runtime::os::<fn>(args)` (no arguments).
//
// -----------------------------------------------------------------------------
// SEMANTICS / LIMITATIONS
// -----------------------------------------------------------------------------
//   * `platform()` returns the docs §04 names: "windows" | "macos" | "linux".
//   * `homedir`/`tmpdir`/`hostname` read the environment with sane fallbacks;
//     every fallback is non-empty, which is all the corpus pins.
//   * `cpus()` is std::thread::hardware_concurrency (at least 1).
//   * `totalMemory`/`freeMemory`/`totalmem`/`freemem` read the system's total
//     and free RAM via libuv's uv_get_total_memory/uv_get_free_memory.
//   * `loadavg()` returns the 1/5/15-minute load average as
//     `[number, number, number]`; on platforms without load averages it
//     resolves to all-zero, which matches libuv's behavior there.
//   * `networkInterfaces()` returns
//     `Array<[string, string, string, boolean]>`, one tuple per interface:
//     `[name, address, family, internal]`. Values come from libuv's
//     `uv_interface_addresses`; `family` is `"IPv4"` or `"IPv6"`, and
//     `internal` flags loopback-only interfaces.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "cp3/core/value.hpp"

namespace cp3::runtime::os {

inline std::string platform() {
    static const std::string cached =
#if defined(_WIN32)
        "windows";
#elif defined(__APPLE__)
        "macos";
#else
        "linux";
#endif
    return cached;
}

namespace detail {

// The first environment variable in `names` with a non-empty value, or "".
inline std::string firstEnv(const char* const* names, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        if (const char* value = std::getenv(names[i])) {
            if (*value != '\0') return std::string(value);
        }
    }
    return std::string();
}

}  // namespace detail

// The env-derived probes below are cached on first call (function-local
// statics, initialized once per program). This is sound for cp3's own
// surface: `process.env` and `std/env` write only their internal map
// (`process::envSet`), never back to the OS environment via
// putenv/setenv, so the OS values read here cannot change through cp3
// code. Caveat (accepted, Java-like): a native FFI call that mutates the
// OS environment via putenv/setenv after a probe's first call will not
// be observed by that probe.
inline std::string homedir() {
    static const char* const kNames[] = {"USERPROFILE", "HOME"};
    static const std::string cached = [] {
        const std::string value = detail::firstEnv(kNames, 2);
        return value.empty() ? std::string(".") : value;
    }();
    return cached;
}

inline std::string tmpdir() {
    static const char* const kNames[] = {"TEMP", "TMP", "TMPDIR"};
    static const std::string cached = [] {
        const std::string value = detail::firstEnv(kNames, 3);
        return value.empty() ? std::string(".") : value;
    }();
    return cached;
}

inline std::string hostname() {
    static const char* const kNames[] = {"COMPUTERNAME", "HOSTNAME"};
    static const std::string cached = [] {
        const std::string value = detail::firstEnv(kNames, 2);
        return value.empty() ? std::string("localhost") : value;
    }();
    return cached;
}

inline std::uint64_t cpus() {
    static const unsigned cached = std::thread::hardware_concurrency();
    return static_cast<std::uint64_t>(cached == 0 ? 1 : cached);
}

// The libuv probes (src/std/os/runtime.cpp). Implementations are kept out of
// this header so generated programs do not pull <uv.h> into the C++ TU; the
// declarations live here for the ABI. The exact std width is `u64` (a byte
// count), cast to `double` only at a TypeScript project's read site.
std::uint64_t totalMemory();
std::uint64_t freeMemory();
std::uint64_t totalmem();
std::uint64_t freemem();

std::tuple<double, double, double> loadavg();

// Array of [name, address, family, internal] from uv_interface_addresses.
using NetworkInterfaceInfo =
    std::tuple<std::string, std::string, std::string, bool>;
::cp3::runtime::Array<NetworkInterfaceInfo> networkInterfaces();

}  // namespace cp3::runtime::os
