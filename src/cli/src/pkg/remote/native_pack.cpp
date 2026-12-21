// =============================================================================
// src/cli/src/pkg/native_pack.cpp - native assets in a `.cp3pak` DEFINITIONS.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/pkg/native_pack.hpp.
// =============================================================================
#include "detail/pkg/native_pack.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "cp3/host/native_bindings.hpp"

#include "detail/core/util.hpp"
#include "detail/cache/checksum.hpp"
#include "detail/pkg/package_graph.hpp"
#include "native/libclang/metadata.hpp"

namespace cp3::cli {

namespace {

namespace fs = std::filesystem;

constexpr const char* kNativePrefix = ".cp3/native/";

bool isPlainBindingId(const std::string& id) {
    if (id.empty() || id == "." || id == "..") return false;
    for (const char c : id) {
        if (c == '/' || c == '\\' || c == ':' || c == '"' || c == '\'') {
            return false;
        }
    }
    return true;
}

fs::path resolvedPath(const fs::path& root, const std::string& recorded) {
    const fs::path path(recorded);
    if (path.is_absolute()) return path.lexically_normal();
    return (root / path).lexically_normal();
}

std::string canonicalText(const fs::path& path) {
    std::error_code ec;
    const fs::path canonical = fs::weakly_canonical(path, ec);
    return (ec ? path.lexically_normal() : canonical).generic_string();
}

// One binding being packed: its archive prefix and the files already emitted,
// so an explicit library that also sits inside a copied lib directory is not
// stored twice.
struct BindingPack {
    const fs::path& projectRoot;
    std::string id;
    std::string root;
    std::vector<TarEntry>& entries;
    std::set<std::string> members;
    std::map<std::string, std::string> copied;
};

bool addFile(BindingPack& pack, const fs::path& source,
             const std::string& member, std::string& err) {
    std::error_code ec;
    if (!fs::is_regular_file(source, ec)) {
        err = "the native binding '" + pack.id + "' records '" +
              source.generic_string() + "', which is not a regular file";
        return false;
    }
    const std::string key = canonicalText(source);
    const auto seen = pack.copied.find(key);
    if (seen != pack.copied.end()) return true;
    if (!pack.members.insert(member).second) {
        err = "the native binding '" + pack.id +
              "' produced the archive member '" + member + "' twice";
        return false;
    }
    std::string data;
    if (!readTextFile(source, data)) {
        err = "cannot read native asset '" + source.generic_string() + "'";
        return false;
    }
    pack.copied.emplace(key, member);
    pack.entries.push_back(TarEntry{member, std::move(data)});
    return true;
}

// Copies every regular file under `sourceDir` into `prefix`, preserving the
// tree's relative layout. A missing directory is a pack error: the archive
// would otherwise install but fail to compile or link.
bool addTree(BindingPack& pack, const fs::path& sourceDir,
             const std::string& prefix, bool headers, std::string& err) {
    std::error_code ec;
    if (!fs::is_directory(sourceDir, ec)) {
        err = "the native binding '" + pack.id + "' records the directory '" +
              sourceDir.generic_string() + "', which does not exist";
        return false;
    }
    if (canonicalText(sourceDir) == canonicalText(pack.projectRoot)) {
        err = "the native binding '" + pack.id +
              "' records the project root as an include/library directory; "
              "vendor the SDK under native/ first";
        return false;
    }
    for (fs::recursive_directory_iterator it(sourceDir, ec), end; it != end;
         it.increment(ec)) {
        if (ec) {
            err = "cannot scan native directory '" + sourceDir.generic_string() +
                  "' (" + ec.message() + ")";
            return false;
        }
        if (it->is_directory(ec)) {
            const auto name = it->path().filename();
            if (name == ".cp3" || name == ".git" || name == "node_modules")
                it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        const auto extension = it->path().extension().string();
        if (headers && (extension == ".json" || extension == ".cp3" ||
                        extension == ".cp3pak" || extension == ".exe")) continue;
        if (!headers && extension != ".a" && extension != ".lib" && extension != ".dll" &&
            extension != ".dylib" && it->path().filename().string().find(".so") == std::string::npos)
            continue;
        const fs::path rel = fs::relative(it->path(), sourceDir, ec);
        if (ec) {
            err = "cannot relativize native asset '" +
                  it->path().generic_string() + "'";
            return false;
        }
        const std::string member =
            prefix + "/" + rel.generic_string();
        if (!addFile(pack, it->path(), member, err)) return false;
    }
    return true;
}

// An explicit library/DLL/source file. A numbered directory keeps two files
// with the same name from colliding while preserving the original basename -
// Windows resolves a linked DLL by name beside the executable.
std::string explicitMember(BindingPack& pack, const std::string& group,
                           std::size_t index, const fs::path& source) {
    std::string name = source.filename().generic_string();
    if (name.empty()) name = "file";
    return pack.root + "/" + group + "/" + std::to_string(index) + "/" + name;
}

bool addExplicitFiles(BindingPack& pack, const std::vector<std::string>& paths,
                      const std::string& group,
                      std::vector<std::string>& rewritten, std::string& err) {
    for (std::size_t i = 0; i < paths.size(); ++i) {
        const fs::path source = resolvedPath(pack.projectRoot, paths[i]);
        const std::string key = canonicalText(source);
        const auto seen = pack.copied.find(key);
        if (seen != pack.copied.end()) {
            rewritten.push_back(seen->second);
            continue;
        }
        const std::string member = explicitMember(pack, group, i, source);
        if (!addFile(pack, source, member, err)) return false;
        rewritten.push_back(member);
    }
    return true;
}

bool addIncludeDirs(BindingPack& pack, const NativeModule& module,
                    NativeModule& rewritten, std::string& err) {
    for (std::size_t i = 0; i < module.includeDirs.size(); ++i) {
        const fs::path source =
            resolvedPath(pack.projectRoot, module.includeDirs[i]);
        const std::string member =
            pack.root + "/include/" + std::to_string(i);
        if (!addTree(pack, source, member, true, err)) return false;
        rewritten.includeDirs.push_back(member);
    }
    return true;
}

bool addLibDirs(BindingPack& pack, const NativeModule& module,
                NativeModule& rewritten, std::string& err) {
    for (std::size_t i = 0; i < module.libDirs.size(); ++i) {
        const fs::path source =
            resolvedPath(pack.projectRoot, module.libDirs[i]);
        const std::string member = pack.root + "/lib/" + std::to_string(i);
        if (!addTree(pack, source, member, false, err)) return false;
        rewritten.libDirs.push_back(member);
    }
    return true;
}

bool packBinding(const fs::path& projectRoot, const std::string& id,
                 std::vector<TarEntry>& entries, std::string& err) {
    if (!isPlainBindingId(id)) {
        err = "native binding id '" + id + "' is not usable in an archive";
        return false;
    }
    const fs::path bindingDir = projectRoot / ".cp3" / "native" / fs::path(id);
    JsonValue metadata;
    std::string metadataError;
    if (readJsonFile(bindingDir / "native.json", metadata, metadataError) &&
        fieldString(metadata, "schema") == "cp3-native-binding/2") {
        std::vector<TarEntry> snapshot;
        if (!snapshotFiles(bindingDir, snapshot, err)) return false;
        for (auto& item : snapshot) {
            item.name = std::string(kNativePrefix) + id + "/" + item.name;
            entries.push_back(std::move(item));
        }
        return true;
    }
    const NativeReadResult read = readNativeBinding(bindingDir);
    if (read.status != NativeReadStatus::Ok) {
        err = "cannot pack native binding '" + id + "': " + read.message;
        if (!read.remedy.empty()) err += "; " + read.remedy;
        return false;
    }
    std::string index;
    if (!readTextFile(bindingDir / "index.cp3", index)) {
        err = "cannot read the native binding declaration '" +
              (bindingDir / "index.cp3").generic_string() + "'";
        return false;
    }

    BindingPack pack{projectRoot, id, std::string(kNativePrefix) + id,
                     entries, {}, {}};
    NativeModule rewritten = read.module;
    rewritten.includeDirs.clear();
    rewritten.libDirs.clear();
    rewritten.staticLibraries.clear();
    rewritten.sharedLibraries.clear();
    rewritten.runtimeDlls.clear();

    if (!addIncludeDirs(pack, read.module, rewritten, err)) return false;
    if (!addLibDirs(pack, read.module, rewritten, err)) return false;
    if (!addExplicitFiles(pack, read.module.staticLibraries, "static",
                          rewritten.staticLibraries, err)) {
        return false;
    }
    if (!addExplicitFiles(pack, read.module.sharedLibraries, "shared",
                          rewritten.sharedLibraries, err)) {
        return false;
    }
    if (!addExplicitFiles(pack, read.module.runtimeDlls, "runtime",
                          rewritten.runtimeDlls, err)) {
        return false;
    }
    if (!read.module.source.empty()) {
        // `source` is descriptive: native-install records the SDK root, a
        // header path or even a pkg-config locator. Only a real file can be
        // archived; anything else stays as the author's note.
        const fs::path source = resolvedPath(projectRoot, read.module.source);
        std::error_code ec;
        if (fs::is_regular_file(source, ec)) {
            const std::string member =
                explicitMember(pack, "source", 0, source);
            if (!addFile(pack, source, member, err)) return false;
            rewritten.source = member;
        }
    }

    // The rewritten paths are relative to the project root, exactly like the
    // original metadata's paths, so the module loader needs no special case.
    entries.push_back(TarEntry{pack.root + "/native.json",
                               native::renderMetadata(rewritten, index)});
    entries.push_back(TarEntry{pack.root + "/index.cp3", std::move(index)});
    return true;
}

bool hasNativeImport(const std::string& text, const std::string& id) {
    const std::string needle = "import native";
    std::size_t at = 0;
    while ((at = text.find(needle, at)) != std::string::npos) {
        std::size_t pos = at + needle.size();
        while (pos < text.size() &&
               (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r' ||
                text[pos] == '\n')) {
            ++pos;
        }
        if (pos >= text.size() || (text[pos] != '"' && text[pos] != '\'')) {
            at = pos;
            continue;
        }
        const char quote = text[pos++];
        const std::size_t end = text.find(quote, pos);
        if (end == std::string::npos) return false;
        if (text.compare(pos, end - pos, id) == 0 &&
            end - pos == id.size()) {
            return true;
        }
        at = end + 1;
    }
    return false;
}

std::string importAlias(const std::string& id) {
    std::string out = "cp3Native_";
    for (const char c : id) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') || c == '_';
        out.push_back(plain ? c : '_');
    }
    return out;
}

bool writeEntry(const fs::path& projectRoot, const TarEntry& entry,
                std::string& err) {
    const fs::path dest = projectRoot / fs::path(entry.name);
    if (!writeTextFile(dest, entry.data, nullptr)) {
        err = "cannot write native asset " + dest.generic_string();
        return false;
    }
    return true;
}

}  // namespace

bool isNativeArchiveMember(const std::string& name) {
    return name.rfind(kNativePrefix, 0) == 0 &&
           name.size() > std::string(kNativePrefix).size();
}

std::vector<std::string> nativeBindingIdsInArchive(
    const std::vector<TarEntry>& members) {
    std::vector<std::string> ids;
    const std::string suffix = "/native.json";
    for (const TarEntry& member : members) {
        if (!isNativeArchiveMember(member.name)) continue;
        if (member.name.size() <= suffix.size()) continue;
        if (member.name.compare(member.name.size() - suffix.size(),
                                suffix.size(), suffix) != 0) {
            continue;
        }
        const std::string rest = member.name.substr(
            std::string(kNativePrefix).size(),
            member.name.size() - std::string(kNativePrefix).size() -
                suffix.size());
        if (rest.empty() || rest.find('/') != std::string::npos) continue;
        if (std::find(ids.begin(), ids.end(), rest) == ids.end()) {
            ids.push_back(rest);
        }
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

std::vector<std::string> nativeBindingIdsInText(const std::string& text) {
    std::vector<std::string> ids;
    const std::string needle = "import native";
    std::size_t at = 0;
    while ((at = text.find(needle, at)) != std::string::npos) {
        std::size_t pos = at + needle.size();
        while (pos < text.size() &&
               (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r' ||
                text[pos] == '\n')) {
            ++pos;
        }
        if (pos >= text.size() || (text[pos] != '"' && text[pos] != '\'')) {
            at = pos;
            continue;
        }
        const char quote = text[pos++];
        const std::size_t end = text.find(quote, pos);
        if (end == std::string::npos) break;
        const std::string id = text.substr(pos, end - pos);
        if (!id.empty() &&
            std::find(ids.begin(), ids.end(), id) == ids.end()) {
            ids.push_back(id);
        }
        at = end + 1;
    }
    return ids;
}

std::vector<std::string> nativeBindingIdsInDirectory(
    const fs::path& packageRoot) {
    std::vector<std::string> ids;
    const fs::path root = packageRoot / ".cp3" / "native";
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return ids;
    for (fs::directory_iterator it(root, ec), end; it != end;
         it.increment(ec)) {
        if (ec) break;
        if (!it->is_directory(ec)) continue;
        if (!fs::is_regular_file(it->path() / "native.json", ec)) continue;
        ids.push_back(it->path().filename().string());
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

bool collectNativeBindingMembers(const fs::path& projectRoot,
                                 const std::vector<std::string>& ids,
                                 std::vector<TarEntry>& entries,
                                 std::string& err) {
    for (const std::string& id : ids) {
        if (!packBinding(projectRoot, id, entries, err)) return false;
    }
    return true;
}

namespace {
std::string commonIndex(std::string index) {
    const auto begin = index.find("// Source: ");
    if (begin != std::string::npos) {
        const auto end = index.find('\n', begin);
        index.erase(begin, end == std::string::npos ? end : end - begin + 1);
    }
    return index;
}

std::string publicInterface(std::string_view index) {
    // Compiler-specific diagnostic comments and the physical system-header
    // tree can vary by target. The exposed CP3 declarations must agree.
    std::string result;
    while (!index.empty()) {
        const auto end = index.find('\n');
        const auto line = index.substr(0, end);
        if (!line.empty() && !line.starts_with("//")) {
            result.append(line);
            result.push_back('\n');
        }
        if (end == std::string_view::npos) break;
        index.remove_prefix(end + 1);
    }
    return result;
}

std::string normalizeVariantPath(const std::string& prefix, const std::string& target,
                                 const std::string& path) {
    if (!path.starts_with(prefix)) return path;
    return prefix + "targets/" + target + "/" + path.substr(prefix.size());
}

void upsertMember(std::map<std::string, std::string>& files, std::string path,
                   std::string contents) {
    files[std::move(path)] = std::move(contents);
}

bool runtimeMatchesTarget(std::string_view image, std::string_view filename, std::string_view triple) {
    const auto read = [&](std::size_t offset, unsigned bytes, bool bigEndian = false) {
        std::uint32_t value = 0;
        if (offset > image.size() || bytes > image.size() - offset) return value;
        for (unsigned i = 0; i < bytes; ++i) {
            const unsigned shift = 8 * (bigEndian ? bytes - 1 - i : i);
            value |= static_cast<std::uint32_t>(static_cast<unsigned char>(image[offset + i])) << shift;
        }
        return value;
    };
    const auto target = nativeTargetKey(triple);
    const auto arch = target.substr(0, target.find('-'));
    if (filename.ends_with(".dll")) {
        if (!target.contains("-windows-") || read(0, 2) != 0x5a4d) return false;
        const auto pe = static_cast<std::size_t>(read(0x3c, 4));
        if (pe < 0x40 || pe > image.size() || image.size() - pe < 24 || read(pe, 4) != 0x00004550)
            return false;
        const auto machine = read(pe + 4, 2);
        return (read(pe + 22, 2) & 0x2000) != 0 &&
            ((arch == "x86_64" && machine == 0x8664) || (arch == "x86" && machine == 0x14c) ||
             (arch == "aarch64" && machine == 0xaa64) || (arch.starts_with("arm") && machine == 0x1c4));
    }
    if (filename.ends_with(".so") || filename.contains(".so.")) {
        if (!(target.contains("-linux-") || target.ends_with("-android") || target.contains("-freebsd")) ||
            !image.starts_with("\x7f" "ELF") || image.size() < 20 || (image[5] != 1 && image[5] != 2)) return false;
        const auto machine = read(18, 2, image[5] == 2);
        if (read(16, 2, image[5] == 2) != 3) return false;
        return (arch == "x86_64" && machine == 62) || (arch == "x86" && machine == 3) ||
            (arch == "aarch64" && machine == 183) || (arch.starts_with("arm") && machine == 40) ||
            (arch.starts_with("riscv") && machine == 243) || (arch.starts_with("powerpc64") && machine == 21);
    }
    if (filename.ends_with(".dylib")) {
        if (!target.ends_with("-darwin")) return false;
        const std::uint32_t cpu = arch == "x86_64" ? 0x01000007 : arch == "aarch64" ? 0x0100000c : 0;
        if (!cpu) return false;
        if (read(0, 4) == 0xfeedfacf) return read(4, 4) == cpu && read(12, 4) == 6;
        const auto magic = read(0, 4, true);
        if (magic != 0xcafebabe && magic != 0xcafebabf) return false;
        const std::size_t entrySize = magic == 0xcafebabe ? 20 : 32;
        const auto count = read(4, 4, true);
        if (image.size() < 8 || count > (image.size() - 8) / entrySize) return false;
        for (std::size_t i = 0; i < count; ++i)
            if (read(8 + i * entrySize, 4, true) == cpu) return true;
        return false;
    }
    return true;
}
}  // namespace

bool stageNativeVariant(const fs::path& rawRoot, const fs::path& previous,
                        const fs::path& stagingRoot, const std::string& id,
                        const std::string& version, const JsonValue& source,
                        bool replaceInterface, bool isolateRuntime, std::string& err) {
    std::vector<TarEntry> raw;
    if (!collectNativeBindingMembers(rawRoot, {id}, raw, err)) return false;
    const std::string prefix = ".cp3/native/" + id + "/";
    JsonValue variant;
    std::string index;
    for (auto& item : raw) {
        if (item.name == prefix + "native.json" &&
            !JsonValue::parse(item.data, variant, err)) return false;
        if (item.name == prefix + "index.cp3") index = commonIndex(item.data);
    }
    const std::string target = fieldString(variant, "target");
    if (!validPackageName(target) || index.empty()) {
        err = "native target metadata does not identify a target or interface";
        return false;
    }
    if (const auto* runtime = variant.arrayField("runtimeDlls")) {
        for (const auto& file : runtime->array) {
            const auto entry = std::find_if(raw.begin(), raw.end(), [&](const auto& item) {
                return item.name == file.string;
            });
            if (entry == raw.end() || !runtimeMatchesTarget(entry->data, fs::path(file.string).filename().string(), target)) {
                err = "native runtime library '" + file.string + "' is incompatible with target '" + target + "'";
                return false;
            }
        }
    }
    const auto platformPath = "targets/" + target + "/";
    std::map<std::string, std::string> files;
    JsonValue metadata = JsonValue::object(), targets = JsonValue::object();
    std::string oldIndex;
    std::error_code ec;
    if (fs::is_directory(previous, ec)) {
        if (!readJsonFile(previous / "native.json", metadata, err) ||
            !readTextFile(previous / "index.cp3", oldIndex)) return false;
        const bool compatible = publicInterface(oldIndex) == publicInterface(index);
        if (!compatible && !replaceInterface) {
            err = "new native target '" + target + "' changes the public CP3 interface of '" + id + "'";
            return false;
        }
        if (compatible && fieldString(metadata, "schema") == "cp3-native-binding/2") {
            index = commonIndex(std::move(oldIndex));
            if (const auto* existing = metadata.find("targets")) targets = *existing;
            std::vector<TarEntry> oldFiles;
            if (!snapshotFiles(previous, oldFiles, err)) return false;
            for (auto& item : oldFiles) {
                if (!item.name.starts_with(platformPath))
                    upsertMember(files, std::move(item.name), std::move(item.data));
            }
        }
    }
    for (const char* field : {"includeDirs", "libDirs", "staticLibraries", "sharedLibraries", "runtimeDlls"}) {
        auto* paths = variant.find(field);
        if (!paths || !paths->isArray()) continue;
        for (auto& value : paths->array)
            value.string = normalizeVariantPath(prefix, target, value.string);
    }
    if (isolateRuntime) {
        const auto* runtime = variant.arrayField("runtimeDlls");
        const auto* functions = variant.arrayField("functions");
        const auto empty = [&](const char* field) {
            const auto* values = variant.arrayField(field);
            return !values || values->array.empty();
        };
        if (runtime && runtime->array.size() == 1 && functions && !functions->array.empty() &&
            empty("globals") && empty("classes") && empty("enums") &&
            std::all_of(functions->array.begin(), functions->array.end(), [&](const auto& fn) {
                const auto* overloads = fn.arrayField("overloads");
                return !fieldString(fn, "cAbiType").empty() && (!overloads || overloads->array.empty());
            })) {
            const auto& path = runtime->array.front().string;
            if (path.starts_with(prefix + platformPath)) {
                const auto rawPath = prefix + path.substr(prefix.size() + platformPath.size());
                const auto library = std::find_if(raw.begin(), raw.end(),
                    [&](const auto& item) { return item.name == rawPath; });
                if (library != raw.end()) {
                    variant.set("isolatedRuntime", JsonValue::text(path));
                    variant.set("isolatedRuntimeHash", JsonValue::text(sha256Hex(library->data)));
                }
            }
        }
    }
    variant.set("source", JsonValue::text(id));
    variant.set("contentHash", JsonValue::text(sha256Hex(index)));
    JsonValue targetRecord = JsonValue::object();
    JsonValue link = JsonValue::arrayValue();
    for (const char* field : {"staticLibraries", "sharedLibraries"}) {
        if (const auto* values = variant.arrayField(field)) {
            for (const auto& value : values->array)
                if (value.string.starts_with(prefix + platformPath))
                    link.array.push_back(JsonValue::text(value.string.substr(prefix.size() + platformPath.size())));
        }
    }
    targetRecord.set("linkLibraries", std::move(link));
    JsonValue runtime = JsonValue::arrayValue();
    if (const auto* values = variant.arrayField("runtimeDlls")) {
        for (const auto& value : values->array)
            if (value.string.starts_with(prefix + platformPath))
                runtime.array.push_back(JsonValue::text(value.string.substr(prefix.size() + platformPath.size())));
    }
    targetRecord.set("runtimeLibraries", std::move(runtime));
    targets.set(target, std::move(targetRecord));
    metadata = JsonValue::object();
    metadata.set("schema", JsonValue::text("cp3-native-binding/2"));
    metadata.set("id", JsonValue::text(id));
    metadata.set("version", JsonValue::text(version));
    const auto* cHeaders = variant.find("cHeaders");
    metadata.set("abi", JsonValue::text(cHeaders && cHeaders->boolean ? "c" : "c++"));
    if (const auto* headers = variant.find("headers")) metadata.set("headers", *headers);
    if (source.isObject() && !source.keys.empty()) {
        JsonValue sourceInfo = source;
        JsonValue validated = JsonValue::arrayValue();
        for (const auto& name : targets.keys) validated.array.push_back(JsonValue::text(name));
        sourceInfo.set("validatedTargets", std::move(validated));
        metadata.set("source", std::move(sourceInfo));
        JsonValue interface = variant;
        for (const char* field : {"libDirs", "linkNames", "staticLibraries", "sharedLibraries", "runtimeDlls"})
            interface.set(field, JsonValue::arrayValue());
        interface.erase("isolatedRuntime");
        interface.erase("isolatedRuntimeHash");
        interface.set("target", JsonValue::text(""));
        files["interface.json"] = interface.dump();
    }
    metadata.set("targets", std::move(targets));
    for (auto& item : raw) {
        std::string relative = item.name.substr(prefix.size());
        if (relative == "native.json" || relative == "index.cp3") continue;
        if (relative.starts_with("include/") && !files.contains(relative)) files[relative] = item.data;
        files[platformPath + relative] = std::move(item.data);
    }
    files[platformPath + "bindings.json"] = variant.dump();
    files["native.json"] = metadata.dump();
    files["index.cp3"] = std::move(index);
    std::vector<TarEntry> members;
    for (auto& [path, data] : files) members.push_back({prefix + path, std::move(data)});
    if (!writeSnapshotFiles(stagingRoot, members, err)) return false;
    const auto check = readNativeBinding(stagingRoot / ".cp3" / "native" / id, target);
    if (check.status != NativeReadStatus::Ok) { err = check.message; return false; }
    return true;
}

bool installNativeMembers(const std::vector<TarEntry>& members,
                          const fs::path& projectRoot, std::string& err) {
    for (const TarEntry& member : members) {
        if (!isNativeArchiveMember(member.name)) continue;
        if (!writeEntry(projectRoot, member, err)) return false;
    }
    return true;
}

bool installNativeBindingsFromDirectory(const fs::path& packageRoot,
                                        const fs::path& projectRoot,
                                        std::string& err) {
    const std::vector<std::string> ids =
        nativeBindingIdsInDirectory(packageRoot);
    if (ids.empty()) return true;
    std::vector<TarEntry> entries;
    if (!collectNativeBindingMembers(packageRoot, ids, entries, err)) {
        return false;
    }
    for (const TarEntry& entry : entries) {
        if (!writeEntry(projectRoot, entry, err)) return false;
    }
    return true;
}

bool nativeBuildFlagsFromProject(const fs::path& projectRoot,
                                 const std::vector<std::string>& ids,
                                 std::vector<std::string>& includeDirs,
                                 std::vector<std::string>& defines,
                                 std::string& err) {
    for (const std::string& id : ids) {
        const fs::path bindingDir =
            projectRoot / ".cp3" / "native" / fs::path(id);
        const NativeReadResult read = readNativeBinding(bindingDir);
        if (read.status != NativeReadStatus::Ok) {
            err = "cannot read native binding '" + id + "': " + read.message;
            if (!read.remedy.empty()) err += "; " + read.remedy;
            return false;
        }
        for (const std::string& dir : read.module.includeDirs) {
            const std::string path =
                resolvedPath(projectRoot, dir).generic_string();
            if (std::find(includeDirs.begin(), includeDirs.end(), path) ==
                includeDirs.end()) {
                includeDirs.push_back(path);
            }
        }
        for (const std::string& define : read.module.defines) {
            if (std::find(defines.begin(), defines.end(), define) ==
                defines.end()) {
                defines.push_back(define);
            }
        }
    }
    return true;
}

bool nativeBuildFlagsFromArchive(const std::vector<TarEntry>& members,
                                 const fs::path& workRoot,
                                 std::vector<std::string>& includeDirs,
                                 std::vector<std::string>& defines,
                                 std::string& err) {
    if (!installNativeMembers(members, workRoot, err)) return false;
    return nativeBuildFlagsFromProject(
        workRoot, nativeBindingIdsInArchive(members), includeDirs, defines,
        err);
}

std::string ensureNativeImports(std::string surface,
                                const std::vector<std::string>& ids) {
    std::string prefix;
    for (const std::string& id : ids) {
        if (!isPlainBindingId(id)) continue;
        if (hasNativeImport(surface, id)) continue;
        prefix += "import native \"" + id + "\" as " + importAlias(id) + ";\n";
    }
    if (prefix.empty()) return surface;
    return prefix + surface;
}

}  // namespace cp3::cli
