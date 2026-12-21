// Private codegen proof; no source-language or runtime ABI.
#pragma once

#include "cp3/core/analysis.hpp"
#include "detail/class/class_model.h"

namespace cp3::detail {
bool isPrivateConstructionDag(const Program& program, const SemaResult& sema,
                              const ClassModel& model, bool intrinsicParseTo);
}
