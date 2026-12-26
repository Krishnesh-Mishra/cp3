#include "detail/native/native_project.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <set>
#include <system_error>

#include "cp3/host/native_bindings.hpp"
#include "detail/cache/checksum.hpp"
#include "detail/cache/cache_binary.hpp"
#include "detail/core/commands.hpp"
#include "detail/core/util.hpp"
#include "detail/native/native_install.hpp"
#include "detail/pkg/package_graph.hpp"
#include "detail/pkg/lockfile.hpp"
#include "detail/pkg/package_json.hpp"
#include "detail/pkg/native_pack.hpp"
#include "detail/toolchain/toolchain.hpp"
#include "native/sdk/sdk.hpp"

namespace cp3::cli {
namespace {

bool reject(std::string& err, std::string message) { err = std::move(message); return false; }

bool enabled(const JsonValue& doc, const char* name) {
    const auto* field = doc.find(name);
    return field && field->type == JsonValue::Type::Bool && field->boolean;
}

JsonValue list(const std::vector<std::string>& values) {
    auto array = JsonValue::arrayValue();
    for (const auto& value : values) array.array.push_back(JsonValue::text(value));
    return array;
}

bool stringList(const JsonValue& doc, const char* field, std::vector<std::string>& out,
                std::string& err, bool paths = false) {
    const auto* value = doc.find(field);
    if (!value) return true;
    if (!value->isArray()) return reject(err, std::string(field) + " must be an array");
    for (const auto& item : value->array) {
        if (!item.isString() || (paths && !portablePackagePath(item.string)))
            return reject(err, std::string("invalid ") + field + " entry");
        out.push_back(item.string);
    }
    return true;
}

std::string compilerTriple(const Toolchain& tc) {
    for (auto it = tc.targetFlags.rbegin(); it != tc.targetFlags.rend(); ++it)
        if (it->starts_with("--target=")) return it->substr(9);
    if (!tc.found()) return {};
    std::string triple;
    if (runProcessCapture({tc.program, "-print-target-triple"}, triple) != 0) return {};
    const auto end = triple.find_first_of(" \r\n\t");
    return triple.substr(0, end);
}

bool windowsTarget(std::string_view target) {
    return target.find("windows") != std::string_view::npos ||
        target.find("mingw") != std::string_view::npos;
}

bool appleTarget(std::string_view target) {
    return target.find("apple") != std::string_view::npos ||
        target.find("darwin") != std::string_view::npos;
}

struct Outputs {
    std::vector<std::string> link;
    std::vector<std::string> runtime;
};

Outputs conventionalOutputs(const std::string& id, const std::string& target, bool staticBuild) {
    if (staticBuild) return {{"lib/lib" + id + ".a"}, {}};
    if (windowsTarget(target)) return {{"lib/lib" + id + ".dll.a"}, {"runtime/" + id + ".dll"}};
    const std::string library = "lib" + id + (appleTarget(target) ? ".dylib" : ".so");
    return {{"lib/" + library}, {"runtime/" + library}};
}

JsonValue outputJson(const Outputs& output) {
    JsonValue doc = JsonValue::object();
    doc.set("linkLibraries", list(output.link));
    doc.set("runtimeLibraries", list(output.runtime));
    return doc;
}

std::string prompt(const char* label, const std::string& fallback) {
    std::cout << label << " [" << fallback << "]: " << std::flush;
    std::string value;
    return std::getline(std::cin, value) && !value.empty() ? value : fallback;
}

struct InitOptions {
    std::string name, description, language, target, mode, script;
    int bundle = -1, watch = -1;
    bool yes = false;
};

bool parseInit(const std::vector<std::string>& args, InitOptions& options, std::string& err) {
    for (std::size_t i = 1; i < args.size(); ++i) {
        const auto& token = args[i];
        if (token == "--yes" || token == "-y") { options.yes = true; continue; }
        if (token == "--bundle-source" || token == "--no-bundle-source") {
            options.bundle = token == "--bundle-source"; continue;
        }
        if (token == "--watch" || token == "--no-watch") {
            options.watch = token == "--watch"; continue;
        }
        std::string* field = nullptr;
        if (token == "--name") field = &options.name;
        else if (token == "--description") field = &options.description;
        else if (token == "--language") field = &options.language;
        else if (token == "--target") field = &options.target;
        else if (token == "--build-mode") field = &options.mode;
        else if (token == "--build-script") field = &options.script;
        else return reject(err, "unknown init-native option '" + token + "'");
        if (++i == args.size() || args[i].empty()) return reject(err, token + " requires a value");
        *field = args[i];
    }
    return true;
}

struct Project {
    fs::path root, externalOutput;
    std::string id, mode, target, fingerprint;
    JsonValue doc, targetDoc;
    std::vector<std::string> sources, headers, includes, defines, dependencies;
    Outputs output;
    std::string sourceIntegrity;
};

bool projectInputs(const fs::path& path, const JsonValue& doc,
                   std::vector<TarEntry>& files, std::string& err) {
    if (!snapshotFiles(path, files, err)) return false;
    std::vector<std::string> exclusions{"out"};
    const auto outputDir = fieldString(doc, "outputDir");
    if (!outputDir.empty()) exclusions.push_back(outputDir);
    if (const auto* targets = doc.find("targets"); targets && targets->isObject()) {
        for (const auto& value : targets->values) {
            const auto output = fieldString(value, "outputDir");
            if (!output.empty()) exclusions.push_back(output);
        }
    }
    std::erase_if(files, [&](const auto& file) {
        return std::any_of(exclusions.begin(), exclusions.end(), [&](const auto& exclude) {
            return file.name == exclude || file.name.starts_with(exclude + "/");
        });
    });
    return true;
}

bool readProject(const fs::path& path, const std::string& target,
                 const Toolchain& tc, Project& out, std::string& err) {
    out.root = path;
    out.target = target;
    if (!readJsonFile(path / "native-project.json", out.doc, err)) return false;
    out.id = fieldString(out.doc, "name");
    out.mode = fieldString(out.doc, "buildMode");
    if (!validPackageName(out.id) || path.filename().string() != out.id ||
        (out.mode != "cp3" && out.mode != "external"))
        return reject(err, "invalid native project name or build mode in " + path.generic_string());
    if (!stringList(out.doc, "sources", out.sources, err, true) ||
        !stringList(out.doc, "headers", out.headers, err, true) ||
        !stringList(out.doc, "includeDirs", out.includes, err, true) ||
        !stringList(out.doc, "defines", out.defines, err) ||
        !stringList(out.doc, "nativeDependencies", out.dependencies, err)) return false;
    if (out.headers.empty()) return reject(err, "native project requires public headers");
    if (const auto* targets = out.doc.find("targets"); targets && targets->isObject()) {
        if (const auto* selected = targets->find(target)) out.targetDoc = *selected;
        else for (std::size_t i = 0; i < targets->keys.size(); ++i) {
            if (nativeTargetKey(targets->keys[i]) == nativeTargetKey(target)) {
                out.targetDoc = targets->values[i];
                break;
            }
        }
    }
    if (!out.targetDoc.isObject()) {
        if (out.mode == "external") return reject(err, "native project '" + out.id + "' has no outputs for " + target);
        out.targetDoc = outputJson(conventionalOutputs(out.id, target, fieldString(out.doc, "linkage") == "static"));
    }
    if (!stringList(out.targetDoc, "linkLibraries", out.output.link, err, true) ||
        !stringList(out.targetDoc, "runtimeLibraries", out.output.runtime, err, true)) return false;
    if (out.mode == "external") {
        std::string directory = fieldString(out.targetDoc, "outputDir");
        if (directory.empty()) {
            const auto base = fieldString(out.doc, "outputDir");
            directory = (base.empty() ? "out" : base) + std::string("/") + target;
        }
        if (!portablePackagePath(directory)) return reject(err, "invalid native outputDir '" + directory + "'");
        out.externalOutput = path / directory;
        const auto overlaps = [&](const auto& inputs) {
            return std::any_of(inputs.begin(), inputs.end(), [&](const auto& input) {
                return input == directory || input.starts_with(directory + "/") ||
                       directory.starts_with(input + "/");
            });
        };
        if (overlaps(out.headers) || overlaps(out.includes) || overlaps(out.sources) ||
            overlaps(std::vector<std::string>{"native-project.json", "src"})) {
            return reject(err, "native outputDir overlaps authored input: " + directory);
        }
    }
    std::vector<TarEntry> files;
    if (!projectInputs(path, out.doc, files, err)) return false;
    if (out.sources.empty()) {
        for (const auto& file : files) {
            const auto ext = fs::path(file.name).extension().string();
            if (file.name.starts_with("src/") && (ext == ".c" || ext == ".cpp" || ext == ".cc" || ext == ".cxx"))
                out.sources.push_back(file.name);
        }
    }
    std::vector<std::string> environment;
    if (!stringList(out.doc, "environmentInputs", environment, err)) return false;
    std::string inputs = snapshotHash(files);
    for (const auto& name : environment) {
        const char* value = std::getenv(name.c_str());
        inputs += "\n" + name + "=" + (value ? value : "");
    }
    out.sourceIntegrity = "sha256:" + sha256Hex(inputs);
    out.fingerprint = "native-build/3\n" + target + "\n" + toolchainCacheKey(tc) + "\n" + out.sourceIntegrity;
    return true;
}

class NativeEnvironment {
public:
    NativeEnvironment(const char* key, const std::string& value) : key_(key) {
        if (const char* previous = std::getenv(key_)) prior_ = previous;
        set(value);
    }
    ~NativeEnvironment() { set(prior_); }
private:
    void set(const std::string& value) {
#ifdef _WIN32
        _putenv_s(key_, value.c_str());
#else
        if (value.empty()) unsetenv(key_);
        else setenv(key_, value.c_str(), 1);
#endif
    }
    const char* key_;
    std::string prior_;
};

bool externalBuild(const Project& project, const fs::path& output, std::string& err) {
    const auto* scripts = project.doc.find("scripts");
    const auto command = scripts ? fieldString(*scripts, "build") : std::string();
    if (command.empty()) return reject(err, "native external build requires scripts.build");
    NativeEnvironment target("CP3_NATIVE_TARGET", project.target);
    NativeEnvironment destination("CP3_NATIVE_OUT", output.string());
    std::error_code ec;
    const auto previous = fs::current_path(ec);
    if (ec) return reject(err, ec.message());
    fs::current_path(project.root, ec);
    if (ec) return reject(err, ec.message());
    const int status = std::system(command.c_str());
    fs::current_path(previous, ec);
    if (status || ec) return reject(err, "native build script failed for " + project.id +
                                    " (" + project.target + "): " + command);
    return true;
}

bool independentManagedC(const Project& project) {
    const auto* systemLibraries = project.doc.arrayField("systemLibraries");
    return project.mode == "cp3" && project.dependencies.empty() &&
        (!systemLibraries || systemLibraries->array.empty()) &&
        std::all_of(project.sources.begin(), project.sources.end(), [](const auto& file) {
            return fs::path(file).extension() == ".c";
        });
}

bool managedBuild(const Project& project, const Toolchain& tc, const fs::path& output,
                  const std::vector<std::string>& dependencyFlags, std::string& err) {
    if (!tc.found() || project.sources.empty())
        return reject(err, "native project '" + project.id + "' requires a toolchain and source files");
    const bool staticBuild = fieldString(project.doc, "linkage") == "static";
    std::vector<std::string> objects;
    for (const auto& source : project.sources) {
        const auto object = output / (std::to_string(objects.size()) + ".o");
        std::vector<std::string> command{tc.program};
        command.insert(command.end(), tc.targetFlags.begin(), tc.targetFlags.end());
        const bool c = fs::path(source).extension() == ".c";
        const auto standard = fieldString(project.doc, c ? "cStandard" : "cppStandard");
        command.insert(command.end(), {"-x", c ? "c" : "c++",
            "-std=" + (standard.empty() ? (c ? "c17" : "c++20") : standard), "-O2"});
        if (!windowsTarget(project.target) && !staticBuild) command.push_back("-fPIC");
        for (const auto& include : project.includes) command.push_back("-I" + (project.root / include).string());
        for (const auto& define : project.defines) command.push_back("-D" + define);
        for (const auto& flag : dependencyFlags) if (flag.starts_with("-I")) command.push_back(flag);
        command.insert(command.end(), {"-c", (project.root / source).string(), "-o", object.string()});
        if (runProcess(command) != 0) return reject(err, "native compilation failed: " + source);
        objects.push_back(object.string());
    }
    if (project.output.link.size() != 1 || project.output.runtime.size() != (staticBuild ? 0 : 1))
        return reject(err, "CP3-managed native projects require one link output and one runtime output for shared linkage");
    const auto link = output / project.output.link.front();
    if (staticBuild) {
        std::string archiver;
        if (!findExecutable("llvm-ar", archiver) && !findExecutable("ar", archiver))
            return reject(err, "native static build needs llvm-ar or ar");
        std::vector<std::string> args{archiver, "rcs", link.string()};
        args.insert(args.end(), objects.begin(), objects.end());
        return runProcess(args) == 0 || reject(err, "native archive creation failed");
    }
    const auto runtime = output / project.output.runtime.front();
    std::vector<std::string> args{tc.program};
    args.insert(args.end(), tc.targetFlags.begin(), tc.targetFlags.end());
    // The private Windows SDK ships static compiler runtimes. Keep the
    // project DLL shared while resolving its runtime symbols from the bundle.
    if (!tc.bundleRoot.empty()) {
        args.push_back("-fuse-ld=lld");
        if (windowsTarget(project.target)) {
            args.push_back("-static-libgcc");
            args.push_back("-static-libstdc++");
        }
    }
    args.insert(args.end(), {"-shared", "-o", runtime.string()});
    args.insert(args.end(), objects.begin(), objects.end());
    for (const auto& flag : dependencyFlags) if (!flag.starts_with("-I")) args.push_back(flag);
    if (windowsTarget(project.target))
        args.push_back("-Wl,--out-implib," + link.string());
    else if (appleTarget(project.target))
        args.push_back("-Wl,-install_name,@rpath/" + runtime.filename().string());
    else {
        args.push_back("-Wl,-soname," + runtime.filename().string());
        if (independentManagedC(project)) args.push_back("-Wl,-Bsymbolic-functions");
    }
    std::vector<std::string> libraries;
    if (!stringList(project.doc, "systemLibraries", libraries, err)) return false;
    for (const auto& library : libraries) args.push_back("-l" + library);
    if (!tc.bundleRoot.empty() && windowsTarget(project.target)) args.push_back("-lwinpthread");
    if (runProcess(args) != 0) return reject(err, "native shared library link failed");
    if (!windowsTarget(project.target)) {
        std::error_code ec;
        fs::copy_file(runtime, link, fs::copy_options::overwrite_existing, ec);
        if (ec) return reject(err, "cannot stage native link library: " + ec.message());
    }
    return true;
}

bool buildProject(const fs::path& owner, Project& project, const Toolchain& tc,
                  PackageLock& lock, std::string& err) {
    const fs::path binding = owner / ".cp3" / "native" / project.id;
    const std::string key = "sha256:" + sha256Hex(project.fingerprint);
    const auto* record = lock.native.find(project.id);
    const auto* builds = record ? record->find("builds") : nullptr;
    const auto* previous = builds ? builds->find(project.target) : nullptr;
    std::error_code ec;
    const bool externalOutputReady = project.externalOutput.empty() ||
        fs::is_directory(project.externalOutput, ec);
    if (externalOutputReady && previous && fieldString(*previous, "inputFingerprint") == key) {
        std::string digest, ignored;
        if (snapshotHash(binding, digest, ignored) && digest == fieldString(*record, "integrity"))
            return true;
    }
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path stage = owner / ".cp3" / "tmp" / ("native-" + std::to_string(stamp));
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); }
    } cleanup{stage};
    const fs::path output = stage / "variant";
    ec.clear();
    fs::create_directories(output, ec);
    for (const auto* paths : {&project.output.link, &project.output.runtime})
        for (const auto& entry : *paths) fs::create_directories((output / entry).parent_path(), ec);
    if (ec) return reject(err, "cannot stage native build: " + ec.message());
    std::vector<std::string> dependencyFlags;
    for (const auto& name : project.dependencies) {
        if (!validPackageName(name)) return reject(err, "invalid native dependency '" + name + "'");
        const auto depRoot = owner / ".cp3" / "native" / name;
        const auto dep = readNativeBinding(depRoot);
        if (dep.status != NativeReadStatus::Ok)
            return reject(err, "native dependency '" + name + "' is unavailable for " + project.target);
        const auto resolve = [&](const std::string& path) { return (owner / fs::path(path)).string(); };
        for (const auto& include : dep.module.includeDirs) dependencyFlags.push_back("-I" + resolve(include));
        for (const auto& dir : dep.module.libDirs) dependencyFlags.push_back("-L" + resolve(dir));
        for (const auto& lib : dep.module.linkNames) dependencyFlags.push_back("-l" + lib);
    }
    if (!(project.mode == "external" ? externalBuild(project, output, err) :
          managedBuild(project, tc, output, dependencyFlags, err))) return false;

    for (const auto* paths : {&project.output.link, &project.output.runtime}) {
        for (const auto& entry : *paths) {
            if (!fs::is_regular_file(output / entry, ec))
                return reject(err, "native build did not produce '" + entry + "'");
        }
    }
    const fs::path sdk = stage / "sdk";
    fs::create_directories(sdk / "include", ec);
    for (const auto& dir : project.includes) {
        fs::copy(project.root / dir, sdk / "include",
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) break;
    }
    if (ec) return reject(err, "cannot stage native headers: " + ec.message());
    for (const auto& header : project.headers) {
        if (!fs::is_regular_file(project.root / header, ec))
            return reject(err, "missing public native header '" + header + "'");
        const auto dest = sdk / "include" / fs::path(header).filename();
        if (!fs::exists(dest, ec)) {
            fs::create_directories(dest.parent_path(), ec);
            fs::copy_file(project.root / header, dest, ec);
        }
        if (ec) return reject(err, "cannot stage public native header '" + header + "'");
    }
    fs::create_directories(sdk / "lib", ec);
    std::vector<std::string> nativeLinks;
    const auto copyLibraries = [&](const auto& files, const fs::path& directory) {
        for (const auto& file : files) {
            const auto dest = directory / fs::path(file).filename();
            fs::copy_file(output / file, dest, ec);
            if (ec) return false;
            nativeLinks.push_back(dest.string());
        }
        return true;
    };
    if (ec || !copyLibraries(project.output.link, sdk / "lib"))
        return reject(err, "cannot stage native link libraries: " + ec.message());
    fs::create_directories(sdk / "bin", ec);
    if (ec || !copyLibraries(project.output.runtime, sdk / "bin"))
        return reject(err, "cannot stage native runtime libraries: " + ec.message());

    NativeOptions options;
    options.name = project.id;
    options.target = project.target;
    options.input = sdk.string();
    options.out = (stage / ".cp3" / "native").string();
    options.defines = project.defines;
    options.quiet = true;
    options.links = std::move(nativeLinks);
    if (runNativeInstall(options) != kExitSuccess)
        return reject(err, "could not validate native project '" + project.id + "'");
    const fs::path prepared = stage / "prepared";
    JsonValue source = JsonValue::object();
    if (enabled(project.doc, "bundleSource")) {
        source.set("path", JsonValue::text("native/" + project.id));
        source.set("buildMode", JsonValue::text(project.mode));
    }
    const std::string oldSourceIntegrity = record ? fieldString(*record, "sourceIntegrity") : "";
    const bool preserveOtherTargets = oldSourceIntegrity == project.sourceIntegrity;
    if (!stageNativeVariant(stage, preserveOtherTargets ? binding : fs::path(), prepared,
                            project.id, record ? fieldString(*record, "version") : "0.0.0",
                            source, true, independentManagedC(project), err)) return false;
    const fs::path next = prepared / ".cp3" / "native" / project.id;
    std::string digest;
    JsonValue installed;
    if (!snapshotHash(next, digest, err) || !readJsonFile(next / "native.json", installed, err)) return false;
    fs::create_directories(binding.parent_path(), ec);
    if (ec) return reject(err, "cannot create native binding directory");
    const fs::path backup = stage / "previous";
    const fs::path outputBackup = stage / "previous-output";
    bool hadOutput = false, publishedOutput = false;
    const auto rollbackOutput = [&]() {
        if (project.externalOutput.empty()) return;
        std::error_code ignored;
        if (publishedOutput) fs::rename(project.externalOutput, output, ignored);
        if (hadOutput) fs::rename(outputBackup, project.externalOutput, ignored);
    };
    if (!project.externalOutput.empty()) {
        fs::create_directories(project.externalOutput.parent_path(), ec);
        if (ec) return reject(err, "cannot create native output directory: " + ec.message());
        const bool exists = fs::exists(project.externalOutput, ec);
        if (exists) fs::rename(project.externalOutput, outputBackup, ec);
        if (ec) return reject(err, "cannot preserve previous native output: " + ec.message());
        hadOutput = exists;
        fs::rename(output, project.externalOutput, ec);
        if (ec) {
            rollbackOutput();
            return reject(err, "cannot promote native output: " + ec.message());
        }
        publishedOutput = true;
    }
    const bool hadBinding = fs::exists(binding, ec);
    if (hadBinding) fs::rename(binding, backup, ec);
    if (ec) {
        rollbackOutput();
        return reject(err, "cannot preserve existing native binding");
    }
    fs::rename(next, binding, ec);
    if (ec) {
        if (hadBinding) { std::error_code ignored; fs::rename(backup, binding, ignored); }
        rollbackOutput();
        return reject(err, "cannot install native binding: " + ec.message());
    }
    JsonValue newRecord = JsonValue::object(), origin = JsonValue::object();
    origin.set("kind", JsonValue::text("source"));
    origin.set("path", JsonValue::text("native/" + project.id));
    origin.set("buildMode", JsonValue::text(project.mode));
    newRecord.set("origin", std::move(origin));
    auto* existingTargets = installed.find("targets");
    newRecord.set("targets", list(existingTargets ? existingTargets->keys : std::vector<std::string>{project.target}));
    newRecord.set("integrity", JsonValue::text(digest));
    newRecord.set("sourceIntegrity", JsonValue::text(project.sourceIntegrity));
    JsonValue targetBuild = JsonValue::object();
    JsonValue targetBuilds = preserveOtherTargets && builds ? *builds : JsonValue::object();
    targetBuild.set("inputFingerprint", JsonValue::text(key));
    targetBuild.set("integrity", JsonValue::text(digest));
    targetBuilds.set(project.target, std::move(targetBuild));
    newRecord.set("builds", std::move(targetBuilds));
    if (record && record->find("version")) newRecord.set("version", *record->find("version"));
    lock.native.set(project.id, std::move(newRecord));
    if (!writePackageLock(owner, lock, err)) {
        fs::remove_all(binding, ec);
        if (hadBinding) fs::rename(backup, binding, ec);
        rollbackOutput();
        return false;
    }
    return true;
}

