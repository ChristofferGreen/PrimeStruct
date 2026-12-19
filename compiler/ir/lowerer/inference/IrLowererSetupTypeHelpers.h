#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/support/CanonicalReceiverType.h"

#include "core/IrLowererHirFacts.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

using ValueKindFromTypeNameFn = std::function<LocalInfo::ValueKind(const std::string &)>;
using CombineNumericKindsFn =
    std::function<LocalInfo::ValueKind(LocalInfo::ValueKind, LocalInfo::ValueKind)>;
using GetReturnInfoForPathFn = std::function<bool(const std::string &, ReturnInfo &)>;
using ResolveMethodCallDefinitionFn =
    std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>;
using ResolveDefinitionCallFn = std::function<HirDefinitionPtr(const HirExprView &)>;

struct SetupTypeAdapters {
  ValueKindFromTypeNameFn valueKindFromTypeName;
  CombineNumericKindsFn combineNumericKinds;
};

SetupTypeAdapters makeSetupTypeAdapters();
ValueKindFromTypeNameFn makeValueKindFromTypeName();
CombineNumericKindsFn makeCombineNumericKinds();

LocalInfo::ValueKind valueKindFromTypeName(const std::string &name);
LocalInfo::ValueKind combineNumericKinds(LocalInfo::ValueKind left, LocalInfo::ValueKind right);
LocalInfo::ValueKind comparisonKind(LocalInfo::ValueKind left, LocalInfo::ValueKind right);
std::string typeNameForValueKind(LocalInfo::ValueKind kind);
std::string normalizeDeclaredCollectionTypeBase(const std::string &base);
bool inferDeclaredReturnCollection(const HirDefinitionView &definition,
                                   std::string &collectionNameOut,
                                   std::vector<std::string> &collectionArgsOut);
bool inferReceiverTypeFromDeclaredReturn(const HirDefinitionView &definition,
                                         std::string &typeNameOut);
std::string resolveMethodReceiverStructTypePathFromCallExpr(
    const HirExprView &receiverCallExpr,
    const std::string &resolvedReceiverPath,
    const std::unordered_map<std::string, std::string> &importAliases,
    const std::unordered_set<std::string> &structNames);
bool getNamespacedCollectionHelperName(const HirExprView &expr,
                                       std::string &collectionOut,
                                       std::string &helperOut);

} // namespace primec::ir_lowerer
