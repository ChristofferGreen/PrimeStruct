#include "statements/IrLowererStatementContext.h"
#include "core/IrLowererSemanticProductCoverage.h"

#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "statements/IrLowererReturnShapes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "statements/IrLowererReturnShapes.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "core/IrLowererSemanticTypeText.h"
#include "structs/IrLowererStructReturnPathHelpers.h"
#include "calls/IrLowererTaskSpawn.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

bool initializerMakesFreshBuiltinVector(const StatementServices &s,
                                        const LocalInfo &vectorInfo,
                                        const Expr &initExpr,
                                        const LocalMap &localsIn) {
  if (s.fileScopeStack.empty() || vectorInfo.kind != LocalInfo::Kind::Vector ||
      vectorInfo.isSoaVector) {
    return false;
  }
  // `take(storage)` moves the vector out of uninitialized storage: the binding owns it now.
  const bool takesFromStorage = initExpr.kind() == Expr::Kind::Call && !initExpr.isMethodCall &&
                                isSimpleCallName(initExpr, "take") && initExpr.args().size() == 1;
  return takesFromStorage || ir_lowerer::isTaskVectorWait(initExpr, localsIn) ||
         ir_lowerer::isFreshBuiltinVectorExpr(
             initExpr,
             ir_lowerer::makeCallOrMethodResolver(
                 s.resolveDefinitionCall, s.resolveMethodCallDefinition, localsIn),
             &s.setupStage.inferredVectorResults);
}

bool initializerMakesFreshSoa(const StatementServices &s,
                              const LocalInfo &soaInfo,
                              const Expr &initExpr,
                              const LocalMap &localsIn) {
  return soaInfo.isSoaVector && !soaInfo.structTypeName.empty() && !s.fileScopeStack.empty() &&
         ir_lowerer::isFreshSoaVectorExpr(
             initExpr,
             ir_lowerer::makeCallOrMethodResolver(
                 s.resolveDefinitionCall, s.resolveMethodCallDefinition, localsIn),
             &s.setupStage.inferredSoaResults);
}

const Definition *declaredReturnDefinition(const StatementServices &s) {
  const auto defIt = s.defMap.find(s.activeInlineContext != nullptr ? s.activeInlineContext->defPath
                                                                    : s.function.name);
  return defIt == s.defMap.end() ? nullptr : defIt->second;
}

bool returnsStructInRealCallBlock(const StatementServices &s) {
  return s.realCallStructReturnLocal >= 0 && s.activeInlineContext == nullptr;
}

std::string declaredStructReturnPath(const StatementServices &s) {
  const Definition *returnDef = declaredReturnDefinition(s);
  if (returnDef == nullptr) {
    return std::string{};
  }
  // A real call returns a builtin `map` (a spawned call's) as its storage struct.
  if (returnsStructInRealCallBlock(s)) {
    if (std::string mapPath = ir_lowerer::declaredReturnMapStoragePath(*returnDef, s.defMap);
        !mapPath.empty()) {
      return mapPath;
    }
  }
  return ir_lowerer::declaredReturnStructPath(*returnDef, s.resolveStructTypeName);
}

const Definition *declaredSumReturnDefinition(const StatementServices &s) {
  const std::string &definitionPath =
      s.activeInlineContext != nullptr ? s.activeInlineContext->defPath : s.function.name;
  auto defIt = s.defMap.find(definitionPath);
  if (defIt == s.defMap.end() || defIt->second == nullptr) {
    return nullptr;
  }
  for (const auto &transform : defIt->second->transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    if (const Definition *sumDef = s.sumHelpers.resolveSumDefinitionForTypeText(
            trimTemplateTypeText(transform.templateArgs.front()), defIt->second->namespacePrefix)) {
      return sumDef;
    }
    break;
  }
  const auto &semanticTargets = s.callResolutionAdapters.semanticProductTargets;
  if (semanticTargets.hasSemanticProduct) {
    const SemanticProgramReturnFact *returnFact =
        findSemanticProductReturnFactByPath(semanticTargets, definitionPath);
    if (returnFact != nullptr) {
      auto resolveSemanticReturnSum = [&](const std::string &typeText,
                                          SymbolId typeTextId) -> const Definition * {
        return s.sumHelpers.resolveSumDefinitionForTypeText(
            resolveSemanticProductTypeText(semanticTargets.semanticProgram, typeText, typeTextId),
            defIt->second->namespacePrefix);
      };
      if (const Definition *sumDef =
              resolveSemanticReturnSum(returnFact->structPath, returnFact->structPathId)) {
        return sumDef;
      }
      if (const Definition *sumDef = resolveSemanticReturnSum(returnFact->bindingTypeText,
                                                              returnFact->bindingTypeTextId)) {
        return sumDef;
      }
    }
  }
  return nullptr;
}

} // namespace primec::ir_lowerer
