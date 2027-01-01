#include "detail/pkg/project_config.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <stdexcept>

#include "cp3/diag/diagnostic.hpp"
#include "cp3/meta/version.hpp"
#include "detail/archive/platform.hpp"
#include "detail/archive/scripts.hpp"
#include "detail/core/arguments.hpp"
#include "detail/core/semver.hpp"
#include "detail/pkg/package_graph.hpp"
#include "detail/pkg/package_json.hpp"

namespace cp3::cli {
namespace {
using J = JsonValue;
using Type = J::Type;

// A CLI invocation has one owning project. Dependency roots never inherit
// the application's author-only settings. Workers only read this snapshot.
fs::path activeRoot;
J settings;

J optionalFile(const fs::path& path) {
    J doc = J::object();
    std::string error;
    if (fs::exists(path) && !readJsonFile(path, doc, error))
        throw std::runtime_error(error);
    if (!doc.isObject()) throw std::runtime_error(path.string() + ": expected an object");
    return doc;
}

void require(bool ok, const std::string& path, const std::string& message) {
    if (!ok) throw std::runtime_error(path + ": " + message);
}

bool nonempty(const J& value) {
    return value.isString() && !value.string.empty();
}

void merge(J& dest, const J& source) {
    for (size_t i = 0; i < source.keys.size(); ++i) {
        const auto& key = source.keys[i];
        if (key == "targets" || key == "extends") continue;
        auto* old = dest.find(key);
        if (old && old->isObject() && source.values[i].isObject()) merge(*old, source.values[i]);
        else dest.set(key, source.values[i]);
    }
}

void checkKeys(const J& obj, const std::string& path, const std::string& names) {
    require(obj.isObject(), path, "expected an object");
    std::set<std::string> seen;
    for (const auto& k : obj.keys) {
        require(seen.insert(k).second, path, "duplicate key " + k);
        require(!k.empty() && k.find(' ') == std::string::npos &&
                (" " + names + " ").find(" " + k + " ") != std::string::npos, path + "." + k,
                "unknown setting. Expected one of " + names);
    }
}

void validate(const J& obj, const std::string& path, int depth) {
    std::string keys = "compiler output diagnostics ";
    if (depth == 0) keys += "build run profiles files cacheBinary excludeSource bundleDependencies";
    else {
        keys += "optimization cache debugSymbols lto nativeCPU unrollLoops strictFP pgo strip";
        if (depth == 1) keys += " extends targets";
    }
    checkKeys(obj, path, keys);
    for (size_t i = 0; i < obj.keys.size(); ++i) {
        const auto& key = obj.keys[i];
        const auto& v = obj.values[i];
        const auto at = path + "." + key;
        if (key == "profiles" || key == "targets") {
            require(v.isObject(), at, "expected an object");
            std::set<std::string> seen;
            for (size_t j = 0; j < v.keys.size(); ++j) {
                const auto& name = v.keys[j];
                require(!name.empty() && seen.insert(name).second, at, "empty or duplicate name");
                if (key == "targets") {
                    PlatformId id;
                    std::string err;
                    require(parsePlatformId(name, id, err) &&
                            name == (id.family == "mac" ? "macos" : id.family) +
                                    (id.arch.empty() ? "" : "-" + id.arch), at, "unknown target " + name);
                }
                validate(v.values[j], at + "." + name, depth + 1);
            }
        } else if (key == "build" || key == "run" || key == "extends") {
            require(nonempty(v), at, "expected a profile name");
        } else if (key == "compiler") {
            checkKeys(v, at, "maxMemory jobs allowPerfCost");
            std::uint64_t mb = 0;
            if (auto* m = v.find("maxMemory"))
                require(parseMaxMemory(m->isString() ? m->string : m->dump(0), mb), at + ".maxMemory",
                        "expected positive MB or a percentage");
            if (auto* j = v.find("jobs"))
                require((j->isString() && j->string == "auto") || (j->type == Type::Number &&
                        j->number >= 1 && j->number <= 65535 && std::floor(j->number) == j->number),
                        at + ".jobs", "expected auto or an integer from 1 to 65535");
            std::vector<std::string> costs;
            std::string error;
            if (!readAllowPerfCost(obj, costs, error)) throw std::runtime_error(at + ": " + error);
        } else if (key == "output") {
            checkKeys(v, at, "name directory bundleNativeLibraries");
            if (auto* n = v.find("name"))
                require(nonempty(*n) && n->string.find_first_of("/\\:") == std::string::npos &&
                        n->string != "." && n->string != "..", at + ".name", "expected a file name");
            if (auto* d = v.find("directory")) require(nonempty(*d), at + ".directory", "expected a path");
            if (auto* b = v.find("bundleNativeLibraries"))
                require(b->type == Type::Bool, at + ".bundleNativeLibraries", "expected a boolean");
        } else if (key == "diagnostics") {
            checkKeys(v, at, "warningsAsErrors suppress");
            if (auto* b = v.find("warningsAsErrors"))
                require(b->type == Type::Bool, at + ".warningsAsErrors", "expected a boolean");
            if (auto* a = v.find("suppress"))
                require(a->isArray() && std::all_of(a->array.begin(), a->array.end(), nonempty),
                        at + ".suppress", "expected an array of warning codes");
        } else if (key == "optimization") {
            require((v.type == Type::Number && v.number >= 0 && v.number <= 3 && std::floor(v.number) == v.number)
                    || (v.isString() && (v.string == "s" || v.string == "z")), at, "expected 0, 1, 2, 3, s or z");
        } else if (key == "pgo") {
            require(nonempty(v) || v.type == Type::Bool, at, "expected true, false, auto or a path");
        } else if (key == "files") {
            require(v.isArray() && std::all_of(v.array.begin(), v.array.end(), nonempty), at, "expected file paths");
        } else if (key == "cacheBinary") {
            require(v.type == Type::Bool || (v.isArray() && std::all_of(v.array.begin(), v.array.end(), nonempty)),
                    at, "expected a boolean or an array of platform ids");
        } else require(v.type == Type::Bool, at, "expected a boolean");
    }
}

J object(const char* text) {
    J value;
    std::string message;
    if (!J::parse(text, value, message)) throw std::logic_error(message);
    return value;
}

std::string resolve(const J& profiles, std::string name, J& result) {
    std::vector<const J*> chain;
    std::set<std::string> seen;
    for (;;) {
        require(seen.insert(name).second, "config/build.json", "profile inheritance cycle at " + name);
        auto* profile = profiles.find(name);
        if (profile) chain.push_back(profile);
        const bool builtin = name == "incremental" || name == "debug" || name == "release";
        if (builtin) {
            require(!profile || !profile->find("extends"), "config/build.json", "built-in profiles cannot extend another profile");
            break;
        }
        require(profile != nullptr, "config/build.json", "unknown profile " + name);
        name = profile->find("extends") ? fieldString(*profile, "extends") : "release";
    }
    const auto& host = currentPlatform();
    const std::string os = host.family == "mac" ? "macos" : host.family;
    for (auto p = chain.rbegin(); p != chain.rend(); ++p) {
        merge(result, **p);
        if (auto* targets = (*p)->find("targets")) {
            if (auto* common = targets->find(os)) merge(result, *common);
            if (auto* specific = targets->find(os + "-" + host.arch)) merge(result, *specific);
        }
    }
    return name;
}

bool flag(const J& obj, const char* key) {
    auto* v = obj.find(key);
    return v && v->boolean;
}

void apply(const fs::path& root, const std::string& command, const J& doc, CliOptions& opt) {
    validate(doc, "config/build.json", 0);
    J empty = J::object(), scratchDefaults = J::object();
    const J& profiles = doc.find("profiles") ? *doc.find("profiles") : empty;
    for (const auto& name : profiles.keys) {
        J scratch = J::object();
        resolve(profiles, name, scratch);
    }
    const auto build = doc.find("build") ? fieldString(doc,"build") : "release";
    const auto run = doc.find("run") ? fieldString(doc,"run") : "incremental";
    resolve(profiles, build, scratchDefaults);
    resolve(profiles, run, scratchDefaults);
    auto selected = opt.profileName.empty() ? (command == "build" || command == "publish" || command == "config" ? build : run) : opt.profileName;
    if (command == "warm") selected = "incremental";
    J overrides = J::object();
    const auto base = resolve(profiles, selected, overrides);
    const bool release = base == "release";
    opt.compile.profile = release ? BuildProfile::Release :
                          base == "debug" ? BuildProfile::Debug : BuildProfile::Incremental;
    opt.profileName = selected;
    settings = object(R"({"compiler":{"maxMemory":"70%","jobs":"auto"},"output":{"directory":".cp3/out","bundleNativeLibraries":true},"diagnostics":{"warningsAsErrors":false,"suppress":[]},"optimization":0,"cache":true,"debugSymbols":false,"lto":false,"nativeCPU":false,"unrollLoops":false,"strictFP":true,"pgo":false,"strip":false})");
    if (release) merge(settings, object(R"({"optimization":3,"cache":false,"strip":true,"lto":true,"nativeCPU":true,"unrollLoops":true,"strictFP":false,"pgo":"auto"})"));
    if (base == "debug") settings.set("debugSymbols", J::truth(true));
    J common = doc;
    for (auto key : {"profiles","build","run"}) common.erase(key);
    merge(settings, common);
    merge(settings, overrides);
    // Resolve explicit flags into the same snapshot used by config show.
    if (opt.noLto) settings.set("lto", J::truth(false));
    if (opt.noNativeIsa) settings.set("nativeCPU", J::truth(false));
    if (opt.noUnrollLoops) settings.set("unrollLoops", J::truth(false));
    if (opt.strictFp) settings.set("strictFP", J::truth(true));
    if (opt.noPgo) settings.set("pgo", J::truth(false));
    if (!opt.pgoProfile.empty()) settings.set("pgo", J::text(opt.pgoProfile));
    if (opt.pgoGenerate) settings.set("pgo", J::text("generate"));
    if (!opt.optLevel.empty())
        settings.set("optimization", opt.optLevel[0] <= '3' ?
                     J::integer(opt.optLevel[0] - '0') : J::text(opt.optLevel));
    if (opt.compile.maxMemoryMb) {
        J mb;
        mb.type = Type::Number;
        mb.number = static_cast<double>(opt.compile.maxMemoryMb);
        settings.find("compiler")->set("maxMemory", mb);
    }
    const auto& compiler = *settings.find("compiler");
    const auto& output = *settings.find("output");
    const auto& diagnostics = *settings.find("diagnostics");
    if (command != "exec" && command != "test") opt.outputName = fieldString(output,"name");
    if (command != "exec" && command != "test") opt.outputDirectory = (root / fieldString(output,"directory")).string();
    const auto& memory = *compiler.find("maxMemory");
    if (!opt.compile.maxMemoryMb)
        parseMaxMemory(memory.isString() ? memory.string : memory.dump(0), opt.compile.maxMemoryMb);
    opt.jobs = static_cast<unsigned>(compiler.find("jobs")->number);
    opt.noLto |= !flag(settings,"lto");
    opt.noNativeIsa |= !flag(settings,"nativeCPU");
    opt.noUnrollLoops |= !flag(settings,"unrollLoops");
    opt.strictFp |= flag(settings,"strictFP");
    opt.cleanBuild = !flag(settings,"cache");
    opt.strip = flag(settings,"strip");
    opt.debugSymbols = flag(settings,"debugSymbols");
    opt.configured = true;
    const auto& level = *settings.find("optimization");
    if (opt.optLevel.empty()) opt.optLevel = level.isString() ? level.string : std::to_string(static_cast<int>(level.number));
    const auto& pgo = *settings.find("pgo");
    if (!opt.noPgo && !opt.pgoGenerate && opt.pgoProfile.empty()) {
        if (pgo.isString() && pgo.string != "auto") opt.pgoProfile = (root / pgo.string).string();
        if (pgo.type == Type::Bool) {
            if (pgo.boolean) opt.pgoProfile = (root / ".cp3/pgo/default.profdata").string();
            else opt.noPgo = true;
        }
    }
    require(!opt.pgoGenerate || release, "--pgo-generate", "requires the release profile (use --release)");
    std::vector<std::string> suppress;
    for (const auto& code : diagnostics.find("suppress")->array) suppress.push_back(code.string);
    DiagnosticSink::setWarningPolicy(flag(diagnostics,"warningsAsErrors"), std::move(suppress));
    settings.set("profile", J::text(selected));
    settings.set("build", J::text(build));
    settings.set("run", J::text(run));
    activeRoot = root;
}

}  // namespace

const J* activeBuild(const fs::path& root) {
    std::error_code ec;
    return !activeRoot.empty() && fs::equivalent(root, activeRoot, ec) ? &settings : nullptr;
}

bool readBuildSettings(const fs::path& root, J& result, std::string& err) {
    if (auto* active = activeBuild(root)) { result = *active; return true; }
    const auto path = root / "config/build.json";
    std::error_code ec;
    result = J::object();
    return !fs::exists(path, ec) || readJsonFile(path, result, err);
}

fs::path configuredExecutable(const CliOptions& opt, fs::path path) {
    if (!opt.outputName.empty()) {
#ifdef _WIN32
        path.replace_filename(opt.outputName + ".exe");
#else
        path.replace_filename(opt.outputName);
#endif
    }
    return opt.outputDirectory.empty() ? path : fs::path(opt.outputDirectory) / path.filename();
}

bool configureProject(const std::string& command, CliOptions& opt, std::string& err) {
    try {
        // A debug adapter can launch multiple builds in the same process.
        activeRoot.clear();
        DiagnosticSink::setWarningPolicy(false, {});
        fs::path root;
        auto start = opt.file.empty() ? fs::current_path() : fs::absolute(opt.file).parent_path();
        if (command == "publish" && !opt.positionals.empty()) start = fs::absolute(opt.positionals.front());
        if (!findPackageRoot(start, root)) {
            if (command == "config" || command == "script") throw std::runtime_error("no config/package.json found");
            require(opt.profileName.empty() || opt.profileName == "release" || opt.profileName == "incremental" ||
                    opt.profileName == "debug", "--profile", "unknown profile " + opt.profileName);
            if (opt.profileName == "release") opt.compile.profile = BuildProfile::Release;
            if (opt.profileName == "debug") opt.compile.profile = BuildProfile::Debug;
            if (opt.profileName == "incremental") opt.compile.profile = BuildProfile::Incremental;
            require(!opt.pgoGenerate || opt.compile.profile == BuildProfile::Release, "--pgo-generate", "requires the release profile (use --release)");
            return true;
        }
        root = fs::weakly_canonical(root);
        J pkg;
        if (!loadPackageJson(root, pkg, err) || !validateProjectManifestFields(pkg, err)) return false;
        if (const auto* engines = pkg.find("engines")) {
            std::string installed = kVersion;
            if (*kVersionStage && installed.find('-') == std::string::npos) installed += "-" + std::string(kVersionStage);
            bool matches = false;
            const auto range = fieldString(*engines, "cp3");
            require(checkEngineRange(parseSemVer(installed), range, matches), "config/package.json", "invalid engines.cp3 version range");
            if (!matches && command != "clean" && command != "tree") {
                std::string reason = "incompatible compiler version: project requires cp3c " + range +
                                     ", installed cp3c " + installed + ". Upgrade CP3 or retry with --ignore-version";
                if (!opt.ignoreVersion) throw std::runtime_error(reason);
                std::fprintf(stderr,"cp3c: warning: %s\n",reason.c_str());
            }
        }
        auto scripts = optionalFile(root / "config/scripts.json");
        checkKeys(scripts,"config/scripts.json","hooks scripts");
        for (auto group : {"hooks", "scripts"}) {
            const auto* entries = scripts.find(group);
            if (!entries) continue;
            require(entries->isObject(), "config/scripts.json", std::string(group) + " must be an object");
            std::set<std::string> names;
            for (size_t i = 0; i < entries->keys.size(); ++i) {
                const auto& name = entries->keys[i];
                require(names.insert(name).second, "config/scripts.json", "duplicate key " + name);
                require(!name.empty() && nonempty(entries->values[i]), "config/scripts.json", name + " must be a non-empty command string");
                if (std::string_view(group) == "hooks")
                    require((name.starts_with("pre") && hookableCommand(name.substr(3))) ||
                            (name.starts_with("post") && hookableCommand(name.substr(4))), "config/scripts.json","unknown hook " + name);
                if (command == "script" && opt.positionals.empty())
                    std::printf("%s.%s  %s\n",group,name.c_str(),entries->values[i].string.c_str());
            }
        }
        apply(root, command, optionalFile(root / "config/build.json"), opt);
        if (command == "config") {
            if (!validateLockedRequirements(root, pkg, err)) return false;
            settings.set("main", J::text(packageMain(pkg)));
            if (opt.positionals.size() > 1 || (!opt.positionals.empty() &&
                opt.positionals.front() != "show" && opt.positionals.front() != "check"))
                throw std::runtime_error("usage: cp3c config [show|check] [--profile NAME]");
            if (!opt.positionals.empty() && opt.positionals.front() == "check") std::puts("Configuration OK");
            else std::puts(settings.dump().c_str());
        }
        return true;
    } catch (const std::exception& exception) {
        err = exception.what();
        return false;
    }
}
}  // namespace cp3::cli
