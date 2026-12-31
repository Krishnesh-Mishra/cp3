#pragma once

#include "detail/core/commands.hpp"
#include "detail/pkg/json.hpp"

namespace cp3::cli {
// Resolve once before hooks and before starting any compiler worker.
bool configureProject(const std::string& command, CliOptions& opt, std::string& err);
const JsonValue* activeBuild(const std::filesystem::path& root);
bool readBuildSettings(const std::filesystem::path& root, JsonValue& settings, std::string& err);
std::filesystem::path configuredExecutable(const CliOptions& opt, std::filesystem::path path);
}  // namespace cp3::cli
