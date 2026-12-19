#include "SemanticProductCoverage.h"
#include "ValidationHirScope.h"

#include <atomic>
#include <cctype>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererHelpers.h"
#include "SemanticProductFacts.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "SemanticProductCoverageHelpers.h"

namespace primec::ir_lowerer {
using namespace semantic_product_coverage_helpers;

std::string resolveSemanticProductTypeText(const SemanticProgram *semanticProgram,
                                           const std::string &text,
                                           SymbolId textId) {
  if (semanticProgram != nullptr && textId != InvalidSymbolId) {
    std::string resolvedTypeText = std::string(
        semanticProgramResolveCallTargetString(*semanticProgram, textId));
    if (!resolvedTypeText.empty()) {
      return trimTemplateTypeText(resolvedTypeText);
    }
  }
  return trimTemplateTypeText(text);
}

bool validateSemanticProductBindingCoverage(const Program &program,
                                           const SemanticProgram *semanticProgram,
                                           std::string &error) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }

  const auto semanticIndexHolder = acquireSemanticProductIndex(semanticProgram);
  const SemanticProductIndex &semanticIndex = *semanticIndexHolder;
  auto validateBindingExpr = [&](const std::string &scopePath,
                                 const std::string &siteKind,
                                 const Expr &expr) {
    if (expr.semanticNodeId == 0) {
      return true;
    }
    const SemanticProgramBindingFact *bindingFact =
        findSemanticProductBindingFact(semanticIndex, expr);
    const std::string bindingTypeText =
        bindingFact != nullptr
            ? resolveSemanticBindingFactTypeText(semanticProgram, *bindingFact)
            : std::string{};
    if (bindingFact == nullptr || bindingTypeText.empty()) {
      error = "missing semantic-product binding fact: " +
              describeBindingSite(scopePath, siteKind, expr);
      return false;
    }
    const std::string siteDescription = describeBindingSite(scopePath, siteKind, expr);
    if (!validateInternedSemanticTextMetadata(*semanticProgram,
                                              bindingFact->bindingTypeTextId,
                                              bindingFact->bindingTypeText,
                                              "binding",
                                              "type",
                                              siteDescription,
                                              error) ||
        !validateInternedSemanticTextMetadata(*semanticProgram,
                                              bindingFact->referenceRootId,
                                              bindingFact->referenceRoot,
                                              "binding",
                                              "reference root",
                                              siteDescription,
                                              error)) {
      return false;
    }
    if (bindingFact->resolvedPathId == InvalidSymbolId ||
        semanticProgramBindingFactResolvedPath(*semanticProgram, *bindingFact).empty()) {
      error = "missing semantic-product binding resolved path id: " +
              siteDescription;
      return false;
    }
    return true;
  };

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
    if (expr.isBinding && !validateBindingExpr(scopePath, "local", expr)) {
      return false;
    }
    return validateExprs(scopePath, expr.args()) && validateExprs(scopePath, expr.bodyArguments());
  };

  for (const auto &def : program.definitions) {
    for (const auto &param : def.parameters) {
      if (!validateBindingExpr(def.fullPath, "parameter", param)) {
        return false;
      }
    }
    if (!validateExprs(def.fullPath, def.statements) ||
        (def.returnExpr.has_value() && !validateExpr(def.fullPath, *def.returnExpr))) {
      return false;
    }
  }

  return true;
}