bool authoredProjects(const fs::path& root, std::vector<fs::path>& projects, std::string& err) {
    std::error_code ec;
    if (!fs::is_directory(root / "native", ec)) return true;
    for (const auto& entry : fs::directory_iterator(root / "native", ec)) {
        if (fs::is_regular_file(entry.path() / "native-project.json", ec)) projects.push_back(entry.path());
        ec.clear();
    }
    if (ec) return reject(err, "cannot scan native source projects");
    std::sort(projects.begin(), projects.end());
    return true;
}

}  // namespace

std::string selectedNativeTarget() { return compilerTriple(detectToolchain()); }

int installProjectNativeSdk(const NativeOptions& options) {
    std::error_code ec;
    fs::path root;
    if (!options.out.empty() || options.dryRun || !findPackageRoot(fs::current_path(ec), root))
        return runNativeInstall(options);
    const auto fail = [](const std::string& err) {
        std::fprintf(stderr, "cp3c: %s\n", err.c_str());
        return kExitCompileError;
    };
    PackageLock lock;
    JsonValue author;
    std::string err;
    if (!readPackageLock(root, lock, err) || !loadPackageJson(root, author, err)) return fail(err);
    const std::string name = options.name.empty() ? packageName(author, root) : options.name;
    if (!validPackageName(name)) return fail("native binding name is not portable: " + name);
    const auto* old = lock.native.find(name);
    const auto* origin = old ? old->find("origin") : nullptr;
    if (origin && fieldString(*origin, "kind") == "source")
        return fail("native binding '" + name + "' is managed by a source project");
    if (!author.find("native")) author.set("native", JsonValue::arrayValue());
    auto* declared = author.find("native");
    if (!declared->isArray()) return fail("package.json native must be an array");
    if (std::none_of(declared->array.begin(), declared->array.end(), [&](const auto& value) {
            return value.isString() && value.string == name;
        })) declared->array.push_back(JsonValue::text(name));
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path stage = root / ".cp3" / "tmp" / ("sdk-" + std::to_string(stamp));
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); }
    } cleanup{stage};
    NativeOptions staged = options;
    staged.name = name;
    staged.out = (stage / ".cp3" / "native").string();
    staged.quiet = true;
    const int rc = runNativeInstall(staged);
    if (rc != kExitSuccess) return rc;
    const fs::path binding = root / ".cp3" / "native" / name;
    JsonValue raw, earlier;
    if (!readJsonFile(stage / ".cp3" / "native" / name / "native.json", raw, err)) return fail(err);
    const std::string target = fieldString(raw, "target");
    const bool hadDirectory = fs::is_directory(binding, ec);
    const bool readable = hadDirectory && readJsonFile(binding / "native.json", earlier, err);
    if (hadDirectory && !readable && !options.force) {
        std::fprintf(stderr, "cp3c: native binding '%s' already exists; pass --force to replace it\n", name.c_str());
        return kExitUsageError;
    }
    const auto* priorTargets = earlier.find("targets");
    const bool replacing = (priorTargets && priorTargets->find(target)) ||
        fieldString(earlier, "target") == target;
    const fs::path prepared = stage / "prepared";
    if (!stageNativeVariant(stage, readable ? binding : fs::path(), prepared, name, packageVersion(author),
                            JsonValue::object(), replacing && options.force, false, err)) return fail(err);
    const fs::path next = prepared / ".cp3" / "native" / name;
    std::string digest;
    if (!snapshotHash(next, digest, err)) return fail(err);
    auto result = readNativeBinding(next, target);
    if (result.status != NativeReadStatus::Ok) return fail(result.message);
    const std::string reportSource = fieldString(raw, "source");
    if (replacing && !options.force) {
        std::string existing;
        if (!snapshotHash(binding, existing, err) || existing != digest) {
            std::fprintf(stderr, "cp3c: native target already exists; pass --force to replace it\n");
            return kExitUsageError;
        }
        if (old && fieldString(*old, "integrity") == digest) {
            reportProjectNativeInstall(options, binding, reportSource, std::move(result.module), true);
            return kExitSuccess;
        }
    }
    JsonValue metadata;
    if (!readJsonFile(next / "native.json", metadata, err)) return fail(err);
    const auto* targetMap = metadata.find("targets");
    const auto backup = stage / "previous";
    fs::create_directories(binding.parent_path(), ec);
    if (ec) return fail("cannot create SDK directory");
    const bool hadBinding = fs::exists(binding, ec);
    if (hadBinding) fs::rename(binding, backup, ec);
    if (ec) return fail("cannot preserve SDK directory: " + ec.message());
    fs::rename(next, binding, ec);
    if (ec) {
        if (hadBinding) { std::error_code ignored; fs::rename(backup, binding, ignored); }
        return fail("cannot install SDK: " + ec.message());
    }
    JsonValue record = JsonValue::object(), source = JsonValue::object();
    source.set("kind", JsonValue::text("sdk"));
    source.set("path", JsonValue::text(options.input));
    record.set("origin", std::move(source));
    record.set("version", JsonValue::text(packageVersion(author)));
    record.set("targets", list(targetMap ? targetMap->keys : std::vector<std::string>{target}));
    record.set("integrity", JsonValue::text(digest));
    lock.native.set(name, std::move(record));
    if (!writePackageLock(root, lock, err) || !writeTextFile(root / "package.json", author.dump())) {
        fs::remove_all(binding, ec);
        if (hadBinding) fs::rename(backup, binding, ec);
        return fail(err.empty() ? "cannot record SDK registration" : err);
    }
    reportProjectNativeInstall(options, binding, reportSource, std::move(result.module), false);
    return kExitSuccess;
}

