#pragma once

#include "detail/pkg/cp3pak.hpp"
#include "detail/pkg/package_graph.hpp"

namespace cp3 { class ModuleGraph; }

namespace cp3::cli {

// Author manifest and lock become portable archive metadata and members.
bool collectPackagePayload(const std::filesystem::path& root,
                           const JsonValue& author, const ModuleGraph* graph,
                           Cp3pakManifest& manifest, std::vector<TarEntry>& members,
                           std::string& err);

// Read an archive and normalize supported legacy metadata to the portable
// package representation. Archive integrity is checked separately.
bool readPackagePayload(const std::filesystem::path& archive, Cp3pakManifest& manifest,
                        std::vector<TarEntry>& members, std::string& err);

JsonValue referenceDescriptor(const ResolvedPackage& node, const std::string& requirement);

}  // namespace cp3::cli
