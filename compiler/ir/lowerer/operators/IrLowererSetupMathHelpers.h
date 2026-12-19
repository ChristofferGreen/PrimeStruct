#pragma once

#include <functional>
#include "core/IrLowererHirExprView.h"
#include <string>
#include <vector>

#include "bindings/IrLowererBindingAdapters.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

using GetSetupMathBuiltinNameFn = std::function<bool(const HirExprView &, std::string &)>;
using GetSetupMathConstantNameFn = std::function<bool(const std::string &, std::string &)>;

struct SetupMathResolvers {
  GetSetupMathBuiltinNameFn getMathBuiltinName{};
  GetSetupMathConstantNameFn getMathConstantName{};
};
struct SetupMathAndBindingAdapters {
  SetupMathResolvers setupMathResolvers{};
  BindingTypeAdapters bindingTypeAdapters{};
};

bool isMathImportPath(const std::string &path);
bool hasProgramMathImport(const std::vector<std::string> &imports);
bool isSupportedMathBuiltinName(const std::string &name);
SetupMathResolvers makeSetupMathResolvers(bool hasMathImport);
SetupMathAndBindingAdapters makeSetupMathAndBindingAdapters(bool hasMathImport);
GetSetupMathBuiltinNameFn makeGetSetupMathBuiltinName(bool hasMathImport);
GetSetupMathConstantNameFn makeGetSetupMathConstantName(bool hasMathImport);
bool getSetupMathBuiltinName(const HirExprView &expr, bool hasMathImport, std::string &out);
bool getSetupMathConstantName(const std::string &name, bool hasMathImport, std::string &out);

} // namespace primec::ir_lowerer
