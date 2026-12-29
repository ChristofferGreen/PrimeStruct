#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirBindingTypes.h"
#include "structs/IrLowererLowerSumHelpers.h"

#include <algorithm>

#include "access/IrLowererCountAccessClassifiers.h"
#include "core/IrLowererDefinitionPathIndex.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

SumHelpersContext::SumHelpersContext(LowerSetupStageState &setupStageIn,
                                     LowerReturnEmitStageState &stateOutIn,
                                     const CallResolutionAdapters &callResolutionAdaptersIn,
                                     std::string &errorIn)
    : setupStage(setupStageIn), returnEmitStage(stateOutIn),
      callResolutionAdapters(callResolutionAdaptersIn), error(errorIn),
      function(setupStageIn.function), nextLocal(setupStageIn.nextLocal),
      defMap(setupStageIn.defMap), emitExpr(stateOutIn.emitExpr),
      emitStatement(stateOutIn.emitStatement), allocTempLocal(stateOutIn.allocTempLocal),
      resolveDefinitionCall(stateOutIn.resolveDefinitionCall),
      resolveStructTypeName(setupStageIn.setupLocalsOrchestration.setupTypeAndStructTypeAdapters
                                .structTypeResolutionAdapters.resolveStructTypeName),
      resolveStructSlotLayout(setupStageIn.setupLocalsOrchestration.structSlotResolutionAdapters
                                  .resolveStructSlotLayout),
      resolveExprPath(callResolutionAdaptersIn.resolveExprPath),
      inferExprKind(setupStageIn.inferenceSetupBootstrap.inferExprKind),
      inferStructExprPath(setupStageIn.setupLocalsOrchestration.uninitializedResolutionAdapters
                              .inferStructExprPath),
      emitStructCopyFromPtrs(stateOutIn.emitStructCopyFromPtrs),
      emitInlineDefinitionCall(stateOutIn.emitInlineDefinitionCall) {
}

bool SumHelpersContext::isLowerableSumDefinition(const HirDefinitionView &def) {
  return ir_lowerer::definitionHasTransform(def, "sum");
}

const HirSumVariant *SumHelpersContext::findSumVariantByName(const HirDefinitionView &sumDef,
                                                             const std::string &variantName) {
  for (const auto &variant : sumDef.sumVariants) {
    if (variant.name == variantName) {
      return &variant;
    }
  }
  return nullptr;
}

