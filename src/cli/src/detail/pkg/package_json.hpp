// =============================================================================
// src/cli/src/detail/pkg/package_json.hpp - package.json helpers DECLARATIONS.
//
// OWNERSHIP: cli module (src/cli/**). PRIVATE header.
//
// Definitions live in src/cli/src/pkg/manifest/package_json.cpp (STYLE.md §3/§8: headers
// declare, `.cpp` defines).
//
// Shared by application and package builds and dependency installation.
// Missing fields default to the directory name, version 0.0.0, entry
// src/index.cp3 and type application.
// =============================================================================
#pragma once

#include <filesystem>
#include <string>

#include "cp3/host/options.hpp"
#include "detail/pkg/json.hpp"

namespace cp3::cli {

// Nearest ancestor of `startDir` (itself included) containing config/package.json.
// Returns false and leaves `root` untouched when there is none.
bool findPackageRoot(const std::filesystem::path& startDir,
                     std::filesystem::path& root);

// Read config/package.json for an author project or cp3pak.json for an
// installed snapshot. Attach build options to the in-memory copy only.
bool loadPackageJson(const std::filesystem::path& root, JsonValue& out,
                     std::string& err);

// True when package.json declares `"type": "package"`.
bool isPackageProject(const std::filesystem::path& root);

// Copy native runtimes next to the executable unless the effective profile
// sets output.bundleNativeLibraries to false.
bool bundleNativeDlls(const std::filesystem::path& root);

std::string packageName(const JsonValue& manifest,
                        const std::filesystem::path& root);
std::string packageVersion(const JsonValue& manifest);
std::string packageMain(const JsonValue& manifest);

// Validates the manifest at `root`. A standalone project can omit its
// manifest. Returns false and
// fills `err` (a `config/package.json: ...`-prefixed message) when the manifest
// must be fixed; the caller reports it as a CLI-level error.
bool validateProjectManifest(const std::filesystem::path& root, std::string& err);
bool validateProjectManifestFields(const JsonValue& manifest, std::string& err);

// Validate compiler.allowPerfCost on the effective build settings. CP3424
// includes a spelling suggestion for unrecognized categories.
bool readAllowPerfCost(const JsonValue& manifest,
                       std::vector<std::string>& out, std::string& err);

// Read the owning project's configured categories. Standalone source files
// have no project-level acknowledgements.
bool allowPerfCostForRoot(const std::filesystem::path& root,
                          std::vector<std::string>& out, std::string& err);

}  // namespace cp3::cli