namespace {
fs::path derivedOwner(const fs::path& root, const std::string& key, const ResolvedPackage& node) {
    return root / ".cp3" / "cache" / "native" /
        sha256Hex(key + "\n" + node.integrity).substr(0, 28);
}
}

fs::path derivedNativeOwner(const fs::path& owner) {
    const auto normalized = owner.lexically_normal();
    for (fs::path root = normalized.parent_path(); !root.empty(); root = root.parent_path()) {
        if (packageLockExists(root)) {
            const auto key = normalized.lexically_relative(packageStore(root)).generic_string();
            PackageLock lock;
            std::string ignored;
            if (!readPackageLock(root, lock, ignored)) return {};
            const auto found = lock.packages.find(key);
            if (found != lock.packages.end()) return derivedOwner(root, key, found->second);
            return {};
        }
        if (root == root.parent_path()) break;
    }
    return {};
}

bool prepareNativeDependencies(const fs::path& root, std::string& err) {
    PackageLock graph;
    if (!readPackageLock(root, graph, err)) return false;
    for (const auto& [key, entry] : graph.packages) {
        const fs::path installed = packageStore(root) / fs::path(key);
        std::vector<fs::path> projects;
        if (!authoredProjects(installed, projects, err)) return false;
        if (projects.empty()) continue;
        const std::string target = selectedNativeTarget();
        if (target.empty()) return reject(err, "cannot determine target for native dependency '" + key + "'");
        bool missing = false;
        for (const auto& project : projects) {
            const auto existing = readNativeBinding(installed / ".cp3" / "native" /
                                                     project.filename(), target);
            if (existing.status != NativeReadStatus::Ok || existing.module.target.empty()) {
                missing = true;
                break;
            }
        }
        if (!missing) continue;
        const auto derived = derivedOwner(root, key, entry);
        std::error_code ec;
        if (!fs::is_directory(derived / "native", ec)) {
            std::vector<TarEntry> files;
            if (!snapshotFiles(installed, files, err)) return false;
            const std::string expected = entry.mode == "embedded" ? entry.integrity : entry.snapshotIntegrity;
            if (snapshotHash(files) != expected)
                return reject(err, "native source package snapshot was modified: " + key);
            std::erase_if(files, [](const auto& file) {
                return !file.name.starts_with("native/") && !file.name.starts_with(".cp3/native/");
            });
            if (!writeSnapshotFiles(derived, files, err)) return false;
        }
        if (!prepareNativeProjects(derived, false, err)) {
            err = "native dependency '" + key + "': " + err;
            return false;
        }
    }
    std::vector<LockEntry> links;
    if (!readLockfile(root, links, err)) return false;
    for (const auto& link : links) {
        if (link.kind != kLinkArtifact || !validPackageName(link.name)) continue;
        const auto workspace = root / ".cp3" / "link" / link.name / "graph";
        if (packageLockExists(workspace) && !prepareNativeDependencies(workspace, err)) return false;
    }
    return true;
}

