#include "detail/pkg/scoped_install.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <set>
#include <system_error>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include "cp3/host/native_bindings.hpp"
#include "detail/cache/checksum.hpp"
#include "detail/core/semver.hpp"
#include "detail/core/commands.hpp"
#include "detail/core/util.hpp"
#include "detail/cache/package_cache.hpp"
#include "detail/pkg/install.hpp"
#include "detail/pkg/github.hpp"
#include "detail/pkg/lockfile.hpp"
#include "detail/pkg/package_graph.hpp"
#include "detail/pkg/package_json.hpp"
#include "detail/pkg/package_payload.hpp"
#include "detail/pkg/native_pack.hpp"

namespace cp3::cli {
namespace {
namespace fs = std::filesystem;

bool fail(std::string& err, std::string message) {
    err = std::move(message);
    return false;
}

std::string folded(std::string value) {
    for (char& c : value) {
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    return value;
}

bool equalName(const std::string& a, const std::string& b) { return folded(a) == folded(b); }
bool githubUrl(const std::string& url) { return url.starts_with("https://github.com/"); }

JsonValue makeOrigin(const std::string& kind) {
    JsonValue origin = JsonValue::object();
    origin.set("kind", JsonValue::text(kind));
    return origin;
}

JsonValue remoteOrigin(const GithubRepositoryInfo& repo, const std::string& tag,
                       const std::string& asset) {
    JsonValue origin = makeOrigin("github-release");
    origin.set("repositoryId", JsonValue::text(repo.id));
    origin.set("repository", JsonValue::text("https://github.com/" + repo.canonical.fullName()));
    origin.set("tag", JsonValue::text(tag));
    origin.set("asset", JsonValue::text(asset));
    return origin;
}

struct MoveOperation {
    fs::path staged;
    fs::path destination;
    fs::path backup;
    bool hadPrevious = false;
    bool installed = false;
};

// MinGW's recursive directory iterator can stop advancing at MAX_PATH.
// A failed install still has a complete package tree under .cp3/tmp, so use
// extended paths for rollback cleanup as well as snapshot enumeration.
bool discardStagingTree(const fs::path& root) {
    std::error_code ec;
#ifdef _WIN32
    auto path = fs::absolute(root, ec).lexically_normal().make_preferred().wstring();
    if (ec) return false;
    if (!path.starts_with(L"\\\\?\\")) {
        if (path.starts_with(L"\\\\")) path = L"\\\\?\\UNC\\" + path.substr(2);
        else path = L"\\\\?\\" + path;
    }
    std::vector<fs::path> dirs{fs::path(path)};
    for (std::size_t i = 0; i < dirs.size(); ++i) {
        const auto dir = dirs[i];
        const auto attr = GetFileAttributesW(dir.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) {
            const auto error = GetLastError();
            return i == 0 && (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND);
        }
        if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) return false;
        if (attr & FILE_ATTRIBUTE_REPARSE_POINT) continue;  // remove the link itself
        WIN32_FIND_DATAW entry{};
        HANDLE search = FindFirstFileW((dir / L"*").c_str(), &entry);
        if (search == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_NOT_FOUND) continue;
            return false;
        }
        struct CloseSearch { HANDLE handle; ~CloseSearch() { FindClose(handle); } } guard{search};
        do {
            const fs::path name(entry.cFileName);
            if (name == L"." || name == L"..") continue;
            const auto child = dir / name;
            if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) dirs.push_back(child);
            else if (!DeleteFileW(child.c_str())) return false;
        } while (FindNextFileW(search, &entry));
        if (GetLastError() != ERROR_NO_MORE_FILES) return false;
    }
    for (auto dir = dirs.rbegin(); dir != dirs.rend(); ++dir)
        if (!RemoveDirectoryW(dir->c_str())) return false;
    return true;
#else
    fs::remove_all(root, ec);
    return !ec;
#endif
}

// A transaction owns a fresh workspace. It only replaces project files after
// the complete graph has been resolved and checked. All previous files are
// retained in the workspace until the new lock has been committed.
class Transaction {
public:
    explicit Transaction(const fs::path& root) : root_(root) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        base_ = root / ".cp3" / "tmp" / ("p" + std::to_string(stamp));
    }
    ~Transaction() {
        if (!base_.empty()) discardStagingTree(base_);
#ifdef _WIN32
        if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
#else
        if (handle_ >= 0) close(handle_);
#endif
    }

    bool open(std::string& err) {
        std::error_code ec;
        fs::create_directories(base_.parent_path(), ec);
        if (ec) return fail(err, "cannot create package transaction directory");
        const fs::path guard = base_.parent_path() / "package.lock";
#ifdef _WIN32
        handle_ = CreateFileW(guard.wstring().c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE)
            return fail(err, "another package operation is in progress");
#else
        handle_ = ::open(guard.c_str(), O_CREAT | O_RDWR, 0600);
        if (handle_ < 0 || flock(handle_, LOCK_EX | LOCK_NB) != 0)
            return fail(err, "another package operation is in progress");
#endif
        if (!fs::exists(journal(), ec)) return !ec;
        return recover(err);
    }

    const fs::path& base() const { return base_; }
    fs::path package(const std::string& key) const { return base_ / "packages" / fs::path(key); }

    void add(const fs::path& staged, const fs::path& destination) {
        operations_.push_back({staged, destination,
            base_ / "previous" / std::to_string(operations_.size())});
    }

    bool commit(std::string& err) {
        std::error_code ec;
        fs::create_directories(base_ / "previous", ec);
        if (ec) return fail(err, "cannot stage previous project state: " + ec.message());
        JsonValue plan = JsonValue::object(), operations = JsonValue::arrayValue();
        plan.set("stage", JsonValue::text(base_.lexically_relative(root_).generic_string()));
        for (auto& operation : operations_) {
            operation.hadPrevious = fs::exists(operation.destination, ec);
            if (ec) return fail(err, "cannot inspect prior package state");
            JsonValue item = JsonValue::object();
            item.set("from", JsonValue::text(operation.staged.lexically_relative(base_).generic_string()));
            item.set("to", JsonValue::text(operation.destination.lexically_relative(root_).generic_string()));
            item.set("hadPrevious", JsonValue::truth(operation.hadPrevious));
            operations.array.push_back(std::move(item));
        }
        plan.set("operations", std::move(operations));
        const auto planFile = base_ / "journal.json";
        if (!writeTextFile(planFile, plan.dump(), nullptr))
            return fail(err, "cannot stage transaction journal");
        fs::rename(planFile, journal(), ec);
        if (ec) return fail(err, "cannot record package transaction");
        for (auto& operation : operations_) {
            fs::create_directories(operation.destination.parent_path(), ec);
            if (ec) return rollback(err, ec);
            if (operation.hadPrevious) {
                fs::rename(operation.destination, operation.backup, ec);
                if (ec) return rollback(err, ec);
            }
            fs::rename(operation.staged, operation.destination, ec);
            if (ec) return rollback(err, ec);
            operation.installed = true;
        }
        fs::remove(journal(), ec);
        if (ec) return rollback(err, ec);
        return true;
    }

