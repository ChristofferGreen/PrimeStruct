#include "SemanticProductValidation.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "SemanticProductCoverage.h"
#include "ValidationHirScope.h"
#include "SemanticProductFacts.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "calls/IrLowererCallHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

bool validateSemanticProductDirectCallCoverage(const Program &program,
                                               const SemanticProgram *semanticProgram,
                                               std::string &error) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }

  const SemanticProductTargetAdapter semanticTargets =
      buildSemanticProductTargetAdapter(semanticProgram);
  const SemanticProductMeaningContext semanticMeaning{&semanticTargets};
  const auto directCallTargets = semanticProgramDirectCallTargetView(*semanticProgram);
  std::unordered_map<uint64_t, const SemanticProgramDirectCallTarget *> directCallTargetsByExpr;
  directCallTargetsByExpr.reserve(directCallTargets.size());
  for (const auto *entry : directCallTargets) {
    if (entry->semanticNodeId != 0) {
      directCallTargetsByExpr.insert_or_assign(entry->semanticNodeId, entry);
    }
  }
  std::function<bool(const std::string &, const Expr &)> validateExpr;
  auto validateExprs = [&](const std::string &scopePath, const std::vector<Expr> &exprs) {
    for (const auto &expr : exprs) {
      if (!validateExpr(scopePath, expr)) {
        return false;
      }
    }
    return true;
  };

  validateExpr = [&](const std::string &scopePath, const Expr &expr) {
    if (expr.kind() == Expr::Kind::Call && !expr.isMethodCall) {
      if (expr.semanticNodeId == 0) {
        error = "missing semantic-product direct-call semantic id: " +
                describeSyntaxCallSite({scopePath, &expr});
        return false;
      }
      const auto publishedDirectTargetId =
          semanticProgramLookupPublishedDirectCallTargetId(*semanticProgram, expr.semanticNodeId);
      if (publishedDirectTargetId.has_value()) {
        const auto it = directCallTargetsByExpr.find(expr.semanticNodeId);
        if (it == directCallTargetsByExpr.end()) {
          error = "missing semantic-product direct-call target: " +
                  describeSyntaxCallSite({scopePath, &expr});
          return false;
        }
        const auto &entry = *it->second;
        const std::string siteDescription = describeSyntaxCallSite({scopePath, &expr});
        const std::string_view resolvedPath =
            semanticProgramDirectCallTargetResolvedPath(*semanticProgram, entry);
        if (entry.resolvedPathId == InvalidSymbolId || resolvedPath.empty()) {
          error = "missing semantic-product direct-call resolved path id: " + siteDescription;
          return false;
        }
        if (entry.scopePathId != InvalidSymbolId) {
          const std::string_view resolvedScope =
              semanticProgramResolveCallTargetString(*semanticProgram, entry.scopePathId);
          if (resolvedScope.empty()) {
            error = "missing semantic-product direct-call scope id: " + siteDescription;
            return false;
          }
          if (resolvedScope != entry.scopePath) {
            error = "stale semantic-product direct-call scope metadata: " + siteDescription;
            return false;
          }
        }
        if (entry.callNameId != InvalidSymbolId) {
          const std::string_view resolvedCallName =
              semanticProgramResolveCallTargetString(*semanticProgram, entry.callNameId);
          if (resolvedCallName.empty()) {
            error = "missing semantic-product direct-call name id: " + siteDescription;
            return false;
          }
          if (resolvedCallName != entry.callName) {
            error = "stale semantic-product direct-call name metadata: " + siteDescription;
            return false;
          }
        }
        const std::string_view publishedTarget =
            semanticProgramResolveCallTargetString(*semanticProgram, *publishedDirectTargetId);
        if (publishedTarget.empty()) {
          error = "missing semantic-product direct-call resolved path id: " + siteDescription;
          return false;
        }
        if (publishedTarget != resolvedPath) {
          error = "stale semantic-product direct-call target metadata: " + siteDescription;
          return false;
        }
      }
      SemanticProductCallTarget bridgeTarget;
      SemanticProductCallTarget directTarget;
      if (!lookupSemanticProductCallTarget(semanticMeaning,
                                           expr,
                                           SemanticProductCallTargetKind::BridgePathChoice,
                                           bridgeTarget) &&
          !lookupSemanticProductCallTarget(
              semanticMeaning, expr, SemanticProductCallTargetKind::DirectCall, directTarget)) {
        const std::string resolvedPath = resolveCallPathFromPublishedLookups(expr);
        if (!isBridgeHelperCall(expr, resolvedPath) &&
            !resolvesToPublishedDefinitionFamilyTarget(resolvedPath)) {
          return validateExprs(scopePath, expr.args()) &&
                 validateExprs(scopePath, expr.bodyArguments());
        }
        return requireSemanticProductCallTarget(
            {
                .meaning = semanticMeaning,
                .syntax = {.scopePath = scopePath, .expr = &expr},
            },
            SemanticProductCallTargetKind::DirectCall,
            directTarget,
            error);
      }
    }
    return validateExprs(scopePath, expr.args()) && validateExprs(scopePath, expr.bodyArguments());
  };

  for (const auto &def : program.definitions) {
    if (!validateExprs(def.fullPath, def.parameters) ||
        !validateExprs(def.fullPath, def.statements) ||
        (def.returnExpr.has_value() && !validateExpr(def.fullPath, *def.returnExpr))) {
      return false;
    }
  }

  for (const auto &exec : program.executions) {
    if (!validateExprs(exec.fullPath, exec.arguments) ||
        !validateExprs(exec.fullPath, exec.bodyArguments)) {
      return false;
    }
  }

  return true;
}