int cmdInitNative(const std::vector<std::string>& args) {
    const auto fail = [](const std::string& error) {
        std::fprintf(stderr, "cp3c: %s\n", error.c_str());
        return kExitUsageError;
    };
    if (std::find(args.begin(), args.end(), "--help") != args.end() ||
        std::find(args.begin(), args.end(), "-h") != args.end()) {
        std::puts("usage: cp3 init-native --name <name> [--description <text>] [--language c|cpp]\n"
                  "       [--target <triple>] [--build-mode cp3|external] [--build-script <command>]\n"
                  "       [--bundle-source|--no-bundle-source] [--watch|--no-watch] [--yes]");
        return kExitSuccess;
    }
    InitOptions options;
    std::string err;
    if (!parseInit(args, options, err)) return fail(err);
    std::error_code ec;
    fs::path root;
    if (!findPackageRoot(fs::current_path(ec), root)) return fail("run cp3 init first");
    JsonValue author;
    PackageLock lock;
    if (!loadPackageJson(root, author, err) || !readPackageLock(root, lock, err)) return fail(err);
    const bool interactive = !options.yes && isTty(stdin);
    if (options.name.empty() && interactive) options.name = prompt("Binding name", packageName(author, root));
    if (!validPackageName(options.name)) return fail("init-native requires a portable --name");
    if (options.description.empty() && interactive) options.description = prompt("Description", "");
    if (options.language.empty()) options.language = interactive ? prompt("Language (c/cpp)", "c") : "c";
    if (options.target.empty()) {
        options.target = compilerTriple(detectToolchain());
        if (interactive) options.target = prompt("Initial compiler target", options.target);
    }
    if (options.mode.empty()) options.mode = interactive ? prompt("Build mode (cp3/external)", "cp3") : "cp3";
    if (options.mode == "external" && options.script.empty() && interactive)
        options.script = prompt("External build command", "");
    if (options.bundle < 0) options.bundle = interactive && prompt("Bundle native source (y/N)", "n") == "y";
    if (options.watch < 0) options.watch = interactive && prompt("Watch native source under dev (y/N)", "n") == "y";
    if (!validPackageName(options.target) || (options.language != "c" && options.language != "cpp") ||
        (options.mode != "cp3" && options.mode != "external") ||
        (options.mode == "external" && options.script.empty()))
        return fail("invalid language, target, or native build mode/script");
    const fs::path path = root / "native" / options.name;
    if (fs::exists(path, ec) || fs::exists(root / ".cp3" / "native" / options.name, ec) ||
        lock.native.find(options.name)) return fail("native binding already exists: " + options.name);
    if (!author.find("native")) author.set("native", JsonValue::arrayValue());
    auto* registered = author.find("native");
    if (!registered->isArray()) return fail("package.json native must be an array");
    for (const auto& id : registered->array)
        if (id.isString() && id.string == options.name) return fail("native binding already registered");
    registered->array.push_back(JsonValue::text(options.name));
    JsonValue doc = JsonValue::object(), targets = JsonValue::object();
    doc.set("name", JsonValue::text(options.name));
    if (!options.description.empty()) doc.set("description", JsonValue::text(options.description));
    doc.set("buildMode", JsonValue::text(options.mode));
    doc.set("watchUnderDev", JsonValue::truth(options.watch != 0));
    doc.set("bundleSource", JsonValue::truth(options.bundle != 0));
    const std::string header = options.name + ".h";
    doc.set("headers", list({"include/" + header}));
    doc.set("includeDirs", list({"include"}));
    targets.set(options.target, outputJson(conventionalOutputs(options.name, options.target, false)));
    doc.set("targets", std::move(targets));
    if (options.mode == "external") {
        JsonValue scripts = JsonValue::object();
        scripts.set("build", JsonValue::text(options.script));
        doc.set("scripts", std::move(scripts));
        doc.set("outputDir", JsonValue::text("out"));
        fs::create_directories(path / "out", ec);
    }
    std::string function = options.name;
    std::replace_if(function.begin(), function.end(), [](char c) { return c == '-' || c == '.'; }, '_');
    function = "cp3_" + function + "_add";
    std::string declaration = "#pragma once\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
        "int " + function + "(int left, int right);\n#ifdef __cplusplus\n}\n#endif\n";
    const std::string source = "#include \"" + header + "\"\nint " + function +
        "(int left, int right) { return left + right; }\n";
    JsonValue record = JsonValue::object(), origin = JsonValue::object();
    origin.set("kind", JsonValue::text("source"));
    origin.set("path", JsonValue::text("native/" + options.name));
    origin.set("buildMode", JsonValue::text(options.mode));
    record.set("version", JsonValue::text(packageVersion(author)));
    record.set("origin", std::move(origin));
    record.set("targets", JsonValue::arrayValue());
    lock.native.set(options.name, std::move(record));
    if (ec || !writeTextFile(path / "native-project.json", doc.dump()) ||
        !writeTextFile(path / "include" / header, declaration) ||
        !writeTextFile(path / "src" / (options.name + "." + options.language), source) ||
        !writeTextFile(path / ".gitignore", "/out/\n") || !writePackageLock(root, lock, err) ||
        !writeTextFile(root / "package.json", author.dump()))
        return fail(err.empty() ? "cannot write native project scaffold" : err);
    std::fprintf(stderr, "cp3c: initialized native source project '%s'\n", options.name.c_str());
    return kExitSuccess;
}

