// System compiler probes for development builds and terminal input for init.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "detail/toolchain/toolchain.hpp"

namespace cp3::cli {

// The one selectable compiler family in beta one.
struct ToolchainCandidate {
    std::string id = "clang";
    std::string name = "Clang";
    std::string exe = "clang++";  // driver searched on PATH
};

// One discovered system installation. `version` is the normalized compiler
// version; `banner` is the first line of the vendor version output.
struct ToolchainInstall {
    ToolchainCandidate candidate;
    std::string program;
    std::string version;
    std::string banner;
    std::string problem;
    bool usable = false;
};

// Result of probing Clang. `program`/`version` describe the newest installed
// version; `problem` explains why an unusable install cannot be used.
struct CandidateStatus {
    ToolchainCandidate candidate;
    std::string program;
    std::string version;
    std::string banner;
    std::string problem;
    bool found = false;
    bool usable = false;
};

// The Clang candidate, in the shape the command surface and tests expect.
std::vector<ToolchainCandidate> toolchainCandidates();

// Extra driver flags this machine needs for the driver to work at all.
//
// A stock Windows LLVM install defaults to the MSVC target. Beta one targets
// MinGW-w64 GNU (`x86_64-w64-windows-gnu` or the matching machine
// architecture), so the driver is given the GNU triple and, when needed, the
// MinGW-w64 sysroot prefix. The returned flags are the ones verified by
// compiling, linking and running a probe program, so the probe and the real
// build always agree. Empty on POSIX when the driver's default target is
// already correct.
std::vector<std::string> toolchainTargetFlags(const std::string& program);

// Parses and compares compiler versions. Missing patch components become zero.
std::string normalizeCompilerVersion(std::string_view text);
int compareCompilerVersions(const std::string& left, const std::string& right);

// Every installed supported Clang version, newest first. `validate` runs the
// tiny compile-link-run probe for each version; without it, entries describe
// what was found and parsed. Never copies or installs a compiler.
std::vector<ToolchainInstall> discoverToolchainVersions(
    const ToolchainCandidate& candidate, bool validate);

// Locates the newest installed Clang and reports its status.
CandidateStatus probeToolchainCandidate(const ToolchainCandidate& candidate,
                                        bool validate);

// Probes one exact program (used after a version is chosen).
CandidateStatus probeToolchainProgram(const ToolchainCandidate& candidate,
                                      const std::string& program,
                                      bool validate);

bool validVersionSpec(const std::string& version);
int minimumClangMajor();

// Minimal single-select menu. A TTY uses arrow keys and Enter (q or Esc
// cancels); a pipe reads one line: a 1-based row number or one of `keys`.
// Returns the chosen index, or -1 when `cancelled` was set (q/Esc/EOF/empty).
// -----------------------------------------------------------------------------
int runMenu(const std::string& title, const std::vector<std::string>& rows,
            const std::vector<std::string>& keys, int initial, bool& cancelled);

}  // namespace cp3::cli