private:
    bool recover(std::string& err) {
        JsonValue recovery;
        if (!readJsonFile(journal(), recovery, err)) return false;
        const std::string relative = fieldString(recovery, "stage");
        const std::string prefix = ".cp3/tmp/p";
        if (!portablePackagePath(relative) || !relative.starts_with(prefix) ||
            relative.size() <= prefix.size() ||
            relative.find_first_not_of("0123456789", prefix.size()) != std::string::npos)
            return fail(err, "invalid package transaction recovery path");
        const fs::path prior = root_ / fs::path(relative);
        const auto* operations = recovery.arrayField("operations");
        if (!operations) return fail(err, "invalid package transaction journal");
        std::error_code ec;
        for (std::size_t i = operations->array.size(); i-- > 0;) {
            const auto& raw = operations->array[i];
            const auto from = fieldString(raw, "from"), to = fieldString(raw, "to");
            const auto* had = raw.find("hadPrevious");
            if (!portablePackagePath(from) || !portablePackagePath(to) || !had ||
                had->type != JsonValue::Type::Bool ||
                (to != "config/lock.json" &&
                 !to.starts_with(".cp3/packages/")) ||
                (from != "lock.json" &&
                 !from.starts_with("packages/")))
                return fail(err, "invalid package recovery operation");
            const auto staged = prior / fs::path(from);
            const auto destination = root_ / fs::path(to);
            const auto backup = prior / "previous" / std::to_string(i);
            if (fs::exists(backup, ec)) {
                if (fs::exists(destination, ec)) fs::rename(destination, staged, ec);
                if (!ec) fs::rename(backup, destination, ec);
            } else if (!had->boolean && !fs::exists(staged, ec) && fs::exists(destination, ec)) {
                fs::rename(destination, staged, ec);
            }
            if (ec) return fail(err, "could not recover interrupted package operation: " + ec.message());
        }
        fs::remove(journal(), ec);
        if (ec) return fail(err, "cannot clear package transaction journal");
        discardStagingTree(prior);
        return true;
    }

    bool rollback(std::string& err, std::error_code failure) {
        if (!recover(err)) {
            base_.clear();  // preserve recovery data until it can be restored
            return false;
        }
        return fail(err, "package transaction failed: " + failure.message());
    }

    fs::path journal() const { return root_ / ".cp3" / "tmp" / "package-transaction.json"; }
    fs::path root_, base_;
    std::vector<MoveOperation> operations_;
#ifdef _WIN32
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
    int handle_ = -1;
#endif
};

struct DownloadedPackage {
    Cp3pakManifest manifest;
    std::vector<TarEntry> members;
    JsonValue origin;
    std::string integrity;
};

struct ReferenceRequest {
    std::string alias;
    std::string name;
    std::string requirement;
    std::string repository;
    std::string repositoryId;
    std::string version;
    std::string tag;
    std::string asset;
    std::string integrity;
};

bool readReference(const std::string& alias, const JsonValue& value,
                   ReferenceRequest& request, std::string& err) {
    request.alias = alias;
    request.name = fieldString(value, "name");
    request.requirement = fieldString(value, "requirement");
    const auto* source = value.find("source");
    const auto* tested = value.find("tested");
    if (!validPackageName(alias) || !validPackageName(request.name) ||
        !validPackageRequirement(request.requirement) || !source || !tested ||
        fieldString(*source, "kind") != "github-release")
        return fail(err, "invalid external dependency '" + alias + "'");
    request.repository = fieldString(*source, "repository");
    request.repositoryId = fieldString(*source, "repositoryId");
    request.version = fieldString(*tested, "version");
    request.tag = fieldString(*tested, "tag");
    request.asset = fieldString(*tested, "asset");
    request.integrity = fieldString(*tested, "integrity");
    if (!githubUrl(request.repository) || request.repositoryId.empty() ||
        request.repositoryId.find_first_not_of("0123456789") != std::string::npos ||
        !validPackageVersion(request.version) ||
        !packageVersionSatisfies(request.version, request.requirement) ||
        request.tag.empty() || !portablePackagePath(request.asset) ||
        !validArtifactHash(request.integrity))
        return fail(err, "invalid tested artifact for dependency '" + alias + "'");
    return true;
}

