#include "detail/pkg/package_graph.hpp"

#include <algorithm>
#include <cctype>
#include <functional>
#include <set>
#include <system_error>
#ifdef _WIN32
#include <windows.h>
#endif

#include "detail/cache/checksum.hpp"
#include "detail/core/semver.hpp"
#include "detail/core/util.hpp"

namespace cp3::cli {
namespace {
namespace fs = std::filesystem;

std::string lower(std::string_view value) {
    std::string result(value);
    for (char& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

bool safeComponent(std::string_view name) {
    if (name.empty() || name == "." || name == ".." ||
        name.back() == '.' || name.back() == ' ') return false;
    for (unsigned char c : name) {
        if (c < 32 || c == 127 || std::string_view("<>:\"/\\|?*").find(c) !=
                                     std::string_view::npos) return false;
    }
    const std::string base = lower(name.substr(0, name.find('.')));
    if (base == "con" || base == "prn" || base == "aux" || base == "nul" ||
        base == "conin$" || base == "conout$") return false;
    if (base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) &&
        base[3] >= '1' && base[3] <= '9') return false;
    return true;
}

bool readEdges(const JsonValue* value, DependencyEdges& edges, std::string& err) {
    if (value == nullptr || !value->isObject()) {
        err = "lock dependencies must be an object";
        return false;
    }
    std::set<std::string> aliases;
    for (std::size_t i = 0; i < value->keys.size(); ++i) {
        const auto& alias = value->keys[i];
        const auto& key = value->values[i];
        if (!validPackageName(alias) || !aliases.insert(lower(alias)).second ||
            !key.isString() || !portablePackagePath(key.string)) {
            err = "invalid or conflicting dependency edge '" + alias + "'";
            return false;
        }
        edges.emplace(alias, key.string);
    }
    return true;
}

JsonValue edgesJson(const DependencyEdges& edges) {
    JsonValue value = JsonValue::object();
    for (const auto& [alias, key] : edges) value.set(alias, JsonValue::text(key));
    return value;
}

bool validRepositoryId(const std::string& id) {
    return !id.empty() && std::all_of(id.begin(), id.end(),
        [](char c) { return c >= '0' && c <= '9'; });
}

bool nodeKeyMatches(const std::string& key, const ResolvedPackage& node) {
    if (node.mode == "reference") {
        const std::string repositoryId = fieldString(node.origin, "repositoryId");
        return validRepositoryId(repositoryId) &&
            key == referencedPackageKey(repositoryId, node.name, node.version);
    }
    if (node.mode != "embedded") return false;
    // Embedded ownership is validated against incoming edges below.
    return key.starts_with("embedded/") ||
        key.find("/.cp3/packages/embedded/") != std::string::npos;
}

bool visit(const PackageLock& lock, const std::string& key,
           std::set<std::string>& active, std::set<std::string>& done,
           std::vector<std::string>& chain, std::string& err) {
    if (done.contains(key)) return true;
    if (!active.insert(key).second) {
        err = "circular package dependency:";
        for (const auto& part : chain) err += " " + part + " ->";
        err += " " + key;
        return false;
    }
    const auto found = lock.packages.find(key);
    if (found == lock.packages.end()) {
        err = "lock refers to missing package '" + key + "'";
        return false;
    }
    chain.push_back(key);
    std::set<std::string> aliases;
    for (const auto& [alias, child] : found->second.dependencies) {
        const auto target = lock.packages.find(child);
        if (!validPackageName(alias) || !aliases.insert(lower(alias)).second ||
            target == lock.packages.end() ||
            (target->second.mode == "embedded" &&
             child != embeddedPackageKey(key, alias, target->second.version))) {
            err = "invalid dependency '" + alias + "' in '" + key + "'";
            return false;
        }
        if (!visit(lock, child, active, done, chain, err)) return false;
    }
    chain.pop_back();
    active.erase(key);
    done.insert(key);
    return true;
}

bool ignoredSnapshotPath(const fs::path& relative) {
    // Every embedded owner can have its own .cp3 directory. Only immutable
    // native and embedded content belongs to its verified snapshot.
    for (auto part = relative.begin(); part != relative.end(); ++part) {
        if (*part == ".git" || *part == ".bin" || *part == "node_modules") return true;
        if (*part != ".cp3") continue;
        ++part;
        if (part == relative.end()) return false;
        if (*part == "native") continue;
        if (*part != "packages") return true;
        ++part;
        if (part == relative.end()) return false;
        if (*part != "embedded") return true;
    }
    return false;
}

bool appendSnapshot(const fs::path& root, std::vector<TarEntry>& files, std::string& err) {
    std::error_code ec;
#ifdef _WIN32
    // Use the native directory API for deeply nested embedded packages. Some
    // MinGW recursive iterators truncate the path or fail to advance when a
    // child crosses MAX_PATH, even in a long-path-aware process.
    auto absolute = fs::absolute(root, ec).lexically_normal().make_preferred().wstring();
    if (ec) return false;
    if (!absolute.starts_with(L"\\\\?\\")) {
        if (absolute.starts_with(L"\\\\")) absolute = L"\\\\?\\UNC\\" + absolute.substr(2);
        else absolute = L"\\\\?\\" + absolute;
    }
    const fs::path scanRoot = fs::path(absolute);
    const auto attributes = GetFileAttributesW(scanRoot.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
        attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
        err = "missing or unsupported package snapshot '" + root.generic_string() + "'";
        return false;
    }
    std::vector<fs::path> directories{fs::path()};
    while (!directories.empty()) {
        fs::path current = std::move(directories.back());
        directories.pop_back();
        WIN32_FIND_DATAW data;
        const auto handle = FindFirstFileW((scanRoot / current / L"*").c_str(), &data);
        if (handle == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_NOT_FOUND) continue;
            err = "cannot scan package snapshot '" + (root / current).generic_string() + "'";
            return false;
        }
        struct CloseSearch { HANDLE handle; ~CloseSearch() { FindClose(handle); } } search{handle};
        do {
            const fs::path name(data.cFileName);
            if (name == L"." || name == L"..") continue;
            const auto relative = current / name;
            if (ignoredSnapshotPath(relative)) continue;
            if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                err = "unsupported snapshot member '" + relative.generic_string() + "'";
                return false;
            }
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                directories.push_back(relative);
                continue;
            }
            std::string contents;
            const auto portable = relative.generic_string();
            if (!portablePackagePath(portable) || !readTextFile(scanRoot / relative, contents)) {
                err = "cannot read portable snapshot member '" + portable + "'";
                return false;
            }
            files.push_back({portable, std::move(contents)});
        } while (FindNextFileW(handle, &data));
        if (GetLastError() != ERROR_NO_MORE_FILES) {
            err = "cannot finish scanning package snapshot '" + (root / current).generic_string() + "'";
            return false;
        }
    }
#else
    if (!fs::is_directory(root, ec)) {
        err = "missing package snapshot '" + root.generic_string() + "'";
        return false;
    }
    for (fs::recursive_directory_iterator it(root, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        const fs::path relative = it->path().lexically_relative(root);
        if (ignoredSnapshotPath(relative)) {
            it.disable_recursion_pending();
            continue;
        }
        const auto status = it->symlink_status(ec);
        if (ec || fs::is_symlink(status) ||
            (!fs::is_regular_file(status) && !fs::is_directory(status))) {
            err = "unsupported snapshot member '" + relative.generic_string() + "'";
            return false;
        }
        if (fs::is_directory(status)) continue;
        const std::string name = relative.generic_string();
        std::string data;
        if (!portablePackagePath(name) || !readTextFile(it->path(), data)) {
            err = "cannot read portable snapshot member '" + name + "'";
            return false;
        }
        files.push_back({name, std::move(data)});
    }
    if (ec) {
        err = "cannot scan '" + root.generic_string() + "': " + ec.message();
        return false;
    }
#endif
    return true;
}
}  // namespace