bool SumHelpersContext::isStdlibResultSumDefinition(const HirDefinitionView &sumDef) {
  return sumDef.fullPath == "/std/result/Result" ||
         sumDef.fullPath.rfind("/std/result/Result__", 0) == 0;
}

    bool SumHelpersContext::isLegacyResultOkCall(const HirExprView &expr) {
      return expr.kind() == HirExprKind::Call && expr.isMethodCall && !expr.isFieldAccess &&
             expr.name() == "ok" && !expr.args().empty() &&
             expr.args().front().kind() == HirExprKind::Name &&
             expr.args().front().name() == "Result" && expr.templateArgs().empty() &&
             !expr.hasBodyArguments && expr.bodyArguments().empty() &&
             !hasNamedArguments(expr.argNames());
    }

    std::string SumHelpersContext::stripGeneratedResultHelperSuffix(std::string helperPath) {
      const size_t specializationMarker = helperPath.rfind("__t");
      if (specializationMarker != std::string::npos) {
        helperPath.erase(specializationMarker);
      }
      const size_t overloadMarker = helperPath.rfind("__ov");
      if (overloadMarker != std::string::npos) {
        helperPath.erase(overloadMarker);
      }
      return helperPath;
    }

    bool SumHelpersContext::isStdlibResultVariantHelperCall(const HirExprView &expr,
                                                            const std::string &variantName) {
      if (expr.kind() != HirExprKind::Call || expr.hasBodyArguments ||
          !expr.bodyArguments().empty() || hasNamedArguments(expr.argNames())) {
        return false;
      }
      const std::string normalizedExprName = stripGeneratedResultHelperSuffix(expr.name());
      const std::string normalizedSourceName = stripGeneratedResultHelperSuffix(expr.sourceName());
      const std::string resultVariantCallName = "Result." + variantName;
      if ((normalizedExprName == resultVariantCallName ||
           normalizedSourceName == resultVariantCallName) &&
          !expr.isMethodCall) {
        return true;
      }
      if (normalizedExprName == "/std/result/" + variantName ||
          normalizedExprName == "/result/" + variantName ||
          normalizedSourceName == "/std/result/" + variantName ||
          normalizedSourceName == "/result/" + variantName) {
        return true;
      }
      if (!expr.isMethodCall &&
          (normalizedExprName == variantName || normalizedSourceName == variantName) &&
          (expr.namespacePrefix() == "Result" || expr.namespacePrefix() == "/result/Result" ||
           expr.namespacePrefix() == "/std/result/Result")) {
        return true;
      }
      if (!expr.isMethodCall &&
          (normalizedExprName == variantName || normalizedSourceName == variantName) &&
          expr.templateArgs().size() == 2) {
        return true;
      }
      if (expr.isMethodCall &&
          (normalizedExprName == variantName || normalizedSourceName == variantName) &&
          !expr.args().empty() && expr.args().front().kind() == HirExprKind::Name &&
          (expr.args().front().name() == "Result" ||
           expr.args().front().name() == "/result/Result" ||
           expr.args().front().name() == "/std/result/Result")) {
        return true;
      }
      auto semanticResolvedPathMatches = [&](SymbolId resolvedPathId) {
        if (!hasHirPublishedFacts()) {
          return false;
        }
        const std::string resolvedPath = std::string(hirString(resolvedPathId));
        return resolvedPath == "/std/result/" + variantName ||
               resolvedPath == "/result/" + variantName;
      };
      if (std::string resolvedBindingPath;
          findHirBindingFactResolvedPath(expr, resolvedBindingPath) &&
          (resolvedBindingPath == "/std/result/" + variantName ||
           resolvedBindingPath == "/result/" + variantName)) {
        return true;
      }
      if (const SemanticProgramQueryFact *queryFact = findHirQueryFact(expr);
          queryFact != nullptr && semanticResolvedPathMatches(queryFact->resolvedPathId)) {
        return true;
      }
      HirDefinitionPtr callee = resolveDefinitionCall(expr);
      if (callee == nullptr) {
        return false;
      }
      const std::string calleePath =
          stripGeneratedResultHelperSuffix(callee->fullPath);
      return calleePath == "/std/result/" + variantName ||
             calleePath == "/result/" + variantName;
    }

    unsigned SumHelpersContext::stdlibResultVariantHelperPayloadIndex(const HirExprView &expr) {
      return !expr.args().empty() && expr.args().front().kind() == HirExprKind::Name &&
                     expr.args().front().name() == "Result"
                 ? 1u
                 : 0u;
    }

    bool SumHelpersContext::isLegacyResultMapCall(const HirExprView &expr) {
      return expr.kind() == HirExprKind::Call && !expr.isFieldAccess && expr.name() == "map" &&
             expr.args().size() == 3 && expr.args().front().kind() == HirExprKind::Name &&
             expr.args().front().name() == "Result" && expr.templateArgs().empty() &&
             !expr.hasBodyArguments && expr.bodyArguments().empty() &&
             !hasNamedArguments(expr.argNames());
    }

    bool SumHelpersContext::isLegacyResultAndThenCall(const HirExprView &expr) {
      return expr.kind() == HirExprKind::Call && !expr.isFieldAccess && expr.name() == "and_then" &&
             expr.args().size() == 3 && expr.args().front().kind() == HirExprKind::Name &&
             expr.args().front().name() == "Result" && expr.templateArgs().empty() &&
             !expr.hasBodyArguments && expr.bodyArguments().empty() &&
             !hasNamedArguments(expr.argNames());
    }

    bool SumHelpersContext::isLegacyResultMap2Call(const HirExprView &expr) {
      return expr.kind() == HirExprKind::Call && !expr.isFieldAccess && expr.name() == "map2" &&
             expr.args().size() == 4 && expr.args().front().kind() == HirExprKind::Name &&
             expr.args().front().name() == "Result" && expr.templateArgs().empty() &&
             !expr.hasBodyArguments && expr.bodyArguments().empty() &&
             !hasNamedArguments(expr.argNames());
    }

    std::string SumHelpersContext::sumPayloadTypeText(const HirSumVariant &variant) {
      if (!variant.hasPayload) {
        return std::string{};
      }
      if (!variant.payloadTypeText.empty()) {
        return trimTemplateTypeText(variant.payloadTypeText);
      }
      if (variant.payloadTemplateArgs.empty()) {
        return trimTemplateTypeText(variant.payloadType);
      }
      return trimTemplateTypeText(variant.payloadType) + "<" +
             joinTemplateArgsText(variant.payloadTemplateArgs) + ">";
    }

    bool SumHelpersContext::splitPointerLikePayloadTypeText(const std::string &typeText,
                                              std::string &elementTypeTextOut) {
      const std::string normalized = trimTemplateTypeText(typeText);
      std::string base;
      std::string arg;
      if (!splitTemplateTypeName(normalized, base, arg)) {
        return false;
      }
      const std::string trimmedBase = trimTemplateTypeText(base);
      if (trimmedBase != "Pointer" && trimmedBase != "/Pointer" &&
          trimmedBase != "Reference" && trimmedBase != "/Reference") {
        return false;
      }
      elementTypeTextOut = trimTemplateTypeText(arg);
      return true;
    }

    LocalInfo::ValueKind SumHelpersContext::pointerLikePayloadValueKind(const std::string &typeText) {
      std::string elementTypeText;
      if (!splitPointerLikePayloadTypeText(typeText, elementTypeText)) {
        return LocalInfo::ValueKind::Unknown;
      }
      return LocalInfo::ValueKind::Int64;
    }

    LocalInfo::ValueKind SumHelpersContext::valueKindOrPointerLikeFromTypeName(const std::string &typeText) {
      const LocalInfo::ValueKind kind = valueKindFromTypeName(typeText);
      if (kind != LocalInfo::ValueKind::Unknown) {
        return kind;
      }
      return pointerLikePayloadValueKind(typeText);
    }

    // A definition whose declared return type is the stdlib Result sum returns a pointer to
    // its sum storage, whatever the payload types.
    HirDefinitionPtr
    SumHelpersContext::declaredStdlibResultSumReturn(const HirDefinitionView &def) {
      for (const auto &transform : def.transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        HirDefinitionPtr returnSumDef = resolveSumDefinitionForTypeText(
            trimTemplateTypeText(transform.templateArgs.front()), def.namespacePrefix);
        if (returnSumDef != nullptr && isStdlibResultSumDefinition(*returnSumDef)) {
          return returnSumDef;
        }
        return nullptr;
      }
      return nullptr;
    }

    static bool resolveVectorPayloadStructPath(const std::string &typeText, std::string &pathOut);

    void SumHelpersContext::applyStdlibResultSumInfoToLocal(const HirDefinitionView &sumDef,
                                                            LocalInfo &info) {
      if (!isStdlibResultSumDefinition(sumDef)) {
        return;
      }
      const HirSumVariant *okVariant = findSumVariantByName(sumDef, "ok");
      const HirSumVariant *errorVariant = findSumVariantByName(sumDef, "error");
      info.isResult = true;
      info.resultHasValue = okVariant != nullptr && okVariant->hasPayload;
      info.resultValueKind = LocalInfo::ValueKind::Unknown;
      info.resultValueCollectionKind = LocalInfo::Kind::Value;
      info.resultValueMapKeyKind = LocalInfo::ValueKind::Unknown;
      info.resultValueIsFileHandle = false;
      info.resultValueStructType.clear();
      info.resultErrorType.clear();
      if (okVariant != nullptr && okVariant->hasPayload) {
        const std::string valueTypeText = sumPayloadTypeText(*okVariant);
        info.resultValueKind = valueKindFromTypeName(valueTypeText);
        if (info.resultValueKind == LocalInfo::ValueKind::Unknown) {
          std::string valueStructPath;
          if (resolveStructTypeName(valueTypeText,
                                    sumDef.namespacePrefix,
                                    valueStructPath) ||
              resolveVectorPayloadStructPath(valueTypeText, valueStructPath)) {
            info.resultValueStructType = std::move(valueStructPath);
          }
        }
      }
      if (errorVariant != nullptr && errorVariant->hasPayload) {
        info.resultErrorType = sumPayloadTypeText(*errorVariant);
      }
    }

    static bool resolveVectorPayloadStructPath(const std::string &typeText, std::string &pathOut) {
      return resolveVectorPayloadRecordPath(typeText, pathOut);
    }

    bool SumHelpersContext::resolveSumPayloadStorageInfo(const HirDefinitionView &sumDef,
                                                         const HirSumVariant &variant,
                                                         LoweredSumPayloadStorageInfo &infoOut) {
      infoOut = {};
      if (!variant.hasPayload) {
        infoOut.slotCount = 0;
        return true;
      }
      const std::string payloadTypeText = sumPayloadTypeText(variant);
      std::string pointerElementTypeText;
      if (splitPointerLikePayloadTypeText(payloadTypeText, pointerElementTypeText)) {
        infoOut.valueKind = LocalInfo::ValueKind::Int64;
        infoOut.isPointerLike = true;
        infoOut.pointerElementTypeText = std::move(pointerElementTypeText);
        infoOut.slotCount = 1;
        return true;
      }
      std::string payloadStructPath;
      // A struct payload is stored inline even when its single field is an int (the
      // error structs), so construction, pick, try and why share one storage rule.
      const bool isStructPayload =
          resolveStructTypeName(payloadTypeText, sumDef.namespacePrefix, payloadStructPath);
      if (!isStructPayload) {
        infoOut.valueKind = valueKindFromTypeName(payloadTypeText);
        if (infoOut.valueKind != LocalInfo::ValueKind::Unknown) {
          infoOut.slotCount = 1;
          return true;
        }
        if (!resolveVectorPayloadStructPath(payloadTypeText, payloadStructPath)) {
          return false;
        }
      }
      StructSlotLayout payloadLayout;
      if (!resolveStructSlotLayout(payloadStructPath, payloadLayout)) {
        return false;
      }
      infoOut.lifecyclePath = payloadStructPath;
      if (std::string vectorPath;
          resolveBuiltinVectorElementStructPath(
              payloadTypeText, sumDef.namespacePrefix, resolveStructTypeName, vectorPath) &&
          isNestedBuiltinVectorElementPath(vectorPath)) {
        infoOut.lifecyclePath = std::move(vectorPath);
      }
      infoOut.structPath = std::move(payloadStructPath);
      infoOut.slotCount = payloadLayout.totalSlots;
      infoOut.isAggregate = true;
      return true;
    }

    bool SumHelpersContext::resolvePublishedSumPayloadStorageInfo(
        const HirDefinitionView &sumDef,
        const SemanticProgramSumVariantMetadata &publishedVariant,
        LoweredSumPayloadStorageInfo &infoOut) {
      infoOut = {};
      if (!publishedVariant.hasPayload) {
        infoOut.slotCount = 0;
        return true;
      }
      const std::string payloadTypeText =
          trimTemplateTypeText(publishedVariant.payloadTypeText);
      std::string pointerElementTypeText;
      if (splitPointerLikePayloadTypeText(payloadTypeText, pointerElementTypeText)) {
        infoOut.valueKind = LocalInfo::ValueKind::Int64;
        infoOut.isPointerLike = true;
        infoOut.pointerElementTypeText = std::move(pointerElementTypeText);
        infoOut.slotCount = 1;
        return true;
      }
      std::string payloadStructPath;
      // A struct payload is stored inline even when its single field is an int (the
      // error structs), so construction, pick, try and why share one storage rule.
      const bool isStructPayload =
          resolveStructTypeName(payloadTypeText, sumDef.namespacePrefix, payloadStructPath);
      if (!isStructPayload) {
        infoOut.valueKind = valueKindFromTypeName(payloadTypeText);
        if (infoOut.valueKind != LocalInfo::ValueKind::Unknown) {
          infoOut.slotCount = 1;
          return true;
        }
        if (!resolveVectorPayloadStructPath(payloadTypeText, payloadStructPath)) {
          return false;
        }
      }
      StructSlotLayout payloadLayout;
      if (!resolveStructSlotLayout(payloadStructPath, payloadLayout)) {
        return false;
      }
      infoOut.lifecyclePath = payloadStructPath;
      if (std::string vectorPath;
          resolveBuiltinVectorElementStructPath(
              payloadTypeText, sumDef.namespacePrefix, resolveStructTypeName, vectorPath) &&
          isNestedBuiltinVectorElementPath(vectorPath)) {
        infoOut.lifecyclePath = std::move(vectorPath);
      }
      infoOut.structPath = std::move(payloadStructPath);
      infoOut.slotCount = payloadLayout.totalSlots;
      infoOut.isAggregate = true;
      return true;
    }

    HirDefinitionPtr SumHelpersContext::resolveSumDefinitionByPath(const std::string &path) {
      if (path.empty()) {
        return nullptr;
      }
      auto defIt = defMap.find(path);
      if (defIt == defMap.end() || defIt->second == nullptr ||
          !isLowerableSumDefinition(*defIt->second)) {
        return nullptr;
      }
      return defIt->second;
    }

    HirDefinitionPtr
    SumHelpersContext::resolveSumDefinitionForTypeText(const std::string &typeText,
                                                       const std::string &namespacePrefix) {
      std::string normalized = trimTemplateTypeText(typeText);
      std::string_view base;
      std::string_view argList;
      if (scanTemplateTypeName(normalized, base, argList)) {
        normalized = trimTemplateTypeText(std::string(base));
      }
      if (normalized.empty()) {
        return nullptr;
      }

      std::vector<std::string> candidatePaths;
      auto addCandidate = [&](std::string candidate) {
        candidate = trimTemplateTypeText(candidate);
        if (!candidate.empty()) {
          candidatePaths.push_back(std::move(candidate));
        }
      };
      addCandidate(normalized);
      if (normalized.front() != '/') {
        addCandidate("/" + normalized);
        if (!namespacePrefix.empty()) {
          addCandidate(namespacePrefix + "/" + normalized);
        }
      }
      if (hasHirPublishedFacts()) {
        // A synthetic type name has no call target fact, so the path is the
        // plain scoped spelling; no expression view is needed to compute it.
        if (normalized.front() == '/') {
          addCandidate(normalized);
        } else if (!namespacePrefix.empty()) {
          addCandidate((namespacePrefix.front() == '/' ? "" : "/") + namespacePrefix + "/" +
                       normalized);
        } else {
          addCandidate("/" + normalized);
        }
      } else {
        HirBuiltExpr syntheticTypeExpr;
        syntheticTypeExpr.setKind(HirExprKind::Call);
        syntheticTypeExpr.setName(normalized);
        syntheticTypeExpr.setNamespacePrefix(namespacePrefix);
        addCandidate(resolveExprPath(syntheticTypeExpr));
      }

      std::sort(candidatePaths.begin(), candidatePaths.end());
      candidatePaths.erase(std::unique(candidatePaths.begin(), candidatePaths.end()), candidatePaths.end());
      for (const std::string &candidate : candidatePaths) {
        if (HirDefinitionPtr sumDef = resolveSumDefinitionByPath(candidate)) {
          return sumDef;
        }
      }

      const std::string suffix = normalized.front() == '/' ? normalized : "/" + normalized;
      std::vector<std::string> suffixMatches;
      for (const std::string &path : definitionPathIndexOf(setupStage).sumDefinitionPaths()) {
        if (path.size() >= suffix.size() &&
            path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0) {
          suffixMatches.push_back(path);
        }
      }
      std::sort(suffixMatches.begin(), suffixMatches.end());
      suffixMatches.erase(std::unique(suffixMatches.begin(), suffixMatches.end()), suffixMatches.end());
      return suffixMatches.size() == 1 ? resolveSumDefinitionByPath(suffixMatches.front()) : nullptr;
    }

    HirDefinitionPtr SumHelpersContext::resolveSumDefinitionForLocalInfo(const LocalInfo &info) {
      return resolveSumDefinitionForTypeText(info.structTypeName, function.name);
    }

    std::string SumHelpersContext::unsupportedSumPayloadError(const HirDefinitionView &sumDef,
                                                              const HirSumVariant &variant) {
      return "native backend does not support sum payload type: " +
             sumDef.fullPath + "/" + variant.name + " (" + sumPayloadTypeText(variant) + ")";
    }

    bool SumHelpersContext::resolveSemanticProductSumVariantMetadata(
        const HirDefinitionView &sumDef,
        const HirSumVariant &variant,
        std::string_view operationLabel,
        const SemanticProgramSumVariantMetadata *&publishedVariantOut) {
      publishedVariantOut = nullptr;
      if (!hasHirPublishedFacts()) {
        return true;
      }
      const SemanticProgramSumVariantMetadata *publishedVariant =
          findHirSumVariantMetadata(sumDef.fullPath, variant.name);
      const std::string diagnosticSuffix = sumDef.fullPath + " -> " + variant.name;
      if (publishedVariant == nullptr) {
        error = "missing semantic-product sum variant metadata for " +
                std::string(operationLabel) + ": " + diagnosticSuffix;
        return false;
      }
      const std::string expectedPayloadType =
          variant.hasPayload ? sumPayloadTypeText(variant) : std::string{};
      const uint32_t expectedTagValue = static_cast<uint32_t>(variant.variantIndex);
      if (publishedVariant->variantIndex != variant.variantIndex ||
          publishedVariant->tagValue != expectedTagValue ||
          publishedVariant->hasPayload != variant.hasPayload ||
          trimTemplateTypeText(publishedVariant->payloadTypeText) != expectedPayloadType) {
        error = "stale semantic-product sum variant metadata for " +
                std::string(operationLabel) + ": " + diagnosticSuffix;
        return false;
      }
      publishedVariantOut = publishedVariant;
      return true;
    }

    bool SumHelpersContext::resolveSemanticProductSumVariantTag(const HirDefinitionView &sumDef,
                                                                const HirSumVariant &variant,
                                                                std::string_view operationLabel,
                                                                int32_t &tagValueOut) {
      tagValueOut = static_cast<int32_t>(variant.variantIndex);
      const SemanticProgramSumVariantMetadata *publishedVariant = nullptr;
      if (!resolveSemanticProductSumVariantMetadata(
              sumDef, variant, operationLabel, publishedVariant)) {
        return false;
      }
      if (publishedVariant != nullptr) {
        tagValueOut = static_cast<int32_t>(publishedVariant->tagValue);
      }
      return true;
    }

    bool SumHelpersContext::resolveSemanticProductSumPayloadStorageInfo(
        const HirDefinitionView &sumDef,
        const HirSumVariant &variant,
        std::string_view operationLabel,
        LoweredSumPayloadStorageInfo &infoOut) {
      const SemanticProgramSumVariantMetadata *publishedVariant = nullptr;
      if (!resolveSemanticProductSumVariantMetadata(
              sumDef, variant, operationLabel, publishedVariant)) {
        return false;
      }
      if (publishedVariant == nullptr) {
        return resolveSumPayloadStorageInfo(sumDef, variant, infoOut);
      }
      return resolvePublishedSumPayloadStorageInfo(sumDef, *publishedVariant, infoOut);
    }

    bool SumHelpersContext::loweredSumSlotCount(const HirDefinitionView &sumDef,
                                                int32_t &totalSlotsOut) {
      int32_t maxPayloadSlots = 0;
      for (const auto &variant : sumDef.sumVariants) {
        LoweredSumPayloadStorageInfo payloadInfo;
        if (!resolveSemanticProductSumPayloadStorageInfo(
                sumDef, variant, "sum slot layout", payloadInfo)) {
          totalSlotsOut = 0;
          return false;
        }
        maxPayloadSlots = std::max(maxPayloadSlots, payloadInfo.slotCount);
      }
      totalSlotsOut = 2 + maxPayloadSlots;
      return true;
    }

    const HirSumVariant *SumHelpersContext::defaultUnitVariant(const HirDefinitionView &sumDef) {
      if (sumDef.sumVariants.empty() || sumDef.sumVariants.front().hasPayload) {
        return nullptr;
      }
      return &sumDef.sumVariants.front();
    }

    const HirSumVariant *SumHelpersContext::unitVariantForNameExpr(const HirDefinitionView &sumDef,
                                                                   const HirExprView &expr) {
      if (expr.kind() != HirExprKind::Name) {
        return nullptr;
      }
      const HirSumVariant *variant = findSumVariantByName(sumDef, expr.name());
      return variant != nullptr && !variant->hasPayload ? variant : nullptr;
    }

    const HirSumVariant *
    SumHelpersContext::unitVariantForConstructorArg(const HirDefinitionView &sumDef,
                                                    const HirExprView &arg) {
      if (const HirSumVariant *variant = unitVariantForNameExpr(sumDef, arg)) {
        return variant;
      }
      if (arg.kind() != HirExprKind::Call || arg.name() != "block" || !arg.hasBodyArguments ||
          !arg.args().empty() || arg.bodyArguments().size() != 1) {
        return nullptr;
      }
      return unitVariantForNameExpr(sumDef, arg.bodyArguments().front());
    }

    const HirSumVariant *
    SumHelpersContext::payloadVariantForConstructorArg(const HirDefinitionView &sumDef,
                                                       const HirExprView &arg) {
      const HirSumVariant *matchedVariant = nullptr;
      for (const auto &transform : arg.transforms()) {
        if (!transform.arguments.empty()) {
          continue;
        }
        const HirSumVariant *variant = findSumVariantByName(sumDef, transform.name);
        if (variant == nullptr || !variant->hasPayload) {
          continue;
        }
        if (matchedVariant != nullptr) {
          return nullptr;
        }
        matchedVariant = variant;
      }
      return matchedVariant;
    }

    const HirSumVariant *
    SumHelpersContext::firstUnsupportedSumPayloadVariant(const HirDefinitionView &sumDef) {
      for (const auto &variant : sumDef.sumVariants) {
        LoweredSumPayloadStorageInfo payloadInfo;
        if (!resolveSumPayloadStorageInfo(sumDef, variant, payloadInfo)) {
          return &variant;
        }
      }
      return nullptr;
    }

    bool SumHelpersContext::selectExplicitSumVariantForConstructor(
        const HirExprView &initializer,
        const HirDefinitionView &targetSum,
        LoweredSumVariantSelection &selectionOut) {
      selectionOut = {};
      if (initializer.kind() != HirExprKind::Call || initializer.isMethodCall ||
          initializer.isFieldAccess) {
        return false;
      }
      auto constructorNameMatchesTargetSum = [&]() {
        std::string targetPath = targetSum.fullPath;
        if (const size_t arityMarker = targetPath.rfind("__arity");
            arityMarker != std::string::npos) {
          targetPath.erase(arityMarker);
        }
        if (const size_t specializationMarker = targetPath.rfind("__t");
            specializationMarker != std::string::npos) {
          targetPath.erase(specializationMarker);
        }
        const size_t slash = targetPath.find_last_of('/');
        const std::string targetName =
            slash == std::string::npos ? targetPath : targetPath.substr(slash + 1);
        return initializer.name() == targetName || initializer.name() == targetPath ||
               (!targetPath.empty() && targetPath.front() == '/' &&
                initializer.name() == targetPath.substr(1));
      };
      HirDefinitionPtr constructorSum =
          resolveSumDefinitionForTypeText(initializer.name(), initializer.namespacePrefix());
      if ((constructorSum == nullptr || constructorSum->fullPath != targetSum.fullPath) &&
          !constructorNameMatchesTargetSum()) {
        return false;
      }
      const std::vector<HirBuiltExpr> noConstructorArgs;
      const bool emptyBlockArgument = initializer.args().size() == 1 &&
                                      initializer.argNameCount() == 1 &&
                                      !initializer.argName(0).has_value() &&
                                      initializer.args().front().kind() == HirExprKind::Call &&
                                      initializer.args().front().name() == "block" &&
                                      initializer.args().front().hasBodyArguments &&
                                      initializer.args().front().bodyArguments().empty() &&
                                      initializer.args().front().args().empty();
      const HirExprViewRange constructorArgs =
          emptyBlockArgument ? HirExprViewRange(noConstructorArgs) : initializer.args();
      const size_t constructorArgNameCount = emptyBlockArgument ? 0 : initializer.argNameCount();
      const std::optional<std::string> firstArgName =
          constructorArgNameCount > 0 ? initializer.argName(0) : std::optional<std::string>();
      const HirSumVariant *variant = nullptr;
      if (constructorArgs.empty() && constructorArgNameCount == 0) {
        variant = defaultUnitVariant(targetSum);
      } else if (constructorArgs.size() == 1 && constructorArgNameCount == 1 &&
                 !firstArgName.has_value()) {
        variant = unitVariantForConstructorArg(targetSum, constructorArgs.front());
        if (variant == nullptr) {
          variant = payloadVariantForConstructorArg(targetSum, constructorArgs.front());
        }
      } else if (constructorArgs.size() == 1 && constructorArgNameCount == 1 &&
                 firstArgName.has_value()) {
        variant = findSumVariantByName(targetSum, *firstArgName);
      }
      if (variant == nullptr) {
        return false;
      }
      LoweredSumPayloadStorageInfo payloadInfo;
      if (!resolveSemanticProductSumPayloadStorageInfo(
              targetSum, *variant, "sum constructor selection", payloadInfo)) {
        return false;
      }
      selectionOut.sumDef = HirDefinitionPtr(targetSum);
      selectionOut.variant = variant;
      selectionOut.payloadExpr =
          variant->hasPayload ? HirExprPtr(constructorArgs.front()) : nullptr;
      selectionOut.payloadKind = payloadInfo.valueKind;
      selectionOut.payloadLifecyclePath = payloadInfo.lifecyclePath;
      selectionOut.payloadStructPath = std::move(payloadInfo.structPath);
      selectionOut.payloadSlotCount = payloadInfo.slotCount;
      selectionOut.payloadIsAggregate = payloadInfo.isAggregate;
      return true;
    }

    bool
    SumHelpersContext::selectSumVariantForInitializer(const HirExprView &initializer,
                                                      const HirDefinitionView &targetSum,
                                                      const LocalMap &valueLocals,
                                                      LoweredSumVariantSelection &selectionOut) {
      if (isStdlibResultSumDefinition(targetSum)) {
        for (const char *variantName : {"ok", "error"}) {
          if (!isStdlibResultVariantHelperCall(initializer, variantName)) {
            continue;
          }
          const HirSumVariant *variant = findSumVariantByName(targetSum, variantName);
          if (variant == nullptr) {
            return false;
          }
          const size_t payloadIndex =
              stdlibResultVariantHelperPayloadIndex(initializer);
          if (variant->hasPayload != (initializer.args().size() == payloadIndex + 1)) {
            return false;
          }
          LoweredSumPayloadStorageInfo payloadInfo;
          if (!resolveSemanticProductSumPayloadStorageInfo(
                  targetSum, *variant, "Result helper selection", payloadInfo)) {
            return false;
          }
          selectionOut.sumDef = HirDefinitionPtr(targetSum);
          selectionOut.variant = variant;
          selectionOut.payloadExpr =
              variant->hasPayload ? HirExprPtr(initializer.args()[payloadIndex]) : nullptr;
          selectionOut.payloadKind = payloadInfo.valueKind;
          selectionOut.payloadLifecyclePath = payloadInfo.lifecyclePath;
          selectionOut.payloadStructPath = std::move(payloadInfo.structPath);
          selectionOut.payloadSlotCount = payloadInfo.slotCount;
          selectionOut.payloadIsAggregate = payloadInfo.isAggregate;
          return true;
        }
      }
      if (isStdlibResultSumDefinition(targetSum) && isLegacyResultOkCall(initializer)) {
        if (initializer.args().size() != 2 && initializer.args().size() != 1) {
          return false;
        }
        const HirSumVariant *variant = findSumVariantByName(targetSum, "ok");
        if (variant == nullptr) {
          return false;
        }
        if (variant->hasPayload != (initializer.args().size() == 2)) {
          return false;
        }
        LoweredSumPayloadStorageInfo payloadInfo;
        if (!resolveSemanticProductSumPayloadStorageInfo(
                targetSum, *variant, "Result.ok selection", payloadInfo)) {
          return false;
        }
        selectionOut.sumDef = HirDefinitionPtr(targetSum);
        selectionOut.variant = variant;
        selectionOut.payloadExpr =
            variant->hasPayload ? HirExprPtr(initializer.args()[1]) : nullptr;
        selectionOut.payloadKind = payloadInfo.valueKind;
        selectionOut.payloadLifecyclePath = payloadInfo.lifecyclePath;
        selectionOut.payloadStructPath = std::move(payloadInfo.structPath);
        selectionOut.payloadSlotCount = payloadInfo.slotCount;
        selectionOut.payloadIsAggregate = payloadInfo.isAggregate;
        return true;
      }
      if (selectExplicitSumVariantForConstructor(initializer, targetSum, selectionOut)) {
        return true;
      }
      if (!error.empty()) {
        return false;
      }
      if (const HirSumVariant *variant = unitVariantForNameExpr(targetSum, initializer)) {
        selectionOut.sumDef = HirDefinitionPtr(targetSum);
        selectionOut.variant = variant;
        return true;
      }
      if (initializer.kind() == HirExprKind::Call && initializer.name() == "block" &&
          initializer.hasBodyArguments && initializer.bodyArguments().empty() &&
          initializer.args().empty()) {
        if (const HirSumVariant *variant = defaultUnitVariant(targetSum)) {
          selectionOut.sumDef = HirDefinitionPtr(targetSum);
          selectionOut.variant = variant;
          return true;
        }
      }
      const HirSumVariant *matchedVariant = nullptr;
      LoweredSumPayloadStorageInfo matchedPayloadInfo;
      auto resolveSemanticProductInitializerPayloadShape =
          [&](LocalInfo::ValueKind &initializerKindOut,
              std::string &initializerStructPathOut) -> std::optional<bool> {
        initializerKindOut = LocalInfo::ValueKind::Unknown;
        initializerStructPathOut.clear();
        if (!hasHirPublishedFacts() || initializer.semanticNodeId == 0) {
          return std::nullopt;
        }
        std::vector<std::string> candidateTypeTexts;
        auto addSemanticProductCandidateTypeText =
            [&](const std::string &typeText, auto typeTextId) {
          std::string resolvedTypeText;
          if (hasHirPublishedFacts() && typeTextId != InvalidSymbolId) {
            resolvedTypeText = std::string(hirString(typeTextId));
          }
          if (resolvedTypeText.empty()) {
            resolvedTypeText = typeText;
          }
          resolvedTypeText = trimTemplateTypeText(resolvedTypeText);
          if (!resolvedTypeText.empty()) {
            candidateTypeTexts.push_back(std::move(resolvedTypeText));
          }
        };
        if (std::string factTypeText; findHirBindingFactTypeText(initializer, factTypeText)) {
          addSemanticProductCandidateTypeText(factTypeText, InvalidSymbolId);
        }
        if (const SemanticProgramQueryFact *queryFact = findHirQueryFact(initializer);
            queryFact != nullptr) {
          addSemanticProductCandidateTypeText(queryFact->bindingTypeText,
                                              queryFact->bindingTypeTextId);
          addSemanticProductCandidateTypeText(queryFact->queryTypeText,
                                              queryFact->queryTypeTextId);
        }
        if (candidateTypeTexts.empty()) {
          return std::nullopt;
        }
        auto resolveTypeText = [&](const std::string &typeText) {
          const std::string normalizedTypeText = trimTemplateTypeText(typeText);
          if (normalizedTypeText.empty()) {
            return false;
          }
          const LocalInfo::ValueKind valueKind = valueKindOrPointerLikeFromTypeName(normalizedTypeText);
          if (valueKind != LocalInfo::ValueKind::Unknown) {
            initializerKindOut = valueKind;
            return true;
          }
          HirBuiltExpr syntheticTypeExpr;
          syntheticTypeExpr.setKind(HirExprKind::Call);
          syntheticTypeExpr.setName(normalizedTypeText);
          syntheticTypeExpr.setNamespacePrefix(initializer.namespacePrefix());
          if (HirDefinitionPtr typeDef = resolveDefinitionCall(syntheticTypeExpr);
              typeDef != nullptr && ir_lowerer::isStructDefinition(*typeDef)) {
            initializerStructPathOut = typeDef->fullPath;
            return true;
          }
          if (!targetSum.namespacePrefix.empty() &&
              !normalizedTypeText.empty() && normalizedTypeText.front() != '/') {
            syntheticTypeExpr.setName(normalizedTypeText);
            syntheticTypeExpr.setNamespacePrefix(targetSum.namespacePrefix);
            if (HirDefinitionPtr typeDef = resolveDefinitionCall(syntheticTypeExpr);
                typeDef != nullptr && ir_lowerer::isStructDefinition(*typeDef)) {
              initializerStructPathOut = typeDef->fullPath;
              return true;
            }
          }
          if (!normalizedTypeText.empty() && normalizedTypeText.front() != '/') {
            syntheticTypeExpr.setName("/" + normalizedTypeText);
            syntheticTypeExpr.mutableNamespacePrefix().clear();
            if (HirDefinitionPtr typeDef = resolveDefinitionCall(syntheticTypeExpr);
                typeDef != nullptr && ir_lowerer::isStructDefinition(*typeDef)) {
              initializerStructPathOut = typeDef->fullPath;
              return true;
            }
          }
          return false;
        };
        for (const std::string &typeText : candidateTypeTexts) {
          if (resolveTypeText(typeText)) {
            return true;
          }
        }
        error = "stale semantic-product sum initializer type metadata: " +
                targetSum.fullPath;
        return false;
      };
      LocalInfo::ValueKind initializerKind = LocalInfo::ValueKind::Unknown;
      std::string initializerStructPath;
      const std::optional<bool> resolvedInitializerShape =
          resolveSemanticProductInitializerPayloadShape(initializerKind, initializerStructPath);
      if (resolvedInitializerShape.has_value() && !*resolvedInitializerShape) {
        return false;
      }
      if (!resolvedInitializerShape.has_value()) {
        initializerKind = inferExprKind(initializer, valueLocals);
        initializerStructPath = inferStructExprPath(initializer, valueLocals);
        if (initializerStructPath.empty() && initializer.kind() == HirExprKind::Call) {
          if (HirDefinitionPtr initCallee = resolveDefinitionCall(initializer);
              initCallee != nullptr && ir_lowerer::isStructDefinition(*initCallee)) {
            initializerStructPath = initCallee->fullPath;
          }
        }
      }
      for (const auto &variant : targetSum.sumVariants) {
        if (!variant.hasPayload) {
          continue;
        }
        LoweredSumPayloadStorageInfo payloadInfo;
        if (!resolveSemanticProductSumPayloadStorageInfo(
                targetSum, variant, "sum initializer selection", payloadInfo)) {
          if (!error.empty()) {
            return false;
          }
          continue;
        }
        const bool matchesPayload =
            payloadInfo.isAggregate
                ? (!initializerStructPath.empty() &&
                   initializerStructPath == payloadInfo.structPath)
                : payloadInfo.valueKind == initializerKind;
        if (!matchesPayload) {
          continue;
        }
        if (matchedVariant != nullptr) {
          return false;
        }
        matchedVariant = &variant;
        matchedPayloadInfo = std::move(payloadInfo);
      }
      if (matchedVariant == nullptr) {
        return false;
      }
      selectionOut.sumDef = HirDefinitionPtr(targetSum);
      selectionOut.variant = matchedVariant;
      selectionOut.payloadExpr = HirExprPtr(initializer);
      selectionOut.payloadKind = matchedPayloadInfo.valueKind;
      selectionOut.payloadLifecyclePath = matchedPayloadInfo.lifecyclePath;
      selectionOut.payloadStructPath = std::move(matchedPayloadInfo.structPath);
      selectionOut.payloadSlotCount = matchedPayloadInfo.slotCount;
      selectionOut.payloadIsAggregate = matchedPayloadInfo.isAggregate;
      return true;
    }

    void SumHelpersContext::emitLoweredSumHeader(int32_t baseLocal, int32_t totalSlots) {
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(totalSlots - 1)));
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
    }

    // Decodes the packed Result that emitPackedValue pushes (the error code in the high 32 bits,
    // or the whole value for a status-only Result; zero means ok) into the stdlib Result sum at
    // baseLocal. nullopt, with nothing emitted, when
    // either payload is an aggregate.
    std::optional<bool>
    SumHelpersContext::emitPackedResultIntoSum(const HirDefinitionView &sumDef,
                                               int32_t baseLocal,
                                               const std::function<bool()> &emitPackedValue) {
      const HirSumVariant *okVariant = findSumVariantByName(sumDef, "ok");
      const HirSumVariant *errorVariant = findSumVariantByName(sumDef, "error");
      if (okVariant == nullptr || errorVariant == nullptr) {
        return std::nullopt;
      }
      LoweredSumPayloadStorageInfo okPayload;
      LoweredSumPayloadStorageInfo errorPayload;
      int32_t okTag = 0;
      int32_t errorTag = 0;
      if (!resolveSemanticProductSumPayloadStorageInfo(
              sumDef, *okVariant, "packed Result ok decode", okPayload) ||
          !resolveSemanticProductSumPayloadStorageInfo(
              sumDef, *errorVariant, "packed Result error decode", errorPayload)) {
        return false;
      }
      if (okPayload.isAggregate) {
        return std::nullopt;
      }
      // An error payload that is a one-field int struct is rebuilt inline from the code.
      int32_t errorFieldSlot = -1;
      if (errorPayload.isAggregate) {
        StructSlotLayout errorLayout;
        if (!resolveStructSlotLayout(errorPayload.structPath, errorLayout)) {
          return false;
        }
        if (errorLayout.fields.size() != 1 || errorLayout.fields.front().slotOffset < 0 ||
            !errorLayout.fields.front().structPath.empty() ||
            errorLayout.fields.front().valueKind != LocalInfo::ValueKind::Int32) {
          return std::nullopt;
        }
        errorFieldSlot = errorLayout.fields.front().slotOffset;
      }
      if (!resolveSemanticProductSumVariantTag(
              sumDef, *okVariant, "packed Result ok decode", okTag) ||
          !resolveSemanticProductSumVariantTag(
              sumDef, *errorVariant, "packed Result error decode", errorTag)) {
        return false;
      }
      if (!emitPackedValue()) {
        return false;
      }
      auto &instructions = function.instructions;
      const int32_t packedLocal = allocTempLocal();
      const int32_t upperLocal = allocTempLocal();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(packedLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(packedLocal));
      if (okVariant->hasPayload) {
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 4294967296ull);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::DivI64, 0);
      }
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(upperLocal));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(upperLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI64, 0);
      const size_t jumpToError = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, static_cast<uint64_t>(okTag));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 1));
      if (okVariant->hasPayload) {
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(packedLocal));
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 2));
      }
      const size_t jumpToEnd = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
      patchJumpToHere(instructions, jumpToError);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::PushI32, static_cast<uint64_t>(errorTag));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 1));
      if (errorVariant->hasPayload) {
        if (errorFieldSlot >= 0) {
          IrLowererFunctionEmitter(instructions)
              .emit(IrOpcode::PushI32, static_cast<uint64_t>(errorPayload.slotCount - 1));
          IrLowererFunctionEmitter(instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 2));
        }
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(upperLocal));
        const int32_t errorPayloadSlot = baseLocal + 2 + std::max(errorFieldSlot, 0);
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(errorPayloadSlot));
      }
      patchJumpToHere(instructions, jumpToEnd);
      return true;
    }

    bool SumHelpersContext::emitActiveSumPayloadCopyFromSumPtrs(const HirDefinitionView &sumDef,
                                                                int32_t destSumPtrLocal,
                                                                int32_t sourceSumPtrLocal,
                                                                const LocalMap &valueLocals) {
      const auto findCopyHelper = [&](const std::string &path) -> HirDefinitionPtr {
        auto copyIt = defMap.find(path + "/Copy");
        return copyIt == defMap.end() ? nullptr : copyIt->second;
      };
      std::vector<size_t> endJumps;
      for (const auto &variant : sumDef.sumVariants) {
        LoweredSumPayloadStorageInfo payloadInfo;
        if (!resolveSemanticProductSumPayloadStorageInfo(
                sumDef, variant, "sum payload copy", payloadInfo)) {
          if (error.empty()) {
            error = unsupportedSumPayloadError(sumDef, variant);
          }
          return false;
        }
        if (!payloadInfo.isAggregate ||
            !ir_lowerer::structNeedsCopyHelpersOrVectorCopies(
                payloadInfo.lifecyclePath, findCopyHelper, resolveStructSlotLayout)) {
          continue;
        }
        int32_t tagValue = 0;
        if (!resolveSemanticProductSumVariantTag(sumDef, variant, "sum payload copy", tagValue)) {
          return false;
        }
        emitSumTagComparison(sourceSumPtrLocal, tagValue);
        const size_t nextVariantJump =
            IrLowererFunctionEmitter(function.instructions).currentPosition();
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
        const auto payloadPtr = [&](int32_t sumPtrLocal) {
          const int32_t ptrLocal = allocTempLocal();
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sumPtrLocal));
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes);
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
          return ptrLocal;
        };
        const int32_t destPayloadPtrLocal = payloadPtr(destSumPtrLocal);
        const int32_t sourcePayloadPtrLocal = payloadPtr(sourceSumPtrLocal);
        bool ranCopyHelper = false;
        if (!ir_lowerer::emitStructCopyHelpersFromPtrs(destPayloadPtrLocal,
                                                       sourcePayloadPtrLocal,
                                                       payloadInfo.lifecyclePath,
                                                       findCopyHelper,
                                                       resolveStructSlotLayout,
                                                       allocTempLocal,
                                                       function.instructions,
                                                       valueLocals,
                                                       emitInlineDefinitionCall,
                                                       ranCopyHelper,
                                                       error)) {
          return false;
        }
        endJumps.push_back(IrLowererFunctionEmitter(function.instructions).currentPosition());
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Jump, 0);
        patchJumpToHere(function, nextVariantJump);
      }
      for (size_t jumpIndex : endJumps) {
        patchJumpToHere(function, jumpIndex);
      }
      return true;
    }

    std::optional<bool> SumHelpersContext::emitLegacyResultOkAsSumPointer(
        const HirExprView &arg, const std::string &targetPath, const LocalMap &valueLocals) {
      if (!isLegacyResultOkCall(arg)) {
        return std::nullopt;
      }
      HirDefinitionPtr sumDef = resolveSumDefinitionByPath(targetPath);
      if (sumDef == nullptr || !isStdlibResultSumDefinition(*sumDef)) {
        return std::nullopt;
      }
      int32_t totalSlots = 0;
      if (!loweredSumSlotCount(*sumDef, totalSlots)) {
        return false;
      }
      const int32_t baseLocal = nextLocal;
      nextLocal += totalSlots;
      emitLoweredSumHeader(baseLocal, totalSlots);
      if (!emitLoweredSumConstructionIntoLocal(baseLocal, *sumDef, arg, valueLocals)) {
        return false;
      }
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
      return true;
    }

} // namespace primec::ir_lowerer
