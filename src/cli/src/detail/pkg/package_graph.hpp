#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "detail/pkg/json.hpp"
#include "detail/archive/tar.hpp"

namespace cp3::cli {

using DependencyEdges = std::map<std::string, std::string>;

struct ResolvedPackage {
    std::string name;
    std::string version;
    std::string mode;
    JsonValue origin = JsonValue::object();
    std::string integrity;
    // The extracted tree digest also detects edits to cached reference files.
    std::string snapshotIntegrity;
    DependencyEdges dependencies;
};

struct PackageLock {
    DependencyEdges direct;
    JsonValue requirements = JsonValue::object();
    JsonValue devDependencies = JsonValue::object();
    JsonValue native = JsonValue::object();
    std::map<std::string, ResolvedPackage> packages;
};

bool validPackageName(std::string_view name);
bool portablePackagePath(std::string_view path);
bool validArtifactHash(std::string_view hash);
bool validPackageVersion(std::string_view version);
std::string fieldString(const JsonValue& value, std::string_view key);
bool readJsonFile(const std::filesystem::path& path, JsonValue& value, std::string& err);

bool packageLockExists(const std::filesystem::path& root);
bool readPackageLock(const std::filesystem::path& root, PackageLock& lock, std::string& err);
bool validatePackageLock(const PackageLock& lock, std::string& err);
bool validateLockedRequirements(const std::filesystem::path& root, const JsonValue& manifest,
                                std::string& err);
bool verifyLockedNativeSnapshots(const std::filesystem::path& root, const PackageLock& lock,
                                 std::string& err);
JsonValue packageLockJson(const PackageLock& lock);
bool writePackageLock(const std::filesystem::path& root, const PackageLock& lock, std::string& err);
std::filesystem::path packageStore(const std::filesystem::path& root);
std::string embeddedPackageKey(const std::string& owner, const std::string& alias,
                               const std::string& version);
std::string referencedPackageKey(const std::string& repositoryId, const std::string& name,
                                 const std::string& version);
// Returns true if an ancestor has a v2 lock, even when the import is missing.
bool resolveScopedPackage(const std::filesystem::path& owner, const std::string& alias,
                          std::filesystem::path& result);
void pruneUnreachablePackages(PackageLock& lock);

// Copy and verify portable package snapshot files. Generated build/reference
// trees are excluded by the caller when creating the snapshot.
bool snapshotFiles(const std::filesystem::path& root, std::vector<TarEntry>& files,
                   std::string& err);
bool writeSnapshotFiles(const std::filesystem::path& root, const std::vector<TarEntry>& files,
                        std::string& err);
std::string snapshotHash(const std::vector<TarEntry>& files);
bool snapshotHash(const std::filesystem::path& root, std::string& hash, std::string& err);

}  // namespace cp3::cli