bool validateSemanticProductLocalAutoCoverage(const Program &program,
                                              const SemanticProgram *semanticProgram,
                                              std::string &error) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }

  const auto semanticIndexHolder = acquireSemanticProductIndex(semanticProgram);
  const SemanticProductIndex &semanticIndex = *semanticIndexHolder;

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
    if (expr.isBinding && expr.args().size() == 1 && expr.semanticNodeId != 0 &&
        isLocalAutoBindingCandidate(expr)) {
      const SemanticProgramLocalAutoFact *localAutoFact =
          findSemanticProductLocalAutoFactBySemanticId(semanticIndex, expr);
      const std::string localAutoBindingTypeText =
          localAutoFact != nullptr
              ? resolveSemanticProductTypeText(semanticProgram,
                                               localAutoFact->bindingTypeText,
                                               localAutoFact->bindingTypeTextId)
              : std::string{};
      if (localAutoFact == nullptr || localAutoBindingTypeText.empty()) {
        error = "missing semantic-product local-auto fact: " +
                describeBindingSite(scopePath, "local", expr);
        return false;
      }
      const std::string siteDescription = describeBindingSite(scopePath, "local", expr);
      if (!validateInternedSemanticTextMetadata(*semanticProgram,
                                                localAutoFact->bindingTypeTextId,
                                                localAutoFact->bindingTypeText,
                                                "local-auto",
                                                "binding type",
                                                siteDescription,
                                                error)) {
        return false;
      }
      if (localAutoFact != nullptr &&
          localAutoFact->initializerResolvedPathId != InvalidSymbolId &&
          semanticProgramLocalAutoFactInitializerResolvedPath(*semanticProgram, *localAutoFact).empty()) {
        error = "missing semantic-product local-auto initializer path id: " +
                siteDescription;
        return false;
      }
      auto validateInitializerCallPath = [&](SymbolId pathId,
                                             SymbolId returnKindId,
                                             std::optional<StdlibSurfaceId> callSurfaceId,
                                             const char *missingLabel,
                                             const char *staleLabel) {
        if (pathId == InvalidSymbolId) {
          return true;
        }
        if (semanticProgramResolveCallTargetString(*semanticProgram, pathId).empty()) {
          error = std::string("missing semantic-product local-auto ") + missingLabel +
                  " path id: " + siteDescription;
          return false;
        }
        const std::string_view callPath =
            semanticProgramResolveCallTargetString(*semanticProgram, pathId);
        const std::string_view initializerPath =
            localAutoFact->initializerResolvedPathId != InvalidSymbolId
                ? semanticProgramResolveCallTargetString(
                      *semanticProgram, localAutoFact->initializerResolvedPathId)
                : std::string_view{};
        const bool sameInitializerPath =
            localAutoFact->initializerResolvedPathId == InvalidSymbolId ||
            pathId == localAutoFact->initializerResolvedPathId ||
            (!initializerPath.empty() &&
             stripResolvedPathSpecializationSuffix(callPath) ==
                 stripResolvedPathSpecializationSuffix(initializerPath));
        const bool samePublishedStdlibSurface =
            localAutoFact->initializerStdlibSurfaceId.has_value() &&
            callSurfaceId.has_value() &&
            *localAutoFact->initializerStdlibSurfaceId == *callSurfaceId;
        if (!sameInitializerPath && !samePublishedStdlibSurface) {
          error = std::string("stale semantic-product local-auto ") + staleLabel +
                  " fact: " + siteDescription;
          return false;
        }
        if (returnKindId != InvalidSymbolId) {
          const std::string_view returnKind =
              semanticProgramResolveCallTargetString(*semanticProgram, returnKindId);
          if (returnKind.empty()) {
            error = std::string("missing semantic-product local-auto ") + missingLabel +
                    " return-kind id: " + siteDescription;
            return false;
          }
          const auto *summary =
              semanticProgramLookupPublishedCallableSummaryByPathId(*semanticProgram, pathId);
          if (summary != nullptr) {
            const std::string_view expectedReturnKind =
                summary->returnKindId != InvalidSymbolId
                    ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                             summary->returnKindId)
                    : std::string_view(summary->returnKind);
            if (!expectedReturnKind.empty() && returnKind != expectedReturnKind) {
              error = std::string("stale semantic-product local-auto ") + staleLabel +
                      " return-kind fact: " + siteDescription;
              return false;
            }
          }
        }
        return true;
      };
      if (!validateInitializerCallPath(localAutoFact->initializerDirectCallResolvedPathId,
                                       localAutoFact->initializerDirectCallReturnKindId,
                                       localAutoFact->initializerDirectCallStdlibSurfaceId,
                                       "direct-call",
                                       "direct-call")) {
        return false;
      }
      if (!validateInitializerCallPath(localAutoFact->initializerMethodCallResolvedPathId,
                                       localAutoFact->initializerMethodCallReturnKindId,
                                       localAutoFact->initializerMethodCallStdlibSurfaceId,
                                       "method-call",
                                       "method-call")) {
        return false;
      }
      const SemanticProgramBindingFact *bindingFact =
          findSemanticProductBindingFact(semanticIndex, expr);
      const std::string bindingTypeText =
          bindingFact != nullptr
              ? resolveSemanticBindingFactTypeText(semanticProgram, *bindingFact)
              : std::string{};
      if (bindingFact != nullptr &&
          !bindingTypeText.empty() &&
          !semanticTypeTextsMatchForLocalAuto(localAutoBindingTypeText,
                                              bindingTypeText)) {
        error = "stale semantic-product local-auto fact: " +
                siteDescription;
        return false;
      }
    }
    return validateExprs(scopePath, expr.args()) && validateExprs(scopePath, expr.bodyArguments());
  };

  for (const auto &def : program.definitions) {
    if (!validateExprs(def.fullPath, def.statements) ||
        (def.returnExpr.has_value() && !validateExpr(def.fullPath, *def.returnExpr))) {
      return false;
    }
  }

  return true;
}

