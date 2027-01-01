// =============================================================================
// src/cli/src/commands/arguments.cpp - command-line option parsing DEFINITIONS.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/arguments.hpp.
//
// Kept apart from the dispatcher (src/cli.cpp) so each unit stays inside the
// STYLE.md file-size budget: this file owns flags and value options, cli.cpp
// owns command routing and usage.
// =============================================================================
#include "detail/core/arguments.hpp"

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "detail/core/util.hpp"
#include "detail/editor/editor_plugin.hpp"

namespace cp3::cli {

// Parses "<MB>" or "<N%>" into a megabyte cap. Returns false when malformed.
bool parseMaxMemory(const std::string& value, std::uint64_t& outMb) {
    if (value.empty()) return false;
    if (value.back() == '%') {
        const std::string number = value.substr(0, value.size() - 1);
        if (number.empty()) return false;
        char* end = nullptr;
        const double pct = std::strtod(number.c_str(), &end);
        if (end == number.c_str() || *end != '\0' || !std::isfinite(pct) || pct <= 0.0 || pct > 100.0) return false;
        const std::uint64_t total = cp3::cli::totalPhysicalMemoryMb();
        if (total == 0) return false;
        outMb = static_cast<std::uint64_t>(static_cast<double>(total) * pct / 100.0);
        if (outMb == 0) outMb = 1;
        return true;
    }
    char* end = nullptr;
    errno = 0;
    const long mb = std::strtol(value.c_str(), &end, 10);
    if (end == value.c_str() || *end != '\0' || mb <= 0 || errno == ERANGE) return false;
    outMb = static_cast<std::uint64_t>(mb);
    return true;
}

namespace {

// Simple boolean flags shared by every command. Returns true when `t` matched.
bool matchFlag(const std::string& t, cp3::cli::CliOptions& opt, bool& sawRelease,
               bool& sawDebug, bool& sawIncremental) {
    if (t == "--release") {
        sawRelease = true;
        opt.compile.profile = cp3::BuildProfile::Release;
        return true;
    }
    if (t == "--debug") {
        sawDebug = true;
        opt.compile.profile = cp3::BuildProfile::Debug;
        return true;
    }
    if (t == "--incremental") {
        sawIncremental = true;
        opt.compile.profile = cp3::BuildProfile::Incremental;
        return true;
    }
    if (t == "--no-lto") { opt.noLto = true; return true; }
    if (t == "--no-native") { opt.noNativeIsa = true; return true; }
    if (t == "--no-unroll") { opt.noUnrollLoops = true; return true; }
    if (t == "--strict-fp") { opt.strictFp = true; return true; }
    if (t == "--no-pgo") { opt.noPgo = true; return true; }
    if (t == "--pgo-generate") { opt.pgoGenerate = true; return true; }
    if (t == "--verbose" || t == "-v") { opt.verbose = true; return true; }
    if (t == "--report") { opt.reportCycle = true; return true; }
    if (t == "--show-runtime" || t == "--show") {
        opt.showRuntime = true;
        return true;
    }
    if (t == "--all") { opt.all = true; return true; }
    if (t == "--yes" || t == "-y") { opt.yes = true; return true; }
    if (t == "--once") { opt.once = true; return true; }
    if (t == "--auto") { opt.autoSelect = true; return true; }
    if (cp3::cli::matchEditorFlag(t, opt)) return true;
    if (t == "--force") { opt.force = true; return true; }
    if (t == "-f") { opt.force = true; return true; }
    if (t == "--dry-run") { opt.dryRun = true; return true; }
    if (t == "--json") { opt.json = true; return true; }
    if (t == "--list") { opt.listLinks = true; return true; }
    return false;
}

// Handles the package/init value-taking options. Split out of
// parseValueOption to keep both functions inside the STYLE.md budget.
bool parsePackageValueOption(const std::vector<std::string>& tokens,
                             std::size_t& i, cp3::cli::CliOptions& opt,
                             std::string& err) {
    const std::string& t = tokens[i];
    if (t == "--version" || cp3::cli::startsWith(t, "--version=")) {
        if (t == "--version") {
            if (i + 1 >= tokens.size()) { err = "--version requires a requirement"; return true; }
            opt.packageRequirement = tokens[++i];
        } else opt.packageRequirement = t.substr(std::strlen("--version="));
        if (opt.packageRequirement.empty()) err = "--version requires a requirement";
        return true;
    }
    if (t == "--type") {
        if (i + 1 >= tokens.size()) {
            err = "--type requires a value (application|package)";
            return true;
        }
        const std::string value = tokens[++i];
        if (value != "application" && value != "package") {
            err = "invalid --type '" + value +
                  "' (expected application or package)";
            return true;
        }
        opt.initType = value;
        return true;
    }
    if (t == "--description" || cp3::cli::startsWith(t, "--description=")) {
        std::string value;
        if (t == "--description") {
            if (i + 1 >= tokens.size()) {
                err = "--description requires a value";
                return true;
            }
            value = tokens[++i];
        } else {
            value = t.substr(std::strlen("--description="));
        }
        opt.initDescription = value;
        return true;
    }
    if (t == "--author" || cp3::cli::startsWith(t, "--author=")) {
        std::string value;
        if (t == "--author") {
            if (i + 1 >= tokens.size()) {
                err = "--author requires a value";
                return true;
            }
            value = tokens[++i];
        } else {
            value = t.substr(std::strlen("--author="));
        }
        opt.initAuthor = value;
        return true;
    }
    if (t == "--out" || cp3::cli::startsWith(t, "--out=")) {
        if (t == "--out") {
            if (i + 1 >= tokens.size()) {
                err = "--out requires a directory or file path";
                return true;
            }
            opt.outDir = tokens[++i];
        } else {
            opt.outDir = t.substr(std::strlen("--out="));
        }
        if (opt.outDir.empty()) err = "--out requires a directory or file path";
        return true;
    }
    if (t == "--name" || cp3::cli::startsWith(t, "--name=")) {
        if (t == "--name") {
            if (i + 1 >= tokens.size()) {
                err = "--name requires a value";
                return true;
            }
            opt.name = tokens[++i];
        } else {
            opt.name = t.substr(std::strlen("--name="));
        }
        if (opt.name.empty()) err = "--name requires a value";
        return true;
    }
    return false;
}

// Handles value-taking build and package options. Returns true when `t` was recognized; a malformed value is
// reported through `err` (the caller aborts). `i` is advanced past a separate
// value token.
bool parseValueOption(const std::vector<std::string>& tokens, std::size_t& i,
                      cp3::cli::CliOptions& opt, const std::string& command,
                      std::string& err) {
    const std::string& t = tokens[i];
    if (t == "--max-memory" || cp3::cli::startsWith(t, "--max-memory=")) {
        std::string value;
        if (t == "--max-memory") {
            if (i + 1 >= tokens.size()) {
                err = "--max-memory requires a value (<MB> or <N%>)";
                return true;
            }
            value = tokens[++i];
        } else {
            value = t.substr(std::strlen("--max-memory="));
        }
        std::uint64_t mb = 0;
        if (!parseMaxMemory(value, mb)) {
            err = "invalid --max-memory value '" + value + "'";
            return true;
        }
        opt.compile.maxMemoryMb = mb;
        return true;
    }
    if (command == "editor-plugin" || command == "editor-plugins") {
        if (cp3::cli::matchEditorValueOption(tokens, i, opt, err)) return true;
    } else if (parsePackageValueOption(tokens, i, opt, err)) {
        return true;
    }
    if (t == "--opt-level" || cp3::cli::startsWith(t, "--opt-level=")) {
        std::string value;
        if (t == "--opt-level") {
            if (i + 1 >= tokens.size()) {
                err = "--opt-level requires a value (0-3, s or z)";
                return true;
            }
            value = tokens[++i];
        } else {
            value = t.substr(std::strlen("--opt-level="));
        }
        if (value != "0" && value != "1" && value != "2" && value != "3" &&
            value != "s" && value != "z") {
            err = "invalid --opt-level '" + value + "' (expected 0-3, s or z)";
            return true;
        }
        opt.optLevel = value;
        return true;
    }
    if (t == "--pgo" || cp3::cli::startsWith(t, "--pgo=")) {
        if (t == "--pgo") {
            if (i + 1 >= tokens.size()) {
                err = "--pgo requires a profile file";
                return true;
            }
            opt.pgoProfile = tokens[++i];
        } else {
            opt.pgoProfile = t.substr(std::strlen("--pgo="));
        }
        if (opt.pgoProfile.empty()) err = "--pgo requires a profile file";
        return true;
    }
    if (cp3::cli::startsWith(t, "--pgo-generate=")) {
        opt.pgoGenerate = true;
        opt.pgoGenerateDir = t.substr(std::strlen("--pgo-generate="));
        if (opt.pgoGenerateDir.empty()) {
            err = "--pgo-generate requires a directory";
        }
        return true;
    }
    return false;
}

}  // namespace

std::string parseOptions(const std::string& command,
                         const std::vector<std::string>& tokens,
                         CliOptions& opt) {
    bool sawRelease = false;
    bool sawDebug = false;
    bool sawIncremental = false;
    bool afterSeparator = false;

    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const std::string& t = tokens[i];

        if (afterSeparator) {
            opt.positionals.push_back(t);
            continue;
        }
        if (t == "--") {
            afterSeparator = true;
            continue;
        }
        if (t == "--ignore-version") { opt.ignoreVersion = true; continue; }
        if (t == "--no-hooks") { opt.noHooks = true; continue; }
        if (command == "install" && t == "--frozen") { opt.frozen = true; continue; }
        if (command == "install" && t == "--dev") { opt.devDependency = true; continue; }
        if (t == "--profile" || t.starts_with("--profile=")) {
            if (!opt.profileName.empty()) return "only one --profile may be specified";
            if (t == "--profile" && ++i == tokens.size()) return "--profile requires a name";
            opt.profileName = t == "--profile" ? tokens[i] : t.substr(10);
            if (opt.profileName.empty()) return "--profile requires a name";
            continue;
        }
        if (t == "--embed" || t == "--reference") {
            const std::string mode = t == "--embed" ? "embedded" : "reference";
            if (command != "install") return t + " requires 'install'";
            if (!opt.packageMode.empty() && opt.packageMode != mode)
                return "--embed and --reference are mutually exclusive";
            opt.packageMode = mode;
            continue;
        }
        if (matchFlag(t, opt, sawRelease, sawDebug, sawIncremental)) continue;

        std::string err;
        if (parseValueOption(tokens, i, opt, command, err)) {
            if (!err.empty()) return err;
            continue;
        }
        if (!t.empty() && t[0] == '-') {
            return "unknown option '" + t + "'";
        }
        opt.positionals.push_back(t);
    }

    if (static_cast<int>(sawRelease) + static_cast<int>(sawDebug) +
            static_cast<int>(sawIncremental) >
        1) {
        return "--release, --debug and --incremental are mutually exclusive";
    }
    if (sawRelease || sawDebug || sawIncremental) {
        if (!opt.profileName.empty()) return "--profile conflicts with an explicit profile flag";
        opt.profileName = sawRelease ? "release" : sawDebug ? "debug" : "incremental";
    }
    // `cp3 build` ships the optimized profile by default. `run`/`exec` keep
    // the fast incremental profile; `dev` only runs the frontend.
    if (command == "build" && !sawRelease && !sawDebug && !sawIncremental) {
        opt.compile.profile = cp3::BuildProfile::Release;
    }
    if (opt.pgoGenerate && !opt.pgoProfile.empty()) {
        return "--pgo and --pgo-generate are mutually exclusive";
    }
    return {};
}

}  // namespace cp3::cli
