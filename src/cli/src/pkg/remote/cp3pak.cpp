// =============================================================================
// src/cli/src/pkg/cp3pak.cpp - the `.cp3pak` container DEFINITIONS.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/cp3pak.hpp.
//
// See detail/cp3pak.hpp for the format contract. The manifest is written
// first so a reader can validate the container version before doing anything
// with the payload.
// =============================================================================
#include "detail/pkg/cp3pak.hpp"

#include <string>

#include "detail/archive/gzip.hpp"
#include "detail/pkg/json.hpp"
#include "detail/core/util.hpp"

namespace cp3::cli {

namespace {

constexpr const char* kManifestName = "cp3pak.json";

// Reads an optional array of strings from the manifest. A malformed value is
// ignored: the field is advisory, and a reader must never reject an archive
// over it.
void readStringList(const JsonValue& doc, const char* key,
                    std::vector<std::string>& out) {
    const JsonValue* list = doc.arrayField(key);
    if (list == nullptr) return;
    for (const JsonValue& item : list->array) {
        if (item.type == JsonValue::Type::String) out.push_back(item.string);
    }
}

std::string manifestToJson(const Cp3pakManifest& manifest) {
    std::string out;
    out += "{\n";
    out += "  \"formatVersion\": " +
           std::to_string(manifest.formatVersion) + ",\n";
    out += "  \"name\": " + jsonQuote(manifest.name) + ",\n";
    out += "  \"version\": " + jsonQuote(manifest.version) + ",\n";
    out += "  \"main\": " + jsonQuote(manifest.main);
    // The binary-cache fields are optional: a source package keeps the
    // minimal manifest shape. Hand-made archives and `cp3 recompile` may
    // still record them.
    if (!manifest.cachePlatforms.empty()) {
        out += ",\n  \"cachePlatforms\": [";
        for (std::size_t i = 0; i < manifest.cachePlatforms.size(); ++i) {
            if (i != 0) out += ", ";
            out += jsonQuote(manifest.cachePlatforms[i]);
        }
        out += "]";
    }
    if (!manifest.cacheClaims.empty()) {
        out += ",\n  \"cacheClaims\": [";
        for (std::size_t i = 0; i < manifest.cacheClaims.size(); ++i) {
            if (i != 0) out += ", ";
            out += jsonQuote(manifest.cacheClaims[i]);
        }
        out += "]";
    }
    out += "\n}\n";
    return out;
}

bool parseManifest(const std::string& text, Cp3pakManifest& manifest,
                   std::string& err) {
    JsonValue doc;
    if (!JsonValue::parse(text, doc, err)) {
        err = std::string("invalid ") + kManifestName + ": " + err;
        return false;
    }
    const JsonValue* version = doc.find("formatVersion");
    if (version == nullptr || version->type != JsonValue::Type::Number) {
        err = std::string(kManifestName) + ": missing integer formatVersion";
        return false;
    }
    if (version->number != kCp3pakFormatVersion) {
        err = "unsupported .cp3pak formatVersion " +
              std::to_string(version->number) +
              " (rebuild and reinstall the package with this cp3c)";
        return false;
    }
    manifest.formatVersion = kCp3pakFormatVersion;
    if (const std::string* name = doc.stringField("name")) {
        manifest.name = *name;
    }
    if (const std::string* pkgVersion = doc.stringField("version")) {
        manifest.version = *pkgVersion;
    }
    if (const std::string* main = doc.stringField("main")) {
        manifest.main = *main;
    }
    readStringList(doc, "cachePlatforms", manifest.cachePlatforms);
    readStringList(doc, "cacheClaims", manifest.cacheClaims);
    return true;
}

}  // namespace

bool validateInstalledCp3pak(const std::filesystem::path& root, std::string& err) {
    const auto metadata = root / kManifestName;
    std::error_code ec;
    if (!std::filesystem::exists(metadata, ec) && !ec) return true;
    std::string text;
    if (!readTextFile(metadata, text)) {
        err = "cannot read " + metadata.string();
        return false;
    }
    Cp3pakManifest manifest;
    return parseManifest(text, manifest, err);
}

bool writeCp3pak(const std::filesystem::path& outPath,
                 const Cp3pakManifest& manifest,
                 const std::vector<TarEntry>& entries, std::string& err) {
    err.clear();
    std::vector<TarEntry> members;
    members.reserve(entries.size() + 1);
    TarEntry header;
    header.name = kManifestName;
    header.data = manifestToJson(manifest);
    members.push_back(std::move(header));
    members.insert(members.end(), entries.begin(), entries.end());

    std::string tarBytes;
    if (!tarWrite(members, tarBytes, err)) return false;
    std::string gzBytes;
    if (!gzipCompress(tarBytes, gzBytes, err)) return false;
    if (!writeTextFile(outPath, gzBytes, nullptr)) {
        err = "cannot write '" + outPath.string() + "'";
        return false;
    }
    return true;
}

bool readCp3pak(const std::filesystem::path& path, Cp3pakManifest& manifest,
                std::vector<TarEntry>& entries, std::string& err,
                std::string* rawManifest) {
    err.clear();
    manifest = Cp3pakManifest{};
    entries.clear();
    if (rawManifest != nullptr) rawManifest->clear();

    std::string bytes;
    if (!readTextFile(path, bytes)) {
        err = "cannot read '" + path.string() + "'";
        return false;
    }
    std::string tarBytes;
    if (!gzipDecompress(bytes, tarBytes, err)) {
        err = "'" + path.string() + "' is not a valid .cp3pak: " + err;
        return false;
    }
    std::vector<TarEntry> all;
    if (!tarRead(tarBytes, all, err)) {
        err = "'" + path.string() + "' is not a valid .cp3pak archive: " + err;
        return false;
    }

    bool sawManifest = false;
    bool sawPackageJson = false;
    for (TarEntry& member : all) {
        if (member.name == kManifestName) {
            sawManifest = true;
            if (rawManifest != nullptr) *rawManifest = member.data;
            if (!parseManifest(member.data, manifest, err)) return false;
            continue;
        }
        if (member.name == "package.json") sawPackageJson = true;
        entries.push_back(std::move(member));
    }
    if (!sawManifest) {
        err = "not a .cp3pak: no " + std::string(kManifestName) +
              " manifest inside";
        return false;
    }
    if (!sawPackageJson) {
        err = "invalid .cp3pak: no package.json inside";
        return false;
    }
    return true;
}

}  // namespace cp3::cli