bool validPackageName(std::string_view name) {
    if (!safeComponent(name) || name.front() == '.' || name.size() > 128) return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
    });
}

bool portablePackagePath(std::string_view path) {
    if (path.empty() || path.size() > 4096) return false;
    std::size_t start = 0;
    for (;;) {
        const auto end = path.find('/', start);
        const auto part = path.substr(start, end == std::string_view::npos ? end : end - start);
        if (!safeComponent(part)) return false;
        if (end == std::string_view::npos) return true;
        start = end + 1;
    }
}

bool validArtifactHash(std::string_view hash) {
    return hash.starts_with("sha256:") && hash.size() == 71 &&
        std::all_of(hash.begin() + 7, hash.end(), [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        });
}

bool validPackageVersion(std::string_view version) {
    return !version.starts_with("v") && safeComponent(version) &&
        parseSemVer(version).valid && validPackageRequirement(version);
}

std::string fieldString(const JsonValue& value, std::string_view key) {
    const std::string* field = value.stringField(key);
    return field ? *field : std::string();
}

bool readJsonFile(const fs::path& path, JsonValue& value, std::string& err) {
    std::string text;
    if (!readTextFile(path, text)) {
        err = "cannot read '" + path.generic_string() + "'";
        return false;
    }
    if (!JsonValue::parse(text, value, err) || !value.isObject()) {
        err = path.generic_string() + ": invalid JSON object: " + err;
        return false;
    }
    return true;
}

