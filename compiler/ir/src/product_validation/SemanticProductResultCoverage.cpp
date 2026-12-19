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
#include "results/IrLowererResultFileLocal.h"
#include "results/IrLowererResultHelpers.h"
#include "inference/IrLowererHirReturnFacts.h"

namespace primec::ir_lowerer {
using namespace result_helpers_file_local;

namespace {

std::vector<const SemanticProgramReturnFact *>
publishedReturnFactsByDefinitionMap(const SemanticProgram &semanticProgram) {
  std::vector<std::size_t> factIndices;
  factIndices.reserve(
      semanticProgram.publishedRoutingLookups.returnFactIndicesByDefinitionId.size());
  for (const auto &[definitionSemanticId, factIndex] :
       semanticProgram.publishedRoutingLookups.returnFactIndicesByDefinitionId) {
    (void)definitionSemanticId;
    if (factIndex < semanticProgram.returnFacts.size()) {
      factIndices.push_back(factIndex);
    }
  }
  std::sort(factIndices.begin(), factIndices.end());
  factIndices.erase(std::unique(factIndices.begin(), factIndices.end()), factIndices.end());

  std::vector<const SemanticProgramReturnFact *> facts;
  facts.reserve(factIndices.size());
  for (const std::size_t factIndex : factIndices) {
    facts.push_back(&semanticProgram.returnFacts[factIndex]);
  }
  return facts;
}

} // namespace

bool validateSemanticProductResultMetadataCompleteness(const SemanticProgram *semanticProgram,
                                                       std::string &error) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }

  const auto callableSummaries = hirCallableSummaryView();
  for (const auto *summary : callableSummaries) {
    const std::string_view callablePath =
        semanticProgramCallableSummaryFullPath(*semanticProgram, *summary);
    if (summary->fullPathId == InvalidSymbolId || callablePath.empty()) {
      error = "missing semantic-product callable summary path id";
      return false;
    }
    if (summary->hasResultType && summary->resultTypeHasValue) {
      ResultExprInfo resultInfo;
      const std::string resultValueType =
          resolveSemanticResultFactText(summary->resultValueType, summary->resultValueTypeId);
      if (!applySemanticResultValueTypeText(resultValueType, resultInfo)) {
        error = "missing semantic-product callable result metadata: " + std::string(callablePath);
        return false;
      }
    }
  }

  const auto returnFacts = publishedReturnFactsByDefinitionMap(*semanticProgram);
  for (const auto *returnFact : returnFacts) {
    const std::string_view definitionPath =
        semanticProgramReturnFactDefinitionPath(*semanticProgram, *returnFact);
    const std::string returnDefinitionPath(definitionPath);
    if (returnFact->definitionPathId == InvalidSymbolId || definitionPath.empty()) {
      error = "missing semantic-product return definition path id";
      return false;
    }
    if (!validateInternedSemanticTextMetadata(returnFact->bindingTypeTextId,
                                              returnFact->bindingTypeText,
                                              "return",
                                              "binding type",
                                              returnDefinitionPath,
                                              error) ||
        !validateInternedSemanticTextMetadata(returnFact->structPathId,
                                              returnFact->structPath,
                                              "return",
                                              "struct path",
                                              returnDefinitionPath,
                                              error) ||
        !validateInternedSemanticTextMetadata(returnFact->referenceRootId,
                                              returnFact->referenceRoot,
                                              "return",
                                              "reference root",
                                              returnDefinitionPath,
                                              error)) {
      return false;
    }
    const std::string returnBindingType =
        resolveSemanticResultFactText(returnFact->bindingTypeText, returnFact->bindingTypeTextId);
    if (returnBindingType.empty()) {
      error = "missing semantic-product return binding type: " + returnDefinitionPath;
      return false;
    }
    if (returnFact->returnKindId != InvalidSymbolId) {
      const auto *summary = findHirCallableSummary(std::string(definitionPath));
      if (summary != nullptr) {
        const std::string_view returnKind =
            semanticProgramResolveCallTargetString(*semanticProgram, returnFact->returnKindId);
        const std::string_view expectedReturnKind =
            summary->returnKindId != InvalidSymbolId
                ? semanticProgramResolveCallTargetString(*semanticProgram, summary->returnKindId)
                : std::string_view(summary->returnKind);
        if (!returnKind.empty() && !expectedReturnKind.empty() &&
            returnKind != expectedReturnKind) {
          error = "stale semantic-product return fact: " + returnDefinitionPath;
          return false;
        }
      }
    }
  }

  const auto queryFacts = semanticProgramQueryFactView(*semanticProgram);
  for (const auto *queryFact : queryFacts) {
    const std::string_view resolvedPath =
        semanticProgramQueryFactResolvedPath(*semanticProgram, *queryFact);
    const std::string_view queryCallNameView =
        queryFact->callNameId != InvalidSymbolId
            ? semanticProgramResolveCallTargetString(*semanticProgram, queryFact->callNameId)
            : std::string_view(queryFact->callName);
    const std::string queryCallName =
        queryCallNameView.empty() ? "<call>" : std::string(queryCallNameView);
    if (queryFact->resolvedPathId == InvalidSymbolId || resolvedPath.empty()) {
      error = "missing semantic-product query resolved path id: " + queryCallName;
      return false;
    }
    std::optional<SymbolId> publishedTargetId = semanticProgramLookupPublishedDirectCallTargetId(
        *semanticProgram, queryFact->semanticNodeId);
    if (!publishedTargetId.has_value()) {
      publishedTargetId = semanticProgramLookupPublishedMethodCallTargetId(
          *semanticProgram, queryFact->semanticNodeId);
    }
    bool queryTargetMatchesPublishedTarget =
        !publishedTargetId.has_value() || *publishedTargetId == queryFact->resolvedPathId;
    if (!queryTargetMatchesPublishedTarget && publishedTargetId.has_value()) {
      const std::string_view publishedTargetPath =
          semanticProgramResolveCallTargetString(*semanticProgram, *publishedTargetId);
      queryTargetMatchesPublishedTarget =
          isQueryOwnedBuiltinCountTargetMatch(queryCallNameView, resolvedPath, publishedTargetPath);
      if (!queryTargetMatchesPublishedTarget) {
        queryTargetMatchesPublishedTarget = isInternalSoaStorageQueryTargetMatch(
            queryCallNameView, resolvedPath, publishedTargetPath);
      }
    }
    if (!queryTargetMatchesPublishedTarget) {
      error = "stale semantic-product query fact: " + queryCallName;
      return false;
    }
    if (!validateInternedSemanticTextMetadata(queryFact->queryTypeTextId,
                                              queryFact->queryTypeText,
                                              "query",
                                              "type",
                                              queryCallName,
                                              error) ||
        !validateInternedSemanticTextMetadata(queryFact->bindingTypeTextId,
                                              queryFact->bindingTypeText,
                                              "query",
                                              "binding type",
                                              queryCallName,
                                              error) ||
        !validateInternedSemanticTextMetadata(queryFact->receiverBindingTypeTextId,
                                              queryFact->receiverBindingTypeText,
                                              "query",
                                              "receiver binding type",
                                              queryCallName,
                                              error)) {
      return false;
    }
    const auto *queryTargetSummary = findHirCallableSummary(std::string(
        semanticProgramResolveCallTargetString(*semanticProgram, queryFact->resolvedPathId)));
    const bool hasInternedQueryResultMetadata = queryFact->resultValueTypeId != InvalidSymbolId ||
                                                queryFact->resultErrorTypeId != InvalidSymbolId;
    if (queryTargetSummary != nullptr && queryTargetSummary->hasResultType &&
        queryFact->hasResultType && hasInternedQueryResultMetadata) {
      const std::string_view queryResultValueType =
          queryFact->resultValueTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                       queryFact->resultValueTypeId)
              : std::string_view(queryFact->resultValueType);
      const std::string_view expectedResultValueType =
          queryTargetSummary->resultValueTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                       queryTargetSummary->resultValueTypeId)
              : std::string_view(queryTargetSummary->resultValueType);
      const std::string_view queryResultErrorType =
          queryFact->resultErrorTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                       queryFact->resultErrorTypeId)
              : std::string_view(queryFact->resultErrorType);
      const std::string_view expectedResultErrorType =
          queryTargetSummary->resultErrorTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                       queryTargetSummary->resultErrorTypeId)
              : std::string_view(queryTargetSummary->resultErrorType);
      if (queryFact->resultTypeHasValue != queryTargetSummary->resultTypeHasValue ||
          (queryFact->resultTypeHasValue && !expectedResultValueType.empty() &&
           queryResultValueType != expectedResultValueType) ||
          (!expectedResultErrorType.empty() && queryResultErrorType != expectedResultErrorType)) {
        error = "stale semantic-product query result metadata: " + queryCallName;
        return false;
      }
    }
    if (queryFact->hasResultType && queryFact->resultTypeHasValue) {
      ResultExprInfo resultInfo;
      if (!applySemanticResultValueTypeText(resolveSemanticQueryResultValueTypeText(*queryFact),
                                            resultInfo)) {
        error = "incomplete semantic-product query fact: " + queryCallName;
        return false;
      }
    }
  }

  const auto tryFacts = semanticProgramTryFactView(*semanticProgram);
  for (const auto *tryFact : tryFacts) {
    const std::string_view operandResolvedPath =
        semanticProgramTryFactOperandResolvedPath(*semanticProgram, *tryFact);
    if (tryFact->operandResolvedPathId == InvalidSymbolId || operandResolvedPath.empty()) {
      error = "missing semantic-product try operand resolved path id: try";
      return false;
    }
    const std::string tryValueTypeText =
        resolveSemanticResultFactText(tryFact->valueType, tryFact->valueTypeId);
    if (tryValueTypeText.empty()) {
      error = "incomplete semantic-product try fact: try";
      return false;
    }
    if (!validateInternedSemanticTextMetadata(tryFact->operandBindingTypeTextId,
                                              tryFact->operandBindingTypeText,
                                              "try",
                                              "operand binding type",
                                              "try",
                                              error) ||
        !validateInternedSemanticTextMetadata(tryFact->operandReceiverBindingTypeTextId,
                                              tryFact->operandReceiverBindingTypeText,
                                              "try",
                                              "operand receiver binding type",
                                              "try",
                                              error) ||
        !validateInternedSemanticTextMetadata(tryFact->operandQueryTypeTextId,
                                              tryFact->operandQueryTypeText,
                                              "try",
                                              "operand query type",
                                              "try",
                                              error)) {
      return false;
    }
    const auto *tryOperandSummary = findHirCallableSummary(std::string(
        semanticProgramResolveCallTargetString(*semanticProgram, tryFact->operandResolvedPathId)));
    const bool hasInternedTryResultMetadata =
        tryFact->valueTypeId != InvalidSymbolId || tryFact->errorTypeId != InvalidSymbolId;
    if (tryOperandSummary != nullptr && tryOperandSummary->hasResultType &&
        tryOperandSummary->resultTypeHasValue && hasInternedTryResultMetadata) {
      const std::string_view tryValueType =
          tryFact->valueTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram, tryFact->valueTypeId)
              : std::string_view(tryFact->valueType);
      const std::string_view expectedValueType =
          tryOperandSummary->resultValueTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                       tryOperandSummary->resultValueTypeId)
              : std::string_view(tryOperandSummary->resultValueType);
      const std::string_view tryErrorType =
          tryFact->errorTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram, tryFact->errorTypeId)
              : std::string_view(tryFact->errorType);
      const std::string_view expectedErrorType =
          tryOperandSummary->resultErrorTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                       tryOperandSummary->resultErrorTypeId)
              : std::string_view(tryOperandSummary->resultErrorType);
      if ((!expectedValueType.empty() && tryValueType != expectedValueType) ||
          (!expectedErrorType.empty() && tryErrorType != expectedErrorType)) {
        error = "stale semantic-product try result metadata: try";
        return false;
      }
    }
    const std::string_view tryScopePath =
        tryFact->scopePathId != InvalidSymbolId
            ? semanticProgramResolveCallTargetString(*semanticProgram, tryFact->scopePathId)
            : std::string_view(tryFact->scopePath);
    const auto *scopeSummary = findHirCallableSummary(std::string(tryScopePath));
    if (scopeSummary != nullptr && tryFact->contextReturnKindId != InvalidSymbolId) {
      const std::string_view tryContextReturnKind =
          semanticProgramResolveCallTargetString(*semanticProgram, tryFact->contextReturnKindId);
      const std::string_view expectedReturnKind =
          scopeSummary->returnKindId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram, scopeSummary->returnKindId)
              : std::string_view(scopeSummary->returnKind);
      if (!tryContextReturnKind.empty() && !expectedReturnKind.empty() &&
          tryContextReturnKind != expectedReturnKind) {
        error = "stale semantic-product try context return kind: try";
        return false;
      }
    }
    if (scopeSummary != nullptr && scopeSummary->hasOnError) {
      const std::string_view tryOnErrorHandlerPath =
          semanticProgramResolveCallTargetString(*semanticProgram, tryFact->onErrorHandlerPathId);
      if (tryFact->onErrorHandlerPathId == InvalidSymbolId || tryOnErrorHandlerPath.empty()) {
        error = "missing semantic-product try on_error handler path id: try";
        return false;
      }
      const std::string_view tryOnErrorErrorType =
          tryFact->onErrorErrorTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                       tryFact->onErrorErrorTypeId)
              : std::string_view(tryFact->onErrorErrorType);
      const std::string_view expectedOnErrorHandlerPath =
          scopeSummary->onErrorHandlerPathId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                       scopeSummary->onErrorHandlerPathId)
              : std::string_view(scopeSummary->onErrorHandlerPath);
      const std::string_view expectedOnErrorErrorType =
          scopeSummary->onErrorErrorTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*semanticProgram,
                                                       scopeSummary->onErrorErrorTypeId)
              : std::string_view(scopeSummary->onErrorErrorType);
      if (tryOnErrorHandlerPath != expectedOnErrorHandlerPath ||
          tryOnErrorErrorType != expectedOnErrorErrorType ||
          tryFact->onErrorBoundArgCount != scopeSummary->onErrorBoundArgCount) {
        error = "stale semantic-product try on_error fact: try";
        return false;
      }
    }
  }

  return true;
}

} // namespace primec::ir_lowerer
