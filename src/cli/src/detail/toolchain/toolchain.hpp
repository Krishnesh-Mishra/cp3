// =============================================================================
// src/cli/src/detail/toolchain.hpp - system C++ toolchain DECLARATIONS for cp3c.
//
// OWNERSHIP: cli module (src/cli/**). PRIVATE header.
//
// Definitions live in src/toolchain/toolchain.cpp (STYLE.md §3/§8: headers declare,
// `.cpp` defines).
//
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "cp3/host/options.hpp"

#include "detail/core/util.hpp"

namespace cp3::cli {

struct Toolchain {
    std::string program;  // full path to clang++, empty when none found
    std::string name;     // always "Clang"
    std::string id;       // always "clang"
    std::string version;  // exact parsed effective compiler version
    // Extra driver flags this machine needs (the GNU target triple and, when
    // necessary, the MinGW-w64 sysroot on Windows). They are part of the
    // compiler identity: the same driver with a different target produces
    // different objects.
    std::vector<std::string> targetFlags;
    fs::path bundleRoot;  // populated for the private toolchain shipped with CP3

    bool found() const noexcept { return !program.empty(); }
};

// Use the distribution's private compiler. Source builds probe system
// installations when the bundle is absent. Cached once per process.
const Toolchain& detectToolchain();

// Human-readable summary for --verbose and failure messages.
std::string describeToolchain(const Toolchain& tc);

// Stable build-cache identity: compiler, exact parsed version and program path.
std::string toolchainCacheKey(const Toolchain& tc);

// One compilation step: the TU, its object, the program's include roots and any
// native-backend compile flags (DECISIONS D68, detail/native_packages.hpp).
struct CompileStep {
    std::vector<fs::path> includes;
    fs::path cpp;
    fs::path obj;
    std::vector<std::string> extraFlags;
};

// One link step: every object of the program, the output executable and any
// native-backend flags (-L directories then -l archives, D68).
struct LinkStep {
    std::vector<fs::path> objects;
    fs::path exe;
    std::vector<std::string> extraFlags;
};

// Per-build optimization switches layered on top of the profile. The release
// profile turns these on by default; the CLI flags in commands.hpp can turn
// each one off. They are also passed to the link step because LTO performs
// code generation there and needs the same -O/march/math settings.
struct BuildOptimizations {
    bool configured = false;
    bool debugSymbols = false;
    bool strip = false;
    std::string optLevel;   // empty: profile default (release O3, incremental O2)
    bool lto = false;
    bool thinLto = false;     // opt-in mode only: -flto=thin instead of -flto
    bool nativeIsa = false;
    std::string targetIsa;    // opt-in mode only: explicit -march=/-mcpu= value;
                              // non-empty overrides nativeIsa (portable builds)
    bool functionMultiversioning = false;  // opt-in: -ffunction-multiversioning
    bool unrollLoops = false;
    bool noMathErrno = false;
    bool noPlt = false;
    bool hiddenVisibility = false;       // -fvisibility=hidden{,-inlines-hidden}
    bool symbolicFunctions = false;      // link-only: -Wl,-Bsymbolic-functions (ELF)
    bool icfSafe = false;                // opt-in link-only: lld --icf=safe
    bool sanitize = false;               // Debug only: ASan+UBSan (release untouched)
    std::string pgoProfile;   // -fprofile-instr-use=<file>
    std::string sampleProfile;  // opt-in mode only: -fprofile-sample-use=<file>
    std::string pgoGenerate;  // -fprofile-instr-generate=<template>
};

// Command line for compiling one generated/real C++ translation unit to an
// object file. The working directory is irrelevant (all paths are explicit).
// `step.extraFlags` is appended verbatim (register-level defines such as
// UWS_NO_ZLIB must apply to every TU of an std/network program).
std::vector<std::string> compileArgs(
    const Toolchain& tc, BuildProfile profile, const CompileStep& step,
    const BuildOptimizations& optimizations = {});

// Command line for linking every object into the final executable.
// `step.extraFlags` is appended after the objects, so `-l` resolution order
// stays correct.
std::vector<std::string> linkArgs(
    const Toolchain& tc, BuildProfile profile, const LinkStep& step,
    const BuildOptimizations& optimizations = {});

}  // namespace cp3::cli
