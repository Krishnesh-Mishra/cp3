// =============================================================================
// src/cli/src/pkg/package_json.cpp - package.json helpers DEFINITIONS.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/package_json.hpp.
// =============================================================================
#include "detail/pkg/package_json.hpp"

#include <algorithm>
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
        if (fs::is_regular_file(probe / "package.json", ec)) {
            root = probe;
            return true;
        }
        const fs::path parent = probe.parent_path();
        if (parent.empty() || parent == probe) return false;
        probe = parent;
    }
}

bool loadPackageJson(const fs::path& root, JsonValue& out, std::string& err) {
    fs::path path = root / "package.json";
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
    JsonValue manifest;
    std::string err;
    if (!loadPackageJson(root, manifest, err)) return true;
    const JsonValue* build = manifest.find("build");
    if (build == nullptr || !build->isObject()) return true;
    const JsonValue* bundle = build->find("bundleNativeDlls");
    if (bundle == nullptr || bundle->type != JsonValue::Type::Bool) return true;
    return bundle->boolean;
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
    if (!fs::is_regular_file(root / "package.json", ec) &&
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
        err = "package.json: \"compiler\" must be an object";
        return false;
    }
    const JsonValue* value = compiler->find("allowPerfCost");
    if (value == nullptr) return true;
    if (!value->isArray()) {
        err = "package.json: \"compiler.allowPerfCost\" must be an array of "
              "category strings";
        return false;
    }
    for (const JsonValue& entry : value->array) {
        if (!entry.isString()) {
            err = "package.json: \"compiler.allowPerfCost\" must be an "
                  "array of category strings";
            return false;
        }
        if (!isPerfCostCategory(entry.string)) {
            err = "package.json: unknown allowPerfCost category \"" +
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
    if (!fs::is_regular_file(root / "package.json", ec)) return true;
    JsonValue manifest;
    if (!loadPackageJson(root, manifest, err)) return false;
    return readAllowPerfCost(manifest, out, err);
}

bool validateProjectManifestFields(const JsonValue& manifest, std::string& err) {
    if (!manifest.isObject()) {
        err = "package.json: top-level value must be an object";
        return false;
    }
    // v0.3.0 §1.4: the `strictNumericCasts` field was removed. Its presence
    // (any value) is a hard error so an old manifest cannot silently keep the
    // old implicit-conversion behavior.
    if (manifest.find("strictNumericCasts")) {
        err = "package.json: \"strictNumericCasts\" was removed in v0.3.0. "
              "Delete the field. Numeric conversions are explicit.";
        return false;
    }
    if (manifest.find("typeSystem")) {
        err = "package.json: remove the retired \"typeSystem\" field. "
              "See the native numeric type reference at "
              "docs/content/language/04-numbers/02-native-fixed-width-types.md.";
        return false;
    }
    // Slice A: an unknown compiler.allowPerfCost category is a hard
    // manifest error (CP3424), like the retired fields above.
    {
        std::vector<std::string> categories;
        if (!readAllowPerfCost(manifest, categories, err)) return false;
    }
    return true;
}

}  // namespace cp3::cli
