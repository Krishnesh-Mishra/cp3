// =============================================================================
// src/cli/src/pkg/package_json.cpp - package.json helpers DEFINITIONS.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/package_json.hpp.
// =============================================================================
#include "detail/pkg/package_json.hpp"

#include <system_error>

#include "detail/core/util.hpp"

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
    const fs::path path = root / "package.json";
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

bool applyProjectTypeSettings(const fs::path& root, CompileOptions& compile,
                              std::string& err) {
    err.clear();
    // No manifest is not an error: one-off `cp3c run file.cp3` outside a
    // project (and the test runner's preflight probe) simply keeps the
    // compiler default (typescript, or an explicit --type-system flag). Only
    // an existing-but-broken manifest is a hard error.
    std::error_code ec;
    if (!fs::is_regular_file(root / "package.json", ec)) return true;
    JsonValue manifest;
    if (!loadPackageJson(root, manifest, err)) return false;
    // v0.3.0 §1.4: the `strictNumericCasts` field was removed. Its presence
    // (any value) is a hard error so an old manifest cannot silently keep the
    // old implicit-conversion behavior.
    if (const JsonValue* strict = manifest.find("strictNumericCasts")) {
        (void)strict;
        err = "package.json: \"strictNumericCasts\" was removed in v0.3.0. "
              "Native mode has no implicit numeric conversions at all, and "
              "typescript mode has no native types - delete the field.";
        return false;
    }
    // v0.3.0 §1.2: `typeSystem` is exactly "typescript" or "native". Any other
    // value (including the old "rust"/"cpp") is a hard error with the
    // migration text.
    compile.typeSystem = TypeSystem::TypeScript;
    if (const JsonValue* field = manifest.find("typeSystem")) {
        if (!field->isString()) {
            err = "package.json: \"typeSystem\" must be \"typescript\" or \"native\".";
            return false;
        }
        if (!parseTypeSystem(field->string, compile.typeSystem)) {
            err = "package.json: \"typeSystem\": \"" + field->string +
                  "\" is no longer supported. v0.3.0 has two modes: "
                  "\"typescript\" (default) or \"native\". Switch the manifest "
                  "to \"native\" and fix the old type sites by hand "
                  "(i8/i16/i32/i64/i128/u8/.../usize/isize/f32/f64/bool).";
            return false;
        }
    }
    return true;
}

}  // namespace cp3::cli