class Installer {
public:
    Installer(fs::path root, const CliOptions& options)
        : root_(std::move(root)), options_(options), transaction_(root_) {}

    bool load(std::string& err) {
        if (!transaction_.open(err) || !loadPackageJson(root_, author_, err) ||
            !readPackageLock(root_, lock_, err) || !readLockfile(root_, legacy_, err)) return false;
        old_ = lock_;
        if (options_.frozen && !packageLockExists(root_))
            return fail(err, "--frozen requires config/lock.json");
        return true;
    }

    bool restore(std::string& err);
    bool add(const std::string& source, const std::string& alias,
             const std::string& requirement, const std::string& mode,
             bool replacing, std::string& err);
    bool update(const std::string& alias, std::string& err);
    bool remove(const std::string& alias, std::string& err);
    bool finish(std::string& err);
    const PackageLock& lock() const { return lock_; }
    const std::map<std::string, std::string>& platforms() const { return platforms_; }
    bool nativeSourceAvailable() const { return nativeSource_; }
    bool hasNative() const { return hasNative_; }

private:
    fs::path pathFor(const std::string& key) const;
    bool verify(const std::string& key, std::string& err);
    bool resolveReference(const ReferenceRequest& request, std::string& key, std::string& err);
    bool resolveChildren(const std::string& key, std::string& err);
    bool discoverEmbedded(const std::string& key, std::string& err);
    bool download(const ReferenceRequest& request, bool latest,
                  DownloadedPackage& output, std::string& err);
    bool materialize(const std::string& key, DownloadedPackage& package, const std::string& mode,
                     std::string& err);
    bool sourcePayload(const fs::path& source, DownloadedPackage& output, std::string& err);
    bool collision(const std::string& alias, const ResolvedPackage& candidate,
                   bool replacing, std::string& err) const;
    bool setDirect(const std::string& alias, const std::string& key,
                   const std::string& requirement, bool replacing, std::string& err);
    bool verifyRemoteIdentity(const DownloadedPackage& package, std::string& err) const;
    bool restoreOne(const std::string& key, const ResolvedPackage& node, std::string& err);
    bool loadCached(const ReferenceRequest& request, DownloadedPackage& output, std::string& err);
    bool collectPlatforms(std::string& err);

    fs::path root_;
    const CliOptions& options_;
    Transaction transaction_;
    JsonValue author_;
    PackageLock lock_, old_;
    std::vector<LockEntry> legacy_;
    std::set<std::string> staged_, active_, resolved_;
    std::size_t downloads_ = 0;
    bool nativeSource_ = false, hasNative_ = false;
    std::map<std::string, std::string> platforms_;
};

fs::path Installer::pathFor(const std::string& key) const {
    std::error_code ec;
    const auto staged = transaction_.package(key);
    return fs::is_directory(staged, ec) ? staged : packageStore(root_) / fs::path(key);
}

bool Installer::verify(const std::string& key, std::string& err) {
    const auto& node = lock_.packages.at(key);
    std::string actual;
    if (!snapshotHash(pathFor(key), actual, err)) return false;
    const std::string& expected = node.mode == "embedded" ? node.integrity : node.snapshotIntegrity;
    if (expected.empty() || actual != expected)
        return fail(err, "package snapshot integrity mismatch for '" + key + "' (expected " +
                    expected + ", got " + actual + ")");
    return true;
}

bool Installer::loadCached(const ReferenceRequest& request, DownloadedPackage& output,
                           std::string& err) {
    if (!validArtifactHash(request.integrity)) return false;
    const fs::path archive = root_ / ".cp3" / "cache" / "packages" /
                             (request.integrity.substr(7) + ".cp3pak");
    std::string bytes;
    if (!readTextFile(archive, bytes)) return false;
    if ("sha256:" + sha256Hex(bytes) != request.integrity)
        return fail(err, "cached artifact integrity mismatch for '" + request.name + "'");
    if (!readPackagePayload(archive, output.manifest, output.members, err)) return false;
    if (output.manifest.name != request.name || output.manifest.version != request.version)
        return fail(err, "cached artifact identity mismatch");
    output.origin = makeOrigin("github-release");
    output.origin.set("repositoryId", JsonValue::text(request.repositoryId));
    output.origin.set("repository", JsonValue::text(request.repository));
    output.origin.set("tag", JsonValue::text(request.tag));
    output.origin.set("asset", JsonValue::text(request.asset));
    output.integrity = request.integrity;
    return true;
}

