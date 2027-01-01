// =============================================================================
// src/cli/src/pkg/package_json.cpp - package.json helpers DEFINITIONS.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/package_json.hpp.
// =============================================================================
#include "detail/pkg/project_config.hpp"
#include "detail/pkg/package_json.hpp"

#include <algorithm>
#include <set>
#include <system_error>
#include <vector>

#include "detail/core/util.hpp"
#include "detail/pkg/cp3pak.hpp"
#include "detail/pkg/package_graph.hpp"

namespace cp3::cli {

bool findPackageRoot(const fs::path& startDir, fs::path& root) {
    std::error_code ec;
    fs::path probe = fs::absolute(startDir, ec);
    if (ec) probe = startDir;
    for (;;) {
        if (fs::is_regular_file(probe / "config/package.json", ec)) {
            root = probe;
            return true;
        }
        const fs::path parent = probe.parent_path();
        if (parent.empty() || parent == probe) return false;
        probe = parent;
    }
}

// Check author-facing fields before attaching any internal build data.
static bool validateMetadata(const JsonValue& doc, std::string& err) {
    std::set<std::string> seen;
    const auto invalid = [&](const std::string& key, const char* message) {
        err = "config/package.json: " + key + " " + message;
        return false;
    };
    for (std::size_t i = 0; i < doc.keys.size(); ++i) {
        const auto& name = doc.keys[i];
        const auto& value = doc.values[i];
        if (!seen.insert(name).second) return invalid(name, "is duplicated");
        if (name == "name" || name == "version" || name == "repository") {
            if (!value.isString() || value.string.empty()) return invalid(name, "must be a non-empty string");
        } else if (name == "description" || name == "license" || name == "author" || name == "homepage") {
            if (!value.isString()) return invalid(name, "must be a string");
        } else if (name == "type") {
            if (!value.isString() || (value.string != "application" && value.string != "package"))
                return invalid(name, "must be application or package");
        } else if (name == "keywords") {
            if (!value.isArray() || !std::all_of(value.array.begin(), value.array.end(),
                [](const JsonValue& item) { return item.isString() && !item.string.empty(); }))
                return invalid(name, "must contain non-empty strings");
        } else if (name == "bin") {
            if (!value.isObject() || !std::all_of(value.values.begin(), value.values.end(),
                [](const JsonValue& item) { return item.isString() && portablePackagePath(item.string); }))
                return invalid(name, "must map tool names to relative paths");
        } else if (name == "engines") {
            if (!value.isObject() || value.keys.size() != 1 || !value.stringField("cp3"))
                return invalid(name, "must contain a cp3 version range");
        } else if (name != "main" && name != "private") {
            err = "config/package.json: unsupported field \"" + name + "\"";
            return false;
        }
    }
    return true;
}

bool loadPackageJson(const fs::path& root, JsonValue& out, std::string& err) {
    fs::path path = root / "config/package.json";
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) path = root / "cp3pak.json";
    std::string text;
    if (!readTextFile(path, text)) {
        err = "cannot read " + path.string();
        return false;
    }
    if (!JsonValue::parse(text, out, err)) {
        err = path.string() + ": " + err;
        return false;
    }
    if (!out.isObject()) {
        err = path.string() + ": top-level value must be an object";
        return false;
    }
    if (path.filename() == "package.json") {
        for (auto key : {"build","scripts","dependencies","devDependencies","compiler","native","bundleDependencies"}) {
            if (out.find(key)) {
                err = path.string() + ": unsupported field " + key + ". Use config/build.json, config/scripts.json or config/lock.json";
                return false;
            }
        }
        if (!validateMetadata(out, err)) return false;
        if (const auto* priv = out.find("private"); priv && priv->type != JsonValue::Type::Bool) {
            err = "config/package.json: private must be a boolean";
            return false;
        }
        if (const auto* main = out.find("main"); main && (!main->isString() || !portablePackagePath(main->string))) {
            err = "config/package.json: main must be a relative project path";
            return false;
        }
        // Supply the package builder with its build options in memory only.
        JsonValue build;
        if (!readBuildSettings(root, build, err)) return false;
        if (auto* value = build.find("compiler")) out.set("compiler", *value);
        if (auto* value = build.find("bundleDependencies")) out.set("bundleDependencies", *value);
        out.set("build", std::move(build));
    }
    return true;
}

bool isPackageProject(const fs::path& root) {
    JsonValue manifest;
    std::string err;
    if (!loadPackageJson(root, manifest, err)) return false;
    const std::string* type = manifest.stringField("type");
    return type != nullptr && *type == "package";
}

bool bundleNativeDlls(const fs::path& root) {
    const auto* build = activeBuild(root);
    const auto* output = build ? build->find("output") : nullptr;
    const auto* bundle = output ? output->find("bundleNativeLibraries") : nullptr;
    return !bundle || bundle->boolean;
}

