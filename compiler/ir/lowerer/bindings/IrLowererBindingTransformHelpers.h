#pragma once

#include <string>
#include "core/IrLowererHirExprView.h"
#include <vector>

#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

bool isBindingMutable(const HirExprView &expr);
bool isBindingQualifierName(const std::string &name);
bool extractFirstBindingTypeTransform(const HirExprView &expr,
                                      std::string &typeNameOut,
                                      std::vector<std::string> &templateArgsOut);
bool extractUninitializedTemplateArg(const HirExprView &expr, std::string &typeTextOut);
bool extractTopLevelUninitializedTypeText(const std::string &typeText, std::string &typeTextOut);
std::string unwrapTopLevelUninitializedTypeText(const std::string &typeText);
// The lowering error for an `alloc` of a type that has no slot.
std::string unsupportedAllocTargetMessage(const std::string &targetTypeName);
bool isArgsPackBinding(const HirExprView &expr);
bool isEntryArgsParam(const HirExprView &param);

} // namespace primec::ir_lowerer
