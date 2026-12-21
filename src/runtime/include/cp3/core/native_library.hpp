#pragma once

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif
#endif

namespace cp3::runtime {

inline std::filesystem::path nativeExecutableDirectory() {
#ifdef _WIN32
    std::vector<wchar_t> path(512);
    for (;;) {
        const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0) break;
        if (length < path.size()) return std::filesystem::path(path.data()).parent_path();
        path.resize(path.size() * 2);
    }
#elif defined(__APPLE__)
    std::uint32_t length = 0;
    _NSGetExecutablePath(nullptr, &length);
    std::vector<char> path(length);
    if (_NSGetExecutablePath(path.data(), &length) == 0)
        return std::filesystem::canonical(path.data()).parent_path();
#else
    std::vector<char> path(512);
    for (;;) {
        const auto length = readlink("/proc/self/exe", path.data(), path.size());
        if (length < 0) break;
        if (static_cast<std::size_t>(length) < path.size())
            return std::filesystem::path(std::string(path.data(), static_cast<std::size_t>(length))).parent_path();
        path.resize(path.size() * 2);
    }
#endif
    throw std::runtime_error("cannot find the executable directory for a native SDK");
}

template<class Function>
Function loadNativeFunction(const char* relativePath, const char* symbol) {
    const auto path = nativeExecutableDirectory() / relativePath;
    // Generated call sites cache their typed pointers. Keep the program-owned
    // library loaded until exit so those pointers remain valid on every thread.
#ifdef _WIN32
    const auto module = LoadLibraryExW(path.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    const auto address = module ? GetProcAddress(module, symbol) : nullptr;
    if (module && !address) FreeLibrary(module);
#else
    const auto module = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    const auto address = module ? dlsym(module, symbol) : nullptr;
    if (module && !address) dlclose(module);
#endif
    if (!address)
        throw std::runtime_error("cannot resolve native function '" + std::string(symbol) +
                                 "' in '" + path.string() + "'");
    return reinterpret_cast<Function>(address);
}

}  // namespace cp3::runtime