bool validateSemanticProductCollectionSpecializationCoverage(
    const Program &program,
    const SemanticProgram *semanticProgram,
    std::string &error) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }

  const auto semanticIndexHolder = acquireSemanticProductIndex(semanticProgram);
  const SemanticProductIndex &semanticIndex = *semanticIndexHolder;
  auto validateBindingExpr = [&](const std::string &scopePath,
                                 const std::string &siteKind,
                                 const Expr &expr) {
    if (expr.semanticNodeId == 0) {
      return true;
    }
    const SemanticProgramBindingFact *bindingFact =
        findSemanticProductBindingFact(semanticIndex, expr);
    const std::string bindingTypeText =
        bindingFact != nullptr
            ? resolveSemanticBindingFactTypeText(semanticProgram, *bindingFact)
            : std::string{};
    if (bindingFact == nullptr || bindingTypeText.empty()) {
      return true;
    }

    ExpectedCollectionSpecialization expected;
    if (!extractExpectedCollectionSpecialization(
            bindingTypeText, expected)) {
      return true;
    }

    const SemanticProgramCollectionSpecialization *collectionFact =
        findSemanticProductCollectionSpecialization(semanticIndex, expr);
    if (collectionFact == nullptr) {
      error = "missing semantic-product collection specialization: " +
              describeBindingSite(scopePath, siteKind, expr);
      return false;
    }
    const std::string siteDescription = describeBindingSite(scopePath, siteKind, expr);
    if (!validateInternedSemanticTextMetadata(*semanticProgram,
                                              collectionFact->collectionFamilyId,
                                              collectionFact->collectionFamily,
                                              "collection specialization",
                                              "family",
                                              siteDescription,
                                              error,
                                              false) ||
        !validateInternedSemanticTextMetadata(*semanticProgram,
                                              collectionFact->bindingTypeTextId,
                                              collectionFact->bindingTypeText,
                                              "collection specialization",
                                              "binding type",
                                              siteDescription,
                                              error,
                                              false) ||
        !validateInternedSemanticTextMetadata(*semanticProgram,
                                              collectionFact->elementTypeTextId,
                                              collectionFact->elementTypeText,
                                              "collection specialization",
                                              "element type",
                                              siteDescription,
                                              error,
                                              false) ||
        !validateInternedSemanticTextMetadata(*semanticProgram,
                                              collectionFact->keyTypeTextId,
                                              collectionFact->keyTypeText,
                                              "collection specialization",
                                              "key type",
                                              siteDescription,
                                              error,
                                              false) ||
        !validateInternedSemanticTextMetadata(*semanticProgram,
                                              collectionFact->valueTypeTextId,
                                              collectionFact->valueTypeText,
                                              "collection specialization",
                                              "value type",
                                              siteDescription,
                                              error,
                                              false) ||
        !validateInternedSemanticTextMetadata(*semanticProgram,
                                              collectionFact->structPathId,
                                              collectionFact->structPath,
                                              "collection specialization",
                                              "struct path",
                                              siteDescription,
                                              error)) {
      return false;
    }
    if (!collectionSpecializationMatchesExpected(*collectionFact, expected)) {
      error = "stale semantic-product collection specialization: " +
              siteDescription;
      return false;
    }
    return true;
  };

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
    if (expr.isBinding && !validateBindingExpr(scopePath, "local", expr)) {
      return false;
    }
    return validateExprs(scopePath, expr.args()) && validateExprs(scopePath, expr.bodyArguments());
  };

  for (const auto &def : program.definitions) {
    for (const auto &param : def.parameters) {
      if (!validateBindingExpr(def.fullPath, "parameter", param)) {
        return false;
      }
    }
    if (!validateExprs(def.fullPath, def.statements) ||
        (def.returnExpr.has_value() && !validateExpr(def.fullPath, *def.returnExpr))) {
      return false;
    }
  }

  return true;
}

