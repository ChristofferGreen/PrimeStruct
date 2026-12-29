#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "flow/IrLowererTryResultEmitter.h"

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineCallContextHelpers.h"
#include "inline/IrLowererLowerInlineCallCleanupStep.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "inline/IrLowererInlineStructArgHelpers.h"
#include "flow/IrLowererOnErrorHelpers.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "statements/IrLowererReturnShapes.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "collections/IrLowererVectorRecordLayoutHelpers.h"
#include "structs/IrLowererStructInitializerCallee.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/Diagnostics.h"
#include "primec/support/SourceLocationMapper.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <limits>

namespace primec::ir_lowerer {

namespace {

class TryResultEmitterImpl : public TryContext {
public:
  TryResultEmitterImpl(const TryContext &context, const ResultExprInfo &resultInfoIn)
      : TryContext(context), resultInfo(resultInfoIn) {
  }

  int32_t resultLocal = -1;

  // A `Result<vector<T>, E>` sum stores its ok payload as the specialized vector record.
  auto payloadIsVectorRecordOfResultValue(const LoweredSumPayloadStorageInfo &payload) {
    if (resultInfo.valueCollectionKind != LocalInfo::Kind::Vector ||
        resultInfo.valueMapKeyKind != LocalInfo::ValueKind::Unknown ||
        resultInfo.valueIsFileHandle || !resultInfo.valueStructType.empty() ||
        !payload.isAggregate) {
      return false;
    }
    const std::string elementType = typeNameForValueKind(resultInfo.valueKind);
    return !elementType.empty() &&
           payload.structPath == specializedCollectionVectorRecordPathForElementType(elementType);
  }
  // Whether the try operand's ok value is stored as this sum payload; a `File<Mode>` handle is an i64.
  auto resultValueMatchesSumPayload(const LoweredSumPayloadStorageInfo &payload) {
    if (payloadIsVectorRecordOfResultValue(payload)) {
      return true;
    }
    if (resultInfo.valueCollectionKind != LocalInfo::Kind::Value ||
        resultInfo.valueMapKeyKind != LocalInfo::ValueKind::Unknown) {
      return false;
    }
    if (resultInfo.valueIsFileHandle) {
      return !payload.isAggregate && payload.valueKind == LocalInfo::ValueKind::Int64;
    }
    if (payload.isAggregate) {
      return !resultInfo.valueStructType.empty() &&
             payload.structPath == resultInfo.valueStructType;
    }
    return resultInfo.valueStructType.empty() && payload.valueKind == resultInfo.valueKind;
  }
  bool stdlibResultSumMatchesTryInfo(const HirDefinitionView &candidateDef) {
    if (!sumHelpers.isStdlibResultSumDefinition(candidateDef)) {
      return false;
    }
    const HirSumVariant *candidateOk = sumHelpers.findSumVariantByName(candidateDef, "ok");
    const HirSumVariant *candidateError = sumHelpers.findSumVariantByName(candidateDef, "error");
    if (candidateOk == nullptr || candidateError == nullptr || !candidateError->hasPayload ||
        candidateOk->hasPayload != resultInfo.hasValue) {
      return false;
    }
    LoweredSumPayloadStorageInfo candidateOkPayload;
    LoweredSumPayloadStorageInfo candidateErrorPayload;
    if (candidateOk->hasPayload &&
        !sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
            candidateDef, *candidateOk, "try candidate ok payload", candidateOkPayload)) {
      return false;
    }
    if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
            candidateDef, *candidateError, "try candidate error payload", candidateErrorPayload)) {
      return false;
    }
    auto payloadMatchesValue = [&](const LoweredSumPayloadStorageInfo &payload) {
      return resultValueMatchesSumPayload(payload);
    };
    auto payloadMatchesError = [&](const LoweredSumPayloadStorageInfo &payload) {
      std::string errorStructPath;
      if (resolveStructTypeName(resultInfo.errorType, expr.namespacePrefix(), errorStructPath)) {
        return payload.isAggregate && payload.structPath == errorStructPath;
      }
      const LocalInfo::ValueKind errorKind = valueKindFromTypeName(resultInfo.errorType);
      return errorKind != LocalInfo::ValueKind::Unknown && !payload.isAggregate &&
             payload.valueKind == errorKind;
    };
    return (!resultInfo.hasValue || payloadMatchesValue(candidateOkPayload)) &&
           payloadMatchesError(candidateErrorPayload);
  }
  bool hasSingleStdlibResultSumForTryInfo() {
    std::vector<HirDefinitionPtr> candidates;
    for (const auto &entry : defMap) {
      HirDefinitionPtr candidateDef = entry.second;
      if (candidateDef == nullptr || !stdlibResultSumMatchesTryInfo(*candidateDef)) {
        if (!error.empty()) {
          return false;
        }
        continue;
      }
      candidates.push_back(candidateDef);
    }
    std::sort(
        candidates.begin(), candidates.end(), [](HirDefinitionPtr left, HirDefinitionPtr right) {
          return left->fullPath < right->fullPath;
        });
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    return candidates.size() == 1;
  }
  bool tryEmitDereferencedStdlibResultPointerOperand() {
    const HirExprView operandExpr = expr.args().front();
    if (!(operandExpr.kind() == HirExprKind::Call && isSimpleCallName(operandExpr, "dereference") &&
          operandExpr.args().size() == 1 &&
          operandExpr.args().front().kind() == HirExprKind::Name)) {
      return false;
    }
    auto localIt = localsIn.find(operandExpr.args().front().name());
    if (localIt == localsIn.end() ||
        (localIt->second.kind != LocalInfo::Kind::Reference &&
         localIt->second.kind != LocalInfo::Kind::Pointer) ||
        !localIt->second.isResult || localIt->second.resultHasValue != resultInfo.hasValue ||
        trimTemplateTypeText(localIt->second.resultErrorType) !=
            trimTemplateTypeText(resultInfo.errorType) ||
        !hasSingleStdlibResultSumForTryInfo()) {
      return false;
    }
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index));
    return true;
  }
  bool emitOnErrorHandlerCall(int32_t errorLocal) {
    const OnErrorHandler &handler = *currentOnError;
    auto defIt = defMap.find(handler.handlerPath);
    if (defIt == defMap.end()) {
      error = "unknown on_error handler: " + handler.handlerPath;
      return false;
    }
    std::string errorName = "__on_error_err_" + std::to_string(onErrorTempCounter++);
    LocalInfo errorInfo;
    errorInfo.index = errorLocal;
    errorInfo.isMutable = false;
    errorInfo.kind = LocalInfo::Kind::Value;
    errorInfo.valueKind = LocalInfo::ValueKind::Int32;
    LocalMap handlerLocals = localsIn;
    handlerLocals.emplace(errorName, errorInfo);

    HirBuiltExpr errorExpr;
    errorExpr.setKind(HirExprKind::Name);
    errorExpr.setName(errorName);
    errorExpr.setNamespacePrefix(expr.namespacePrefix());

    HirBuiltExpr handlerErrorExpr = errorExpr;
    std::string errorStructPath;
    if (resolveStructTypeName(handler.errorType, expr.namespacePrefix(), errorStructPath)) {
      StructSlotLayoutInfo layout;
      if (!resolveStructSlotLayout(errorStructPath, layout)) {
        return false;
      }
      if (layout.fields.size() != 1 || layout.fields.front().slotOffset < 0 ||
          !layout.fields.front().structPath.empty() ||
          layout.fields.front().valueKind != LocalInfo::ValueKind::Int32) {
        error = "on_error requires int-backed error type";
        return false;
      }
      HirBuiltExpr ctorExpr;
      ctorExpr.setKind(HirExprKind::Call);
      ctorExpr.setName(errorStructPath);
      ctorExpr.setNamespacePrefix(expr.namespacePrefix());
      ctorExpr.isMethodCall = false;
      ctorExpr.isBinding = false;
      ctorExpr.isBraceConstructor = true;
      ctorExpr.mutableArgs().push_back(errorExpr);
      ctorExpr.mutableArgNames().push_back(std::nullopt);
      handlerErrorExpr = std::move(ctorExpr);
    }

    HirBuiltExpr callExpr;
    callExpr.setKind(HirExprKind::Call);
    callExpr.setName(handler.handlerPath);
    callExpr.setNamespacePrefix(expr.namespacePrefix());
    callExpr.isMethodCall = false;
    callExpr.isBinding = false;
    callExpr.mutableArgs().reserve(handler.boundArgs.size() + 1);
    callExpr.mutableArgs().push_back(handlerErrorExpr);
    for (const auto &argExpr : handler.boundArgs) {
      callExpr.mutableArgs().push_back(argExpr);
    }
    ReturnInfo handlerReturn;
    if (!getReturnInfo(defIt->second->fullPath, handlerReturn)) {
      return false;
    }
    if (!emitInlineDefinitionCall(callExpr, *defIt->second, handlerLocals, false)) {
      return false;
    }
    ir_lowerer::dropInlinedStatementResult(function.instructions, handlerReturn.returnsVoid);
    return true;
  }

  bool emitOnErrorReturn(int32_t errorLocal) {
    if (!emitOnErrorHandlerCall(errorLocal)) {
      return false;
    }
    const bool returnHasValue = currentReturnResult.has_value() && currentReturnResult->hasValue;
    if (activeInlineContext) {
      InlineContext &context = *activeInlineContext;
      if (context.returnLocal < 0) {
        error = "native backend missing inline return local";
        return false;
      }
      emitNestedScopeCleanupForInlineExit(context);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal));
      if (returnHasValue) {
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI64, 4294967296ull);
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::MulI64, 0);
      }
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(context.returnLocal));
      ir_lowerer::emitInlineExitOperandStackPop(function,
                                                setupStage.outModule,
                                                &setupStage.placeholderCallPopsByInstruction,
                                                context.returnJumps,
                                                context.bodyStartInstructionIndex);
      size_t jumpIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Jump, 0);
      context.returnJumps.push_back(jumpIndex);
      return true;
    }
    emitFileScopeCleanupAll();
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal));
    if (returnHasValue) {
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI64, 4294967296ull);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::MulI64, 0);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::ReturnI64, 0);
    } else {
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::ReturnI32, 0);
    }
    return true;
  }

  bool emitOperand() {
    const bool emittedDereferencedStdlibResultPointerOperand =
        tryEmitDereferencedStdlibResultPointerOperand();
    if (!emittedDereferencedStdlibResultPointerOperand) {
      if (!error.empty()) {
        return false;
      }
      if (!emitExpr(expr.args().front(), localsIn)) {
        return false;
      }
    }
    resultLocal = allocTempLocal();
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
    return true;
  }

  bool resultValueMatchesPayload(const LoweredSumPayloadStorageInfo &payload) {
    return resultValueMatchesSumPayload(payload);
  }

  bool resultErrorMatchesPayload(const LoweredSumPayloadStorageInfo &payload) {
    std::string errorStructPath;
    if (resolveStructTypeName(resultInfo.errorType, expr.namespacePrefix(), errorStructPath)) {
      return payload.isAggregate && payload.structPath == errorStructPath;
    }
    const LocalInfo::ValueKind errorKind = valueKindFromTypeName(resultInfo.errorType);
    return errorKind != LocalInfo::ValueKind::Unknown && !payload.isAggregate &&
           payload.valueKind == errorKind;
  }

  bool stdlibResultSumMatchesResultInfo(const HirDefinitionView &candidateDef) {
    if (!sumHelpers.isStdlibResultSumDefinition(candidateDef)) {
      return false;
    }
    const HirSumVariant *candidateOk = sumHelpers.findSumVariantByName(candidateDef, "ok");
    const HirSumVariant *candidateError = sumHelpers.findSumVariantByName(candidateDef, "error");
    if (candidateOk == nullptr || candidateError == nullptr || !candidateError->hasPayload) {
      return false;
    }
    if (resultInfo.hasValue != candidateOk->hasPayload) {
      return false;
    }
    LoweredSumPayloadStorageInfo candidateOkPayload;
    LoweredSumPayloadStorageInfo candidateErrorPayload;
    if (candidateOk->hasPayload &&
        !sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
            candidateDef, *candidateOk, "try operand candidate ok payload", candidateOkPayload)) {
      return false;
    }
    if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
            candidateDef,
            *candidateError,
            "try operand candidate error payload",
            candidateErrorPayload)) {
      return false;
    }
    return (!resultInfo.hasValue || resultValueMatchesPayload(candidateOkPayload)) &&
           resultErrorMatchesPayload(candidateErrorPayload);
  }

  HirDefinitionPtr resolveStdlibResultSumDefinitionForOperand(const HirExprView &operandExpr) {
    auto returnInfoUsesPackedScalarResult = [&](const ReturnInfo &returnInfo) {
      if (!returnInfo.isResult || returnInfo.returnsArray) {
        return false;
      }
      const bool valueUsesPackedScalar =
          !returnInfo.resultHasValue ||
          (returnInfo.resultValueCollectionKind == LocalInfo::Kind::Value &&
           returnInfo.resultValueStructType.empty() &&
           returnInfo.resultValueKind != LocalInfo::ValueKind::Unknown);
      const bool errorUsesPackedScalar =
          valueKindFromTypeName(returnInfo.resultErrorType) != LocalInfo::ValueKind::Unknown;
      return valueUsesPackedScalar && errorUsesPackedScalar;
    };
    // A builtin `File` open or handle method yields a packed Result even when `Result` is the stdlib sum.
    if (ir_lowerer::isBuiltinFilePackedResultCall(operandExpr, localsIn)) {
      return nullptr;
    }
    if (operandExpr.kind() == HirExprKind::Name) {
      auto operandIt = localsIn.find(operandExpr.name());
      if (operandIt != localsIn.end()) {
        HirDefinitionPtr localSumDef =
            sumHelpers.resolveSumDefinitionForLocalInfo(operandIt->second);
        if (localSumDef != nullptr && stdlibResultSumMatchesResultInfo(*localSumDef)) {
          return localSumDef;
        }
        if (!error.empty()) {
          return nullptr;
        }
      }
      return nullptr;
    }

    if (operandExpr.kind() == HirExprKind::Call) {
      if (HirDefinitionPtr calleeDef = resolveDefinitionCall(operandExpr); calleeDef != nullptr) {
        // A definition declared to return the stdlib Result sum returns its storage.
        if (HirDefinitionPtr returnSumDef = sumHelpers.declaredStdlibResultSumReturn(*calleeDef);
            returnSumDef != nullptr && stdlibResultSumMatchesResultInfo(*returnSumDef)) {
          return returnSumDef;
        }
        if (!error.empty()) {
          return nullptr;
        }
        ReturnInfo operandReturnInfo;
        if (getReturnInfo(calleeDef->fullPath, operandReturnInfo) &&
            returnInfoUsesPackedScalarResult(operandReturnInfo)) {
          return nullptr;
        }
      }
    }

    std::string operandStructPath = inferStructExprPath(operandExpr, localsIn);
    if (!operandStructPath.empty()) {
      HirDefinitionPtr operandSumDef = sumHelpers.resolveSumDefinitionForTypeText(
          operandStructPath, operandExpr.namespacePrefix());
      if (operandSumDef != nullptr && stdlibResultSumMatchesResultInfo(*operandSumDef)) {
        return operandSumDef;
      }
      if (!error.empty()) {
        return nullptr;
      }
    }
    if (operandExpr.kind() != HirExprKind::Call) {
      return nullptr;
    }

    if (HirDefinitionPtr calleeDef = resolveDefinitionCall(operandExpr); calleeDef != nullptr) {
      for (const auto &transform : calleeDef->transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        HirDefinitionPtr returnSumDef = sumHelpers.resolveSumDefinitionForTypeText(
            trimTemplateTypeText(transform.templateArgs.front()), calleeDef->namespacePrefix);
        if (returnSumDef != nullptr && stdlibResultSumMatchesResultInfo(*returnSumDef)) {
          return returnSumDef;
        }
        if (!error.empty()) {
          return nullptr;
        }
      }
    }

    std::vector<HirDefinitionPtr> candidates;
    for (const auto &entry : defMap) {
      HirDefinitionPtr candidateDef = entry.second;
      if (candidateDef == nullptr || !stdlibResultSumMatchesResultInfo(*candidateDef)) {
        if (!error.empty()) {
          return nullptr;
        }
        continue;
      }
      candidates.push_back(candidateDef);
    }
    std::sort(
        candidates.begin(), candidates.end(), [](HirDefinitionPtr left, HirDefinitionPtr right) {
          return left->fullPath < right->fullPath;
        });
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    if (candidates.size() > 1) {
      error = "native backend try found ambiguous stdlib Result sum operand";
      return nullptr;
    }
    return candidates.empty() ? nullptr : candidates.front();
  }

  HirDefinitionPtr resolveCurrentStdlibResultReturnSumDefinition() {
    if (!currentReturnResult.has_value()) {
      return nullptr;
    }
    const std::string &definitionPath =
        activeInlineContext != nullptr ? activeInlineContext->defPath : function.name;
    auto defIt = defMap.find(definitionPath);
    if (defIt == defMap.end() || defIt->second == nullptr) {
      return nullptr;
    }
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      HirDefinitionPtr returnSumDef = sumHelpers.resolveSumDefinitionForTypeText(
          trimTemplateTypeText(transform.templateArgs.front()), defIt->second->namespacePrefix);
      if (returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef)) {
        return returnSumDef;
      }
      break;
    }
    if (hasHirPublishedFacts()) {
      const SemanticProgramReturnFact *returnFact = findHirReturnFactByPath(definitionPath);
      if (returnFact != nullptr) {
        auto resolveSemanticReturnSum = [&](const std::string &typeText,
                                            SymbolId typeTextId) -> HirDefinitionPtr {
          return sumHelpers.resolveSumDefinitionForTypeText(
              resolveHirTypeText(typeText, typeTextId), defIt->second->namespacePrefix);
        };
        if (HirDefinitionPtr returnSumDef =
                resolveSemanticReturnSum(returnFact->structPath, returnFact->structPathId);
            returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef)) {
          return returnSumDef;
        }
        if (HirDefinitionPtr returnSumDef = resolveSemanticReturnSum(returnFact->bindingTypeText,
                                                                     returnFact->bindingTypeTextId);
            returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef)) {
          return returnSumDef;
        }
      }
    }
    return nullptr;
  }

  bool emitLoadIntBackedErrorPayload(int32_t sumPtrLocal) {
    if (!errorPayload.isAggregate) {
      if (errorPayload.valueKind != LocalInfo::ValueKind::Int32) {
        error = "native backend requires int-backed stdlib Result error payloads (try over " +
                sumDef->fullPath + ")";
        return false;
      }
      sumHelpers.emitLoadSumSlotIndirect(sumPtrLocal, 2);
      return true;
    }
    StructSlotLayoutInfo layout;
    if (!resolveStructSlotLayout(errorPayload.structPath, layout)) {
      return false;
    }
    if (layout.fields.size() != 1 || layout.fields.front().slotOffset < 0 ||
        !layout.fields.front().structPath.empty() ||
        layout.fields.front().valueKind != LocalInfo::ValueKind::Int32) {
      error = "native backend requires int-backed stdlib Result error payloads (try over " +
              sumDef->fullPath + ")";
      return false;
    }
    sumHelpers.emitLoadSumSlotIndirect(sumPtrLocal, 2 + layout.fields.front().slotOffset);
    return true;
  }

  bool emitLoadOkPayload(int32_t sumPtrLocal) {
    if (!okVariant->hasPayload) {
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
      return true;
    }
    if (okPayload.isAggregate) {
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sumPtrLocal));
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
      return true;
    }
    sumHelpers.emitLoadSumSlotIndirect(sumPtrLocal, 2);
    return true;
  }

  bool emitCopyTryResultErrorPayload(const HirDefinitionView &sourceSumDef,
                                     const HirSumVariant &sourceErrorVariant,
                                     const HirDefinitionView &targetSumDef,
                                     const HirSumVariant &targetErrorVariant,
                                     int32_t sourceSumPtrLocal,
                                     int32_t targetBaseLocal) {
    LoweredSumPayloadStorageInfo sourcePayload;
    LoweredSumPayloadStorageInfo targetPayload;
    if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
            sourceSumDef, sourceErrorVariant, "try source error payload copy", sourcePayload)) {
      if (error.empty()) {
        error = sumHelpers.unsupportedSumPayloadError(sourceSumDef, sourceErrorVariant);
      }
      return false;
    }
    if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
            targetSumDef, targetErrorVariant, "try target error payload copy", targetPayload)) {
      if (error.empty()) {
        error = sumHelpers.unsupportedSumPayloadError(targetSumDef, targetErrorVariant);
      }
      return false;
    }
    if (sourcePayload.isAggregate != targetPayload.isAggregate ||
        sourcePayload.valueKind != targetPayload.valueKind ||
        sourcePayload.structPath != targetPayload.structPath ||
        sourcePayload.slotCount != targetPayload.slotCount) {
      error = "native backend try requires matching stdlib Result error payload storage";
      return false;
    }
    if (sourcePayload.isAggregate) {
      const int32_t srcPtrLocal = allocTempLocal();
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sourceSumPtrLocal));
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
      const int32_t destPtrLocal = allocTempLocal();
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(targetBaseLocal + 2));
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
      return emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, sourcePayload.slotCount);
    }
    sumHelpers.emitLoadSumSlotIndirect(sourceSumPtrLocal, 2);
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(targetBaseLocal + 2));
    return true;
  }

  bool emitReturnStdlibResultErrorPayload(int32_t sourceSumPtrLocal,
                                          const HirDefinitionView &sourceSumDef,
                                          const HirSumVariant &sourceErrorVariant,
                                          const HirDefinitionView &targetSumDef) {
    const HirSumVariant *targetErrorVariant =
        sumHelpers.findSumVariantByName(targetSumDef, "error");
    if (targetErrorVariant == nullptr || !targetErrorVariant->hasPayload) {
      error = "native backend requires stdlib Result error payload variant";
      return false;
    }
    int32_t totalSlots = 0;
    if (!sumHelpers.loweredSumSlotCount(targetSumDef, totalSlots)) {
      if (!error.empty()) {
        return false;
      }
      error = "native backend does not support sum payload type on " + targetSumDef.fullPath;
      return false;
    }
    const int32_t baseLocal = nextLocal;
    nextLocal += totalSlots;
    const int32_t ptrLocal = nextLocal++;
    sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
    int32_t targetErrorTag = 0;
    if (!sumHelpers.resolveSemanticProductSumVariantTag(
            targetSumDef, *targetErrorVariant, "try target error", targetErrorTag)) {
      return false;
    }
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::PushI32, static_cast<uint64_t>(targetErrorTag));
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 1));
    if (!emitCopyTryResultErrorPayload(sourceSumDef,
                                       sourceErrorVariant,
                                       targetSumDef,
                                       *targetErrorVariant,
                                       sourceSumPtrLocal,
                                       baseLocal)) {
      return false;
    }
    if (activeInlineContext) {
      InlineContext &context = *activeInlineContext;
      if (context.returnLocal < 0) {
        error = "native backend missing inline return local";
        return false;
      }
      emitNestedScopeCleanupForInlineExit(context);
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(context.returnLocal));
      ir_lowerer::emitInlineExitOperandStackPop(function,
                                                setupStage.outModule,
                                                &setupStage.placeholderCallPopsByInstruction,
                                                context.returnJumps,
                                                context.bodyStartInstructionIndex);
      size_t jumpIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Jump, 0);
      context.returnJumps.push_back(jumpIndex);
      return true;
    }
    // A real call returns the error in the block of its caller, as a `return` of a struct does.
    const int32_t callerBlockLocal =
        setupLocalsOrchestration.entryReturnConfig.realCallStructReturnLocal;
    if (callerBlockLocal >= 0) {
      if (!emitStructCopyFromPtrs(callerBlockLocal, ptrLocal, totalSlots)) {
        return false;
      }
      emitFileScopeCleanupAll();
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(callerBlockLocal));
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::ReturnI64, 0);
      return true;
    }
    emitFileScopeCleanupAll();
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::ReturnI64, 0);
    return true;
  }

  bool tryEmitStdlibResultSumTry(bool &emittedOut) {
    emittedOut = false;
    sumDef = resolveStdlibResultSumDefinitionForOperand(expr.args().front());
    if (sumDef == nullptr) {
      return error.empty();
    }
    okVariant = sumHelpers.findSumVariantByName(*sumDef, "ok");
    errorVariant = sumHelpers.findSumVariantByName(*sumDef, "error");
    if (okVariant == nullptr || errorVariant == nullptr ||
        okVariant->hasPayload != resultInfo.hasValue || !errorVariant->hasPayload) {
      error = resultInfo.hasValue
                  ? "native backend requires stdlib Result ok/error payload variants"
                  : "native backend requires status-only stdlib Result unit ok and error payload "
                    "variants";
      return false;
    }
    if (okVariant->hasPayload && !sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
                                     *sumDef, *okVariant, "try source ok payload", okPayload)) {
      if (error.empty()) {
        error = sumHelpers.unsupportedSumPayloadError(*sumDef, *okVariant);
      }
      return false;
    }
    if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
            *sumDef, *errorVariant, "try source error payload", errorPayload)) {
      if (error.empty()) {
        error = sumHelpers.unsupportedSumPayloadError(*sumDef, *errorVariant);
      }
      return false;
    }
    HirDefinitionPtr returnSumDef = resolveCurrentStdlibResultReturnSumDefinition();

    const int32_t sumPtrLocal = resultLocal;
    int32_t sourceOkTag = 0;
    if (!sumHelpers.resolveSemanticProductSumVariantTag(
            *sumDef, *okVariant, "try source ok", sourceOkTag)) {
      return false;
    }
    sumHelpers.emitSumTagComparison(sumPtrLocal, sourceOkTag);
    size_t jumpError = IrLowererFunctionEmitter(function.instructions).currentPosition();
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
    if (!emitLoadOkPayload(sumPtrLocal)) {
      return false;
    }
    size_t jumpEnd = IrLowererFunctionEmitter(function.instructions).currentPosition();
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Jump, 0);
    size_t errorIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
    patchJumpTarget(function, jumpError, static_cast<uint64_t>(static_cast<int32_t>(errorIndex)));
    const int32_t errorLocal = allocTempLocal();
    if (!emitLoadIntBackedErrorPayload(sumPtrLocal)) {
      return false;
    }
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal));
    if (returnSumDef != nullptr) {
      if (!emitOnErrorHandlerCall(errorLocal)) {
        return false;
      }
      if (!emitReturnStdlibResultErrorPayload(sumPtrLocal, *sumDef, *errorVariant, *returnSumDef)) {
        return false;
      }
    } else if (!emitOnErrorReturn(errorLocal)) {
      return false;
    }
    size_t endIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
    patchJumpTarget(function, jumpEnd, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
    emittedOut = true;
    return true;
  }

private:
  const ResultExprInfo &resultInfo;
  HirDefinitionPtr sumDef = nullptr;
  const HirSumVariant *okVariant = nullptr;
  const HirSumVariant *errorVariant = nullptr;
  LoweredSumPayloadStorageInfo okPayload;
  LoweredSumPayloadStorageInfo errorPayload;
};

} // namespace

struct TryResultEmitter::Impl : TryResultEmitterImpl {
  using TryResultEmitterImpl::TryResultEmitterImpl;
};

TryResultEmitter::TryResultEmitter(const TryContext &context, const ResultExprInfo &resultInfo)
    : impl(new Impl(context, resultInfo)) {
}

TryResultEmitter::~TryResultEmitter() {
  delete impl;
}

bool TryResultEmitter::emitOperand() {
  return impl->emitOperand();
}

int32_t TryResultEmitter::resultLocal() const {
  return impl->resultLocal;
}

bool TryResultEmitter::tryEmitStdlibResultSumTry(bool &emitted) {
  return impl->tryEmitStdlibResultSumTry(emitted);
}

bool TryResultEmitter::emitOnErrorReturn(int32_t errorLocal) {
  return impl->emitOnErrorReturn(errorLocal);
}

} // namespace primec::ir_lowerer
