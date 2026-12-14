// =============================================================================
// Numeric formatting methods are available without an import.
// =============================================================================
#include "detail/analyzer.h"

#include <optional>
#include <string>

#include "detail/scopes.h"

namespace cp3 {

Type Analyzer::numberMember(const std::string& prop) {
    if (prop == "toFixed" || prop == "toPrecision" ||
        prop == "toExponential") {
        return withOptionalTail(
            Type::function({Type::f64()}, Type::string()));
    }
    if (prop == "toString") {
        return withOptionalTail(
            Type::function({Type::f64()}, Type::string()));
    }
    if (prop == "toLocaleString") {
        // `toLocaleString(locale?, options?)`: grouping only (no locale
        // data in CP3 — extra args accepted and ignored at runtime).
        return withOptionalTail2(Type::function(
            {Type::string(), Type::unknown()}, Type::string()));
    }
    return ambient();
}

}  // namespace cp3
