#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirBindingTypes.h"
#include "structs/IrLowererLowerSumHelpers.h"

#include <algorithm>

#include "access/IrLowererCountAccessClassifiers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

bool SumHelpersContext::tryEmitLoweredSumConstructorExpr(const HirExprView &expr,
                                                         const LocalMap &valueLocals) {
  HirDefinitionPtr sumDef = resolveSumDefinitionForTypeText(expr.name(), expr.namespacePrefix());
  if (sumDef == nullptr && hasHirPublishedFacts() && expr.semanticNodeId != 0) {
    auto resolveSemanticTypeText = [&](const std::string &typeText,
                                       SymbolId typeTextId) -> HirDefinitionPtr {
      std::string resolvedTypeText;
      if (hasHirPublishedFacts() && typeTextId != InvalidSymbolId) {
        resolvedTypeText = std::string(hirString(typeTextId));
      }
      if (resolvedTypeText.empty()) {
        resolvedTypeText = typeText;
      }
      return resolveSumDefinitionForTypeText(trimTemplateTypeText(resolvedTypeText),
                                             expr.namespacePrefix());
    };
    if (std::string factTypeText; findHirBindingFactTypeText(expr, factTypeText)) {
      sumDef = resolveSemanticTypeText(factTypeText, InvalidSymbolId);
    }
    if (sumDef == nullptr) {
      if (const SemanticProgramQueryFact *queryFact = findHirQueryFact(expr);
          queryFact != nullptr) {
        sumDef = resolveSemanticTypeText(queryFact->bindingTypeText, queryFact->bindingTypeTextId);
        if (sumDef == nullptr) {
          sumDef = resolveSemanticTypeText(queryFact->queryTypeText, queryFact->queryTypeTextId);
        }
      }
    }
  }
  if (sumDef == nullptr) {
    return false;
  }
  int32_t totalSlots = 0;
  if (!loweredSumSlotCount(*sumDef, totalSlots)) {
    if (!error.empty()) {
      return false;
    }
    LoweredSumVariantSelection selection;
    const bool selectedForDiagnostic =
        selectExplicitSumVariantForConstructor(expr, *sumDef, selection);
    if (!selectedForDiagnostic && !error.empty()) {
      return false;
    }
    if (selectedForDiagnostic && selection.variant != nullptr) {
      error = unsupportedSumPayloadError(*sumDef, *selection.variant);
    } else if (const HirSumVariant *unsupportedVariant = firstUnsupportedSumPayloadVariant(*sumDef);
               unsupportedVariant != nullptr) {
      error = unsupportedSumPayloadError(*sumDef, *unsupportedVariant);
    } else {
      error = "native backend does not support sum payload type on " + sumDef->fullPath;
    }
    return false;
  }
  const int32_t baseLocal = nextLocal;
  nextLocal += totalSlots;
  emitLoweredSumHeader(baseLocal, totalSlots);
  if (!emitLoweredSumConstructionIntoLocal(baseLocal, *sumDef, expr, valueLocals)) {
    return false;
  }
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
  return true;
}

std::string SumHelpersContext::describePickTargetName(const HirExprView &targetExpr) {
  if (targetExpr.kind() == HirExprKind::Name && !targetExpr.name().empty()) {
    return function.name + " -> " + targetExpr.name();
  }
  if (!targetExpr.name().empty()) {
    return function.name + " -> " + targetExpr.name();
  }
  return function.name + " -> <expr>";
}

