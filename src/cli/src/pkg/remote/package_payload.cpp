#include "detail/pkg/package_payload.hpp"

#include <algorithm>
#include <set>
#include <system_error>

#include "cp3/modules.hpp"
#include "detail/cache/package_cache.hpp"
#include "detail/core/commands.hpp"
#include "detail/core/semver.hpp"
#include "detail/core/util.hpp"
#include "detail/pkg/package_json.hpp"
#include "detail/pkg/native_pack.hpp"
#include "detail/pkg/source_closure.hpp"
#include "detail/native/native_project.hpp"
#include "detail/toolchain/pipeline.hpp"

namespace cp3::cli {
namespace {
namespace fs = std::filesystem;

bool truthField(const JsonValue& object, std::string_view key) {
    const JsonValue* value = object.find(key);
    return value && value->type == JsonValue::Type::Bool && value->boolean;
}

bool validPayloadMember(std::string_view path) {
    constexpr std::string_view embedded = ".cp3/packages/embedded/";
    // Each embedded package owns a fresh scope. Its installed lock must
    // always come from the consumer's resolver, never an authored archive.
    while (path.starts_with(embedded)) {
        path.remove_prefix(embedded.size());
        const auto aliasEnd = path.find('/');
        if (aliasEnd == std::string_view::npos || !validPackageName(path.substr(0, aliasEnd))) return false;
        path.remove_prefix(aliasEnd + 1);
        const auto versionEnd = path.find('/');
        if (versionEnd == std::string_view::npos || !validPackageVersion(path.substr(0, versionEnd))) return false;
        path.remove_prefix(versionEnd + 1);
    }
    return !path.starts_with("config/") && path != "lock.json" && path != "package.json" &&
           (!path.starts_with(".cp3/") || path.starts_with(".cp3/native/"));
}

JsonValue portableMetadata(const JsonValue& author) {
    JsonValue result = JsonValue::object();
    for (const char* key : {"description", "author", "license", "engines", "compiler", "bin"}) {
        if (const auto* field = author.find(key)) result.set(key, *field);
    }
    return result;
}

bool addFile(const fs::path& root, const std::string& name,
             std::vector<TarEntry>& files, std::string& err) {
    if (name.starts_with("config/") || !portablePackagePath(name) || name == "package.json" || name == "lock.json" ||
        name == "cp3pak.json" || name.starts_with(".cp3/")) {
        err = "invalid published file path '" + name + "'";
        return false;
    }
    if (std::any_of(files.begin(), files.end(), [&](const auto& item) { return item.name == name; }))
        return true;
    std::string data;
    std::error_code ec;
    const auto target = fs::weakly_canonical(root / fs::path(name), ec);
    const auto canonicalRoot = fs::weakly_canonical(root, ec);
    const auto relative = target.lexically_relative(canonicalRoot).generic_string();
    if (ec || !portablePackagePath(relative) || !readTextFile(target, data)) {
        err = "cannot read published file '" + name + "'";
        return false;
    }
    files.push_back({name, std::move(data)});
    return true;
}

bool appendExtras(const fs::path& root, const JsonValue& author,
                  std::vector<TarEntry>& files, std::string& err) {
    for (const auto* name : {"README.md", "LICENSE", "LICENSE.md", "NOTICE"}) {
        std::error_code ec;
        if (fs::is_regular_file(root / name, ec) && !addFile(root, name, files, err)) return false;
    }
    const auto* build = author.find("build");
    if (const auto* extra = build ? build->arrayField("files") : nullptr) {
        for (const auto& item : extra->array) {
            if (!item.isString() || !addFile(root, item.string, files, err)) return false;
        }
    }
    if (const auto* bin = author.find("bin"); bin && bin->isObject()) {
        for (const auto& item : bin->values) {
            if (!item.isString() || !addFile(root, item.string, files, err)) return false;
        }
    }
    return true;
}

bool describeDependencies(const fs::path& root, const PackageLock& lock, const DependencyEdges& edges,
                          const JsonValue& requirements, bool bundleAll,
                          std::vector<TarEntry>& members, JsonValue& references, std::string& err);

bool embedPackage(const fs::path& root, const PackageLock& lock, const std::string& alias,
                  const std::string& key, bool bundleAll, std::vector<TarEntry>& members,
                  std::string& err) {
    const auto& node = lock.packages.at(key);
    const fs::path path = packageStore(root) / fs::path(key);
    std::vector<TarEntry> own;
    if (!snapshotFiles(path, own, err)) return false;
    const auto actual = snapshotHash(own);
    const auto expected = node.mode == "embedded" ? node.integrity : node.snapshotIntegrity;
    if (expected.empty() || expected != actual) {
        err = "package snapshot integrity mismatch for '" + key + "'";
        return false;
    }
    JsonValue metadata;
    if (!readJsonFile(path / "cp3pak.json", metadata, err)) return false;
    const JsonValue* versions = metadata.find("dependencies");
    JsonValue empty = JsonValue::object();
    JsonValue refs = JsonValue::object();
    if (!describeDependencies(root, lock, node.dependencies, versions ? *versions : empty,
                              bundleAll, own, refs, err)) return false;
    // Existing children are re-added from the resolved graph. They may include
    // new embedded references when full bundling is selected.
    metadata.set("dependencies", std::move(refs));
    const std::string prefix = ".cp3/packages/" + embeddedPackageKey("", alias, node.version) + "/";
    std::set<std::string> names;
    for (auto it = own.rbegin(); it != own.rend(); ++it) {
        if (it->name == "cp3pak.json" || it->name == "package.json" || it->name == "lock.json") continue;
        if (names.insert(it->name).second)
            members.push_back({prefix + it->name, std::move(it->data)});
    }
    members.push_back({prefix + "cp3pak.json", metadata.dump()});
    return true;
}

bool describeDependencies(const fs::path& root, const PackageLock& lock, const DependencyEdges& edges,
                          const JsonValue& requirements, bool bundleAll,
                          std::vector<TarEntry>& members, JsonValue& references, std::string& err) {
    for (const auto& [alias, key] : edges) {
        const auto& node = lock.packages.at(key);
        if (node.mode == "embedded" || bundleAll) {
            if (!embedPackage(root, lock, alias, key, bundleAll, members, err)) return false;
            continue;
        }
        std::string requirement = node.version;
        if (const auto* value = requirements.find(alias)) {
            if (value->isString() && validPackageRequirement(value->string))
                requirement = value->string;
            else if (const auto* spec = value->stringField("requirement")) requirement = *spec;
        }
        if (!packageVersionSatisfies(node.version, requirement)) {
            err = "locked version of '" + alias + "' does not satisfy " + requirement;
            return false;
        }
        references.set(alias, referenceDescriptor(node, requirement));
    }
    return true;
}

bool collectSources(const fs::path& root, const JsonValue& author, const ModuleGraph* graph,
                    std::vector<TarEntry>& members, std::string& err) {
    const auto main = packageMain(author);
    if (!portablePackagePath(main)) { err = "invalid package main path"; return false; }
    if (graph) {
        if (!collectRelativeClosure(*graph, root, members, err)) return false;
    } else {
        SourceManager sources;
        SourceFile* file = nullptr;
        if (!loadEntrySource((root / fs::path(main)).string(), sources, file, err)) return false;
        CollectingDiagnosticSink sink;
        const auto ownGraph = loadModuleGraph(sources, *file, sink);
        if (!ownGraph || !collectRelativeClosure(*ownGraph, root, members, err)) return false;
    }
    return appendExtras(root, author, members, err);
}
}  // namespace

JsonValue referenceDescriptor(const ResolvedPackage& node, const std::string& requirement) {
    JsonValue result = JsonValue::object(), source = JsonValue::object(), tested = JsonValue::object();
    result.set("name", JsonValue::text(node.name));
    result.set("requirement", JsonValue::text(requirement));
    for (const char* key : {"kind", "repositoryId", "repository"}) {
        if (const auto* value = node.origin.find(key)) source.set(key, *value);
    }
    tested.set("version", JsonValue::text(node.version));
    tested.set("tag", JsonValue::text(fieldString(node.origin, "tag")));
    tested.set("asset", JsonValue::text(fieldString(node.origin, "asset")));
    tested.set("integrity", JsonValue::text(node.integrity));
    result.set("source", std::move(source));
    result.set("tested", std::move(tested));
    return result;
}

bool collectPackagePayload(const fs::path& root, const JsonValue& author, const ModuleGraph* graph,
                           Cp3pakManifest& manifest, std::vector<TarEntry>& members, std::string& err) {
    manifest = {};
    manifest.formatVersion = 4;
    manifest.name = packageName(author, root);
    manifest.version = packageVersion(author);
    manifest.main = packageMain(author);
    if (!validPackageName(manifest.name)) {
        err = "package name '" + manifest.name + "' is not usable in a portable package";
        return false;
    }
    if (!validPackageVersion(manifest.version) || !portablePackagePath(manifest.main)) {
        err = "package requires a full semantic version and relative entry point";
        return false;
    }
    manifest.metadata = portableMetadata(author);
    PackageLock lock;
    if (!readPackageLock(root, lock, err) || !verifyLockedNativeSnapshots(root, lock, err) ||
        !validateLockedRequirements(root, author, err)) return false;
    const JsonValue* requirements = &lock.requirements;
    JsonValue empty = JsonValue::object();
    if (requirements && !requirements->isObject()) { err = "dependencies must be an object"; return false; }
    if (requirements) {
        for (const auto& alias : requirements->keys) {
            if (!lock.direct.contains(alias)) {
                err = "dependency '" + alias + "' is not locked; run cp3 install before packing";
                return false;
            }
        }
    }
    JsonValue refs = JsonValue::object();
    auto runtime = lock.direct;
    for (const auto& name : lock.devDependencies.keys) runtime.erase(name);
    if (!collectSources(root, author, graph, members, err) ||
        !describeDependencies(root, lock, runtime, requirements ? *requirements : empty,
                              truthField(author, "bundleDependencies"), members, refs, err)) return false;
    manifest.metadata.set("dependencies", std::move(refs));
    auto ids = nativeBindingIdsInDirectory(root);
    JsonValue native = JsonValue::arrayValue();
    for (const auto& id : ids) native.array.push_back(JsonValue::text(id));
    if (!collectNativeBindingMembers(root, ids, members, err) ||
        !bundleNativeProjects(root, author, members, err)) return false;
    manifest.metadata.set("native", std::move(native));
    return true;
}

bool readPackagePayload(const fs::path& archive, Cp3pakManifest& manifest,
                        std::vector<TarEntry>& members, std::string& err) {
    if (!readCp3pak(archive, manifest, members, err)) return false;
    if (manifest.formatVersion == 3) {
        const auto author = std::find_if(members.begin(), members.end(), [](const auto& member) {
            return member.name == "package.json";
        });
        JsonValue doc;
        if (author == members.end() || !JsonValue::parse(author->data, doc, err) ||
            !validateProjectManifestFields(doc, err)) return false;
        if (packageName(doc, archive.parent_path()) != manifest.name ||
            packageVersion(doc) != manifest.version) {
            err = "legacy archive manifest identity does not match package.json";
            return false;
        }
        if (const auto* deps = doc.find("dependencies"); deps && !deps->keys.empty()) {
            err = "legacy package has unpinned dependencies; rebuild it with the new package manager";
            return false;
        }
        if (!checkPackageUsable(manifest.name, manifest.version, doc,
                                archiveHasPlatformCache(members, currentPlatform()), err)) return false;
        manifest.metadata = portableMetadata(doc);
        JsonValue native = JsonValue::arrayValue();
        for (const auto& id : nativeBindingIdsInArchive(members)) native.array.push_back(JsonValue::text(id));
        manifest.metadata.set("native", std::move(native));
        manifest.metadata.set("dependencies", JsonValue::object());
        manifest.formatVersion = 4;
        members.erase(author);
    }
    if (!validPackageName(manifest.name) || !validPackageVersion(manifest.version) ||
        !portablePackagePath(manifest.main) ||
        std::none_of(members.begin(), members.end(), [&](const auto& file) { return file.name == manifest.main; })) {
        err = "invalid package identity or missing entry '" + manifest.main + "'";
        return false;
    }
    for (const auto& member : members) {
        if (!validPayloadMember(member.name)) {
            err = "archive contains nonportable package member '" + member.name + "'";
            return false;
        }
    }
    return true;
}
}  // namespace cp3::cli