bool Installer::download(const ReferenceRequest& request, bool latest,
                         DownloadedPackage& output, std::string& err) {
    if (!request.repositoryId.empty() && !request.integrity.empty() &&
        loadCached(request, output, err)) return true;
    if (!err.empty()) return false;
    GithubRepo repo;
    GithubRepositoryInfo repository;
    if (!parseGithubRepoUrl(request.repository, repo, err) ||
        !fetchGithubRepository(repo, repository, err)) return false;
    if (!request.repositoryId.empty() && repository.id != request.repositoryId)
        return fail(err, "GitHub repository identity changed for '" + request.repository + "'");
    std::vector<GithubRelease> releases;
    if (!request.tag.empty()) {
        GithubRelease release;
        if (!fetchGithubRelease(repository.canonical, request.tag, release, err)) return false;
        releases.push_back(std::move(release));
    } else if (latest && request.requirement.empty()) {
        GithubRelease release;
        if (!fetchLatestGithubRelease(repository.canonical, release, err)) return false;
        releases.push_back(std::move(release));
    } else {
        if (!fetchGithubReleases(repository.canonical, releases, err)) return false;
        std::stable_sort(releases.begin(), releases.end(), [](const auto& a, const auto& b) {
            const auto av = parseSemVer(a.tag), bv = parseSemVer(b.tag);
            if (av.valid != bv.valid) return av.valid;
            return av.valid && compareSemVer(av, bv) > 0;
        });
    }
    std::error_code ec;
    fs::create_directories(transaction_.base() / "downloads", ec);
    if (ec) return fail(err, "cannot create package download staging directory");
    for (const auto& release : releases) {
        const auto tagVersion = parseSemVer(release.tag);
        if (request.tag.empty() && !request.requirement.empty() && tagVersion.valid &&
            !semverSatisfies(tagVersion, request.requirement)) continue;
        std::vector<DownloadedPackage> matches;
        for (const auto& asset : release.assets) {
            if (!asset.name.ends_with(".cp3pak") ||
                (!request.asset.empty() && asset.name != request.asset)) continue;
            const fs::path file = transaction_.base() / "downloads" /
                                  (std::to_string(++downloads_) + ".cp3pak");
            DownloadedPackage candidate;
            if (!downloadGithubReleaseAsset(asset, repository.privateRepository, file, err)) return false;
            std::string bytes;
            if (!readTextFile(file, bytes)) return fail(err, "cannot read release asset");
            candidate.integrity = "sha256:" + sha256Hex(bytes);
            if (!request.integrity.empty() && candidate.integrity != request.integrity)
                return fail(err, "release asset changed (expected " + request.integrity +
                            ", got " + candidate.integrity + "); publish a new version");
            if (!readPackagePayload(file, candidate.manifest, candidate.members, err)) return false;
            if ((!request.name.empty() && candidate.manifest.name != request.name) ||
                (!request.version.empty() && candidate.manifest.version != request.version) ||
                (!request.requirement.empty() &&
                 !packageVersionSatisfies(candidate.manifest.version, request.requirement))) continue;
            candidate.origin = remoteOrigin(repository, release.tag, asset.name);
            candidate.origin.set("private", JsonValue::truth(repository.privateRepository));
            if (!verifyRemoteIdentity(candidate, err)) return false;
            const fs::path cache = root_ / ".cp3" / "cache" / "packages" /
                                   (candidate.integrity.substr(7) + ".cp3pak");
            fs::create_directories(cache.parent_path(), ec);
            if (ec || !writeTextFile(cache, bytes, nullptr)) return fail(err, "cannot cache package artifact");
            matches.push_back(std::move(candidate));
        }
        if (matches.empty()) continue;
        if (matches.size() > 1) {
            if (options_.autoSelect) {
                const auto first = std::find_if(matches.begin(), matches.end(), [](const auto& match) {
                    return fieldString(match.origin, "asset") == match.manifest.name + ".cp3pak";
                });
                if (first != matches.end() &&
                    std::count_if(matches.begin(), matches.end(), [](const auto& match) {
                        return fieldString(match.origin, "asset") == match.manifest.name + ".cp3pak";
                    }) == 1) {
                    output = std::move(*first);
                    return true;
                }
            }
            if (!isTty(stdin) || options_.json || options_.yes)
                return fail(err, "release has multiple matching package assets; select one interactively");
            for (std::size_t i = 0; i < matches.size(); ++i)
                std::printf("%zu. %s\n", i + 1, fieldString(matches[i].origin, "asset").c_str());
            std::printf("Select asset: ");
            std::size_t selected = 0;
            if (!(std::cin >> selected) || selected == 0 || selected > matches.size())
                return fail(err, "invalid release asset choice");
            std::cin.ignore(4096, '\n');
            output = std::move(matches[selected - 1]);
            return true;
        }
        output = std::move(matches.front());
        return true;
    }
    return fail(err, "no eligible package release for '" + request.repository + "'");
}

bool Installer::verifyRemoteIdentity(const DownloadedPackage& package, std::string& err) const {
    const auto check = [&](const PackageLock& graph) {
        for (const auto& [key, node] : graph.packages) {
            (void)key;
            if (node.name != package.manifest.name || node.version != package.manifest.version ||
                fieldString(node.origin, "repositoryId") != fieldString(package.origin, "repositoryId")) continue;
            const std::string locked = node.mode == "reference" ? node.integrity : fieldString(node.origin, "artifactIntegrity");
            if (!locked.empty() && locked != package.integrity) {
                return fail(err, "immutable package version " + node.name + "@" + node.version +
                            " changed (expected " + locked + ", got " + package.integrity + ")");
            }
        }
        return true;
    };
    return check(lock_) && check(old_);
}

bool Installer::sourcePayload(const fs::path& source, DownloadedPackage& output, std::string& err) {
    std::error_code ec;
    if (fs::is_directory(source, ec)) {
        JsonValue manifest;
        if (!loadPackageJson(source, manifest, err) ||
            !collectPackagePayload(source, manifest, nullptr, output.manifest, output.members, err))
            return false;
    } else if (!readPackagePayload(source, output.manifest, output.members, err)) return false;
    output.origin = makeOrigin("local");
    const fs::path relative = source.lexically_relative(root_);
    output.origin.set("path", JsonValue::text(relative.empty() ? source.generic_string() : relative.generic_string()));
    return true;
}

