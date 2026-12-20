#pragma once

#include <functional>
#include "core/IrLowererHirProgramView.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "primec/support/CallbackTypes.h"

namespace primec {
}

namespace primec::ir_lowerer {

struct LayoutFieldBinding {
  std::string typeName;
  std::string typeTemplateArg;
  std::string name;

  LayoutFieldBinding() = default;
  LayoutFieldBinding(const std::string &typeNameIn, const std::string &typeTemplateArgIn)
      : typeName(typeNameIn), typeTemplateArg(typeTemplateArgIn) {}
  LayoutFieldBinding(const std::string &typeNameIn,
                     const std::string &typeTemplateArgIn,
                     const std::string &nameIn)
      : typeName(typeNameIn), typeTemplateArg(typeTemplateArgIn), name(nameIn) {}
};

HirExprPtr getEnvelopeValueExpr(const HirExprView &candidate, bool allowAnyName);
bool extractExplicitLayoutFieldBinding(const HirExprView &expr, LayoutFieldBinding &bindingOut);
bool inferPrimitiveFieldBinding(
    const HirExprView &initializer,
    const std::unordered_map<std::string, LayoutFieldBinding> &knownFields,
    LayoutFieldBinding &bindingOut);
bool resolveLayoutFieldBinding(
    const HirDefinitionView &def,
    const HirExprView &expr,
    const std::unordered_map<std::string, LayoutFieldBinding> &knownFields,
    const std::unordered_set<std::string> &structNames,
    const std::function<std::string(const std::string &, const std::string &)>
        &resolveStructTypePath,
    const ExprStringFn &resolveStructLayoutExprPath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    LayoutFieldBinding &bindingOut,
    std::string &errorOut);
bool collectStructLayoutFieldBindings(
    const HirProgramView &program,
    const std::unordered_set<std::string> &structNames,
    const std::function<std::string(const std::string &, const std::string &)>
        &resolveStructTypePath,
    const ExprStringFn &resolveStructLayoutExprPath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &fieldsByStructOut,
    std::string &errorOut);
bool collectStructLayoutFieldBindingsFromProgramContext(
    const HirProgramView &program,
    const std::unordered_set<std::string> &structNames,
    const std::function<std::string(const std::string &, const std::string &)>
        &resolveStructTypePath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases,
    std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &fieldsByStructOut,
    std::string &errorOut);
bool resolveStructLayoutFieldBinding(
    const std::string &structPath,
    const std::string &fieldName,
    const std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &fieldsByStruct,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    LayoutFieldBinding &bindingOut);
std::string formatLayoutFieldEnvelope(const LayoutFieldBinding &binding);

} // namespace primec::ir_lowerer