fs::path packageStore(const fs::path& root) { return root / ".cp3" / "packages"; }

std::string embeddedPackageKey(const std::string& owner, const std::string& alias,
                               const std::string& version) {
    return (owner.empty() ? "" : owner + "/.cp3/packages/") + "embedded/" + alias + "/" + version;
}

std::string referencedPackageKey(const std::string& repositoryId, const std::string& name,
                                 const std::string& version) {
    return "reference/G-" + repositoryId + "/" + name + "/" + version;
}

bool packageLockExists(const fs::path& root) {
    std::error_code ec;
    return fs::exists(root / "config/lock.json", ec);
}

bool validatePackageLock(const PackageLock& lock, std::string& err) {
    std::set<std::string> folded;
    for (const auto& [key, node] : lock.packages) {
        if (!portablePackagePath(key) || !folded.insert(lower(key)).second ||
            !validPackageName(node.name) || !validPackageVersion(node.version) ||
            !validArtifactHash(node.integrity) || !node.origin.isObject() ||
            !nodeKeyMatches(key, node) ||
            (!node.snapshotIntegrity.empty() && !validArtifactHash(node.snapshotIntegrity))) {
            err = "invalid package lock node '" + key + "'";
            return false;
        }
    }
    std::set<std::string> active, done, aliases;
    std::vector<std::string> chain;
    for (const auto& [alias, key] : lock.direct) {
        const auto target = lock.packages.find(key);
        if (!validPackageName(alias) || !aliases.insert(lower(alias)).second ||
            target == lock.packages.end() ||
            (target->second.mode == "embedded" &&
             key != embeddedPackageKey("", alias, target->second.version))) {
            err = "invalid root dependency '" + alias + "'";
            return false;
        }
        if (!visit(lock, key, active, done, chain, err)) return false;
    }
    if (done.size() != lock.packages.size()) {
        err = "lock contains unreachable packages";
        return false;
    }
    return true;
}

