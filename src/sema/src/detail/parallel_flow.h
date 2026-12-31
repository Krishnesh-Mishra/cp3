#pragma once

#include <functional>
#include <optional>
#include <string>

#include "cp3/core/analysis.hpp"
#include "cp3/core/ast.hpp"
#include "cp3/diag/diagnostic.hpp"

namespace cp3::parallel_detail {

using FlowReport = std::function<void(const char*, const SourceSpan&, std::string,
                                      std::string, std::optional<DiagnosticEdit>)>;
void checkFlow(Program& program, SemaResult& sema, const FlowReport& report);

}  // namespace cp3::parallel_detail
