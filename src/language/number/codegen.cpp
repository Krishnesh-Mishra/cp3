// =============================================================================
// src/language/number/codegen.cpp - lowering for the language-level Number surface.
//
// `(1.234).toFixed(2)` -> cp3::runtime::numbers::toFixed(receiver, 2.0)
// =============================================================================
#include "detail/generator/generator.h"

#include <string>

#include "cp3/diag/diagnostic_codes.hpp"

#include "detail/int/builtin_tables.h"
#include "detail/generator/type_map.h"

namespace cp3 {

using namespace detail;

namespace {

const char* const kNumberMethods[] = {"toFixed", "toPrecision",
                                      "toExponential", "toString"};

}  // namespace

std::string Generator::emitNumberMethodCall(const CallExpr& c,
                                            const MemberExpr& m) {
    if (!CP3_IN_TABLE(m.property, kNumberMethods)) return std::string();
    needsNumber_ = true;
    std::string argument;
    if (m.property == "toFixed") {
        argument = c.arguments.empty() ? "0.0"
                                       : (c.arguments.front()
                                              ? expr(*c.arguments.front())
                                              : "0.0");
    } else if (m.property == "toPrecision") {
        argument = c.arguments.empty() ? "6.0"
                                       : (c.arguments.front()
                                              ? expr(*c.arguments.front())
                                              : "6.0");
    } else if (m.property == "toString") {
        argument = c.arguments.empty() ? "10.0"
                                       : (c.arguments.front()
                                              ? expr(*c.arguments.front())
                                              : "10.0");
    } else {
        argument = c.arguments.empty() ? "6.0"
                                       : (c.arguments.front()
                                              ? expr(*c.arguments.front())
                                              : "6.0");
    }
    return "::cp3::runtime::numbers::" + m.property + "(" +
           expr(*m.object) + ", " + argument + ")";
}

}  // namespace cp3
