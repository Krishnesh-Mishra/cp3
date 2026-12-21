// =============================================================================
// src/cli/src/detail/native_install.hpp - `cp3 native-install` internals.
//
// OWNERSHIP: cli module. PRIVATE header shared by the option parser and the
// discovery/bind/emit implementation.
// =============================================================================
#pragma once

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace cp3 { struct NativeModule; }

namespace cp3::cli {

struct NativeOptions {
    std::string input;
    std::string name;
    std::string out;
    std::string target;
    std::vector<std::filesystem::path> includes;
    std::vector<std::string> defines;
    std::vector<std::filesystem::path> libDirs;
    std::vector<std::string> links;
    std::vector<std::string> pointerArguments;
    std::vector<std::string> handleOutputs;
    bool force = false;
    bool dryRun = false;
    bool json = false;
    bool verbose = false;
    bool longDoubleAsF64 = false;
    bool help = false;
    bool quiet = false;  // internal staging of an SDK
};

void printNativeInstallUsage(std::FILE* out);

// Resolves the SDK, parses headers through libclang, writes the binding, and
// reports progress. Returns a process exit code.
int runNativeInstall(const NativeOptions& options);
int installProjectNativeSdk(const NativeOptions& options);
void reportProjectNativeInstall(const NativeOptions& options, const std::filesystem::path& binding,
                                const std::string& source, NativeModule module, bool reused);

}  // namespace cp3::cli
