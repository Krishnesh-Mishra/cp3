// =============================================================================
// src/cli/src/commands/pack.cpp - `cp3c build` for `"type": "package"` projects.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail::packProject.
//
// Writes the v4 portable package archive and generated intermediates.
// =============================================================================
#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "cp3/modules.hpp"

#include "detail/cache/cache.hpp"
#include "detail/cache/cache_binary.hpp"
#include "detail/core/commands.hpp"
#include "detail/pkg/cp3pak.hpp"
#include "detail/pkg/json.hpp"
#include "detail/pkg/native_pack.hpp"
#include "detail/pkg/package_json.hpp"
#include "detail/pkg/package_payload.hpp"
#include "detail/pkg/signatures.hpp"
#include "detail/pkg/source_closure.hpp"
#include "detail/archive/tar.hpp"
#include "detail/core/util.hpp"

namespace cp3::cli {

namespace detail {

namespace {

// Refuses the properties of a package build this build cannot honor.
// Returns kExitSuccess when packing may proceed.
int checkPackManifest(const std::string& entryText, const Program& program) {
    // A package may surface its API through a default export
    // (`export default { ... }`, `export default Counter`) or through named
    // exports (`export class Counter`, `export { Counter }`); either form
    // packs cleanly because the consumer compiles the authored sources.
    if (!hasPackageExportSurface(program)) {
        std::fprintf(stderr,
                     "cp3c: %s: 'type: package' projects need an "
                     "`export default { ... }`, `export class <Name>` or an "
                     "`export { ... }` in the entry file (CLI-README "
                     "§5.2); no .cp3pak was produced\n",
                     entryText.c_str());
        return kExitCompileError;
    }
    return kExitSuccess;
}

// Intermediates mirror the application pipeline: .cp3/build/<module>.{cpp,hpp}
bool writeIntermediates(const PackInput& input, const fs::path& projectRoot,
                        std::string& err) {
    const fs::path moduleBase =
        projectRoot / ".cp3" / "build" / fs::path(*input.moduleName);
    std::error_code ec;
    fs::create_directories(moduleBase.parent_path(), ec);
    if (ec) {
        err = "cannot create " + moduleBase.parent_path().string() + " (" +
              ec.message() + ")";
        return false;
    }
    if (!writeTextFile(moduleBase.string() + ".cpp", input.module->source,
                       nullptr) ||
        !writeTextFile(moduleBase.string() + ".hpp", input.module->header,
                       nullptr)) {
        err = "cannot write build intermediates under " +
              (projectRoot / ".cp3" / "build").string();
        return false;
    }
    return true;
}

// The package's manifest and the optional `build.cacheBinary` plan. The
// field is accepted but IGNORED for source packages: a warning keeps the
// build green, and the value is still parsed so a malformed one is reported
// - as a warning, never a hard error.
bool readPackManifest(const fs::path& projectRoot, JsonValue& manifest,
                      std::string& err) {
    if (!loadPackageJson(projectRoot, manifest, err)) return false;
    std::error_code ec;
    if (fs::is_directory(projectRoot / "native", ec)) return true;
    CacheBinaryPlan plan;
    std::string planErr;
    if (!parseCacheBinary(manifest, plan, planErr)) {
        std::fprintf(stderr,
                     "cp3c: warning: build.cacheBinary is ignored for "
                     "source packages (no cached binary is produced or "
                     "needed): %s\n",
                     planErr.c_str());
        return true;
    }
    if (plan.requested) {
        std::fprintf(stderr,
                     "cp3c: warning: build.cacheBinary is ignored for "
                     "source packages (no cached binary is produced or "
                     "needed)\n");
    }
    return true;
}

}  // namespace

int packProject(const PackInput& input) {
    const fs::path projectRoot = findProjectRoot(*input.entryPath);

    JsonValue manifest;
    std::string err;
    if (!readPackManifest(projectRoot, manifest, err)) {
        std::fprintf(stderr, "cp3c: %s\n", err.c_str());
        return kExitCompileError;
    }

    const int policy =
        checkPackManifest(input.entryPath->string(), *input.program);
    if (policy != kExitSuccess) return policy;

    // Resolve the members first: a package that escapes its root produces
    // nothing, not even intermediates or an empty .cp3/out directory entry.
    std::vector<TarEntry> entries;
    Cp3pakManifest package;
    if (!collectPackagePayload(projectRoot, manifest, input.graph, package, entries, err)) {
        std::fprintf(stderr, "cp3c: %s\n", err.c_str());
        return kExitCompileError;
    }
    if (!writeIntermediates(input, projectRoot, err)) {
        std::fprintf(stderr, "cp3c: %s\n", err.c_str());
        return kExitCompileError;
    }

    const fs::path outDir = input.opt->outputDirectory.empty() ? projectRoot / ".cp3" / "out"
                                                              : fs::path(input.opt->outputDirectory);
    std::error_code ec;
    fs::create_directories(outDir, ec);
    if (ec) {
        std::fprintf(stderr, "cp3c: cannot create %s (%s)\n",
                     outDir.string().c_str(), ec.message().c_str());
        return kExitCompileError;
    }
    const fs::path pakPath = outDir / ((input.opt->outputName.empty() ? package.name : input.opt->outputName) + ".cp3pak");
    if (!writeCp3pak(pakPath, package, entries, err)) {
        std::fprintf(stderr, "cp3c: %s\n", err.c_str());
        return kExitCompileError;
    }

    if (input.opt->verbose) {
        std::fprintf(stderr, "cp3c: %zu archive members, formatVersion %d\n",
                     entries.size() + 1, kCp3pakFormatVersion);
    }
    std::fprintf(stderr, "cp3c: packed %s (%s %s)\n", pakPath.string().c_str(),
                 package.name.c_str(), package.version.c_str());
    return kExitSuccess;
}

}  // namespace detail

}  // namespace cp3::cli