bool validateSemanticProductBridgePathCoverage(const Program &program,
                                               const SemanticProgram *semanticProgram,
                                               std::string &error) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }

  const SemanticProductTargetAdapter semanticTargets =
      buildSemanticProductTargetAdapter(semanticProgram);
  const SemanticProductMeaningContext semanticMeaning{&semanticTargets};
  const auto bridgePathChoices = semanticProgramBridgePathChoiceView(*semanticProgram);
  std::unordered_map<uint64_t, const SemanticProgramBridgePathChoice *> bridgePathChoicesByExpr;
  bridgePathChoicesByExpr.reserve(bridgePathChoices.size());
  for (const auto *entry : bridgePathChoices) {
    if (entry->semanticNodeId != 0) {
      bridgePathChoicesByExpr.insert_or_assign(entry->semanticNodeId, entry);
    }
  }
  std::function<bool(const std::string &, const Expr &)> validateExpr;
  auto validateExprs = [&](const std::string &scopePath, const std::vector<Expr> &exprs) {
    for (const auto &expr : exprs) {
      if (!validateExpr(scopePath, expr)) {
        return false;
      }
    }
    return true;
  };

  validateExpr = [&](const std::string &scopePath, const Expr &expr) {
    if (expr.kind() == Expr::Kind::Call && !expr.isMethodCall) {
      const auto publishedChoiceId =
          semanticProgramLookupPublishedBridgePathChoiceId(*semanticProgram, expr.semanticNodeId);
      if (publishedChoiceId.has_value()) {
        const auto it = bridgePathChoicesByExpr.find(expr.semanticNodeId);
        if (it == bridgePathChoicesByExpr.end()) {
          error = "missing semantic-product bridge-path choice: " +
                  describeSyntaxCallSite({scopePath, &expr});
          return false;
        }
        const auto &entry = *it->second;
        const std::string siteDescription = describeSyntaxCallSite({scopePath, &expr});
        const std::string_view helperName =
            semanticProgramBridgePathChoiceHelperName(*semanticProgram, entry);
        if (entry.helperNameId == InvalidSymbolId || helperName.empty()) {
          error = "missing semantic-product bridge helper name id: " + siteDescription;
          return false;
        }
        const std::string_view chosenPath =
            semanticProgramResolveCallTargetString(*semanticProgram, entry.chosenPathId);
        if (entry.chosenPathId == InvalidSymbolId || chosenPath.empty()) {
          error = "missing semantic-product bridge chosen path id: " + siteDescription;
          return false;
        }
        if (entry.scopePathId != InvalidSymbolId) {
          const std::string_view resolvedScope =
              semanticProgramResolveCallTargetString(*semanticProgram, entry.scopePathId);
          if (resolvedScope.empty()) {
            error = "missing semantic-product bridge scope id: " + siteDescription;
            return false;
          }
          if (resolvedScope != entry.scopePath) {
            error = "stale semantic-product bridge scope metadata: " + siteDescription;
            return false;
          }
        }
        if (entry.collectionFamilyId != InvalidSymbolId) {
          const std::string_view resolvedCollectionFamily =
              semanticProgramResolveCallTargetString(*semanticProgram, entry.collectionFamilyId);
          if (resolvedCollectionFamily.empty()) {
            error = "missing semantic-product bridge collection family id: " + siteDescription;
            return false;
          }
          if (resolvedCollectionFamily != entry.collectionFamily) {
            error = "stale semantic-product bridge collection family metadata: " + siteDescription;
            return false;
          }
        }
        const std::string_view publishedChoice =
            semanticProgramResolveCallTargetString(*semanticProgram, *publishedChoiceId);
        if (publishedChoice.empty()) {
          error = "missing semantic-product bridge chosen path id: " + siteDescription;
          return false;
        }
        if (publishedChoice != chosenPath) {
          error = "stale semantic-product bridge target metadata: " + siteDescription;
          return false;
        }
      }
      SemanticProductCallTarget bridgeTarget;
      if (lookupSemanticProductCallTarget(semanticMeaning,
                                          expr,
                                          SemanticProductCallTargetKind::BridgePathChoice,
                                          bridgeTarget)) {
        return validateExprs(scopePath, expr.args()) &&
               validateExprs(scopePath, expr.bodyArguments());
      }
      SemanticProductCallTarget directTarget;
      const bool hasDirectTarget = lookupSemanticProductCallTarget(
          semanticMeaning, expr, SemanticProductCallTargetKind::DirectCall, directTarget);
      if (isPublishedCollectionBridgeStdlibSurfaceId(directTarget.stdlibSurfaceId)) {
        return requireSemanticProductCallTarget(
            {
                .meaning = semanticMeaning,
                .syntax = {.scopePath = scopePath, .expr = &expr},
            },
            SemanticProductCallTargetKind::BridgePathChoice,
            bridgeTarget,
            error);
      }
      if (hasDirectTarget && isResidualBridgeHelperPath(directTarget.resolvedPath)) {
        return requireSemanticProductCallTarget(
            {
                .meaning = semanticMeaning,
                .syntax = {.scopePath = scopePath, .expr = &expr},
            },
            SemanticProductCallTargetKind::BridgePathChoice,
            bridgeTarget,
            error);
      }
    }
    return validateExprs(scopePath, expr.args()) && validateExprs(scopePath, expr.bodyArguments());
  };

  for (const auto &def : program.definitions) {
    if (!validateExprs(def.fullPath, def.parameters) ||
        !validateExprs(def.fullPath, def.statements) ||
        (def.returnExpr.has_value() && !validateExpr(def.fullPath, *def.returnExpr))) {
      return false;
    }
  }

  for (const auto &exec : program.executions) {
    if (!validateExprs(exec.fullPath, exec.arguments) ||
        !validateExprs(exec.fullPath, exec.bodyArguments)) {
      return false;
    }
  }

  return true;
}