bool Installer::materialize(const std::string& key, DownloadedPackage& package,
                            const std::string& mode, std::string& err) {
    const fs::path stage = transaction_.package(key);
    if (staged_.contains(key)) {
        if (!discardStagingTree(stage)) return fail(err, "cannot replace staged package");
        resolved_.erase(key);
    }
    if (!writeSnapshotFiles(stage, package.members, err)) return false;
    package.members.push_back({"cp3pak.json", renderCp3pakManifest(package.manifest)});
    if (!writeTextFile(stage / "cp3pak.json", package.members.back().data, nullptr))
        return fail(err, "cannot write installed package manifest");
    ResolvedPackage node;
    node.name = package.manifest.name;
    node.version = package.manifest.version;
    node.mode = mode;
    node.origin = package.origin;
    node.snapshotIntegrity = snapshotHash(package.members);
    node.integrity = mode == "reference" ? package.integrity : node.snapshotIntegrity;
    if (mode == "embedded" && !package.integrity.empty())
        node.origin.set("artifactIntegrity", JsonValue::text(package.integrity));
    lock_.packages[key] = std::move(node);
    staged_.insert(key);
    return resolveChildren(key, err);
}

bool Installer::discoverEmbedded(const std::string& key, std::string& err) {
    const fs::path root = pathFor(key) / ".cp3" / "packages" / "embedded";
    std::error_code ec;
    if (!fs::exists(root, ec)) return !ec;
    for (const auto& aliasDirectory : fs::directory_iterator(root, ec)) {
        if (ec) return fail(err, "cannot scan embedded packages");
        const std::string alias = aliasDirectory.path().filename().generic_string();
        if (!validPackageName(alias) || !aliasDirectory.is_directory(ec))
            return fail(err, "invalid embedded package alias '" + alias + "'");
        std::vector<fs::path> versions;
        for (const auto& version : fs::directory_iterator(aliasDirectory.path(), ec)) {
            if (!version.is_directory(ec)) return fail(err, "invalid embedded package directory");
            versions.push_back(version.path());
        }
        if (ec || versions.size() != 1) return fail(err, "embedded alias '" + alias + "' must have one version");
        JsonValue doc;
        if (!readJsonFile(versions.front() / "cp3pak.json", doc, err)) return false;
        ResolvedPackage child;
        child.name = fieldString(doc, "name");
        child.version = fieldString(doc, "version");
        child.mode = "embedded";
        child.origin = makeOrigin("bundle");
        if (!validPackageName(child.name) || !validPackageVersion(child.version) ||
            versions.front().filename().generic_string() != child.version ||
            !snapshotHash(versions.front(), child.integrity, err)) return false;
        const std::string childKey = embeddedPackageKey(key, alias, child.version);
        lock_.packages[childKey] = std::move(child);
        lock_.packages.at(key).dependencies[alias] = childKey;
        if (!resolveChildren(childKey, err)) return false;
    }
    return !ec;
}

bool Installer::resolveChildren(const std::string& key, std::string& err) {
    if (resolved_.contains(key)) return true;
    if (!active_.insert(key).second) return fail(err, "circular package dependency at " + key);
    JsonValue doc;
    if (!readJsonFile(pathFor(key) / "cp3pak.json", doc, err)) return false;
    const auto* external = doc.find("dependencies");
    if (!external || !external->isObject()) return fail(err, "invalid dependencies in " + key);
    if (!discoverEmbedded(key, err)) return false;
    for (std::size_t i = 0; i < external->keys.size(); ++i) {
        const std::string& alias = external->keys[i];
        auto& edges = lock_.packages.at(key).dependencies;
        if (edges.contains(alias)) return fail(err, "dependency '" + alias + "' is both embedded and referenced");
        ReferenceRequest request;
        std::string child;
        if (!readReference(alias, external->values[i], request, err) ||
            !resolveReference(request, child, err)) {
            err = key + " -> " + alias + ": " + err;
            return false;
        }
        edges[alias] = child;
    }
    active_.erase(key);
    resolved_.insert(key);
    return true;
}

bool Installer::resolveReference(const ReferenceRequest& request, std::string& key, std::string& err) {
    for (const auto& [candidate, node] : lock_.packages) {
        if (node.mode != "reference" || node.name != request.name ||
            fieldString(node.origin, "repositoryId") != request.repositoryId ||
            !packageVersionSatisfies(node.version, request.requirement)) continue;
        if (node.version == request.version && node.integrity != request.integrity)
            return fail(err, "tested artifact integrity conflicts for " + candidate);
        key = candidate;
        if (active_.contains(key)) return fail(err, "circular package dependency to " + key);
        return restoreOne(key, node, err);
    }
    DownloadedPackage downloaded;
    if (!download(request, false, downloaded, err)) return false;
    key = referencedPackageKey(request.repositoryId, downloaded.manifest.name, downloaded.manifest.version);
    if (active_.contains(key)) return fail(err, "circular package dependency to " + key);
    return materialize(key, downloaded, "reference", err);
}

bool Installer::restoreOne(const std::string& key, const ResolvedPackage& node, std::string& err) {
    std::error_code ec;
    if (fs::is_directory(pathFor(key), ec)) return verify(key, err);
    if (node.mode != "reference")
        return fail(err, "missing committed embedded snapshot '" + key + "'");
    ReferenceRequest request;
    request.name = node.name;
    request.version = node.version;
    request.requirement = node.version;
    request.repository = fieldString(node.origin, "repository");
    request.repositoryId = fieldString(node.origin, "repositoryId");
    request.tag = fieldString(node.origin, "tag");
    request.asset = fieldString(node.origin, "asset");
    request.integrity = node.integrity;
    DownloadedPackage downloaded;
    if (!download(request, false, downloaded, err)) return false;
    const auto stage = transaction_.package(key);
    if (!writeSnapshotFiles(stage, downloaded.members, err)) return false;
    if (!writeTextFile(stage / "cp3pak.json", renderCp3pakManifest(downloaded.manifest), nullptr))
        return fail(err, "cannot restore package manifest");
    staged_.insert(key);
    return verify(key, err);
}