bool validateSemanticProductArrayExtentCoverage(const Program &program,
                                                const SemanticProgram *semanticProgram,
                                                std::string &error) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }

  const auto semanticIndexHolder = acquireSemanticProductIndex(semanticProgram);
  const SemanticProductIndex &semanticIndex = *semanticIndexHolder;
  std::unordered_map<std::string, std::string> extentExpressionsByResolvedPath;
  for (const auto &def : program.definitions) {
    collectArrayExtentExpressionsForBindings(def.fullPath,
                                             def.statements,
                                             extentExpressionsByResolvedPath);
  }
  auto requireTextMetadata = [&](SymbolId textId,
                                 const std::string &fallback,
                                 const std::string &expected,
                                 std::string_view fieldLabel,
                                 const std::string &siteDescription) {
    if (textId == InvalidSymbolId) {
      error = "missing semantic-product array extent " +
              std::string(fieldLabel) + " id: " + siteDescription;
      return false;
    }
    const std::string actual =
        resolveSemanticTextOrFallback(*semanticProgram, textId, fallback);
    if (actual.empty()) {
      error = "missing semantic-product array extent " +
              std::string(fieldLabel) + " id: " + siteDescription;
      return false;
    }
    if (!expected.empty() && actual != expected) {
      error = "stale semantic-product array extent " +
              std::string(fieldLabel) + " metadata: " + siteDescription;
      return false;
    }
    return true;
  };

  auto validateArrayExtentFact = [&](const SemanticProgramArrayExtentFact *arrayFact,
                                     const ExpectedArrayExtent &expected,
                                     const std::string &expectedSiteKind,
                                     const std::string &expectedTargetName,
                                     const std::string &expectedTargetResolvedPath,
                                     uint64_t expectedTargetSemanticNodeId,
                                     const std::string &expectedBindingTypeText,
                                     const std::string &expectedExtentExpression,
                                     const std::string &siteDescription) {
    if (arrayFact == nullptr) {
      error = "missing semantic-product array extent fact: " + siteDescription;
      return false;
    }
    if (arrayFact->isReference != expected.isReference ||
        arrayFact->targetSemanticNodeId != expectedTargetSemanticNodeId) {
      error = "stale semantic-product array extent fact: " + siteDescription;
      return false;
    }
    if (!requireTextMetadata(arrayFact->siteKindId,
                             arrayFact->siteKind,
                             expectedSiteKind,
                             "site kind",
                             siteDescription) ||
        !requireTextMetadata(arrayFact->targetNameId,
                             arrayFact->targetName,
                             expectedTargetName,
                             "target name",
                             siteDescription) ||
        !requireTextMetadata(arrayFact->targetResolvedPathId,
                             arrayFact->targetResolvedPath,
                             expectedTargetResolvedPath,
                             "target path",
                             siteDescription) ||
        !requireTextMetadata(arrayFact->bindingTypeTextId,
                             arrayFact->bindingTypeText,
                             expectedBindingTypeText,
                             "binding type",
                             siteDescription) ||
        !requireTextMetadata(arrayFact->elementTypeTextId,
                             arrayFact->elementTypeText,
                             expected.elementTypeText,
                             "element type",
                             siteDescription) ||
        !requireTextMetadata(arrayFact->extentExpressionId,
                             arrayFact->extentExpression,
                             expectedExtentExpression,
                             "expression",
                             siteDescription)) {
      return false;
    }
    return true;
  };

  auto validateBindingFact = [&](const SemanticProgramBindingFact &bindingFact) {
    const std::string bindingTypeText =
        resolveSemanticBindingFactTypeText(semanticProgram, bindingFact);
    ExpectedArrayExtent expected;
    if (!extractExpectedArrayExtent(
            bindingTypeText, expected, false, semanticProgram, bindingFact.bindingTypeId)) {
      return true;
    }
    const std::string siteKind =
        resolveSemanticTextOrFallback(*semanticProgram,
                                      bindingFact.siteKindId,
                                      bindingFact.siteKind);
    if (!arrayExtentBindingSiteRequiresFact(siteKind, expected.isReference)) {
      return true;
    }
    const std::string scopePath =
        resolveSemanticTextOrFallback(*semanticProgram,
                                      bindingFact.scopePathId,
                                      bindingFact.scopePath);
    const std::string targetName =
        resolveSemanticTextOrFallback(*semanticProgram,
                                      bindingFact.nameId,
                                      bindingFact.name);
    const std::string targetResolvedPath =
        std::string(semanticProgramBindingFactResolvedPath(*semanticProgram,
                                                           bindingFact));
    const std::string siteDescription =
        describeArrayExtentSite(scopePath, siteKind, targetName);
    if (targetResolvedPath.empty()) {
      error = "missing semantic-product array extent target path: " +
              siteDescription;
      return false;
    }
    std::string expectedExtentExpression = "count(" + targetName + ")";
    if (const auto extentExpression =
            extentExpressionsByResolvedPath.find(targetResolvedPath);
        extentExpression != extentExpressionsByResolvedPath.end()) {
      expectedExtentExpression = extentExpression->second;
    }
    const SemanticProgramArrayExtentFact *arrayFact =
        semanticProgramLookupPublishedArrayExtentFactBySemanticId(
            *semanticProgram, bindingFact.semanticNodeId);
    return validateArrayExtentFact(arrayFact,
                                   expected,
                                   expectedArrayExtentSiteKind(siteKind,
                                                               expected.isReference),
                                   targetName,
                                   targetResolvedPath,
                                   bindingFact.semanticNodeId,
                                   bindingTypeText,
                                   expectedExtentExpression,
                                   siteDescription);
  };

  for (const auto *bindingFact : semanticProgramBindingFactView(*semanticProgram)) {
    if (bindingFact != nullptr && !validateBindingFact(*bindingFact)) {
      return false;
    }
  }

  auto countTarget = [](const Expr &expr) -> const Expr * {
    if (expr.kind() != Expr::Kind::Call || expr.args().empty()) {
      return nullptr;
    }
    std::string_view name = expr.name();
    if (const std::size_t slash = name.find_last_of('/');
        slash != std::string_view::npos) {
      name.remove_prefix(slash + 1);
    }
    if (name != "count") {
      return nullptr;
    }
    return &expr.args().front();
  };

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
    if (const Expr *target = countTarget(expr);
        target != nullptr && target->kind() == Expr::Kind::Name && expr.semanticNodeId != 0) {
      const SemanticProgramBindingFact *targetBindingFact =
          findSemanticProductBindingFact(semanticIndex, *target);
      const std::string targetBindingTypeText =
          targetBindingFact != nullptr
              ? resolveSemanticBindingFactTypeText(semanticProgram, *targetBindingFact)
              : std::string{};
      ExpectedArrayExtent expected;
      if (targetBindingFact != nullptr &&
          extractExpectedArrayExtent(targetBindingTypeText,
                                     expected,
                                     false,
                                     semanticProgram,
                                     targetBindingFact->bindingTypeId)) {
        const std::string targetResolvedPath =
            std::string(semanticProgramBindingFactResolvedPath(*semanticProgram,
                                                               *targetBindingFact));
        const std::string siteDescription =
            describeArrayExtentSite(scopePath, "count", target->name());
        if (targetResolvedPath.empty()) {
          error = "missing semantic-product array extent target path: " +
                  siteDescription;
          return false;
        }
        const SemanticProgramArrayExtentFact *arrayFact =
            semanticProgramLookupPublishedArrayExtentFactBySemanticId(
                *semanticProgram, expr.semanticNodeId);
        if (!validateArrayExtentFact(arrayFact,
                                     expected,
                                     "count-expression",
                                     target->name(),
                                     targetResolvedPath,
                                     target->semanticNodeId,
                                     targetBindingTypeText,
                                     "count(" + target->name() + ")",
                                     siteDescription)) {
          return false;
        }
      }
    }
    return validateExprs(scopePath, expr.args()) && validateExprs(scopePath, expr.bodyArguments());
  };

  for (const auto &def : program.definitions) {
    for (const auto &param : def.parameters) {
      if (!validateExprs(def.fullPath, param.args()) ||
          !validateExprs(def.fullPath, param.bodyArguments())) {
        return false;
      }
    }
    if (!validateExprs(def.fullPath, def.statements) ||
        (def.returnExpr.has_value() && !validateExpr(def.fullPath, *def.returnExpr))) {
      return false;
    }
  }

  return true;
}

} // namespace primec::ir_lowerer
