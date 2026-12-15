// =============================================================================
// src/cli/src/detail/native_packages.cpp - std-module native backends DEFINITIONS.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/native_packages.hpp.
//
// Aggregates the per-family rows (src/std/<family>/native.hpp) into the
// selection table the build driver consults. Adding a backend for a new module
// means adding its row header + one include + one row pointer here; no other
// file in the cli module changes.
// =============================================================================
#include "detail/native/native_packages.hpp"

#include <algorithm>

#include "detail/native/native_parallel.hpp"
#include "detail/native/native_regex.hpp"

#include "../../../../std/buffer/native.hpp"
#include "../../../../std/collections/native.hpp"
#include "../../../../std/console/native.hpp"
#include "../../../../std/crypto/native.hpp"
#include "../../../../std/date/native.hpp"
#include "../../../../std/env/native.hpp"
#include "../../../../std/fs/native.hpp"
#include "../../../../std/io/native.hpp"
#include "../../../../std/json/native.hpp"
#include "../../../../std/math/native.hpp"
#include "../../../../std/network/codegen/native.hpp"
#include "../../../../std/os/native.hpp"
#include "../../../../std/path/native.hpp"
#include "../../../../std/process/native.hpp"
#include "../../../../std/string/native.hpp"
#include "../../../../language/typed-arrays/native.hpp"
#include "../../../../std/url/native.hpp"
#include "../../../../std/time/native.hpp"
#include "../../../../std/hash/native.hpp"
#include "../../../../std/concurrency/native.hpp"

#include "../../../../std/text/native.hpp"
#include "../../../../std/readline/native.hpp"

namespace cp3::cli::detail {

const std::vector<const NativePackage*>& nativePackages() {
    static const std::vector<const NativePackage*> rows = {
        &kCollectionsNativePackage,
        &kConsoleNativePackage,
        &kFsNativePackage,
        &kIoNativePackage,
        &kJsonNativePackage,
        &kMathNativePackage,
        &kOsNativePackage,
        &kPathNativePackage,
        &kProcessNativePackage,
        &kStringNativePackage,
        &kCryptoNativePackage,
        &kNetworkNativePackage,
        &kHttpCompressionNativePackage,
        &kTypedArraysNativePackage,
        &kDateNativePackage,
        &kBufferNativePackage,
        &kEnvNativePackage,
        &kUrlNativePackage,
        &kTimeNativePackage,
        &kHashNativePackage,
        &kConcurrencyNativePackage,

        &kTextNativePackage,
        &kReadlineNativePackage,
    };
    return rows;
}

std::vector<const NativePackage*> selectNativePackages(
    const std::vector<std::string>& importedStdSpecifiers) {
    std::vector<const NativePackage*> selected;
    for (const NativePackage* row : nativePackages()) {
        bool imported =
            std::find(importedStdSpecifiers.begin(), importedStdSpecifiers.end(),
                      row->specifier) != importedStdSpecifiers.end();
        // std/network's named-only sub-specifiers (fetch/websocket/server/
        // transport) share the umbrella's native package: their generated
        // code names the same runtime TUs, marker-gated per TU.
        if (!imported && row == &kNetworkNativePackage) {
            for (const char* part :
                 {"std/network/fetch", "std/network/websocket",
                  "std/network/server", "std/network/transport"}) {
                imported = std::find(importedStdSpecifiers.begin(),
                                      importedStdSpecifiers.end(),
                                      part) != importedStdSpecifiers.end();
                if (imported) break;
            }
        }
        if (imported) selected.push_back(row);
    }
    return selected;
}

std::vector<const NativePackage*> selectCoreNativePackages(
    bool usesRegex, bool usesCollections, bool usesParallel) {
    std::vector<const NativePackage*> selected;
    if (usesRegex) selected.push_back(&kRegexCoreNativePackage);
    if (usesCollections) selected.push_back(&kCollectionsNativePackage);
    if (usesParallel) selected.push_back(&kParallelCoreNativePackage);
    return selected;
}

}  // namespace cp3::cli::detail
