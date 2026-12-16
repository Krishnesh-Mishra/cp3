// =============================================================================
// src/cli/src/detail/package_json.hpp - package.json helpers DECLARATIONS.
//
// OWNERSHIP: cli module (src/cli/**). PRIVATE header.
//
// Definitions live in src/cli/src/pkg/package_json.cpp (STYLE.md §3/§8: headers
// declare, `.cpp` defines).
//
// Shared by `build` (package vs application), `pack` and `install`. Field
// defaults follow CLI-README §5.1: `name` falls back to the project directory
// name, `version` to "0.0.0", `main` to src/index.cp3 or src/main.cp3, and an
// absent (or unparsable) `type` means "application".
// =============================================================================
#pragma once

#include <filesystem>
#include <string>

#include "cp3/host/options.hpp"
#include "detail/pkg/json.hpp"

namespace cp3::cli {

// Nearest ancestor of `startDir` (itself included) containing package.json.
// Returns false and leaves `root` untouched when there is none.
bool findPackageRoot(const std::filesystem::path& startDir,
                     std::filesystem::path& root);

// Reads + parses `<root>/package.json`; false with a message in `err` when the
// file is missing or not valid JSON.
bool loadPackageJson(const std::filesystem::path& root, JsonValue& out,
                     std::string& err);

// True when package.json declares `"type": "package"`.
bool isPackageProject(const std::filesystem::path& root);

// True when the project wants the native bindings' runtime DLLs copied next to
// the executable. The default is true; package.json's
// `"build": { "bundleNativeDlls": false }` turns the copying off.
bool bundleNativeDlls(const std::filesystem::path& root);

std::string packageName(const JsonValue& manifest,
                        const std::filesystem::path& root);
std::string packageVersion(const JsonValue& manifest);
std::string packageMain(const JsonValue& manifest);

// Validates the manifest at `root`. A standalone project can omit its
// manifest. The retired `typeSystem` field is a hard error (any value), as
// is a `strictNumericCasts` field (removed in v0.3.0). Returns false and
// fills `err` (a `package.json: ...`-prefixed message) when the manifest
// must be fixed; the caller reports it as a CLI-level error.
bool validateProjectManifest(const std::filesystem::path& root, std::string& err);
bool validateProjectManifestFields(const JsonValue& manifest, std::string& err);

// Slice A: reads `{"compiler": {"allowPerfCost": [...]}}` from a manifest.
// On success `out` holds the acknowledged categories (empty when the field
// is absent). An unknown category is a hard error in the retired-key style
// (`package.json: unknown allowPerfCost category ... (CP3424)`, listing the
// valid categories and a did-you-mean for near misses within edit
// distance 2); a non-array/non-string shape is likewise a hard error.
bool readAllowPerfCost(const JsonValue& manifest,
                       std::vector<std::string>& out, std::string& err);

// The same reader over `<root>/package.json`. A root with no manifest (or
// an empty root) yields an empty list and success; a manifest that exists
// but cannot be read/parsed, or carries an invalid allowPerfCost, fails
// with the reader's error text.
bool allowPerfCostForRoot(const std::filesystem::path& root,
                          std::vector<std::string>& out, std::string& err);

}  // namespace cp3::cli