bool Installer::collision(const std::string& alias, const ResolvedPackage& candidate,
                          bool replacing, std::string& err) const {
    for (const auto& link : legacy_) {
        if (isLinkEntry(link) && equalName(alias, link.name))
            return fail(err, "import alias '" + alias + "' is linked; choose another name or unlink it first");
    }
    for (const auto& [name, key] : lock_.direct) {
        if (!equalName(alias, name)) continue;
        const auto& prior = lock_.packages.at(key);
        if (alias != name) return fail(err, "import alias '" + alias + "' conflicts with '" + name + "'");
        const std::string previousId = fieldString(prior.origin, "repositoryId");
        const std::string nextId = fieldString(candidate.origin, "repositoryId");
        const bool sameSource = !previousId.empty() ? previousId == nextId :
            fieldString(prior.origin, "path") == fieldString(candidate.origin, "path");
        if (!sameSource && !replacing) return fail(err, "import alias '" + alias +
            "' already names another source; choose another alias or explicitly replace it");
    }
    return true;
}

bool Installer::setDirect(const std::string& alias, const std::string& key,
                          const std::string& requirement, bool replacing, std::string& err) {
    const auto& node = lock_.packages.at(key);
    if (!collision(alias, node, replacing, err)) return false;
    lock_.direct[alias] = key;
    const bool dev = options_.devDependency || lock_.devDependencies.find(alias);
    (dev ? lock_.requirements : lock_.devDependencies).erase(alias);
    (dev ? lock_.devDependencies : lock_.requirements).set(alias, JsonValue::text(requirement));
    return true;
}

bool Installer::add(const std::string& source, const std::string& requestedAlias,
                    const std::string& requirement, const std::string& requestedMode,
                    bool replacing, std::string& err) {
    if (!requirement.empty() && !validPackageRequirement(requirement))
        return fail(err, "invalid version requirement '" + requirement + "'");
    DownloadedPackage package;
    std::string mode = "embedded";
    if (githubUrl(source)) {
        ReferenceRequest request;
        request.repository = source;
        request.requirement = requirement;
        if (!download(request, true, package, err)) return false;
        const auto* privateValue = package.origin.find("private");
        const bool isPrivate = privateValue && privateValue->boolean;
        mode = requestedMode.empty() ? "reference" : requestedMode;
        if (isPrivate && requestedMode.empty()) {
            if (!isTty(stdin) || options_.yes || options_.json)
                return fail(err, "private repository requires --reference or --embed");
            std::printf("Private repository: [r]eference or [e]mbed? ");
            std::string answer;
            if (!std::getline(std::cin, answer) || (answer != "r" && answer != "e"))
                return fail(err, "private dependency mode was not selected");
            mode = answer == "e" ? "embedded" : "reference";
        }
    } else {
        if (requestedMode == "reference") return fail(err, "local packages must be embedded");
        std::string path = source.starts_with("file:") ? source.substr(5) : source;
        std::error_code ec;
        const auto absolute = fs::weakly_canonical(fs::path(path), ec);
        if (ec || !fs::exists(absolute, ec)) return fail(err, "package source does not exist: " + path);
        if (!sourcePayload(absolute, package, err)) return false;
    }
    const std::string alias = requestedAlias.empty() ? package.manifest.name : requestedAlias;
    if (!validPackageName(alias)) return fail(err, "invalid import alias '" + alias + "'");
    const auto range = requirement.empty() ? package.manifest.version : requirement;
    if (!packageVersionSatisfies(package.manifest.version, range))
        return fail(err, "local package version does not satisfy " + range);
    ResolvedPackage candidate;
    candidate.name = package.manifest.name;
    candidate.version = package.manifest.version;
    candidate.origin = package.origin;
    if (!collision(alias, candidate, replacing, err)) return false;
    const std::string key = mode == "reference" ?
        referencedPackageKey(fieldString(package.origin, "repositoryId"), candidate.name, candidate.version) :
        embeddedPackageKey("", alias, candidate.version);
    if (const auto existing = lock_.packages.find(key); existing != lock_.packages.end() &&
        mode == "reference") {
        if (existing->second.integrity != package.integrity)
            return fail(err, "immutable version changed for " + key);
        if (!restoreOne(key, existing->second, err)) return false;
    } else {
        if (!materialize(key, package, mode, err)) return false;
    }
    return setDirect(alias, key, range, replacing, err);
}

bool Installer::restore(std::string& err) {
    // Unresolved sources are allowed only on a non-frozen install. A successful
    // transaction replaces each source with its exact requirement and origin.
    for (const auto* group : {&lock_.requirements, &lock_.devDependencies}) {
        const auto requested = *group;
        for (const auto& alias : requested.keys) {
            if (lock_.direct.contains(alias)) continue;
            auto source = fieldString(requested, alias);
            if (options_.frozen || (!source.starts_with("file:") && !githubUrl(source)))
                return fail(err, "no compatible locked resolution for " + alias);
            if (source.starts_with("file:")) source = (root_ / source.substr(5)).generic_string();
            if (!add(source, alias, {}, {}, false, err)) return false;
        }
    }
    for (const auto& [alias, key] : lock_.direct) {
        const auto& group = lock_.requirements.find(alias) ? lock_.requirements : lock_.devDependencies;
        if (!packageVersionSatisfies(lock_.packages.at(key).version, fieldString(group, alias)))
            return fail(err, "no compatible locked resolution for " + alias);
    }
    // Parent snapshots must be restored before their embedded descendants.
    std::vector<std::string> keys;
    for (const auto& [key, node] : lock_.packages) { (void)node; keys.push_back(key); }
    std::sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.size() < b.size(); });
    for (const auto& key : keys)
        if (!staged_.contains(key) && !restoreOne(key, lock_.packages.at(key), err)) return false;
    return true;
}

