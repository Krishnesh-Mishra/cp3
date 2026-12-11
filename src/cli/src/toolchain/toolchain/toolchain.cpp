// =============================================================================
// src/cli/src/toolchain/toolchain.cpp - Clang detection and driving.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/toolchain.hpp.
//
// cp3c invokes clang++ directly (never CMake) for the compile and link phases;
// this file owns how that driver is invoked. Beta one is Clang-only.
// =============================================================================
#include "detail/toolchain/toolchain.hpp"

#include <string>
#include <utility>
#include <vector>

#include "detail/toolchain/toolchain_select.hpp"
#include "detail/core/util.hpp"

namespace cp3::cli {

namespace {

std::vector<std::string> optimizationFlags(
    BuildProfile profile, const BuildOptimizations& optimizations) {
    std::vector<std::string> flags;
    if (profile == BuildProfile::Debug) {
        flags.push_back("-O0");
        flags.push_back("-g");
        if (optimizations.sanitize) {
            flags.push_back("-fsanitize=address,undefined");
            flags.push_back("-fno-omit-frame-pointer");
        }
        return flags;
    }
    const std::string level =
        optimizations.optLevel.empty()
            ? (profile == BuildProfile::Release ? "3" : "2")
            : optimizations.optLevel;
    flags.push_back("-O" + level);
    if (optimizations.thinLto) {
        flags.push_back("-flto=thin");
    } else if (optimizations.lto) {
        flags.push_back("-flto");
    }
    if (!optimizations.targetIsa.empty()) {
        // Explicit portable ISA (opt-in): replaces -march=native so a shipped
        // binary need not fault on older CPUs. Empty keeps the native default.
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || \
    defined(_M_IX86)
        flags.push_back("-march=" + optimizations.targetIsa);
#elif defined(__aarch64__) || defined(_M_ARM64)
        flags.push_back("-mcpu=" + optimizations.targetIsa);
#endif
    } else if (optimizations.nativeIsa) {
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || \
    defined(_M_IX86)
        flags.push_back("-march=native");
#elif defined(__aarch64__) || defined(_M_ARM64)
        flags.push_back("-mcpu=native");
#endif
    }
    if (optimizations.functionMultiversioning) {
        flags.push_back("-ffunction-multiversioning");
    }
    if (optimizations.hiddenVisibility) {
        flags.push_back("-fvisibility=hidden");
        flags.push_back("-fvisibility-inlines-hidden");
    }
    if (optimizations.unrollLoops) flags.push_back("-funroll-loops");
    if (optimizations.noMathErrno) flags.push_back("-fno-math-errno");
    if (optimizations.noPlt) flags.push_back("-fno-plt");
    // Dead-code elimination (binary footprint): one section per function and
    // per global, so the linker's --gc-sections can drop everything not
    // reachable from the entry point. LTO already deletes unreachable code
    // inside cp3's own objects; this catches the rest - non-LTO inputs and
    // code the LTO pipeline had to keep addressable.
    flags.push_back("-ffunction-sections");
    flags.push_back("-fdata-sections");
    if (!optimizations.sampleProfile.empty()) {
        flags.push_back("-fprofile-sample-use=" + optimizations.sampleProfile);
    }
    if (!optimizations.pgoProfile.empty()) {
        flags.push_back("-fprofile-instr-use=" + optimizations.pgoProfile);
    }
    if (!optimizations.pgoGenerate.empty()) {
        flags.push_back("-fprofile-instr-generate=" +
                        optimizations.pgoGenerate);
    }
    return flags;
}

// Beta one drives Clang to the MinGW-w64 GNU target on Windows. That target
// links against MinGW's libstdc++, whose thread support lives in
// libwinpthread. Clang does not add that library itself, so a fully static
// link names it explicitly.
#if defined(_WIN32)
bool usesMingwTarget(const Toolchain& tc) {
    (void)tc;
    return true;
}
#endif

}  // namespace

Toolchain bundledToolchain() {
#if defined(_WIN32) || defined(__linux__)
    const fs::path bin = executableDirectory();
    if (bin.empty()) return {};
    const fs::path root = bin.parent_path() / "toolchain";
#if defined(_WIN32)
    const fs::path driver = root / "bin" / "clang++.exe";
    const fs::path linker = root / "bin" / "ld.lld.exe";
#  if defined(__aarch64__) || defined(_M_ARM64)
    constexpr const char* target = "aarch64-w64-windows-gnu";
#  else
    constexpr const char* target = "x86_64-w64-windows-gnu";
#  endif
#else
    const fs::path driver = root / "bin" / "clang++";
    const fs::path linker = root / "bin" / "ld.lld";
#  if defined(__aarch64__)
    constexpr const char* target = "aarch64-linux-gnu";
#  else
    constexpr const char* target = "x86_64-linux-gnu";
#  endif
#endif
    const fs::path sysroot = root / "sysroot";
    std::string version;
    std::error_code ec;
    if (!readTextFile(root / "version.txt", version) ||
        !fs::is_regular_file(driver, ec) || !fs::is_regular_file(linker, ec) ||
        !fs::is_directory(sysroot, ec)) return {};
    version.erase(version.find_last_not_of(" \r\n\t") + 1);
    if (!validVersionSpec(version)) return {};

    Toolchain tc;
    tc.program = driver.string();
    tc.name = "Clang";
    tc.id = "clang";
    tc.version = std::move(version);
    tc.policy = "bundled";
    tc.bundleRoot = root;
    tc.targetFlags = {"--no-default-config", std::string("--target=") + target,
                      "--sysroot=" + sysroot.string()};
#if defined(__linux__)
    tc.targetFlags.push_back("--gcc-toolchain=" + (sysroot / "usr").string());
#endif
    return tc;
#else
    return {};
#endif
}

Toolchain probeAutoToolchain() {
    if (Toolchain bundle = bundledToolchain(); bundle.found()) return bundle;
    const std::vector<ToolchainCandidate> candidates = toolchainCandidates();
    if (candidates.empty()) return Toolchain{};
    // Auto-detection validates the driver: a clang++ that cannot link a C++20
    // program is not a usable toolchain, and the caller should be offered the
    // installer instead of getting an opaque compile failure later.
    const CandidateStatus status =
        probeToolchainCandidate(candidates.front(), true);
    if (!status.usable) return Toolchain{};

    Toolchain tc;
    tc.program = status.program;
    tc.name = status.candidate.name;
    tc.id = status.candidate.id;
    tc.version = status.version;
    tc.policy = "auto";
    tc.targetFlags = toolchainTargetFlags(tc.program);
    return tc;
}

std::string describeToolchain(const Toolchain& tc) {
    if (!tc.found()) return "(none found)";
    std::string text = tc.name.empty() ? "Clang" : tc.name;
    if (!tc.version.empty()) text += " " + tc.version;
    return text + " (" + tc.program + ")";
}

std::string toolchainCacheKey(const Toolchain& tc) {
    if (!tc.found()) return "none";
    std::string key = "clang|" +
                      (tc.version.empty() ? "unknown" : tc.version) + "|" +
                      tc.program;
    // The language standard is part of every compile line and of the PCH's
    // identity: clang refuses a .pch built with a different -std, so it must
    // be part of the key, or stale PCHs get accepted and clang errors out.
    key += "|std:c++23";
    // The target is part of the compiler identity: the same driver under a
    // different target produces different objects.
    for (const std::string& flag : tc.targetFlags) key += "|" + flag;
    std::string sysrootVersion;
    if (!tc.bundleRoot.empty() &&
        readTextFile(tc.bundleRoot / "sysroot-version.txt", sysrootVersion)) {
        key += "|" + std::to_string(fnv1a64(sysrootVersion));
    }
    return key;
}

std::vector<std::string> compileArgs(const Toolchain& tc, BuildProfile profile,
                                     const CompileStep& step,
                                     const BuildOptimizations& optimizations) {
    std::vector<std::string> args;
    args.push_back(tc.program);
    for (const std::string& flag : tc.targetFlags) args.push_back(flag);
    args.push_back("-std=c++23");
    // Generated code may throw (cp3/Error derives from std::exception), so
    // exceptions stay enabled - that is the default for clang++, and we
    // deliberately do not pass -fno-exceptions.
    args.push_back("-c");
    args.push_back(step.cpp.string());
    args.push_back("-o");
    args.push_back(step.obj.string());
    for (const fs::path& inc : step.includes) {
        args.push_back("-I" + inc.string());
    }
    for (const std::string& f : optimizationFlags(profile, optimizations)) {
        args.push_back(f);
    }
    // Native-backend flags last: register-level defines (e.g. UWS_NO_ZLIB)
    // apply to every TU of a program that imports the module.
    for (const std::string& f : step.extraFlags) args.push_back(f);
    return args;
}

// The object list in an argv is bounded by the platform's process-creation
// command-line limit (_spawnv: 32767 on Windows). When the program is a large
// module graph, hand the linker a response file (`@file`) instead; GNU ld,
// lld and MSVC's link all read them. Backslashes are not safe inside a
// response file: the LLVM command-line tokenizer eats them as escape
// characters, so paths are written with forward slashes, which every
// consumer on Windows accepts.
bool writeObjectsResponseFile(const std::vector<fs::path>& objects,
                              const fs::path& path) {
    std::string text;
    for (const fs::path& obj : objects) {
        std::string line = obj.string();
        for (char& c : line) {
            if (c == '\\') c = '/';
        }
        text += line;
        text += '\n';
    }
    return writeTextFile(path, text, nullptr);
}

std::vector<std::string> linkArgs(const Toolchain& tc, BuildProfile profile,
                                  const LinkStep& step,
                                  const BuildOptimizations& optimizations) {
    std::vector<std::string> args;
    args.push_back(tc.program);
    for (const std::string& flag : tc.targetFlags) args.push_back(flag);
    args.push_back("-o");
    args.push_back(step.exe.string());
    // The command line is bounded by the platform's process-creation limit
    // (_spawnv: 32767 characters on Windows); when the object list is long
    // the linker reads it from a response file (`@file`) instead, which GNU
    // ld, lld and link.exe all accept.
    std::size_t total = args[1].size() + args[3].size() + step.exe.string().size();
    for (const fs::path& obj : step.objects) total += obj.string().size() + 1;
    const fs::path responseFile =
        step.exe.parent_path().parent_path() / "cache" / "link-objects.rsp";
    if (total > 30000 && !step.objects.empty() &&
        writeObjectsResponseFile(step.objects, responseFile)) {
        args.push_back("@" + responseFile.string());
    } else {
        for (const fs::path& obj : step.objects) args.push_back(obj.string());
    }
    // LTO code generation happens at link time, so the same optimization
    // settings must be visible here, not only in the compile steps.
    for (const std::string& f : optimizationFlags(profile, optimizations)) {
        args.push_back(f);
    }
    // Dead-code elimination: pair with -ffunction-sections/-fdata-sections on
    // the compile side. ld.lld accepts --gc-sections for both COFF (Windows)
    // and ELF (Linux). Debug builds keep every section for the debugger.
    if (profile != BuildProfile::Debug) args.push_back("-Wl,--gc-sections");
#if defined(__linux__)
    // ELF-only, link-only: bind references to functions defined in this
    // executable locally instead of resolving them through the PLT, so the
    // linker may inline/assume no interposition. Symbols the executable does
    // not define (native libraries, the C++ runtime) are unaffected, and an
    // executable exports no dynamic symbols here (no -rdynamic), so native
    // interop through defined symbols is preserved.
    if (optimizations.symbolicFunctions) {
        args.push_back("-Wl,-Bsymbolic-functions");
    }
    if (optimizations.icfSafe) {
        // Address-safe identical-code folding needs lld; --icf=safe folds
        // only bodies whose addresses are never compared/observed.
        args.push_back("-fuse-ld=lld");
        args.push_back("-Wl,--icf=safe");
    }
#endif
#if defined(_WIN32)
    if (usesMingwTarget(tc)) {
        std::error_code ec;
        const fs::path lld = fs::path(tc.program).parent_path() / "ld.lld.exe";
        if (fs::is_regular_file(lld, ec)) args.push_back("-fuse-ld=lld");
    }
    // Startup (startup perf wave): every dynamically linked C++ runtime DLL
    // is one more image the loader maps and one more DllMain that runs before
    // main. On Windows there is no dlopen/NSS contract to keep, so a fully
    // static runtime is safe and measurably cheaper. Linux keeps the dynamic
    // runtime (static glibc breaks getaddrinfo/NSS for std/network).
    args.push_back("-static");
    if (usesMingwTarget(tc)) args.push_back("-lwinpthread");
#else
    // Linux: default linker, unless Clang's ld.lld is beside it; then lld
    // wins on typical-link-latency. Statically linked C++ runtimes stay a
    // Windows thing (D61/Linux keeps the dynamic runtime).
    {
        std::error_code ec;
        const fs::path lld = fs::path(tc.program).parent_path() / "ld.lld";
        if (fs::is_regular_file(lld, ec)) args.push_back("-fuse-ld=lld");
    }
    if (!tc.bundleRoot.empty()) {
        args.push_back("-static-libstdc++");
        args.push_back("-static-libgcc");
    }
#endif
    // Native-backend libraries last: -L dirs then -l archives, after every
    // object, so static-archive resolution order is correct.
    for (const std::string& f : step.extraFlags) args.push_back(f);
    return args;
}

}  // namespace cp3::cli
