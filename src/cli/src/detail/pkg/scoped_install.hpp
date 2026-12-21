#pragma once

#include "detail/core/commands.hpp"

namespace cp3::cli {
int cmdScopedInstall(const CliOptions& options);
int cmdScopedUpdate(const CliOptions& options);
int cmdPackageRemove(const CliOptions& options);
int cmdPackageTree(const CliOptions& options);
bool stageScopedPackageLink(const fs::path& workspace, const fs::path& artifact,
                            const std::string& alias, bool reuse, fs::path& target, std::string& err);
}