bool prepareNativeProjects(const fs::path& root, bool watchOnly, std::string& err) {
    std::vector<fs::path> paths;
    if (!authoredProjects(root, paths, err)) return false;
    if (paths.empty()) return true;
    PackageLock lock;
    if (!readPackageLock(root, lock, err)) return false;
    const Toolchain& tc = detectToolchain();
    const std::string target = compilerTriple(tc);
    if (target.empty()) return reject(err, "cannot determine the native toolchain target");
    std::map<std::string, Project> projects;
    for (const auto& path : paths) {
        Project project;
        if (!readProject(path, target, tc, project, err)) return false;
        projects.emplace(project.id, std::move(project));
    }
    std::set<std::string> active, done;
    const auto prepare = [&](auto&& self, Project& project) -> bool {
        if (done.contains(project.id)) return true;
        if (!active.insert(project.id).second) return reject(err, "circular native dependency at " + project.id);
        for (const auto& dependency : project.dependencies) {
            const auto found = projects.find(dependency);
            if (found != projects.end() && !self(self, found->second)) return false;
            std::string digest;
            if (!validPackageName(dependency) ||
                !snapshotHash(root / ".cp3" / "native" / dependency, digest, err)) return false;
            project.fingerprint += "\n" + dependency + "=" + digest;
        }
        if (!buildProject(root, project, tc, lock, err)) return false;
        active.erase(project.id);
        done.insert(project.id);
        return true;
    };
    for (auto& [id, project] : projects) {
        (void)id;
        if (watchOnly && !enabled(project.doc, "watchUnderDev")) continue;
        if (!prepare(prepare, project)) return false;
    }
    return true;
}