bool readPackageLock(const fs::path& root, PackageLock& lock, std::string& err) {
    lock = {};
    err.clear();
    if (!packageLockExists(root)) return true;
    JsonValue doc;
    if (!readJsonFile(root / "config/lock.json", doc, err)) return false;
    const auto* version = doc.find("lockfileVersion");
    const auto* rootObject = doc.find("root");
    const auto* packages = doc.find("packages");
    if (!version || version->type != JsonValue::Type::Number || version->number != 2 ||
        !rootObject || !rootObject->isObject() || !packages || !packages->isObject()) {
        err = "unsupported or invalid config/lock.json (expected lockfileVersion 2)";
        return false;
    }
    for (auto [key, target] : {std::pair{"requirements", &lock.requirements},
                               std::pair{"devDependencies", &lock.devDependencies}}) {
        const auto* value = rootObject->find(key);
        if (!value || !value->isObject()) {
            err = std::string("config/lock.json: expected root.") + key + " object";
            return false;
        }
        *target = *value;
        for (const auto& range : target->values) {
            if (!range.isString() || (!validPackageRequirement(range.string) &&
                    !range.string.starts_with("file:") && !range.string.starts_with("https://github.com/"))) {
                err = "config/lock.json: invalid dependency requirement";
                return false;
            }
        }
    }
    if (!readEdges(rootObject->find("dependencies"), lock.direct, err)) return false;
    if (const auto* native = rootObject->find("native")) {
        if (!native->isObject()) { err = "lock root.native must be an object"; return false; }
        lock.native = *native;
    }
    for (std::size_t i = 0; i < packages->keys.size(); ++i) {
        const auto& raw = packages->values[i];
        ResolvedPackage node;
        node.name = fieldString(raw, "name");
        node.version = fieldString(raw, "version");
        node.mode = fieldString(raw, "mode");
        node.integrity = fieldString(raw, "integrity");
        node.snapshotIntegrity = fieldString(raw, "snapshotIntegrity");
        const auto* origin = raw.find("origin");
        if (!origin || !origin->isObject() || !readEdges(raw.find("dependencies"), node.dependencies, err)) {
            err = "invalid package lock entry '" + packages->keys[i] + "': " + err;
            return false;
        }
        node.origin = *origin;
        if (!lock.packages.emplace(packages->keys[i], std::move(node)).second) {
            err = "duplicate package lock key";
            return false;
        }
    }
    return validatePackageLock(lock, err);
}

bool validateLockedRequirements(const fs::path& root, const JsonValue& manifest, std::string& err) {
    if (!packageLockExists(root)) return true;
    PackageLock lock;
    if (!readPackageLock(root, lock, err)) return false;
    (void)manifest;
    if (lock.requirements.keys.size() + lock.devDependencies.keys.size() != lock.direct.size()) {
        err = "config/lock.json: no compatible locked resolution for all requirements";
        return false;
    }
    for (const auto& [name, key] : lock.direct) {
        const auto& group = lock.requirements.find(name) ? lock.requirements : lock.devDependencies;
        const std::string requirement = fieldString(group, name);
        if (!packageVersionSatisfies(lock.packages.at(key).version, requirement)) {
            err = "dependency '" + name + "' has no compatible locked resolution; run cp3 install";
            return false;
        }
    }
    return true;
}

bool verifyLockedNativeSnapshots(const fs::path& root, const PackageLock& lock, std::string& err) {
    for (std::size_t i = 0; i < lock.native.keys.size(); ++i) {
        const auto& id = lock.native.keys[i];
        const auto& record = lock.native.values[i];
        if (!validPackageName(id) || !record.isObject()) {
            err = "invalid native SDK lock entry '" + id + "'";
            return false;
        }
        const std::string expected = fieldString(record, "integrity");
        // A newly initialized native source project is recorded before its first build.
        if (expected.empty()) {
            const auto* origin = record.find("origin");
            if (origin && fieldString(*origin, "kind") == "source") continue;
        }
        std::string actual;
        if (!validArtifactHash(expected) || !snapshotHash(root / ".cp3" / "native" / id, actual, err) ||
            actual != expected) {
            err = "native SDK '" + id + "' is missing or its integrity does not match lock.json";
            return false;
        }
    }
    return true;
}

JsonValue packageLockJson(const PackageLock& lock) {
    JsonValue doc = JsonValue::object(), root = JsonValue::object(), packages = JsonValue::object();
    doc.set("lockfileVersion", JsonValue::integer(2));
    root.set("requirements", lock.requirements);
    root.set("devDependencies", lock.devDependencies);
    root.set("dependencies", edgesJson(lock.direct));
    root.set("native", lock.native);
    doc.set("root", std::move(root));
    for (const auto& [key, node] : lock.packages) {
        JsonValue raw = JsonValue::object();
        raw.set("name", JsonValue::text(node.name));
        raw.set("version", JsonValue::text(node.version));
        raw.set("mode", JsonValue::text(node.mode));
        raw.set("origin", node.origin);
        raw.set("integrity", JsonValue::text(node.integrity));
        if (!node.snapshotIntegrity.empty())
            raw.set("snapshotIntegrity", JsonValue::text(node.snapshotIntegrity));
        raw.set("dependencies", edgesJson(node.dependencies));
        packages.set(key, std::move(raw));
    }
    doc.set("packages", std::move(packages));
    return doc;
}