bool Installer::update(const std::string& alias, std::string& err) {
    const auto it = lock_.direct.find(alias);
    if (it == lock_.direct.end()) return fail(err, "unknown direct dependency '" + alias + "'");
    const auto node = lock_.packages.at(it->second);
    const auto requirement = fieldString(lock_.devDependencies.find(alias) ? lock_.devDependencies : lock_.requirements, alias);
    const auto sourceKind = fieldString(node.origin, "kind");
    if (sourceKind == "github-release")
        return add(fieldString(node.origin, "repository"), alias, requirement, node.mode, true, err);
    if (sourceKind == "local") {
        const auto path = fieldString(node.origin, "path");
        if (path.empty()) return fail(err, "no original local source for '" + alias + "'");
        return add((root_ / fs::path(path)).generic_string(), alias, requirement, "embedded", true, err);
    }
    return fail(err, "dependency '" + alias + "' has no refresh source");
}

bool Installer::remove(const std::string& alias, std::string& err) {
    if (lock_.direct.erase(alias) == 0) return fail(err, "unknown direct dependency '" + alias + "'");
    lock_.requirements.erase(alias);
    lock_.devDependencies.erase(alias);
    return true;
}

bool Installer::collectPlatforms(std::string& err) {
    bool constrained = false;
    std::map<std::string, std::string> precompiled;
    const auto addBindings = [&](const fs::path& owner) {
        for (const auto& id : nativeBindingIdsInDirectory(owner)) {
            JsonValue sdk;
            if (!readJsonFile(owner / ".cp3" / "native" / id / "native.json", sdk, err)) return false;
            hasNative_ = true;
            std::map<std::string, std::string> targets;
            if (const auto* variants = sdk.find("targets"); variants && variants->isObject()) {
                for (const auto& triple : variants->keys) targets.emplace(nativeTargetKey(triple), triple);
            } else if (const auto target = fieldString(sdk, "target"); !target.empty()) {
                targets.emplace(nativeTargetKey(target), target);
            }
            const auto* source = sdk.find("source");
            if (source && source->isObject()) {
                nativeSource_ = true;
                precompiled.insert(targets.begin(), targets.end());
                continue;
            }
            // Unknown-target v1 SDKs keep their legacy compatibility behavior.
            if (targets.empty() && fieldString(sdk, "schema") != "cp3-native-binding/2") continue;
            if (!constrained) platforms_ = std::move(targets);
            else std::erase_if(platforms_, [&](const auto& t) { return !targets.contains(t.first); });
            constrained = true;
        }
        return true;
    };
    if (!addBindings(root_)) return false;
    for (const auto& [key, node] : lock_.packages) {
        (void)node;
        if (!addBindings(pathFor(key))) return false;
    }
    if (constrained && platforms_.empty())
        return fail(err, "native packages have no common supported platform and ABI");
    if (!constrained) platforms_ = std::move(precompiled);
    return true;
}

bool Installer::finish(std::string& err) {
    pruneUnreachablePackages(lock_);
    if (!validatePackageLock(lock_, err) || !verifyLockedNativeSnapshots(root_, lock_, err)) return false;
    for (const auto& [key, node] : lock_.packages) {
        (void)node;
        if (!staged_.contains(key) && !restoreOne(key, lock_.packages.at(key), err)) return false;
    }
    if (!collectPlatforms(err)) return false;
    for (const auto& key : staged_) {
        if (!lock_.packages.contains(key)) continue;
        // Descendants are transported within their already staged parent.
        bool withinStagedParent = false;
        for (const auto& other : staged_) {
            if (other != key && key.starts_with(other + "/")) {
                withinStagedParent = true;
                break;
            }
        }
        if (!withinStagedParent)
            transaction_.add(transaction_.package(key), packageStore(root_) / fs::path(key));
    }
    if (options_.dryRun) return true;
    std::error_code ec;
    fs::create_directories(transaction_.base(), ec);
    if (options_.frozen) {
        if (packageLockJson(old_).dump() != packageLockJson(lock_).dump())
            return fail(err, "--frozen would change config/lock.json");
    } else {
        if (ec || !writeTextFile(transaction_.base() / "lock.json", packageLockJson(lock_).dump(), nullptr))
            return fail(err, "cannot stage config/lock.json");
        transaction_.add(transaction_.base() / "lock.json", root_ / "config/lock.json");
    }
    if (!transaction_.commit(err)) return false;
    // Remove only previously recorded unreachable top-level snapshots.
    for (const auto& [key, node] : old_.packages) {
        (void)node;
        if (lock_.packages.contains(key) || key.find("/.cp3/packages/embedded/") != std::string::npos)
            continue;
        fs::remove_all(packageStore(root_) / fs::path(key), ec);
    }
    return true;
}

bool projectRoot(fs::path& root, std::string& err) {
    std::error_code ec;
    fs::path start = fs::current_path(ec);
    while (!ec && findPackageRoot(start, root)) {
        JsonValue manifest;
        if (!loadPackageJson(root, manifest, err)) return false;
        const auto type = fieldString(manifest, "type");
        if ((type != "commonjs" && type != "module") || packageMain(manifest).ends_with(".cp3")) return true;
        start = root.parent_path();
        if (start == root) break;
    }
    return fail(err, "no config/package.json found for a CP3 project; run cp3c init first");
}

int failure(const std::string& err) {
    std::fprintf(stderr, "cp3c: %s\n", err.c_str());
    return kExitCompileError;
}

