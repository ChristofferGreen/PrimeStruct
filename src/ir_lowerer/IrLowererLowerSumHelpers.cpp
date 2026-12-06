#include "IrLowererLowerSumHelpers.h"

#include <algorithm>

#include "IrLowererCountAccessClassifiers.h"
#include "primec/ir_lowerer/IrLowererDefinitionPathIndex.h"
#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererBindingTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererStructLayoutHelpers.h"
#include "primec/ir_lowerer/IrLowererStructTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"
#include "primec/ir/StdlibCollectionPaths.h"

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

    bool SumHelpersContext::isLowerableSumDefinition(const Definition &def) {
      return ir_lowerer::definitionHasTransform(def, "sum");
    }

    const SumVariant * SumHelpersContext::findSumVariantByName(const Definition &sumDef,
                                   const std::string &variantName) {
      for (const auto &variant : sumDef.sumVariants) {
        if (variant.name == variantName) {
          return &variant;
        }
      }
      return nullptr;
    }

    bool SumHelpersContext::isStdlibResultSumDefinition(const Definition &sumDef) {
      return sumDef.fullPath == "/std/result/Result" ||
             sumDef.fullPath.rfind("/std/result/Result__", 0) == 0;
    }

    bool SumHelpersContext::isLegacyResultOkCall(const Expr &expr) {
      return expr.kind() == Expr::Kind::Call && expr.isMethodCall && !expr.isFieldAccess &&
             expr.name() == "ok" && !expr.args().empty() &&
             expr.args().front().kind() == Expr::Kind::Name &&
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

    bool SumHelpersContext::isStdlibResultVariantHelperCall(const Expr &expr, const std::string &variantName) {
      if (expr.kind() != Expr::Kind::Call || expr.hasBodyArguments ||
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
          !expr.args().empty() && expr.args().front().kind() == Expr::Kind::Name &&
          (expr.args().front().name() == "Result" ||
           expr.args().front().name() == "/result/Result" ||
           expr.args().front().name() == "/std/result/Result")) {
        return true;
      }
      const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
      auto semanticResolvedPathMatches = [&](SymbolId resolvedPathId) {
        if (!semanticTargets.hasSemanticProduct ||
            semanticTargets.semanticProgram == nullptr ||
            resolvedPathId == InvalidSymbolId) {
          return false;
        }
        const std::string resolvedPath =
            std::string(semanticProgramResolveCallTargetString(
                *semanticTargets.semanticProgram, resolvedPathId));
        return resolvedPath == "/std/result/" + variantName ||
               resolvedPath == "/result/" + variantName;
      };
      if (const SemanticProgramBindingFact *bindingFact =
              findSemanticProductBindingFact(semanticTargets, expr);
          bindingFact != nullptr &&
          semanticResolvedPathMatches(bindingFact->resolvedPathId)) {
        return true;
      }
      if (const SemanticProgramQueryFact *queryFact =
              findSemanticProductQueryFact(semanticTargets, expr);
          queryFact != nullptr &&
          semanticResolvedPathMatches(queryFact->resolvedPathId)) {
        return true;
      }
      const Definition *callee = resolveDefinitionCall(expr);
      if (callee == nullptr) {
        return false;
      }
      const std::string calleePath =
          stripGeneratedResultHelperSuffix(callee->fullPath);
      return calleePath == "/std/result/" + variantName ||
             calleePath == "/result/" + variantName;
    }

    unsigned SumHelpersContext::stdlibResultVariantHelperPayloadIndex(const Expr &expr) {
      return !expr.args().empty() && expr.args().front().kind() == Expr::Kind::Name &&
                     expr.args().front().name() == "Result"
                 ? 1u
                 : 0u;
    }

    bool SumHelpersContext::isLegacyResultMapCall(const Expr &expr) {
      return expr.kind() == Expr::Kind::Call && !expr.isFieldAccess && expr.name() == "map" &&
             expr.args().size() == 3 && expr.args().front().kind() == Expr::Kind::Name &&
             expr.args().front().name() == "Result" && expr.templateArgs().empty() &&
             !expr.hasBodyArguments && expr.bodyArguments().empty() &&
             !hasNamedArguments(expr.argNames());
    }

    bool SumHelpersContext::isLegacyResultAndThenCall(const Expr &expr) {
      return expr.kind() == Expr::Kind::Call && !expr.isFieldAccess && expr.name() == "and_then" &&
             expr.args().size() == 3 && expr.args().front().kind() == Expr::Kind::Name &&
             expr.args().front().name() == "Result" && expr.templateArgs().empty() &&
             !expr.hasBodyArguments && expr.bodyArguments().empty() &&
             !hasNamedArguments(expr.argNames());
    }

    bool SumHelpersContext::isLegacyResultMap2Call(const Expr &expr) {
      return expr.kind() == Expr::Kind::Call && !expr.isFieldAccess && expr.name() == "map2" &&
             expr.args().size() == 4 && expr.args().front().kind() == Expr::Kind::Name &&
             expr.args().front().name() == "Result" && expr.templateArgs().empty() &&
             !expr.hasBodyArguments && expr.bodyArguments().empty() &&
             !hasNamedArguments(expr.argNames());
    }

    std::string SumHelpersContext::sumPayloadTypeText(const SumVariant &variant) {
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
    const Definition *SumHelpersContext::declaredStdlibResultSumReturn(const Definition &def) {
      for (const auto &transform : def.transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        const Definition *returnSumDef = resolveSumDefinitionForTypeText(
            trimTemplateTypeText(transform.templateArgs.front()), def.namespacePrefix);
        if (returnSumDef != nullptr && isStdlibResultSumDefinition(*returnSumDef)) {
          return returnSumDef;
        }
        return nullptr;
      }
      return nullptr;
    }

    static bool resolveVectorPayloadStructPath(const std::string &typeText, std::string &pathOut);

    void SumHelpersContext::applyStdlibResultSumInfoToLocal(const Definition &sumDef, LocalInfo &info) {
      if (!isStdlibResultSumDefinition(sumDef)) {
        return;
      }
      const SumVariant *okVariant = findSumVariantByName(sumDef, "ok");
      const SumVariant *errorVariant = findSumVariantByName(sumDef, "error");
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

    bool SumHelpersContext::resolveSumPayloadStorageInfo(const Definition &sumDef,
            const SumVariant &variant,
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

    bool SumHelpersContext::resolvePublishedSumPayloadStorageInfo(const Definition &sumDef,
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

    const Definition * SumHelpersContext::resolveSumDefinitionByPath(const std::string &path) {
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

    const Definition * SumHelpersContext::resolveSumDefinitionForTypeText(const std::string &typeText, const std::string &namespacePrefix) {
      std::string normalized = trimTemplateTypeText(typeText);
      std::string base;
      std::string argList;
      if (splitTemplateTypeName(normalized, base, argList)) {
        normalized = trimTemplateTypeText(base);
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
      Expr syntheticTypeExpr;
      syntheticTypeExpr.setKind(Expr::Kind::Call);
      syntheticTypeExpr.setName(normalized);
      syntheticTypeExpr.setNamespacePrefix(namespacePrefix);
      addCandidate(resolveExprPath(syntheticTypeExpr));

      std::sort(candidatePaths.begin(), candidatePaths.end());
      candidatePaths.erase(std::unique(candidatePaths.begin(), candidatePaths.end()), candidatePaths.end());
      for (const std::string &candidate : candidatePaths) {
        if (const Definition *sumDef = resolveSumDefinitionByPath(candidate)) {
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

    const Definition * SumHelpersContext::resolveSumDefinitionForLocalInfo(const LocalInfo &info) {
      return resolveSumDefinitionForTypeText(info.structTypeName, function.name);
    }

    std::string SumHelpersContext::unsupportedSumPayloadError(const Definition &sumDef, const SumVariant &variant) {
      return "native backend does not support sum payload type: " +
             sumDef.fullPath + "/" + variant.name + " (" + sumPayloadTypeText(variant) + ")";
    }

    bool SumHelpersContext::resolveSemanticProductSumVariantMetadata(const Definition &sumDef,
            const SumVariant &variant,
            std::string_view operationLabel,
            const SemanticProgramSumVariantMetadata *&publishedVariantOut) {
      publishedVariantOut = nullptr;
      const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
      if (!semanticTargets.hasSemanticProduct || semanticTargets.semanticProgram == nullptr) {
        return true;
      }
      const SemanticProgramSumVariantMetadata *publishedVariant =
          findSemanticProductSumVariantMetadata(semanticTargets, sumDef.fullPath, variant.name);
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

    bool SumHelpersContext::resolveSemanticProductSumVariantTag(const Definition &sumDef,
            const SumVariant &variant,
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

    bool SumHelpersContext::resolveSemanticProductSumPayloadStorageInfo(const Definition &sumDef,
            const SumVariant &variant,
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

    bool SumHelpersContext::loweredSumSlotCount(const Definition &sumDef, int32_t &totalSlotsOut) {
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

    const SumVariant * SumHelpersContext::defaultUnitVariant(const Definition &sumDef) {
      if (sumDef.sumVariants.empty() || sumDef.sumVariants.front().hasPayload) {
        return nullptr;
      }
      return &sumDef.sumVariants.front();
    }

    const SumVariant * SumHelpersContext::unitVariantForNameExpr(const Definition &sumDef, const Expr &expr) {
      if (expr.kind() != Expr::Kind::Name) {
        return nullptr;
      }
      const SumVariant *variant = findSumVariantByName(sumDef, expr.name());
      return variant != nullptr && !variant->hasPayload ? variant : nullptr;
    }

    const SumVariant * SumHelpersContext::unitVariantForConstructorArg(const Definition &sumDef, const Expr &arg) {
      if (const SumVariant *variant = unitVariantForNameExpr(sumDef, arg)) {
        return variant;
      }
      if (arg.kind() != Expr::Kind::Call || arg.name() != "block" || !arg.hasBodyArguments ||
          !arg.args().empty() || arg.bodyArguments().size() != 1) {
        return nullptr;
      }
      return unitVariantForNameExpr(sumDef, arg.bodyArguments().front());
    }

    const SumVariant * SumHelpersContext::payloadVariantForConstructorArg(const Definition &sumDef, const Expr &arg) {
      const SumVariant *matchedVariant = nullptr;
      for (const auto &transform : arg.transforms()) {
        if (!transform.arguments.empty()) {
          continue;
        }
        const SumVariant *variant = findSumVariantByName(sumDef, transform.name);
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

    const SumVariant * SumHelpersContext::firstUnsupportedSumPayloadVariant(const Definition &sumDef) {
      for (const auto &variant : sumDef.sumVariants) {
        LoweredSumPayloadStorageInfo payloadInfo;
        if (!resolveSumPayloadStorageInfo(sumDef, variant, payloadInfo)) {
          return &variant;
        }
      }
      return nullptr;
    }

    bool SumHelpersContext::selectExplicitSumVariantForConstructor(const Expr &initializer,
            const Definition &targetSum,
            LoweredSumVariantSelection &selectionOut) {
      selectionOut = {};
      if (initializer.kind() != Expr::Kind::Call || initializer.isMethodCall ||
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
      const Definition *constructorSum =
          resolveSumDefinitionForTypeText(initializer.name(), initializer.namespacePrefix());
      if ((constructorSum == nullptr || constructorSum->fullPath != targetSum.fullPath) &&
          !constructorNameMatchesTargetSum()) {
        return false;
      }
      const std::vector<Expr> *constructorArgs = &initializer.args();
      const std::vector<std::optional<std::string>> *constructorArgNames = &initializer.argNames();
      std::vector<Expr> normalizedArgs;
      std::vector<std::optional<std::string>> normalizedArgNames;
      if (initializer.args().size() == 1 && initializer.argNames().size() == 1 &&
          !initializer.argNames().front().has_value() &&
          initializer.args().front().kind() == Expr::Kind::Call &&
          initializer.args().front().name() == "block" &&
          initializer.args().front().hasBodyArguments &&
          initializer.args().front().bodyArguments().empty() &&
          initializer.args().front().args().empty()) {
        constructorArgs = &normalizedArgs;
        constructorArgNames = &normalizedArgNames;
      }
      const SumVariant *variant = nullptr;
      if (constructorArgs->empty() && constructorArgNames->empty()) {
        variant = defaultUnitVariant(targetSum);
      } else if (constructorArgs->size() == 1 && constructorArgNames->size() == 1 &&
                 !constructorArgNames->front().has_value()) {
        variant = unitVariantForConstructorArg(targetSum, constructorArgs->front());
        if (variant == nullptr) {
          variant = payloadVariantForConstructorArg(targetSum, constructorArgs->front());
        }
      } else if (constructorArgs->size() == 1 && constructorArgNames->size() == 1 &&
                 constructorArgNames->front().has_value()) {
        variant = findSumVariantByName(targetSum, *constructorArgNames->front());
      }
      if (variant == nullptr) {
        return false;
      }
      LoweredSumPayloadStorageInfo payloadInfo;
      if (!resolveSemanticProductSumPayloadStorageInfo(
              targetSum, *variant, "sum constructor selection", payloadInfo)) {
        return false;
      }
      selectionOut.sumDef = &targetSum;
      selectionOut.variant = variant;
      selectionOut.payloadExpr = variant->hasPayload ? &constructorArgs->front() : nullptr;
      selectionOut.payloadKind = payloadInfo.valueKind;
      selectionOut.payloadLifecyclePath = payloadInfo.lifecyclePath;
      selectionOut.payloadStructPath = std::move(payloadInfo.structPath);
      selectionOut.payloadSlotCount = payloadInfo.slotCount;
      selectionOut.payloadIsAggregate = payloadInfo.isAggregate;
      return true;
    }

    bool SumHelpersContext::selectSumVariantForInitializer(const Expr &initializer,
            const Definition &targetSum,
            const LocalMap &valueLocals,
            LoweredSumVariantSelection &selectionOut) {
      if (isStdlibResultSumDefinition(targetSum)) {
        for (const char *variantName : {"ok", "error"}) {
          if (!isStdlibResultVariantHelperCall(initializer, variantName)) {
            continue;
          }
          const SumVariant *variant = findSumVariantByName(targetSum, variantName);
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
          selectionOut.sumDef = &targetSum;
          selectionOut.variant = variant;
          selectionOut.payloadExpr =
              variant->hasPayload ? &initializer.args()[payloadIndex] : nullptr;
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
        const SumVariant *variant = findSumVariantByName(targetSum, "ok");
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
        selectionOut.sumDef = &targetSum;
        selectionOut.variant = variant;
        selectionOut.payloadExpr = variant->hasPayload ? &initializer.args()[1] : nullptr;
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
      if (const SumVariant *variant = unitVariantForNameExpr(targetSum, initializer)) {
        selectionOut.sumDef = &targetSum;
        selectionOut.variant = variant;
        return true;
      }
      if (initializer.kind() == Expr::Kind::Call && initializer.name() == "block" &&
          initializer.hasBodyArguments && initializer.bodyArguments().empty() &&
          initializer.args().empty()) {
        if (const SumVariant *variant = defaultUnitVariant(targetSum)) {
          selectionOut.sumDef = &targetSum;
          selectionOut.variant = variant;
          return true;
        }
      }
      const SumVariant *matchedVariant = nullptr;
      LoweredSumPayloadStorageInfo matchedPayloadInfo;
      auto resolveSemanticProductInitializerPayloadShape =
          [&](LocalInfo::ValueKind &initializerKindOut,
              std::string &initializerStructPathOut) -> std::optional<bool> {
        initializerKindOut = LocalInfo::ValueKind::Unknown;
        initializerStructPathOut.clear();
        const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
        if (!semanticTargets.hasSemanticProduct || initializer.semanticNodeId == 0) {
          return std::nullopt;
        }
        std::vector<std::string> candidateTypeTexts;
        auto addSemanticProductCandidateTypeText =
            [&](const std::string &typeText, auto typeTextId) {
          std::string resolvedTypeText;
          if (semanticTargets.semanticProgram != nullptr &&
              typeTextId != InvalidSymbolId) {
            resolvedTypeText = std::string(semanticProgramResolveCallTargetString(
                *semanticTargets.semanticProgram,
                typeTextId));
          }
          if (resolvedTypeText.empty()) {
            resolvedTypeText = typeText;
          }
          resolvedTypeText = trimTemplateTypeText(resolvedTypeText);
          if (!resolvedTypeText.empty()) {
            candidateTypeTexts.push_back(std::move(resolvedTypeText));
          }
        };
        if (const SemanticProgramBindingFact *bindingFact =
                findSemanticProductBindingFact(semanticTargets, initializer);
            bindingFact != nullptr) {
          addSemanticProductCandidateTypeText(bindingFact->bindingTypeText,
                                              bindingFact->bindingTypeTextId);
        }
        if (const SemanticProgramQueryFact *queryFact =
                findSemanticProductQueryFact(semanticTargets, initializer);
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
          Expr syntheticTypeExpr;
          syntheticTypeExpr.setKind(Expr::Kind::Call);
          syntheticTypeExpr.setName(normalizedTypeText);
          syntheticTypeExpr.setNamespacePrefix(initializer.namespacePrefix());
          if (const Definition *typeDef = resolveDefinitionCall(syntheticTypeExpr);
              typeDef != nullptr && ir_lowerer::isStructDefinition(*typeDef)) {
            initializerStructPathOut = typeDef->fullPath;
            return true;
          }
          if (!targetSum.namespacePrefix.empty() &&
              !normalizedTypeText.empty() && normalizedTypeText.front() != '/') {
            syntheticTypeExpr.setName(normalizedTypeText);
            syntheticTypeExpr.setNamespacePrefix(targetSum.namespacePrefix);
            if (const Definition *typeDef = resolveDefinitionCall(syntheticTypeExpr);
                typeDef != nullptr && ir_lowerer::isStructDefinition(*typeDef)) {
              initializerStructPathOut = typeDef->fullPath;
              return true;
            }
          }
          if (!normalizedTypeText.empty() && normalizedTypeText.front() != '/') {
            syntheticTypeExpr.setName("/" + normalizedTypeText);
            syntheticTypeExpr.mutableNamespacePrefix().clear();
            if (const Definition *typeDef = resolveDefinitionCall(syntheticTypeExpr);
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
        if (initializerStructPath.empty() && initializer.kind() == Expr::Kind::Call) {
          if (const Definition *initCallee = resolveDefinitionCall(initializer);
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
      selectionOut.sumDef = &targetSum;
      selectionOut.variant = matchedVariant;
      selectionOut.payloadExpr = &initializer;
      selectionOut.payloadKind = matchedPayloadInfo.valueKind;
      selectionOut.payloadLifecyclePath = matchedPayloadInfo.lifecyclePath;
      selectionOut.payloadStructPath = std::move(matchedPayloadInfo.structPath);
      selectionOut.payloadSlotCount = matchedPayloadInfo.slotCount;
      selectionOut.payloadIsAggregate = matchedPayloadInfo.isAggregate;
      return true;
    }

    void SumHelpersContext::emitLoweredSumHeader(int32_t baseLocal, int32_t totalSlots) {
      function.instructions.push_back(
          {IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(totalSlots - 1))});
      function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});
    }

    // Decodes the packed Result that emitPackedValue pushes (the error code in the high 32 bits,
    // or the whole value for a status-only Result; zero means ok) into the stdlib Result sum at
    // baseLocal. nullopt, with nothing emitted, when
    // either payload is an aggregate.
    std::optional<bool> SumHelpersContext::emitPackedResultIntoSum(
        const Definition &sumDef, int32_t baseLocal, const std::function<bool()> &emitPackedValue) {
      const SumVariant *okVariant = findSumVariantByName(sumDef, "ok");
      const SumVariant *errorVariant = findSumVariantByName(sumDef, "error");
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
      instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(packedLocal)});
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(packedLocal)});
      if (okVariant->hasPayload) {
        instructions.push_back({IrOpcode::PushI64, 4294967296ull});
        instructions.push_back({IrOpcode::DivI64, 0});
      }
      instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(upperLocal)});
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(upperLocal)});
      instructions.push_back({IrOpcode::PushI64, 0});
      instructions.push_back({IrOpcode::CmpEqI64, 0});
      const size_t jumpToError = instructions.size();
      instructions.push_back({IrOpcode::JumpIfZero, 0});
      instructions.push_back({IrOpcode::PushI32, static_cast<uint64_t>(okTag)});
      instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 1)});
      if (okVariant->hasPayload) {
        instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(packedLocal)});
        instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 2)});
      }
      const size_t jumpToEnd = instructions.size();
      instructions.push_back({IrOpcode::Jump, 0});
      instructions[jumpToError].imm = static_cast<uint64_t>(instructions.size());
      instructions.push_back({IrOpcode::PushI32, static_cast<uint64_t>(errorTag)});
      instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 1)});
      if (errorVariant->hasPayload) {
        if (errorFieldSlot >= 0) {
          instructions.push_back(
              {IrOpcode::PushI32, static_cast<uint64_t>(errorPayload.slotCount - 1)});
          instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 2)});
        }
        instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(upperLocal)});
        const int32_t errorPayloadSlot = baseLocal + 2 + std::max(errorFieldSlot, 0);
        instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(errorPayloadSlot)});
      }
      instructions[jumpToEnd].imm = static_cast<uint64_t>(instructions.size());
      return true;
    }

    bool SumHelpersContext::emitActiveSumPayloadCopyFromSumPtrs(const Definition &sumDef,
                                                                int32_t destSumPtrLocal,
                                                                int32_t sourceSumPtrLocal,
                                                                const LocalMap &valueLocals) {
      const auto findCopyHelper = [&](const std::string &path) -> const Definition * {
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
        const size_t nextVariantJump = function.instructions.size();
        function.instructions.push_back({IrOpcode::JumpIfZero, 0});
        const auto payloadPtr = [&](int32_t sumPtrLocal) {
          const int32_t ptrLocal = allocTempLocal();
          function.instructions.push_back(
              {IrOpcode::LoadLocal, static_cast<uint64_t>(sumPtrLocal)});
          function.instructions.push_back(
              {IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes});
          function.instructions.push_back({IrOpcode::AddI64, 0});
          function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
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
        endJumps.push_back(function.instructions.size());
        function.instructions.push_back({IrOpcode::Jump, 0});
        function.instructions[nextVariantJump].imm =
            static_cast<uint64_t>(function.instructions.size());
      }
      for (size_t jumpIndex : endJumps) {
        function.instructions[jumpIndex].imm = static_cast<uint64_t>(function.instructions.size());
      }
      return true;
    }

    std::optional<bool> SumHelpersContext::emitLegacyResultOkAsSumPointer(
        const Expr &arg, const std::string &targetPath, const LocalMap &valueLocals) {
      if (!isLegacyResultOkCall(arg)) {
        return std::nullopt;
      }
      const Definition *sumDef = resolveSumDefinitionByPath(targetPath);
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
      function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
      return true;
    }

} // namespace primec::ir_lowerer
