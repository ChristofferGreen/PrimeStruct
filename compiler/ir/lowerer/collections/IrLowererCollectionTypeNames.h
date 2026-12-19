#pragma once

#include <functional>
#include "core/IrLowererHirExprView.h"
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

std::string normalizeCollectionBindingTypeName(const std::string &name);
bool typeTextUsesRawBuiltinSoaVectorLayout(const std::string &typeText);
bool exprUsesRawBuiltinSoaVectorLayout(const HirExprView &expr);
bool isStringTypeName(const std::string &name);

} // namespace primec::ir_lowerer