HirDefinitionPtr
SumHelpersContext::resolveSemanticProductPickTargetSumDefinition(const HirExprView &targetExpr,
                                                                 const LocalMap &valueLocals) {
  if (!hasHirPublishedFacts()) {
    return nullptr;
  }

  auto requirePublishedSumMetadata = [&](const HirDefinitionView &sumDef,
                                         const HirExprView &sourceExpr) -> HirDefinitionPtr {
    if (findHirSumTypeMetadata(sumDef.fullPath) == nullptr) {
      error = "missing semantic-product sum metadata for pick target: " +
              describePickTargetName(sourceExpr);
      return nullptr;
    }
    return HirDefinitionPtr(sumDef);
  };

  auto resolveHirTypeText = [&](const std::string &typeText, auto typeTextId) {
    std::string resolvedTypeText;
    if (typeTextId != InvalidSymbolId) {
      resolvedTypeText = std::string(hirString(typeTextId));
    }
    if (resolvedTypeText.empty()) {
      resolvedTypeText = typeText;
    }
    return trimTemplateTypeText(resolvedTypeText);
  };

  if (targetExpr.kind() == HirExprKind::Name) {
    std::string bindingTypeText;
    findHirBindingFactTypeText(targetExpr, bindingTypeText);
    if (bindingTypeText.empty()) {
      if (valueLocals.find(targetExpr.name()) != valueLocals.end()) {
        error = "missing semantic-product pick target binding fact: " +
                describePickTargetName(targetExpr);
      }
      return nullptr;
    }
    HirDefinitionPtr semanticSumDef =
        resolveSumDefinitionForTypeText(bindingTypeText, function.name);
    if (semanticSumDef == nullptr) {
      error = "semantic-product pick target binding type is not a sum: " +
              describePickTargetName(targetExpr);
      return nullptr;
    }
    auto localIt = valueLocals.find(targetExpr.name());
    if (localIt != valueLocals.end()) {
      HirDefinitionPtr localSumDef = resolveSumDefinitionForLocalInfo(localIt->second);
      if (localSumDef != nullptr && localSumDef->fullPath != semanticSumDef->fullPath) {
        error = "stale semantic-product pick target binding type: " +
                describePickTargetName(targetExpr);
        return nullptr;
      }
    }
    return requirePublishedSumMetadata(*semanticSumDef, targetExpr);
  }

  if (targetExpr.kind() == HirExprKind::Call) {
    if (!targetExpr.isMethodCall) {
      if (HirDefinitionPtr constructorSum =
              resolveSumDefinitionForTypeText(targetExpr.name(), targetExpr.namespacePrefix());
          constructorSum != nullptr) {
        return requirePublishedSumMetadata(*constructorSum, targetExpr);
      }
    }
    if (targetExpr.semanticNodeId != 0) {
      const SemanticProgramQueryFact *queryFact = findHirQueryFact(targetExpr);
      if (queryFact == nullptr) {
        error = "missing semantic-product pick target query fact: " +
                describePickTargetName(targetExpr);
        return nullptr;
      }
      std::string queryTypeText =
          resolveHirTypeText(queryFact->bindingTypeText, queryFact->bindingTypeTextId);
      if (queryTypeText.empty()) {
        queryTypeText = resolveHirTypeText(queryFact->queryTypeText, queryFact->queryTypeTextId);
      }
      if (queryTypeText.empty()) {
        error = "incomplete semantic-product pick target query fact: " +
                describePickTargetName(targetExpr);
        return nullptr;
      }
      HirDefinitionPtr querySumDef = resolveSumDefinitionForTypeText(queryTypeText, function.name);
      if (querySumDef == nullptr) {
        error = "semantic-product pick target query type is not a sum: " +
                describePickTargetName(targetExpr);
        return nullptr;
      }
      const std::string queryTargetPath = std::string(hirString(queryFact->resolvedPathId));
      if (!queryTargetPath.empty()) {
        const SemanticProgramReturnFact *returnFact = findHirReturnFactByPath(queryTargetPath);
        const std::string returnTypeText =
            returnFact != nullptr
                ? resolveHirTypeText(returnFact->bindingTypeText, returnFact->bindingTypeTextId)
                : std::string{};
        if (!returnTypeText.empty()) {
          HirDefinitionPtr returnSumDef =
              resolveSumDefinitionForTypeText(returnTypeText, function.name);
          if (returnSumDef != nullptr && returnSumDef->fullPath != querySumDef->fullPath) {
            error = "stale semantic-product pick target query type: " +
                    describePickTargetName(targetExpr);
            return nullptr;
          }
        }
      }
      return requirePublishedSumMetadata(*querySumDef, targetExpr);
    }
  }

  return nullptr;
}

