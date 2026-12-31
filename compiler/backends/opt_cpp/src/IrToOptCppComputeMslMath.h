#pragma once

#include "primec/ir/Ir.h"
#include "primec/support/GpuMathOps.h"

#include <optional>
#include <string>
#include <vector>

namespace primec::optcpp::compute_msl {

inline std::optional<GpuMathOpInfo> lookupGpuMathCall(const SsaModule &module, uint64_t fnIndex) {
  if (fnIndex >= module.functions.size()) {
    return std::nullopt;
  }
  return lookupGpuMathOpByIrName(module.functions[static_cast<size_t>(fnIndex)].name);
}

inline std::string formatGpuMathMslCall(const GpuMathOpInfo &info,
                                        const std::vector<std::string> &args) {
  std::string expr(info.mslName);
  expr.push_back('(');
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      expr.append(", ");
    }
    expr.append(args[i]);
  }
  expr.push_back(')');
  return expr;
}

} // namespace primec::optcpp::compute_msl
