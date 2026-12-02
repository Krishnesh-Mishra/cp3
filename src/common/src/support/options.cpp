// =============================================================================
// cp3/options.cpp - the project option vocabulary (cp3/options.hpp).
//
// Only the type-system names live here: package.json stores the lower-case
// spelling ("typescript", "native") and every stage compares the enum.
// =============================================================================
#include "cp3/host/options.hpp"

#include <string>

namespace cp3 {

const char* typeSystemName(TypeSystem ts) noexcept {
    switch (ts) {
        case TypeSystem::TypeScript: return "typescript";
        case TypeSystem::Native: return "native";
    }
    return "typescript";
}

bool parseTypeSystem(const std::string& text, TypeSystem& out) noexcept {
    if (text == "typescript") {
        out = TypeSystem::TypeScript;
        return true;
    }
    if (text == "native") {
        out = TypeSystem::Native;
        return true;
    }
    return false;
}

}  // namespace cp3