bool validateSemanticProductMethodCallCoverage(const Program &program,
                                               const SemanticProgram *semanticProgram,
                                               std::string &error) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }

  const SemanticProductTargetAdapter semanticTargets =
      buildSemanticProductTargetAdapter(semanticProgram);
  const SemanticProductMeaningContext semanticMeaning{&semanticTargets};
  const auto methodCallTargets = semanticProgramMethodCallTargetView(*semanticProgram);
  std::unordered_map<uint64_t, const SemanticProgramMethodCallTarget *> methodCallTargetsByExpr;
  methodCallTargetsByExpr.reserve(methodCallTargets.size());
  for (const auto *entry : methodCallTargets) {
    if (entry->semanticNodeId != 0) {
      methodCallTargetsByExpr.insert_or_assign(entry->semanticNodeId, entry);
    }
  }
  std::function<bool(const std::string &, const Expr &)> validateExpr;
  auto validateExprs = [&](const std::string &scopePath, const std::vector<Expr> &exprs) {
    for (const auto &expr : exprs) {
      if (!validateExpr(scopePath, expr)) {
        return false;
      }
    }
    return true;
  };

  validateExpr = [&](const std::string &scopePath, const Expr &expr) {
    if (expr.kind() == Expr::Kind::Call && expr.isMethodCall && !expr.isFieldAccess) {
      if (expr.semanticNodeId == 0) {
        error = "missing semantic-product method-call semantic id: " +
                describeSyntaxCallSite({scopePath, &expr});
        return false;
      }
      const auto publishedMethodTargetId =
          semanticProgramLookupPublishedMethodCallTargetId(*semanticProgram, expr.semanticNodeId);
      if (publishedMethodTargetId.has_value()) {
        const auto it = methodCallTargetsByExpr.find(expr.semanticNodeId);
        if (it == methodCallTargetsByExpr.end()) {
          error = "missing semantic-product method-call target: " +
                  describeSyntaxCallSite({scopePath, &expr});
          return false;
        }
        const auto &entry = *it->second;
        const std::string siteDescription = describeSyntaxCallSite({scopePath, &expr});
        const std::string_view resolvedPath =
            semanticProgramMethodCallTargetResolvedPath(*semanticProgram, entry);
        if (entry.resolvedPathId == InvalidSymbolId || resolvedPath.empty()) {
          error = "missing semantic-product method-call resolved path id: " + siteDescription;
          return false;
        }
        if (entry.scopePathId != InvalidSymbolId) {
          const std::string_view resolvedScope =
              semanticProgramResolveCallTargetString(*semanticProgram, entry.scopePathId);
          if (resolvedScope.empty()) {
            error = "missing semantic-product method-call scope id: " + siteDescription;
            return false;
          }
          if (resolvedScope != entry.scopePath) {
            error = "stale semantic-product method-call scope metadata: " + siteDescription;
            return false;
          }
        }
        if (entry.methodNameId != InvalidSymbolId) {
          const std::string_view resolvedMethodName =
              semanticProgramResolveCallTargetString(*semanticProgram, entry.methodNameId);
          if (resolvedMethodName.empty()) {
            error = "missing semantic-product method-call name id: " + siteDescription;
            return false;
          }
          if (resolvedMethodName != entry.methodName) {
            error = "stale semantic-product method-call name metadata: " + siteDescription;
            return false;
          }
        }
        if (entry.receiverTypeTextId != InvalidSymbolId) {
          const std::string_view resolvedReceiver =
              semanticProgramResolveCallTargetString(*semanticProgram, entry.receiverTypeTextId);
          if (resolvedReceiver.empty()) {
            error = "missing semantic-product method-call receiver type id: " + siteDescription;
            return false;
          }
          if (resolvedReceiver != entry.receiverTypeText) {
            error = "stale semantic-product method-call receiver metadata: " + siteDescription;
            return false;
          }
        }
        const std::string_view publishedTarget =
            semanticProgramResolveCallTargetString(*semanticProgram, *publishedMethodTargetId);
        if (publishedTarget.empty()) {
          error = "missing semantic-product method-call resolved path id: " + siteDescription;
          return false;
        }
        if (publishedTarget != resolvedPath) {
          error = "stale semantic-product method-call target metadata: " + siteDescription;
          return false;
        }
      }
      SemanticProductCallTarget methodTarget;
      if (!requireSemanticProductCallTarget(
              {
                  .meaning = semanticMeaning,
                  .syntax = {.scopePath = scopePath, .expr = &expr},
              },
              SemanticProductCallTargetKind::MethodCall,
              methodTarget,
              error)) {
        return false;
      }
    }
    return validateExprs(scopePath, expr.args()) && validateExprs(scopePath, expr.bodyArguments());
  };

  for (const auto &def : program.definitions) {
    if (!validateExprs(def.fullPath, def.parameters) ||
        !validateExprs(def.fullPath, def.statements) ||
        (def.returnExpr.has_value() && !validateExpr(def.fullPath, *def.returnExpr))) {
      return false;
    }
  }

  for (const auto &exec : program.executions) {
    if (!validateExprs(exec.fullPath, exec.arguments) ||
        !validateExprs(exec.fullPath, exec.bodyArguments)) {
      return false;
    }
  }

  return true;
}

} // namespace primec::ir_lowerer
