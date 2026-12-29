// =============================================================================
// src/cli/src/commands/build_native.cpp - the native binding build integration.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/native_build.hpp.
//
// A native binding records what its C++ library needs: the include roots, the
// preprocessor defines, the library directories, the libraries to link and the
// runtime DLLs the executable must find next to it. This unit adds those to
// the build (the incremental profile and `--release` alike) and copies the
// runtime DLLs.
//
// The recorded paths are absolute (native-install wrote them that way) or
// relative to the project root, which the module resolver resolved when it
// loaded the binding.
// =============================================================================
#include "detail/native/native_build.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "detail/cache/checksum.hpp"
#include "detail/core/util.hpp"
#include "detail/pkg/package_json.hpp"
#include "detail/toolchain/toolchain.hpp"

namespace cp3::cli::detail {

namespace fs = std::filesystem;

namespace {

struct TargetAbi {
    std::string_view arch;
    std::string_view platform;
    std::string_view environment;
};

TargetAbi targetAbi(std::string_view triple) {
    TargetAbi result;
    result.arch = triple.substr(0, triple.find('-'));
    if (result.arch == "amd64") result.arch = "x86_64";
    if (result.arch == "arm64") result.arch = "aarch64";
    if (result.arch == "i386" || result.arch == "i486" ||
        result.arch == "i586" || result.arch == "i686") result.arch = "x86";

    if (triple.contains("windows") || triple.contains("mingw") ||
        triple.contains("win32") || triple.contains("msvc")) {
        result.platform = "windows";
        if (triple.contains("msvc")) result.environment = "msvc";
        else if (triple.contains("mingw") || triple.contains("windows-gnu"))
            result.environment = "gnu";
    } else if (triple.contains("android")) {
        result.platform = "android";
    } else if (triple.contains("linux")) {
        result.platform = "linux";
        if (triple.contains("musleabihf")) result.environment = "musleabihf";
        else if (triple.contains("musleabi")) result.environment = "musleabi";
        else if (triple.contains("musl")) result.environment = "musl";
        else if (triple.contains("gnueabihf")) result.environment = "gnueabihf";
        else if (triple.contains("gnueabi")) result.environment = "gnueabi";
        else if (triple.contains("gnu")) result.environment = "gnu";
    } else if (triple.contains("darwin") || triple.contains("macos")) {
        result.platform = "macos";
    } else if (triple.contains("ios")) {
        result.platform = "ios";
    } else if (triple.contains("freebsd")) {
        result.platform = "freebsd";
    } else if (result.arch.starts_with("wasm")) {
        result.platform = "wasm";
    }
    return result;
}

std::string compilerTarget(const Toolchain& toolchain) {
    for (auto it = toolchain.targetFlags.rbegin(); it != toolchain.targetFlags.rend(); ++it) {
        if (it->starts_with("--target=")) return it->substr(9);
    }
    std::vector<std::string> command{toolchain.program};
    command.insert(command.end(), toolchain.targetFlags.begin(), toolchain.targetFlags.end());
    command.push_back("-print-target-triple");
    std::string output;
    if (runProcessCapture(command, output) != 0) return {};
    const auto begin = output.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    return output.substr(begin, output.find_first_of(" \t\r\n", begin) - begin);
}

bool checkTargetAbis(const std::vector<NativeBinding>& bindings, const Toolchain& toolchain) {
    if (std::none_of(bindings.begin(), bindings.end(), [](const auto& binding) {
            return !binding.module.target.empty();
        })) return true;
    const std::string target = compilerTarget(toolchain);
    if (target.empty()) return true;
    const TargetAbi actual = targetAbi(target);
    const auto differs = [](std::string_view left, std::string_view right) {
        return !left.empty() && !right.empty() && left != right;
    };
    for (const NativeBinding& binding : bindings) {
        if (binding.module.target.empty()) continue;
        const TargetAbi expected = targetAbi(binding.module.target);
        if (!differs(expected.arch, actual.arch) &&
            !differs(expected.platform, actual.platform) &&
            !differs(expected.environment, actual.environment)) continue;
        std::fprintf(stderr,
                     "cp3c: native binding '%s' targets '%s', which is incompatible "
                     "with compiler target '%s'; regenerate the binding for this target\n",
                     binding.id.c_str(), binding.module.target.c_str(), target.c_str());
        return false;
    }
    return true;
}

// Copies one recorded runtime library next to the executable.
bool copyRuntimeDll(const std::string& id, const std::string& recorded,
                    const fs::path& destination) {
    std::error_code ec;
    const fs::path source(recorded);
    if (!fs::is_regular_file(source, ec)) {
        std::fprintf(stderr,
                     "cp3c: the native binding '%s' records the runtime library "
                     "'%s', which does not exist\n",
                     id.c_str(), recorded.c_str());
        return false;
    }
    fs::create_directories(destination.parent_path(), ec);
    if (!ec) fs::copy_file(source, destination,
                  fs::copy_options::overwrite_existing, ec);
    if (ec) {
#ifdef _WIN32
        // A running executable may have this DLL mapped without write sharing.
        // The existing copy is usable if it contains exactly the required bytes.
        std::string required, existing;
        if (ec == std::errc::permission_denied &&
            readTextFile(source, required) && readTextFile(destination, existing) &&
            required == existing) return true;
#endif
        std::fprintf(stderr,
                     "cp3c: cannot copy the native runtime library '%s' next to "
                     "the executable: %s\n",
                     recorded.c_str(), ec.message().c_str());
        return false;
    }
    return true;
}

// The runtime DLLs of every binding, next to the executable.
bool copyRuntimeDlls(const std::vector<NativeBinding>& bindings,
                     const BuildLayout& layout) {
    if (bindings.empty()) return true;
    // package.json's "build": { "bundleNativeDlls": false } turns the copying
    // off (the DLLs are then the user's to provide).
    if (!bundleNativeDlls(layout.projectRoot)) return true;
    const fs::path targetDir = layout.exePath.parent_path();
    for (const NativeBinding& binding : bindings) {
        if (!binding.module.isolatedRuntime.empty()) {
            const auto destination = targetDir / isolatedNativeRuntimePath(binding.module);
            std::string existing;
            if ((!readTextFile(destination, existing) || sha256Hex(existing) != binding.module.isolatedRuntimeHash) &&
                !copyRuntimeDll(binding.id, binding.module.isolatedRuntime, destination)) return false;
            continue;
        }
        for (const std::string& dll : binding.module.runtimeDlls) {
            if (!copyRuntimeDll(binding.id, dll, targetDir / fs::path(dll).filename())) return false;
        }
    }
    return true;
}

bool checkNativeLibraryConflicts(const std::vector<NativeBinding>& bindings) {
    struct Library { std::string path; const NativeBinding* binding; };
    std::map<std::string, Library> runtimeNames;
    std::map<std::string, const NativeBinding*> linkNames;
    for (const auto& binding : bindings) {
        if (!binding.module.isolatedRuntime.empty()) continue;
        for (const auto& path : binding.module.runtimeDlls) {
            std::string name = fs::path(path).filename().generic_string();
#ifdef _WIN32
            for (char& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
#endif
            const auto [it, inserted] = runtimeNames.emplace(name, Library{path, &binding});
            if (inserted || it->second.path == path) continue;
            std::string first, second;
            if (readTextFile(it->second.path, first) && readTextFile(path, second) && first == second) continue;
            std::fprintf(stderr, "cp3c: native runtime '%s' for '%s' conflicts with '%s' (target %s)\n",
                         name.c_str(), binding.dir.c_str(), it->second.binding->dir.c_str(),
                         binding.module.target.c_str());
            return false;
        }
        for (const auto& name : binding.module.linkNames) {
            const auto [it, inserted] = linkNames.emplace(name, &binding);
            if (inserted || it->second->dir == binding.dir) continue;
            // System libraries can be deliberately shared. A SDK-local library
            // with the same linker name requires unambiguous owner-specific linking.
            if (it->second->module.staticLibraries.empty() && it->second->module.sharedLibraries.empty() &&
                binding.module.staticLibraries.empty() && binding.module.sharedLibraries.empty()) continue;
            std::fprintf(stderr, "cp3c: native link name '%s' is shared by '%s' and '%s' (target %s)\n",
                         name.c_str(), it->second->dir.c_str(), binding.dir.c_str(),
                         binding.module.target.c_str());
            return false;
        }
    }
    return true;
}

// MinGW linkers can consume an exported DLL directly. A bare -lfoo may
// search only for import/static archives (in particular with -static).
// Retain the usual linker search order whenever an archive is available.
std::string nativeLinkInput(const NativeModule& module, const std::string& name) {
    const auto matchesFile = [&](const std::string& path, std::string_view extension) {
        const auto file = fs::path(path).filename().string();
        if (!file.ends_with(extension)) return false;
        const auto stem = std::string_view(file).substr(0, file.size() - extension.size());
        return stem == name || (stem.starts_with("lib") && stem.substr(3) == name);
    };
    // Explicit SDK artifacts have priority over the global linker search
    // path. Import archives are usable with the application's static profile.
    for (const auto* libraries : {&module.staticLibraries, &module.sharedLibraries}) {
        for (const auto& path : *libraries)
            if (matchesFile(path, ".dll.a")) return path;
    }
    for (const auto* libraries : {&module.staticLibraries, &module.sharedLibraries}) {
        for (const auto& path : *libraries) {
            if (matchesFile(path, ".a") || matchesFile(path, ".lib") ||
                matchesFile(path, ".so") || matchesFile(path, ".dylib")) return path;
        }
    }
    const auto target = targetAbi(module.target);
    if (target.environment == "gnu" && target.platform == "windows") {
        const auto archive = [&](const auto& path) {
            return matchesFile(path, ".dll.a") || matchesFile(path, ".a") || matchesFile(path, ".lib");
        };
        if (std::none_of(module.staticLibraries.begin(), module.staticLibraries.end(), archive) &&
            std::none_of(module.sharedLibraries.begin(), module.sharedLibraries.end(), archive)) {
            for (const auto& path : module.sharedLibraries) {
                if (matchesFile(path, ".dll")) return path;
            }
        }
    }
    return "-l" + name;
}

}  // namespace

bool staticArchiveBindings(const std::vector<NativeBinding>& bindings) {
    for (const auto& binding : bindings) {
        const auto& module = binding.module;
        if (!module.sharedLibraries.empty() || !module.runtimeDlls.empty() ||
            !module.isolatedRuntime.empty() || module.linkNames.empty()) return false;
        for (const auto& name : module.linkNames) {
            const auto path = nativeLinkInput(module, name);
            if (!path.ends_with(".a") || path.ends_with(".dll.a") ||
                std::find(module.staticLibraries.begin(), module.staticLibraries.end(),
                          path) == module.staticLibraries.end()) return false;
        }
    }
    return true;
}

bool applyNativeBindings(const std::vector<NativeBinding>& bindings,
                         const Toolchain& toolchain, BuildLayout& layout,
                         NativeBuildFlags& flags) {
    if (bindings.empty()) return true;
    if (!checkTargetAbis(bindings, toolchain) || !checkNativeLibraryConflicts(bindings)) return false;
#if !defined(_WIN32) && !defined(__APPLE__)
    if (std::any_of(bindings.begin(), bindings.end(), [](const auto& binding) {
            return !binding.module.isolatedRuntime.empty();
        })) flags.link.push_back("-ldl");
#endif
    if (bundleNativeDlls(layout.projectRoot) && std::any_of(bindings.begin(), bindings.end(), [](const auto& binding) {
            return !binding.module.runtimeDlls.empty();
        })) {
#if defined(__APPLE__)
        flags.link.push_back("-Wl,-rpath,@loader_path");
#elif !defined(_WIN32)
        flags.link.push_back("-Wl,-rpath,$ORIGIN");
#endif
    }
    std::error_code ec;
    for (const NativeBinding& binding : bindings) {
        if (!binding.module.isolatedRuntime.empty()) continue;
        for (const std::string& dir : binding.module.includeDirs) {
            const fs::path path(dir);
            if (!fs::is_directory(path, ec)) {
                std::fprintf(stderr,
                             "cp3c: the native binding '%s' records the include "
                             "directory '%s', which does not exist\n",
                             binding.id.c_str(), dir.c_str());
                return false;
            }
            // The include root joins the program's own: the header
            // fingerprint then covers the SDK's headers, so a changed one
            // retires the object (detail/cache.hpp). A root already in
            // the list (an always-available D72 tree, say) is not added
            // twice.
            addUniqueIncludeDir(layout.includeDirs, path);
        }
        for (const std::string& define : binding.module.defines) {
            flags.compile.push_back("-D" + define);
        }
        for (const std::string& dir : binding.module.libDirs) {
            flags.link.push_back("-L" + dir);
        }
        for (const std::string& name : binding.module.linkNames) {
            flags.link.push_back(nativeLinkInput(binding.module, name));
        }
    }
    return copyRuntimeDlls(bindings, layout);
}

}  // namespace cp3::cli::detail