bool writePackageLock(const fs::path& root, const PackageLock& lock, std::string& err) {
    if (!validatePackageLock(lock, err)) return false;
    if (!writeTextFile(root / "config/lock.json", packageLockJson(lock).dump(), nullptr)) {
        err = "cannot write lock.json";
        return false;
    }
    return true;
}

bool resolveScopedPackage(const fs::path& owner, const std::string& alias, fs::path& result) {
    result.clear();
    std::error_code ec;
    fs::path current = fs::weakly_canonical(owner, ec);
    if (ec) current = owner.lexically_normal();
    for (fs::path root = current; !root.empty(); root = root.parent_path()) {
        if (packageLockExists(root)) {
            PackageLock lock;
            std::string err;
            if (!readPackageLock(root, lock, err)) return true;
            const DependencyEdges* edges = &lock.direct;
            if (current != root) {
                const auto key = current.lexically_relative(packageStore(root)).generic_string();
                const auto node = lock.packages.find(key);
                if (node == lock.packages.end()) return true;
                edges = &node->second.dependencies;
            }
            const auto hit = edges->find(alias);
            if (hit != edges->end()) result = packageStore(root) / fs::path(hit->second);
            return true;
        }
        if (root == root.parent_path()) break;
    }
    return false;
}

void pruneUnreachablePackages(PackageLock& lock) {
    std::set<std::string> live;
    std::function<void(const std::string&)> mark = [&](const std::string& key) {
        if (!live.insert(key).second) return;
        const auto found = lock.packages.find(key);
        if (found == lock.packages.end()) return;
        for (const auto& [alias, child] : found->second.dependencies) {
            (void)alias;
            mark(child);
        }
    };
    for (const auto& [alias, key] : lock.direct) { (void)alias; mark(key); }
    std::erase_if(lock.packages, [&](const auto& entry) { return !live.contains(entry.first); });
}

bool snapshotFiles(const fs::path& root, std::vector<TarEntry>& files, std::string& err) {
    files.clear();
    if (!appendSnapshot(root, files, err)) return false;
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    std::set<std::string> folded;
    for (const auto& member : files) {
        if (!folded.insert(lower(member.name)).second) {
            err = "snapshot paths collide on Windows: " + member.name;
            return false;
        }
    }
    return true;
}

bool writeSnapshotFiles(const fs::path& root, const std::vector<TarEntry>& files,
                        std::string& err) {
    std::set<std::string> seen;
    for (const auto& member : files) {
        if (!portablePackagePath(member.name) || !seen.insert(lower(member.name)).second) {
            err = "invalid or conflicting archive member '" + member.name + "'";
            return false;
        }
    }
    for (const auto& member : files) {
        const fs::path destination = root / fs::path(member.name);
        std::error_code ec;
        fs::create_directories(destination.parent_path(), ec);
        if (ec || !writeTextFile(destination, member.data, nullptr)) {
            err = "cannot install archive member '" + member.name + "'";
            return false;
        }
    }
    return true;
}

std::string snapshotHash(const std::vector<TarEntry>& files) {
    std::map<std::string, std::string> hashes;
    for (const auto& member : files) hashes.emplace(member.name, sha256Hex(member.data));
    std::string input;
    for (const auto& [name, hash] : hashes)
        input += std::to_string(name.size()) + ":" + name + ":" + hash + "\n";
    return "sha256:" + sha256Hex(input);
}

bool snapshotHash(const fs::path& root, std::string& hash, std::string& err) {
    std::vector<TarEntry> files;
    if (!snapshotFiles(root, files, err)) return false;
    hash = snapshotHash(files);
    return true;
}
}  // namespace cp3::cli