HirDefinitionPtr SumHelpersContext::resolvePickTargetSumDefinition(const HirExprView &targetExpr,
                                                                   const LocalMap &valueLocals) {
  if (HirDefinitionPtr semanticSumDef =
          resolveSemanticProductPickTargetSumDefinition(targetExpr, valueLocals);
      semanticSumDef != nullptr || !error.empty()) {
    return semanticSumDef;
  }
  if (targetExpr.kind() == HirExprKind::Name) {
    auto localIt = valueLocals.find(targetExpr.name());
    if (localIt != valueLocals.end()) {
      return resolveSumDefinitionForLocalInfo(localIt->second);
    }
  }
  if (targetExpr.kind() == HirExprKind::Call && !targetExpr.isMethodCall) {
    return resolveSumDefinitionForTypeText(targetExpr.name(), targetExpr.namespacePrefix());
  }
  return nullptr;
}

    void SumHelpersContext::emitLoadSumSlotIndirect(int32_t sumPtrLocal, int32_t slotOffset) {
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sumPtrLocal));
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::PushI64, static_cast<uint64_t>(slotOffset) * IrSlotBytes);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::LoadIndirect, 0);
    }

    void SumHelpersContext::emitSumTagComparison(int32_t sumPtrLocal, int32_t tagValue) {
      emitLoadSumSlotIndirect(sumPtrLocal, 1);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(tagValue)));
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CmpEqI32, 0);
    }

    HirDefinitionPtr SumHelpersContext::findSumPayloadMoveHelper(const std::string &structPath) {
      auto moveIt = defMap.find(structPath + "/Move");
      if (moveIt != defMap.end()) {
        return moveIt->second;
      }
      moveIt = defMap.find(structPath + "/Copy");
      if (moveIt != defMap.end()) {
        return moveIt->second;
      }
      return nullptr;
    }

    HirDefinitionPtr SumHelpersContext::findSumPayloadDestroyHelper(const std::string &structPath) {
      auto destroyIt = defMap.find(structPath + "/DestroyStack");
      if (destroyIt != defMap.end()) {
        return destroyIt->second;
      }
      destroyIt = defMap.find(structPath + "/Destroy");
      if (destroyIt != defMap.end()) {
        return destroyIt->second;
      }
      return nullptr;
    }

    // Whether some variant's payload has destroy helpers to run when the sum is destroyed.
    bool SumHelpersContext::sumPayloadsNeedDestroy(const HirDefinitionView &sumDef) {
      for (const auto &variant : sumDef.sumVariants) {
        LoweredSumPayloadStorageInfo payloadInfo;
        if (resolveSumPayloadStorageInfo(sumDef, variant, payloadInfo) && payloadInfo.isAggregate &&
            ir_lowerer::structNeedsDestroyHelpers(
                payloadInfo.lifecyclePath,
                [&](const std::string &path) {
                  return ir_lowerer::findStackDestroyHelper(defMap, path);
                },
                resolveStructSlotLayout)) {
          return true;
        }
      }
      error.clear();
      return false;
    }

    bool SumHelpersContext::emitActiveSumPayloadDestroyFromSumPtr(const HirDefinitionView &sumDef,
                                                                  int32_t sourceSumPtrLocal,
                                                                  const LocalMap &valueLocals) {
      std::vector<size_t> endJumps;
      for (const auto &variant : sumDef.sumVariants) {
        LoweredSumPayloadStorageInfo payloadInfo;
        if (!resolveSemanticProductSumPayloadStorageInfo(
                sumDef, variant, "sum payload destroy", payloadInfo)) {
          if (error.empty()) {
            error = unsupportedSumPayloadError(sumDef, variant);
          }
          return false;
        }
        if (!payloadInfo.isAggregate) {
          continue;
        }
        // The active payload runs its destroy helpers, its fields' included.
        const auto findDestroyHelper = [&](const std::string &path) {
          return ir_lowerer::findStackDestroyHelper(defMap, path);
        };
        if (!ir_lowerer::structNeedsDestroyHelpers(
                payloadInfo.lifecyclePath, findDestroyHelper, resolveStructSlotLayout)) {
          continue;
        }
        int32_t tagValue = 0;
        if (!resolveSemanticProductSumVariantTag(
                sumDef, variant, "sum payload destroy", tagValue)) {
          return false;
        }
        emitSumTagComparison(sourceSumPtrLocal, tagValue);
        const size_t nextVariantJump =
            IrLowererFunctionEmitter(function.instructions).currentPosition();
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
        const int32_t payloadPtrLocal = allocTempLocal();
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sourceSumPtrLocal));
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes);
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(payloadPtrLocal));
        if (!ir_lowerer::emitStructDestroyHelpersFromPtr(payloadPtrLocal,
                                                         payloadInfo.lifecyclePath,
                                                         findDestroyHelper,
                                                         resolveStructSlotLayout,
                                                         allocTempLocal,
                                                         function.instructions,
                                                         valueLocals,
                                                         emitInlineDefinitionCall,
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

    bool SumHelpersContext::emitActiveSumPayloadMoveFromSumPtr(int32_t destBaseLocal,
                                                               const HirDefinitionView &sumDef,
                                                               int32_t sourceSumPtrLocal,
                                                               const LocalMap &valueLocals) {
      std::vector<size_t> endJumps;
      for (const auto &variant : sumDef.sumVariants) {
        LoweredSumPayloadStorageInfo payloadInfo;
        if (!resolveSemanticProductSumPayloadStorageInfo(
                sumDef, variant, "sum payload move", payloadInfo)) {
          if (error.empty()) {
            error = unsupportedSumPayloadError(sumDef, variant);
          }
          return false;
        }
        int32_t tagValue = 0;
        if (!resolveSemanticProductSumVariantTag(
                sumDef, variant, "sum payload move", tagValue)) {
          return false;
        }
        emitSumTagComparison(sourceSumPtrLocal, tagValue);
        const size_t nextVariantJump =
            IrLowererFunctionEmitter(function.instructions).currentPosition();
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
        if (!variant.hasPayload) {
          endJumps.push_back(IrLowererFunctionEmitter(function.instructions).currentPosition());
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Jump, 0);
          patchJumpToHere(function, nextVariantJump);
          continue;
        }
        if (payloadInfo.isAggregate) {
          const int32_t destPtrLocal = allocTempLocal();
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(destBaseLocal + 2));
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
          const int32_t srcPtrLocal = allocTempLocal();
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sourceSumPtrLocal));
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes);
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
          if (HirDefinitionPtr moveHelper = findSumPayloadMoveHelper(payloadInfo.structPath)) {
            if (!ir_lowerer::emitMoveHelperFromPtrs(
                    destPtrLocal,
                    srcPtrLocal,
                    payloadInfo.structPath,
                    moveHelper,
                    valueLocals,
                    [&](const HirExprView &callExpr,
                        const HirDefinitionView &callee,
                        const LocalMap &callLocals,
                        bool requireValue) {
                      return emitInlineDefinitionCall(callExpr, callee, callLocals, requireValue);
                    },
                    error)) {
              return false;
            }
          } else if (!emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, payloadInfo.slotCount)) {
            return false;
          }
        } else {
          emitLoadSumSlotIndirect(sourceSumPtrLocal, 2);
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destBaseLocal + 2));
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

    bool SumHelpersContext::tryEmitLoweredSumMoveIntoLocal(int32_t baseLocal,
                                                           const HirDefinitionView &sumDef,
                                                           const HirExprView &initializer,
                                                           const LocalMap &valueLocals,
                                                           bool &emittedOut) {
      emittedOut = false;
      if (initializer.kind() != HirExprKind::Call || initializer.isMethodCall ||
          initializer.isFieldAccess || !isSimpleCallName(initializer, "move") ||
          initializer.args().size() != 1 ||
          initializer.args().front().kind() != HirExprKind::Name ||
          hasNamedArguments(initializer.argNames()) || !initializer.templateArgs().empty() ||
          initializer.hasBodyArguments || !initializer.bodyArguments().empty()) {
        return true;
      }
      auto sourceIt = valueLocals.find(initializer.args().front().name());
      if (sourceIt == valueLocals.end()) {
        error =
            "native backend sum move requires a local source: " + initializer.args().front().name();
        return false;
      }
      HirDefinitionPtr sourceSumDef = resolveSumDefinitionForLocalInfo(sourceIt->second);
      if (sourceSumDef == nullptr || sourceSumDef->fullPath != sumDef.fullPath) {
        error = "native backend sum move source type mismatch on " + sumDef.fullPath;
        return false;
      }
      const int32_t sourceSumPtrLocal = allocTempLocal();
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sourceIt->second.index));
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(sourceSumPtrLocal));
      emitLoadSumSlotIndirect(sourceSumPtrLocal, 1);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 1));
      if (!emitActiveSumPayloadMoveFromSumPtr(baseLocal, sumDef, sourceSumPtrLocal, valueLocals)) {
        return false;
      }
      emittedOut = true;
      return true;
    }

    bool SumHelpersContext::isMutableLocalExpr(const HirExprView &candidate,
                                               const LocalMap &localsIn) {
      if (candidate.kind() != HirExprKind::Name) {
        return false;
      }
      auto it = localsIn.find(candidate.name());
      return it != localsIn.end() && it->second.isMutable;
    }

    bool SumHelpersContext::makePickPayloadLocalInfo(const HirDefinitionView &sumDef,
                                                     const HirSumVariant &variant,
                                                     LocalInfo &payloadInfoOut) {
      LoweredSumPayloadStorageInfo payloadStorage;
      if (!resolveSemanticProductSumPayloadStorageInfo(
              sumDef, variant, "pick payload local", payloadStorage)) {
        if (error.empty()) {
          error = unsupportedSumPayloadError(sumDef, variant);
        }
        return false;
      }
      payloadInfoOut = {};
      if (payloadStorage.isPointerLike) {
        payloadInfoOut.kind = LocalInfo::Kind::Pointer;
        payloadInfoOut.valueKind = valueKindFromTypeName(payloadStorage.pointerElementTypeText);
        std::string pointerElementStructPath;
        if (payloadInfoOut.valueKind == LocalInfo::ValueKind::Unknown &&
            resolveStructTypeName(payloadStorage.pointerElementTypeText,
                                  sumDef.namespacePrefix,
                                  pointerElementStructPath)) {
          payloadInfoOut.structTypeName = std::move(pointerElementStructPath);
        }
        return true;
      }
      // A `vector<T>` payload binds as a vector local the sum keeps owning, so the arm reads, copies
      // and returns it like any named vector (docs/spec/value-lifecycle.md).
      if (std::string elementStructPath; ir_lowerer::isNestedBuiltinVectorElementPath(
              payloadStorage.lifecyclePath, &elementStructPath)) {
        const std::string &vectorPath = payloadStorage.lifecyclePath;
        const size_t elementStart = vectorPath.find('<') + 1;
        payloadInfoOut.kind = LocalInfo::Kind::Vector;
        payloadInfoOut.valueKind = elementStructPath.empty()
                                       ? valueKindFromTypeName(vectorPath.substr(
                                             elementStart, vectorPath.size() - elementStart - 1))
                                       : LocalInfo::ValueKind::Unknown;
        payloadInfoOut.structTypeName = elementStructPath;
        if (StructSlotLayout elementLayout;
            !elementStructPath.empty() &&
            resolveStructSlotLayout(elementStructPath, elementLayout)) {
          payloadInfoOut.vectorStructElementSlotCount = elementLayout.totalSlots;
        }
        return true;
      }
      payloadInfoOut.kind = LocalInfo::Kind::Value;
      payloadInfoOut.valueKind =
          payloadStorage.isAggregate ? LocalInfo::ValueKind::Int64 : payloadStorage.valueKind;
      payloadInfoOut.structTypeName = payloadStorage.structPath;
      payloadInfoOut.structSlotCount = payloadStorage.slotCount;
      return true;
    }

    bool SumHelpersContext::bindPickPayload(const HirDefinitionView &sumDef,
                                            const HirSumVariant &variant,
                                            const HirExprView &binderExpr,
                                            int32_t sumPtrLocal,
                                            LocalMap &branchLocals,
                                            bool isMutable,
                                            int32_t ownerDropFlagLocal) {
      LocalInfo payloadInfo;
      if (!makePickPayloadLocalInfo(sumDef, variant, payloadInfo)) {
        return false;
      }
      payloadInfo.isMutable = isMutable;
      // The payload is what the sum owns in this arm, so the binding shares the sum's drop flag: moving the
      // payload out (`move(line)`, `return(line)`, the arm's value) leaves nothing for the sum to destroy.
      const bool vectorPayload = payloadInfo.kind == LocalInfo::Kind::Vector;
      if (!payloadInfo.structTypeName.empty() && !vectorPayload) {
        payloadInfo.dropFlagLocal = ownerDropFlagLocal;
      }
      payloadInfo.index = nextLocal++;
      if (!payloadInfo.structTypeName.empty() || vectorPayload) {
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sumPtrLocal));
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes);
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
      } else {
        emitLoadSumSlotIndirect(sumPtrLocal, 2);
      }
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(payloadInfo.index));
      branchLocals.emplace(binderExpr.name(), payloadInfo);
      return true;
    }

    // Whether the subject of a `pick` is a value nobody else owns: a constructor, or a call (a method call
    // included) of a definition that returns a value rather than a reference or pointer. A name, a field, an
    // element and anything unresolved is a place that keeps owning its value.
    bool SumHelpersContext::isOwnedTemporaryPickSubject(const HirExprView &subject,
                                                        const LocalMap &valueLocals) {
      if (!returnEmitStage.isTemporaryStructCopySource(subject, valueLocals) ||
          isSimpleCallName(subject, "move") || isSimpleCallName(subject, "borrow")) {
        return false;
      }
      if (subject.isBraceConstructor) {
        return true;
      }
      const auto &resolveMethodCallDefinition =
          setupStage.inferenceSetupBootstrap.resolveMethodCallDefinition;
      HirDefinitionPtr callee = nullptr;
      if (subject.isMethodCall) {
        callee = resolveMethodCallDefinition ? resolveMethodCallDefinition(subject, valueLocals)
                                             : nullptr;
      } else if (resolveDefinitionCall) {
        callee = resolveDefinitionCall(subject);
      }
      if (callee == nullptr) {
        return false;
      }
      for (const auto &transform : callee->transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        std::string base;
        std::string argText;
        if (splitTemplateTypeName(
                trimTemplateTypeText(transform.templateArgs.front()), base, argText)) {
          const std::string normalizedBase = trimTemplateTypeText(base);
          return normalizedBase != "Reference" && normalizedBase != "Pointer";
        }
      }
      return true;
    }

    // The drop flag of the sum local a `pick` reads, or -1 when the subject is not an owning local.
    int32_t SumHelpersContext::pickSubjectDropFlagLocal(const HirExprView &subject,
                                                        const LocalMap &valueLocals) {
      if (subject.kind() != HirExprKind::Name) {
        return -1;
      }
      const auto it = valueLocals.find(subject.name());
      return it == valueLocals.end() ? -1 : it->second.dropFlagLocal;
    }

    // A `pick` on a temporary owns it: the sum at `sumPtrLocal` gets a drop flag and a scope of its own, so its
    // active payload is destroyed when the `pick` ends or a `return` in an arm leaves the function, unless the arm
    // moved the payload out (docs/spec/value-lifecycle.md). Returns whether a scope was opened.
    bool SumHelpersContext::beginOwnedPickSubjectScope(const HirExprView &subject,
                                                       const HirDefinitionView &sumDef,
                                                       int32_t sumPtrLocal,
                                                       const LocalMap &valueLocals,
                                                       int32_t &dropFlagLocalOut) {
      dropFlagLocalOut = pickSubjectDropFlagLocal(subject, valueLocals);
      if (setupStage.fileScopeStack.empty() || !isOwnedTemporaryPickSubject(subject, valueLocals) ||
          !sumPayloadsNeedDestroy(sumDef)) {
        return false;
      }
      returnEmitStage.pushFileScope();
      dropFlagLocalOut = allocTempLocal();
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 1);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(dropFlagLocalOut));
      LowerSetupStageState::DropEntry entry{sumPtrLocal, dropFlagLocalOut, sumDef.fullPath};
      entry.sumDef = HirDefinitionPtr(sumDef);
      setupStage.dropEntries.push_back(std::move(entry));
      setupStage.fileScopeStack.back().push_back(
          -static_cast<int32_t>(setupStage.dropEntries.size()));
      return true;
    }

    void SumHelpersContext::endOwnedPickSubjectScope() {
      returnEmitStage.emitFileScopeCleanup(setupStage.fileScopeStack.back());
      returnEmitStage.popFileScope();
    }

    bool SumHelpersContext::isPickCall(const HirExprView &candidate) {
      return candidate.kind() == HirExprKind::Call && !candidate.isBinding &&
             !candidate.isMethodCall && !candidate.isFieldAccess &&
             (isSimpleCallName(candidate, "pick") ||
              (candidate.name() == "pick" &&
               (candidate.namespacePrefix().empty() || candidate.namespacePrefix() == "/Maybe"))) &&
             candidate.templateArgs().empty() && !hasNamedArguments(candidate.argNames());
    }

    bool SumHelpersContext::isPickArmEnvelopeBase(const HirExprView &candidate) {
      return candidate.kind() == HirExprKind::Call && !candidate.isBinding &&
             !candidate.isMethodCall && !candidate.isFieldAccess && candidate.hasBodyArguments &&
             !candidate.name().empty() && candidate.templateArgs().empty() &&
             !hasNamedArguments(candidate.argNames());
    }

    bool SumHelpersContext::isPayloadPickArmEnvelope(const HirExprView &candidate) {
      return isPickArmEnvelopeBase(candidate) && candidate.args().size() == 1 &&
             candidate.args().front().kind() == HirExprKind::Name;
    }

    bool SumHelpersContext::isUnitCallPickArmEnvelope(const HirExprView &candidate) {
      return isPickArmEnvelopeBase(candidate) && candidate.args().empty();
    }

    bool SumHelpersContext::isUnitBindingPickArmEnvelope(const HirExprView &candidate) {
      return candidate.kind() == HirExprKind::Call && candidate.isBinding &&
             !candidate.isMethodCall && !candidate.isFieldAccess && !candidate.name().empty() &&
             candidate.transforms().empty() && candidate.templateArgs().empty() &&
             !candidate.hasBodyArguments && candidate.bodyArguments().empty() &&
             candidate.args().size() == 1 && candidate.argNames().size() == 1 &&
             !candidate.argNames().front().has_value();
    }

    bool SumHelpersContext::isSupportedPickArmEnvelope(const HirExprView &candidate) {
      return isPayloadPickArmEnvelope(candidate) ||
             isUnitCallPickArmEnvelope(candidate) ||
             isUnitBindingPickArmEnvelope(candidate);
    }

    std::vector<HirExprPtr> SumHelpersContext::pickArmBodyExprs(const HirExprView &arm) {
      std::vector<HirExprPtr> out;
      if (isPayloadPickArmEnvelope(arm) || isUnitCallPickArmEnvelope(arm)) {
        out.reserve(arm.bodyArguments().size());
        for (const HirExprView bodyExpr : arm.bodyArguments()) {
          out.push_back(HirExprPtr(bodyExpr));
        }
        return out;
      }
      if (!isUnitBindingPickArmEnvelope(arm)) {
        return out;
      }
      const HirExprView initializer = arm.args().front();
      if (initializer.kind() == HirExprKind::Call && initializer.name() == "block" &&
          initializer.hasBodyArguments && initializer.args().empty()) {
        out.reserve(initializer.bodyArguments().size());
        for (const HirExprView bodyExpr : initializer.bodyArguments()) {
          out.push_back(HirExprPtr(bodyExpr));
        }
        return out;
      }
      out.push_back(HirExprPtr(initializer));
      return out;
    }

    HirExprPtr SumHelpersContext::findPickArmValueExpr(const HirExprView &arm) {
      HirExprPtr valueExpr = nullptr;
      bool sawReturn = false;
      for (HirExprPtr bodyExprPtr : pickArmBodyExprs(arm)) {
        const HirExprView bodyExpr = *bodyExprPtr;
        if (bodyExpr.isBinding) {
          continue;
        }
        if (isReturnCall(bodyExpr)) {
          if (bodyExpr.args().size() != 1) {
            return nullptr;
          }
          valueExpr = HirExprPtr(bodyExpr.args().front());
          sawReturn = true;
          continue;
        }
        if (!sawReturn) {
          valueExpr = HirExprPtr(bodyExpr);
        }
      }
      return valueExpr;
    }

    const HirSumVariant *SumHelpersContext::resolvePickArmVariant(const HirDefinitionView &sumDef,
                                                                  const HirExprView &arm) {
      const HirSumVariant *variant = findSumVariantByName(sumDef, arm.name());
      if (variant == nullptr) {
        error = "native backend unknown pick variant on " + sumDef.fullPath + ": " + arm.name();
        return nullptr;
      }
      return variant;
    }

    bool SumHelpersContext::emitPickArmPrefixStatements(const HirExprView &arm,
                                                        HirExprPtr valueExpr,
                                                        LocalMap &branchLocals) {
      for (HirExprPtr bodyExprPtr : pickArmBodyExprs(arm)) {
        const HirExprView bodyExpr = *bodyExprPtr;
        if (isReturnCall(bodyExpr) && bodyExpr.args().size() == 1 &&
            valueExpr == HirExprPtr(bodyExpr.args().front())) {
          return true;
        }
        if (HirExprPtr(bodyExpr) == valueExpr) {
          return true;
        }
        if (!emitStatement(bodyExpr, branchLocals)) {
          return false;
        }
      }
      return true;
    }

    std::optional<bool> SumHelpersContext::resolveSemanticProductPickAggregateResultStructPath(
        const HirExprView &valueExpr,
        const HirDefinitionView &sumDef,
        const HirSumVariant &variant,
        std::string &structPathOut,
        std::string &vectorLifecyclePathOut) {
      structPathOut.clear();
      vectorLifecyclePathOut.clear();
      if (!hasHirPublishedFacts() || valueExpr.semanticNodeId == 0) {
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
      if (std::string factTypeText; findHirBindingFactTypeText(valueExpr, factTypeText)) {
        addSemanticProductCandidateTypeText(factTypeText, InvalidSymbolId);
      }
      if (const SemanticProgramQueryFact *queryFact = findHirQueryFact(valueExpr);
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
        if (valueKindOrPointerLikeFromTypeName(normalizedTypeText) != LocalInfo::ValueKind::Unknown) {
          return true;
        }
        // A `vector<T>` result is its five-slot record, copied and destroyed by the builtin vector helpers.
        if (std::string vectorPath;
            ir_lowerer::resolveVectorPayloadRecordPath(normalizedTypeText, structPathOut) &&
            ir_lowerer::resolveBuiltinVectorElementStructPath(
                normalizedTypeText, sumDef.namespacePrefix, resolveStructTypeName, vectorPath) &&
            ir_lowerer::isNestedBuiltinVectorElementPath(vectorPath)) {
          vectorLifecyclePathOut = std::move(vectorPath);
          return true;
        }
        structPathOut.clear();

        auto tryResolveStruct = [&](const std::string &namespacePrefix) {
          std::string candidateStructPath;
          if (resolveStructTypeName(normalizedTypeText,
                                    namespacePrefix,
                                    candidateStructPath)) {
            structPathOut = std::move(candidateStructPath);
            return true;
          }
          return false;
        };
        if (tryResolveStruct(valueExpr.namespacePrefix()) || tryResolveStruct(function.name) ||
            tryResolveStruct(sumDef.namespacePrefix)) {
          return true;
        }
        return false;
      };

      for (const std::string &typeText : candidateTypeTexts) {
        if (resolveTypeText(typeText)) {
          return true;
        }
      }
      error = "stale semantic-product pick aggregate result metadata: " +
              sumDef.fullPath + "/" + variant.name;
      return false;
    }

    bool SumHelpersContext::inferPickAggregateResult(const HirExprView &expr,
                                                     const HirDefinitionView &sumDef,
                                                     const LocalMap &valueLocals,
                                                     std::string &structPathOut,
                                                     StructSlotLayout &layoutOut,
                                                     std::string &vectorLifecyclePathOut) {
      structPathOut.clear();
      vectorLifecyclePathOut.clear();
      bool sawAggregateResult = false;
      for (const HirExprView arm : expr.bodyArguments()) {
        const bool payloadArm = isPayloadPickArmEnvelope(arm);
        if (!isSupportedPickArmEnvelope(arm)) {
          error = "native backend requires pick arms as variant blocks";
          return false;
        }
        const HirSumVariant *variant = resolvePickArmVariant(sumDef, arm);
        if (variant == nullptr) {
          return false;
        }
        if (variant->hasPayload != payloadArm) {
          error = variant->hasPayload
                      ? "native backend requires payload pick arm for " +
                            sumDef.fullPath + "/" + variant->name
                      : "native backend unit pick arm cannot bind payload: " +
                            sumDef.fullPath + "/" + variant->name;
          return false;
        }
        int32_t tagValue = 0;
        if (!resolveSemanticProductSumVariantTag(sumDef, *variant, "pick arm", tagValue)) {
          return false;
        }
        LocalMap branchLocals = valueLocals;
        if (payloadArm) {
          LocalInfo payloadInfo;
          if (!makePickPayloadLocalInfo(sumDef, *variant, payloadInfo)) {
            return false;
          }
          branchLocals.emplace(arm.args().front().name(), payloadInfo);
        }
        HirExprPtr valueExpr = findPickArmValueExpr(arm);
        if (valueExpr == nullptr) {
          error = "native backend requires pick arms to produce a value";
          return false;
        }
        std::string branchStructPath;
        std::string branchVectorLifecyclePath;
        const std::optional<bool> resolvedBySemanticProduct =
            resolveSemanticProductPickAggregateResultStructPath(
                *valueExpr, sumDef, *variant, branchStructPath, branchVectorLifecyclePath);
        if (!branchVectorLifecyclePath.empty()) {
          vectorLifecyclePathOut = branchVectorLifecyclePath;
        }
        if (resolvedBySemanticProduct.has_value() && !*resolvedBySemanticProduct) {
          return false;
        }
        if (!resolvedBySemanticProduct.has_value()) {
          branchStructPath = inferStructExprPath(*valueExpr, branchLocals);
        }
        if (branchStructPath.empty()) {
          structPathOut.clear();
          vectorLifecyclePathOut.clear();
          return true;
        }
        if (!sawAggregateResult) {
          structPathOut = branchStructPath;
          sawAggregateResult = true;
          continue;
        }
        if (branchStructPath != structPathOut) {
          error = "native backend requires pick aggregate arms to produce the same struct type";
          return false;
        }
      }
      if (!sawAggregateResult) {
        structPathOut.clear();
        vectorLifecyclePathOut.clear();
        return true;
      }
      if (!resolveStructSlotLayout(structPathOut, layoutOut)) {
        error = "native backend could not resolve pick aggregate result layout: " + structPathOut;
        return false;
      }
      return true;
    }

    LoweredSumPickEmitResult SumHelpersContext::tryEmitPickExpr(const HirExprView &expr,
                                                                const LocalMap &valueLocals) {
      if (!isPickCall(expr)) {
        return LoweredSumPickEmitResult::NotMatched;
      }
      if (!expr.hasBodyArguments && expr.bodyArguments().empty()) {
        return LoweredSumPickEmitResult::NotMatched;
      }
      if (expr.args().size() != 1 || expr.bodyArguments().empty()) {
        error = "native backend requires pick(value) with variant arms";
        return LoweredSumPickEmitResult::Error;
      }
      HirDefinitionPtr sumDef = resolvePickTargetSumDefinition(expr.args().front(), valueLocals);
      if (sumDef == nullptr) {
        if (error.empty()) {
          error = "native backend pick target requires sum value";
        }
        return LoweredSumPickEmitResult::Error;
      }
      const int32_t sumPtrLocal = allocTempLocal();
      if (!emitExpr(expr.args().front(), valueLocals)) {
        return LoweredSumPickEmitResult::Error;
      }
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(sumPtrLocal));
      int32_t subjectDropFlagLocal = -1;
      const bool ownsSubject = beginOwnedPickSubjectScope(
          expr.args().front(), *sumDef, sumPtrLocal, valueLocals, subjectDropFlagLocal);
      std::string aggregateResultStructPath;
      StructSlotLayout aggregateResultLayout;
      std::string vectorResultLifecyclePath;
      if (!inferPickAggregateResult(expr,
                                    *sumDef,
                                    valueLocals,
                                    aggregateResultStructPath,
                                    aggregateResultLayout,
                                    vectorResultLifecyclePath)) {
        return LoweredSumPickEmitResult::Error;
      }
      const bool emitsAggregateResult = !aggregateResultStructPath.empty();
      int32_t resultBaseLocal = -1;
      int32_t resultLocal = allocTempLocal();
      if (emitsAggregateResult) {
        resultBaseLocal = nextLocal;
        nextLocal += aggregateResultLayout.totalSlots;
        IrLowererFunctionEmitter(function.instructions)
            .emit(
                IrOpcode::PushI32,
                static_cast<uint64_t>(static_cast<int32_t>(aggregateResultLayout.totalSlots - 1)));
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultBaseLocal));
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(resultBaseLocal));
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
      }
      std::vector<size_t> endJumps;
      for (const HirExprView arm : expr.bodyArguments()) {
        const bool payloadArm = isPayloadPickArmEnvelope(arm);
        if (!isSupportedPickArmEnvelope(arm)) {
          error = "native backend requires pick arms as variant blocks";
          return LoweredSumPickEmitResult::Error;
        }
        const HirSumVariant *variant = resolvePickArmVariant(*sumDef, arm);
        if (variant == nullptr) {
          return LoweredSumPickEmitResult::Error;
        }
        if (variant->hasPayload != payloadArm) {
          error = variant->hasPayload
                      ? "native backend requires payload pick arm for " +
                            sumDef->fullPath + "/" + variant->name
                      : "native backend unit pick arm cannot bind payload: " +
                            sumDef->fullPath + "/" + variant->name;
          return LoweredSumPickEmitResult::Error;
        }
        int32_t tagValue = 0;
        if (!resolveSemanticProductSumVariantTag(*sumDef, *variant, "pick arm", tagValue)) {
          return LoweredSumPickEmitResult::Error;
        }
        emitSumTagComparison(sumPtrLocal, tagValue);
        const size_t nextArmJump =
            IrLowererFunctionEmitter(function.instructions).currentPosition();
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
        LocalMap branchLocals = valueLocals;
        // An arm is a scope of its own, so no later exit reads the drop flag of an arm that never ran.
        const bool armHasScope = !setupStage.fileScopeStack.empty();
        if (armHasScope) {
          returnEmitStage.pushFileScope();
        }
        if (payloadArm && !bindPickPayload(*sumDef,
                                           *variant,
                                           arm.args().front(),
                                           sumPtrLocal,
                                           branchLocals,
                                           isMutableLocalExpr(expr.args().front(), valueLocals),
                                           subjectDropFlagLocal)) {
          return LoweredSumPickEmitResult::Error;
        }
        HirExprPtr valueExpr = findPickArmValueExpr(arm);
        if (valueExpr == nullptr) {
          error = "native backend requires pick arms to produce a value";
          return LoweredSumPickEmitResult::Error;
        }
        if (!emitPickArmPrefixStatements(arm, valueExpr, branchLocals) ||
            !emitExpr(*valueExpr, branchLocals)) {
          return LoweredSumPickEmitResult::Error;
        }
        if (emitsAggregateResult) {
          const int32_t srcPtrLocal = allocTempLocal();
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
          if (!emitStructCopyFromPtrs(resultLocal, srcPtrLocal, aggregateResultLayout.totalSlots)) {
            return LoweredSumPickEmitResult::Error;
          }
          // The result owns its value. A fresh value is taken over as it is, and so is a local that ends with
          // the arm: one the arm declared, or the payload binding of a subject the `pick` owns, whose sum then
          // has nothing left to destroy. Any other place (a local of the enclosing scope, the payload of a sum
          // somebody else owns, a field, an element) keeps its value and is copied
          // (docs/spec/value-lifecycle.md).
          int32_t releasedDropFlagLocal = -1;
          if (valueExpr->kind() == HirExprKind::Name) {
            const bool isPayloadBinding =
                payloadArm && valueExpr->name() == arm.args().front().name();
            if (isPayloadBinding) {
              releasedDropFlagLocal = ownsSubject ? subjectDropFlagLocal : -1;
            } else if (valueLocals.find(valueExpr->name()) == valueLocals.end()) {
              if (const auto localIt = branchLocals.find(valueExpr->name());
                  localIt != branchLocals.end()) {
                releasedDropFlagLocal = localIt->second.dropFlagLocal;
              }
            }
          }
          const bool freshValue =
              vectorResultLifecyclePath.empty()
                  ? returnEmitStage.isTemporaryStructCopySource(*valueExpr, branchLocals)
                  : ir_lowerer::isFreshBuiltinVectorExpr(
                        *valueExpr,
                        ir_lowerer::makeCallOrMethodResolver(
                            resolveDefinitionCall,
                            setupStage.inferenceSetupBootstrap.resolveMethodCallDefinition,
                            valueLocals),
                        &setupStage.inferredVectorResults);
          if (releasedDropFlagLocal >= 0) {
            IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
            IrLowererFunctionEmitter(function.instructions)
                .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(releasedDropFlagLocal));
          } else if (!freshValue) {
            bool ranCopyHelper = false;
            if (!ir_lowerer::emitStructCopyHelpersFromPtrs(
                    resultLocal,
                    srcPtrLocal,
                    vectorResultLifecyclePath.empty() ? aggregateResultStructPath
                                                      : vectorResultLifecyclePath,
                    [&](const std::string &path) -> HirDefinitionPtr {
                      auto copyIt = defMap.find(path + "/Copy");
                      return copyIt == defMap.end() ? nullptr : copyIt->second;
                    },
                    resolveStructSlotLayout,
                    allocTempLocal,
                    function.instructions,
                    branchLocals,
                    emitInlineDefinitionCall,
                    ranCopyHelper,
                    error)) {
              return LoweredSumPickEmitResult::Error;
            }
          } else if (vectorResultLifecyclePath.empty()) {
            ir_lowerer::emitDisarmTemporaryStructAfterCopy(
                [&](IrOpcode op, uint64_t imm) {
                  IrLowererFunctionEmitter(function.instructions).emit(op, imm);
                },
                srcPtrLocal,
                aggregateResultStructPath);
          }
        } else {
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
        }
        // The arm's value is computed (a scalar) or copied into the result block, and the local it ends with
        // is released above, so what the arm still owns is destroyed here, before the jump to the end.
        if (armHasScope) {
          returnEmitStage.emitFileScopeCleanup(setupStage.fileScopeStack.back());
          returnEmitStage.popFileScope();
        }
        endJumps.push_back(IrLowererFunctionEmitter(function.instructions).currentPosition());
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Jump, 0);
        patchJumpToHere(function, nextArmJump);
      }
      for (size_t jumpIndex : endJumps) {
        patchJumpToHere(function, jumpIndex);
      }
      if (ownsSubject) {
        endOwnedPickSubjectScope();
      }
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
      return LoweredSumPickEmitResult::Emitted;
    }

    void SumHelpersContext::emitKeepSumBlockInFrame(const std::string &structPath) {
      if (resolveSumDefinitionByPath(structPath) == nullptr) {
        return;
      }
      // A frame is as large as its highest local that an instruction names, and a sum built from a unit variant never
      // names its payload slots; a copy of the whole block reads them, so a local after the block is written.
      const int32_t frameEndLocal = nextLocal++;
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(frameEndLocal));
    }

} // namespace primec::ir_lowerer