bool collectNativeProjectInputs(const fs::path& root, std::vector<fs::path>& paths, std::string& err) {
    std::vector<fs::path> projects;
    if (!authoredProjects(root, projects, err)) return false;
    for (const auto& project : projects) {
        JsonValue doc;
        if (!readJsonFile(project / "native-project.json", doc, err)) return false;
        if (!enabled(doc, "watchUnderDev")) continue;
        std::vector<TarEntry> files;
        if (!projectInputs(project, doc, files, err)) return false;
        for (const auto& file : files) paths.push_back(project / fs::path(file.name));
    }
    return true;
}

bool bundleNativeProjects(const fs::path& root, const JsonValue& author,
                          std::vector<TarEntry>& members, std::string& err) {
    std::vector<fs::path> projects;
    if (!authoredProjects(root, projects, err)) return false;
    if (projects.empty()) return true;
    CacheBinaryPlan cache;
    if (!parseCacheBinary(author, cache, err)) return false;
    for (const auto& project : projects) {
        JsonValue doc;
        if (!readJsonFile(project / "native-project.json", doc, err)) return false;
        const std::string id = fieldString(doc, "name");
        const std::string prefix = ".cp3/native/" + id + "/";
        auto metadata = std::find_if(members.begin(), members.end(), [&](const auto& item) {
            return item.name == prefix + "native.json";
        });
        JsonValue sdk;
        if (metadata == members.end() || !JsonValue::parse(metadata->data, sdk, err))
            return reject(err, "native project '" + id + "' has no validated SDK; run cp3 build");
        auto* targets = sdk.find("targets");
        if (!targets || !targets->isObject())
            return reject(err, "native project '" + id + "' has no target manifest");
        if (!enabled(doc, "bundleSource")) {
            if (const auto* desired = doc.find("targets"); desired && desired->isObject()) {
                for (const auto& target : desired->keys) {
                    const bool exists = std::any_of(targets->keys.begin(), targets->keys.end(), [&](const auto& available) {
                        return nativeTargetKey(available) == nativeTargetKey(target);
                    });
                    if (!exists) return reject(err, "binary-only project '" + id + "' lacks target '" + target + "'");
                }
            }
            continue;
        }
        std::vector<TarEntry> files;
        if (!projectInputs(project, doc, files, err)) return false;
        JsonValue retained = JsonValue::object();
        std::vector<PlatformId> included;
        for (std::size_t i = 0; i < targets->keys.size(); ++i) {
            const auto& triple = targets->keys[i];
            PlatformId platform;
            platform.family = windowsTarget(triple) ? "windows" : appleTarget(triple) ? "mac" :
                triple.find("linux") != std::string::npos ? "linux" : "";
            const auto arch = triple.substr(0, triple.find('-'));
            platform.arch = arch == "x86_64" ? "x64" : arch == "aarch64" ? "arm64" : arch;
            if (std::any_of(cache.claims.begin(), cache.claims.end(), [&](const auto& claim) {
                    return platformSatisfies(claim, platform);
                })) {
                retained.set(triple, targets->values[i]);
                included.push_back(std::move(platform));
            }
        }
        const auto missing = unsatisfiedClaims(cache.claims, included);
        if (!missing.empty()) return reject(err, "native project '" + id +
            "' has no validated binary for requested platform '" + missing.front() + "'");
        *targets = std::move(retained);
        metadata->data = sdk.dump();
        std::erase_if(members, [&](const auto& item) {
            const std::string directory = prefix + "targets/";
            if (!item.name.starts_with(directory)) return false;
            const auto rest = item.name.substr(directory.size());
            return !targets->find(rest.substr(0, rest.find('/')));
        });
        for (auto& file : files)
            members.push_back({"native/" + id + "/" + file.name, std::move(file.data)});
    }
    return true;
}
}  // namespace cp3::cli
