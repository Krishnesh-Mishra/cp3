// =============================================================================
// src/language/number/sema_docs.cpp - documentation for the Number surface.
// =============================================================================
#include "detail/std_tables.hpp"

#include <string>
#include <vector>

namespace cp3 {

namespace {

const DocRow kNumberMemberRows[] = {
    {"toFixed", "toFixed(digits?: f64): string",
     "Returns the number in fixed-point notation with `digits` digits after "
     "the decimal point (0 by default)."},
    {"toPrecision", "toPrecision(precision?: f64): string",
     "Returns the number in fixed or exponential notation with `precision` "
     "significant digits."},
    {"toExponential", "toExponential(digits?: f64): string",
     "Returns the number in exponential notation with `digits` digits after "
     "the decimal point."},
    {"toString", "toString(radix?: f64): string",
     "Returns the number in the given radix (default 10)."},
    {"toLocaleString", "toLocaleString(locale?: string, options?: unknown): string",
     "Returns the decimal spelling with thousands grouping in the integer "
     "part. CP3 carries no locale data: the locale/options arguments are "
     "accepted and ignored."},
};

}  // namespace

StdMemberDoc numberMemberDoc(const std::string& prop) {
    return memberDoc(kNumberMemberRows, prop);
}

std::vector<std::string> numberMemberNames() {
    return docRowNames(kNumberMemberRows);
}

}  // namespace cp3
