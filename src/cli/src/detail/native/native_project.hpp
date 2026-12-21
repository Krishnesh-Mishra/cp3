#pragma once

#include <filesystem>
#include <string>
#include <vector>
#include "detail/archive/tar.hpp"
#include "detail/pkg/json.hpp"

namespace cp3::cli {

int cmdInitNative(const std::vector<std::string>& args);
bool prepareNativeProjects(const std::filesystem::path& root, bool watchOnly,
                           std::string& err);
bool collectNativeProjectInputs(const std::filesystem::path& root,
                                std::vector<std::filesystem::path>& paths,
                                std::string& err);
bool bundleNativeProjects(const std::filesystem::path& root, const JsonValue& author,
                          std::vector<TarEntry>& members, std::string& err);
std::string selectedNativeTarget();
bool prepareNativeDependencies(const std::filesystem::path& root, std::string& err);
std::filesystem::path derivedNativeOwner(const std::filesystem::path& owner);

}
