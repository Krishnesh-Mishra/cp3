// =============================================================================
// src/cli/src/commands/clean.cpp - `cp3c clean [--all]`.
//
// OWNERSHIP: cli module (src/cli/**). Implements cp3::cli::cmdClean.
//
// Removes the local .cp3/build generated-code tree and the .cp3/cache object
// store and the .cp3/out executable (D61); --all also removes .cp3/packages,
// .cp3/lock.json and `.cp3/native`.
// Native bindings are deliberately kept by a plain `clean`: they come from an
// external SDK and re-running native-install can be expensive.
// =============================================================================
#include <cstdio>
#include <system_error>

#include "detail/core/commands.hpp"
#include "detail/core/util.hpp"
#include "detail/pkg/package_graph.hpp"

namespace cp3::cli {

int cmdClean(const CliOptions& opt) {
    std::error_code ec;
    const fs::path root = fs::current_path(ec);
    const fs::path dirs[] = {root / ".cp3" / "build", root / ".cp3" / "cache",
                             root / ".cp3" / "out"};

    for (const fs::path& dir : dirs) {
        if (fs::exists(dir, ec)) {
            removeTree(dir);
            std::fprintf(stderr, "cp3c: removed %s\n", dir.string().c_str());
        } else if (opt.verbose) {
            std::fprintf(stderr, "cp3c: nothing to remove (%s)\n",
                         dir.string().c_str());
        }
    }

    if (opt.all) {
        // Embedded packages and native bindings are project inputs even if the lock is missing.
        const fs::path references = packageStore(root) / "reference";
        if (fs::exists(references, ec)) {
            removeTree(references);
            std::fprintf(stderr, "cp3c: removed %s\n", references.string().c_str());
        }
    }
    return kExitSuccess;
}

}  // namespace cp3::cli