std::string packageName(const JsonValue& manifest, const fs::path& root) {
    if (const std::string* name = manifest.stringField("name")) {
        if (!name->empty()) return *name;
    }
    const std::string dirName = root.filename().string();
    return dirName.empty() ? "package" : dirName;
}

std::string packageVersion(const JsonValue& manifest) {
    if (const std::string* version = manifest.stringField("version")) {
        if (!version->empty()) return *version;
    }
    return "0.0.0";
}

std::string packageMain(const JsonValue& manifest) {
    if (const std::string* main = manifest.stringField("main")) {
        if (!main->empty()) return *main;
    }
    return "src/index.cp3";
}

bool validateProjectManifest(const fs::path& root, std::string& err) {
    err.clear();
    if (!validateInstalledCp3pak(root, err)) return false;
    // Standalone source files can compile without a manifest.
    std::error_code ec;
    if (!fs::is_regular_file(root / "config/package.json", ec) &&
        !fs::is_regular_file(root / "cp3pak.json", ec)) return true;
    JsonValue manifest;
    if (!loadPackageJson(root, manifest, err)) return false;
    return validateProjectManifestFields(manifest, err) && validateLockedRequirements(root, manifest, err);
}

namespace {

// Plain Levenshtein distance over bytes (categories are ASCII); used only
// for the did-you-mean suggestion on an unknown allowPerfCost category.
std::size_t editDistance(const std::string& a, const std::string& b) {
    std::vector<std::size_t> prev(b.size() + 1);
    std::vector<std::size_t> cur(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) prev[j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i) {
        cur[0] = i;
        for (std::size_t j = 1; j <= b.size(); ++j) {
            const std::size_t cost = a[i - 1] == b[j - 1] ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
        }
        prev.swap(cur);
    }
    return prev[b.size()];
}

const char* perfCostDidYouMean(const std::string& bad) {
    const char* best = nullptr;
    std::size_t bestDistance = 3;  // only distances <= 2 suggest
    for (const char* candidate : {kPerfCostCategoryUnion, kPerfCostCategoryArray}) {
        const std::size_t distance = editDistance(bad, candidate);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = candidate;
        }
    }
    return best;
}

}  // namespace

bool readAllowPerfCost(const JsonValue& manifest,
                       std::vector<std::string>& out, std::string& err) {
    out.clear();
    err.clear();
    const JsonValue* compiler = manifest.find("compiler");
    if (compiler == nullptr) return true;
    if (!compiler->isObject()) {
        err = "config/build.json: \"compiler\" must be an object";
        return false;
    }
    const JsonValue* value = compiler->find("allowPerfCost");
    if (value == nullptr) return true;
    if (!value->isArray()) {
        err = "config/build.json: \"compiler.allowPerfCost\" must be an array of "
              "category strings";
        return false;
    }
    for (const JsonValue& entry : value->array) {
        if (!entry.isString()) {
            err = "config/build.json: \"compiler.allowPerfCost\" must be an "
                  "array of category strings";
            return false;
        }
        if (!isPerfCostCategory(entry.string)) {
            err = "config/build.json: unknown allowPerfCost category \"" +
                  entry.string +
                  "\" (CP3424); valid categories are \"" +
                  kPerfCostCategoryUnion + "\", \"" + kPerfCostCategoryArray +
                  "\"";
            if (const char* suggestion = perfCostDidYouMean(entry.string)) {
                err += "; did you mean \"" + std::string(suggestion) + "\"?";
            }
            return false;
        }
        out.push_back(entry.string);
    }
    return true;
}

bool allowPerfCostForRoot(const fs::path& root,
                          std::vector<std::string>& out, std::string& err) {
    out.clear();
    err.clear();
    if (root.empty()) return true;
    std::error_code ec;
    if (!fs::is_regular_file(root / "config/package.json", ec) && !fs::is_regular_file(root / "cp3pak.json", ec)) return true;
    JsonValue manifest;
    if (!loadPackageJson(root, manifest, err)) return false;
    return readAllowPerfCost(manifest, out, err);
}

bool validateProjectManifestFields(const JsonValue& manifest, std::string& err) {
    if (!manifest.isObject()) {
        err = "package.json: top-level value must be an object";
        return false;
    }
    for (const auto* field : {"strictNumericCasts", "typeSystem", "toolchain"}) {
        if (manifest.find(field)) {
            err = std::string("package.json: unsupported field \"") + field + "\"";
            return false;
        }
    }
    {
        std::vector<std::string> categories;
        if (!readAllowPerfCost(manifest, categories, err)) return false;
    }
    return true;
}

}  // namespace cp3::cli