void printGraph(const PackageLock& lock, bool json) {
    if (json) {
        std::fputs(packageLockJson(lock).dump().c_str(), stdout);
        return;
    }
    std::set<std::string> shown;
    const auto print = [&](auto&& self, const DependencyEdges& edges, const std::string& indent) -> void {
        for (const auto& [alias, key] : edges) {
            const auto& node = lock.packages.at(key);
            const bool fresh = shown.insert(key).second;
            std::printf("%s%s@%s [%s%s]\n", indent.c_str(), alias.c_str(), node.version.c_str(),
                        node.mode.c_str(), fresh ? "" : ", shared");
            if (fresh) self(self, node.dependencies, indent + "  ");
        }
    };
    print(print, lock.direct, "");
}
}  // namespace

int cmdScopedInstall(const CliOptions& options) {
    if (options.frozen && !options.positionals.empty())
        return failure("--frozen cannot add a dependency");
    fs::path root;
    std::string err;
    if (!projectRoot(root, err)) return failure(err);
    if (!options.positionals.empty()) {
        const auto& source = options.positionals.front();
        if (source.find("://") != std::string::npos && !githubUrl(source)) {
            std::fprintf(stderr, "cp3c: only https://github.com/<owner>/<repo> URLs are supported for remote installs\n");
            return kExitUsageError;
        }
    }
    Installer installer(root, options);
    if (!installer.load(err)) return failure(err);
    if (options.positionals.empty()) {
        if (!installer.restore(err)) return failure(err);
    } else if (!installer.add(options.positionals[0], options.name, options.packageRequirement,
                              options.packageMode, options.force, err)) return failure(err);
    if (!installer.finish(err)) return failure(err);
    for (const auto& [key, node] : installer.lock().packages) {
        const auto path = packageStore(root) / fs::path(key);
        warnUnsatisfiedEngines(path, node.name);
        if (!options.json) reportPackageArtifactMode(node.name, path);
    }
    if (options.json) printGraph(installer.lock(), true);
    else {
        if (installer.lock().packages.empty()) std::fprintf(stderr, "cp3c: nothing to install\n");
        else {
            for (const auto& [alias, key] : installer.lock().direct) {
                const auto& node = installer.lock().packages.at(key);
                std::fprintf(stderr, "cp3c: installed %s %s (%s)\n", alias.c_str(), node.version.c_str(), node.mode.c_str());
            }
            std::fprintf(stderr, "cp3c: installed %zu resolved package(s)\n", installer.lock().packages.size());
        }
        if (installer.hasNative()) {
            if (!installer.platforms().empty()) {
                std::fprintf(stderr, "  Native targets:\n");
                for (const auto& [key, triple] : installer.platforms()) {
                    (void)key;
                    std::fprintf(stderr, "    %s\n", triple.c_str());
                }
                if (!installer.platforms().contains(nativeTargetKey(hostNativeTarget())))
                    std::fprintf(stderr, "  No listed native target matches this host.\n");
            }
            if (installer.nativeSourceAvailable())
                std::fprintf(stderr, "  Bundled native source can build compatible targets on demand.\n");
        }
    }
    return kExitSuccess;
}

int cmdScopedUpdate(const CliOptions& options) {
    fs::path root;
    std::string err;
    if (!projectRoot(root, err)) return failure(err);
    if (options.dryRun && !packageLockExists(root)) return cmdUpdate(options);
    Installer installer(root, options);
    if (!installer.load(err)) return failure(err);
    if (!installer.restore(err)) return failure(err);
    if (!options.positionals.empty()) {
        if (!installer.update(options.positionals.front(), err)) return failure(err);
    } else {
        std::vector<std::string> names;
        for (const auto& [alias, key] : installer.lock().direct) { (void)key; names.push_back(alias); }
        for (const auto& alias : names) if (!installer.update(alias, err)) return failure(err);
    }
    if (!installer.finish(err)) return failure(err);
    if (!options.json && installer.lock().direct.empty())
        std::fprintf(stderr, "cp3c: no dependencies to update\n");
    else printGraph(installer.lock(), options.json);
    return kExitSuccess;
}

int cmdPackageRemove(const CliOptions& options) {
    if (options.positionals.size() != 1) return failure("usage: cp3 remove <import-name>");
    fs::path root;
    std::string err;
    if (!projectRoot(root, err)) return failure(err);
    Installer installer(root, options);
    if (!installer.load(err) || !installer.remove(options.positionals.front(), err) ||
        !installer.finish(err)) return failure(err);
    return kExitSuccess;
}

int cmdPackageTree(const CliOptions& options) {
    fs::path root;
    std::string err;
    PackageLock lock;
    if (!projectRoot(root, err) || !readPackageLock(root, lock, err)) return failure(err);
    printGraph(lock, options.json);
    return kExitSuccess;
}

bool stageScopedPackageLink(const fs::path& workspace, const fs::path& artifact,
                            const std::string& alias, bool reuse, fs::path& target, std::string& err) {
    if (!validPackageName(alias)) return fail(err, "invalid link alias '" + alias + "'");
    std::error_code ec;
    fs::create_directories(workspace / "config", ec);
    if (!fs::is_regular_file(workspace / "config/package.json", ec) &&
        !writeTextFile(workspace / "config/package.json", "{\"name\":\"development-link\",\"version\":\"1.0.0\"}\n"))
        return fail(err, "cannot create package link workspace");
    CliOptions options;
    options.yes = true;
    Installer installer(workspace, options);
    if (!installer.load(err)) return false;
    if (reuse && installer.lock().direct.contains(alias)) {
        if (!installer.restore(err)) return false;
    } else if (!installer.add(artifact.generic_string(), alias, {}, "embedded", true, err)) {
        return false;
    }
    if (!installer.finish(err)) return false;
    target = packageStore(workspace) / fs::path(installer.lock().direct.at(alias));
    return true;
}
}  // namespace cp3::cli
