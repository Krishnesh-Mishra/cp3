#pragma once

#include "detail/core/commands.hpp"

namespace cp3::cli {
int cmdScopedInstall(const CliOptions& options);
int cmdScopedUpdate(const CliOptions& options);
int cmdPackageRemove(const CliOptions& options);
int cmdPackageTree(const CliOptions& options);
}
