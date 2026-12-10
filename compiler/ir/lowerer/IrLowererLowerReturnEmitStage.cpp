#include "IrLowererLowerReturnEmitStage.h"
#include "IrLowererOwnedArrayField.h"
#include "IrLowererOwnedArrayLocal.h"
#include "IrLowererReturnedArray.h"
#include "IrLowererReturnedArrayHoist.h"
#include "IrLowererStringPushMarks.h"
#include "primec/support/CollectionSpellingClassifier.h"

#include "primec/ir/SoaPathHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/SourceLocationMapper.h"

#include "IrLowererBindingTypeHelpers.h"
#include "IrLowererHelpers.h"
#include "IrLowererBindingTransformHelpers.h"
#include "IrLowererFileWriteHelpers.h"
#include "IrLowererFlowHelpers.h"
#include "IrLowererIndexKindHelpers.h"
#include "IrLowererInlineCallContextHelpers.h"
#include "IrLowererInlineParamHelpers.h"
#include "IrLowererInlineStructArgHelpers.h"
#include "IrLowererBindingCopyInit.h"
#include "IrLowererBindingInit.h"
#include "IrLowererBindingValueInit.h"
#include "IrLowererReturnStatementPrep.h"
#include "IrLowererKeyValueDirectHelper.h"
#include "IrLowererEmitTailCallDispatch.h"
#include "IrLowererEmitTailRules.h"
#include "IrLowererBindingLocalInfo.h"
#include "IrLowererLoopStatements.h"
#include "IrLowererScopeCleanup.h"
#include "IrLowererTaskSpawnBinding.h"
#include "IrLowererNativeTailArrayVectorTarget.h"
#include "IrLowererBindingVectorTail.h"
#include "IrLowererStructInitializerCallee.h"
#include "IrLowererStructAssign.h"
#include "IrLowererDirectDefinitionCall.h"
#include "IrLowererCountAccessCalls.h"
#include "IrLowererCollectionAccessCalls.h"
#include "IrLowererMethodDefinitionCall.h"
#include "IrLowererFieldAccessEmit.h"
#include "IrLowererResultCombinators.h"
#include "IrLowererResultFileCalls.h"
#include "IrLowererEmitExprDispatch.h"
#include "IrLowererEmitHelpers.h"
#include "IrLowererExprStatements.h"
#include "IrLowererStorageAccess.h"
#include "IrLowererPackedResultPayload.h"
#include "IrLowererCallHeadRules.h"
#include "IrLowererNameLiteralEmit.h"
#include "IrLowererSemanticTypeText.h"
#include "IrLowererStatementTemporaryReads.h"
#include "IrLowererOperatorExprRules.h"
#include "IrLowererLowerEmitExprCollectionHelpers.h"
#include "IrLowererLocalDebugNames.h"
#include "IrLowererLowerEmitExprPrintArg.h"
#include "IrLowererLowerEmitExprTailDispatchHelpers.h"
#include "IrLowererLowerEmitExprTryHelpers.h"
#include "IrLowererLowerInlineCallActiveContextStep.h"
#include "IrLowererLowerInlineCalls.h"
#include "IrLowererLowerStatementsExprHelpers.h"
#include "IrLowererLowerSumHelpers.h"
#include "IrLowererLowerInlineCallCleanupStep.h"
#include "IrLowererLowerInlineCallContextSetupStep.h"
#include "IrLowererLowerInlineCallGpuLocalsStep.h"
#include "IrLowererLowerInlineCallReturnValueStep.h"
#include "IrLowererLowerInlineCallStatementStep.h"
#include "IrLowererLowerStatementsCallsStep.h"
#include "IrLowererOnErrorHelpers.h"
#include "IrLowererRequirementContractHelpers.h"
#include "IrLowererOperatorArithmeticHelpers.h"
#include "IrLowererOperatorArcHyperbolicHelpers.h"
#include "IrLowererOperatorClampMinMaxTrigHelpers.h"
#include "IrLowererOperatorComparisonHelpers.h"
#include "IrLowererOperatorConversionsAndCallsHelpers.h"
#include "IrLowererOperatorPowAbsSignHelpers.h"
#include "IrLowererOperatorSaturateRoundingRootsHelpers.h"
#include "IrLowererReferenceCallAddress.h"
#include "IrLowererReturnInferenceHelpers.h"
#include "IrLowererSemanticProductTargetAdapters.h"
#include "IrLowererSetupMathHelpers.h"
#include "IrLowererSetupTypeCollectionHelpers.h"
#include "IrLowererStatementBindingHelpers.h"
#include "IrLowererStatementCallHelpers.h"
#include "IrLowererStructFieldBindingHelpers.h"
#include "IrLowererStructLayoutHelpers.h"
#include "IrLowererStructReturnPathHelpers.h"
#include "IrLowererStructTypeHelpers.h"
#include "IrLowererStringLiteralHelpers.h"
#include "IrLowererTemplateTypeParseHelpers.h"
#include "IrLowererTaskSpawn.h"
#include "IrLowererReturnShapes.h"
#include "IrLowererUninitializedTypeHelpers.h"
#include "IrLowererVectorRecordLayoutHelpers.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <limits>
#include <string_view>
#include <utility>

namespace primec::ir_lowerer {

bool runLowerReturnEmitStage(const LowerReturnEmitStageInput &input,
                             LowerReturnEmitStageState &stateOut,
                             std::string &errorOut) {
  if (input.setupStage == nullptr || input.onErrorByDef == nullptr) {
    errorOut = "native backend missing return-emit stage input";
    return false;
  }

  stateOut = LowerReturnEmitStageState{};
  std::string &error = errorOut;

  LowerSetupStageState &setupStage = *input.setupStage;
  auto &defMap = setupStage.defMap;
  auto &structNames = setupStage.structNames;
  IrFunction &function = setupStage.function;
  bool &sawReturn = setupStage.sawReturn;
  int32_t &nextLocal = setupStage.nextLocal;
  auto &instructionSourceRangesByFunction = setupStage.instructionSourceRangesByFunction;
  auto &fileScopeStack = setupStage.fileScopeStack;
  auto &currentReturnResult = setupStage.currentReturnResult;
  auto &setupLocalsOrchestration = setupStage.setupLocalsOrchestration;

  const auto &runtimeErrorAndStringLiteralSetup =
      setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup;
  const auto &stringLiteralHelpers = runtimeErrorAndStringLiteralSetup.stringLiteralHelpers;
  auto &internString = stringLiteralHelpers.internString;
  auto &resolveStringTableTarget = stringLiteralHelpers.resolveStringTableTarget;

  const auto &runtimeErrorEmitters = runtimeErrorAndStringLiteralSetup.runtimeErrorEmitters;
  auto &emitArrayIndexOutOfBounds = runtimeErrorEmitters.emitArrayIndexOutOfBounds;
  auto &emitPointerIndexOutOfBounds = runtimeErrorEmitters.emitPointerIndexOutOfBounds;
  auto &emitStringIndexOutOfBounds = runtimeErrorEmitters.emitStringIndexOutOfBounds;
  auto &emitMapKeyNotFound = runtimeErrorEmitters.emitMapKeyNotFound;
  auto &emitVectorCapacityExceeded = runtimeErrorEmitters.emitVectorCapacityExceeded;
  auto &emitVectorPopOnEmpty = runtimeErrorEmitters.emitVectorPopOnEmpty;
  auto &emitVectorIndexOutOfBounds = runtimeErrorEmitters.emitVectorIndexOutOfBounds;
  auto &emitVectorReserveNegative = runtimeErrorEmitters.emitVectorReserveNegative;
  auto &emitVectorReserveExceeded = runtimeErrorEmitters.emitVectorReserveExceeded;
  auto &emitLoopCountNegative = runtimeErrorEmitters.emitLoopCountNegative;
  auto &emitPowNegativeExponent = runtimeErrorEmitters.emitPowNegativeExponent;

  const auto &entryReturnConfig = setupLocalsOrchestration.entryReturnConfig;
  const bool &returnsVoid = entryReturnConfig.returnsVoid;
  const int32_t &realCallStructReturnLocal = entryReturnConfig.realCallStructReturnLocal;

  const auto &entryCountAccessSetup = setupLocalsOrchestration.entryCountAccessSetup;
  const bool &hasEntryArgs = entryCountAccessSetup.hasEntryArgs;
  const std::string &entryArgsName = entryCountAccessSetup.entryArgsName;
  const auto &countAccessClassifiers = entryCountAccessSetup.classifiers;
  auto &isEntryArgsName = countAccessClassifiers.isEntryArgsName;
  auto &isArrayCountCall = countAccessClassifiers.isArrayCountCall;
  auto &isVectorCapacityCall = countAccessClassifiers.isVectorCapacityCall;
  auto &isStringCountCall = countAccessClassifiers.isStringCountCall;

  const auto &entryCallOnErrorSetup = setupLocalsOrchestration.entryCallOnErrorSetup;
  const auto &callResolutionAdapters = entryCallOnErrorSetup.callResolutionAdapters;
  const SemanticProgram *const &semanticProgram = callResolutionAdapters.semanticProgram;
  auto &resolveExprPath = callResolutionAdapters.resolveExprPath;

  const auto &setupMathResolvers = setupLocalsOrchestration.setupMathResolvers;
  stateOut.getMathBuiltinName = setupMathResolvers.getMathBuiltinName;
  stateOut.getMathConstantName = setupMathResolvers.getMathConstantName;

  const auto &bindingTypeAdapters = setupLocalsOrchestration.bindingTypeAdapters;
  auto &isBindingMutable = bindingTypeAdapters.isBindingMutable;
  auto &setReferenceArrayInfo = bindingTypeAdapters.setReferenceArrayInfo;
  auto &bindingKind = bindingTypeAdapters.bindingKind;
  auto &hasExplicitBindingTypeTransform = stateOut.hasExplicitBindingTypeTransform;
  hasExplicitBindingTypeTransform = bindingTypeAdapters.hasExplicitBindingTypeTransform;
  if (!hasExplicitBindingTypeTransform) {
    hasExplicitBindingTypeTransform = [](const Expr &expr) {
      return ir_lowerer::hasExplicitBindingTypeTransform(expr);
    };
  }
  auto &isStringBinding = bindingTypeAdapters.isStringBinding;
  auto &isFileErrorBinding = bindingTypeAdapters.isFileErrorBinding;
  auto &bindingValueKind = bindingTypeAdapters.bindingValueKind;

  const auto &setupTypeAndStructTypeAdapters = setupLocalsOrchestration.setupTypeAndStructTypeAdapters;
  auto &valueKindFromTypeName = setupTypeAndStructTypeAdapters.valueKindFromTypeName;
  const auto &structTypeResolutionAdapters = setupTypeAndStructTypeAdapters.structTypeResolutionAdapters;
  auto &resolveStructTypeName = structTypeResolutionAdapters.resolveStructTypeName;

  using StructSlotFieldInfo = ir_lowerer::StructSlotFieldInfo;
  const auto &structArrayInfoAdapters = setupLocalsOrchestration.structArrayInfoAdapters;
  auto &applyStructArrayInfo = structArrayInfoAdapters.applyStructArrayInfo;

  using StructSlotLayout = ir_lowerer::StructSlotLayoutInfo;
  const auto &structSlotResolutionAdapters = setupLocalsOrchestration.structSlotResolutionAdapters;
  auto &resolveStructSlotLayout = structSlotResolutionAdapters.resolveStructSlotLayout;
  auto &resolveStructFieldSlot = structSlotResolutionAdapters.resolveStructFieldSlot;

  const auto &uninitializedResolutionAdapters = setupLocalsOrchestration.uninitializedResolutionAdapters;
  auto &resolveUninitializedTypeInfo = uninitializedResolutionAdapters.resolveUninitializedTypeInfo;
  auto &resolveUninitializedStorage = uninitializedResolutionAdapters.resolveUninitializedStorage;
  auto &inferStructExprPath = uninitializedResolutionAdapters.inferStructExprPath;

  auto &applyStructValueInfo = setupLocalsOrchestration.applyStructValueInfo;
  stateOut.hasMathImport = setupStage.hasMathImport;
  auto &combineNumericKinds = setupTypeAndStructTypeAdapters.combineNumericKinds;
  auto &stringTable = setupStage.stringTable;

  auto &getReturnInfo = setupStage.inferenceSetupBootstrap.getReturnInfo;
  auto &inferExprKind = setupStage.inferenceSetupBootstrap.inferExprKind;
  auto &inferArrayElementKind = setupStage.inferenceSetupBootstrap.inferArrayElementKind;
  auto &resolveMethodCallDefinition = setupStage.inferenceSetupBootstrap.resolveMethodCallDefinition;

  auto &appendInstructionSourceRange = stateOut.appendInstructionSourceRange;
  appendInstructionSourceRange = [&](const std::string &functionName,
                                     const Expr &expr,
                                     size_t beginIndex,
                                     size_t endIndex) {
    if (functionName.empty() || endIndex <= beginIndex) {
      return;
    }
    InstructionSourceRange range;
    range.beginIndex = beginIndex;
    range.endIndex = endIndex;
    if (expr.sourceLine > 0) {
      range.line = static_cast<uint32_t>(expr.sourceLine);
    }
    if (expr.sourceColumn > 0) {
      range.column = static_cast<uint32_t>(expr.sourceColumn);
    }
    if (setupStage.expandedSource != nullptr && expr.sourceLine > 0 && expr.sourceColumn > 0) {
      const std::optional<SourceUnitLocation> location =
          mapExpandedSourceLocation(*setupStage.expandedSource, expr.sourceLine, expr.sourceColumn);
      if (location.has_value()) {
        if (location->line > 0) {
          range.line = static_cast<uint32_t>(location->line);
        }
        if (location->column > 0) {
          range.column = static_cast<uint32_t>(location->column);
        }
        range.sourceUnit = location->file;
      }
    }
    instructionSourceRangesByFunction[functionName].push_back(range);
  };

  auto *&activeInlineContext = stateOut.activeInlineContext;
  auto &emitFileErrorWhy = stateOut.emitFileErrorWhy;
  auto &emitMovePassthroughCall = stateOut.emitMovePassthroughCall;
  auto &emitUploadPassthroughCall = stateOut.emitUploadPassthroughCall;
  auto &emitReadbackPassthroughCall = stateOut.emitReadbackPassthroughCall;
  auto &emitFloatLiteral = stateOut.emitFloatLiteral;
  auto &emitCompareToZero = stateOut.emitCompareToZero;
  auto &getMathConstantName = stateOut.getMathConstantName;
  auto &resolveDefinitionCall = stateOut.resolveDefinitionCall;
  auto &resolveResultExprInfo = stateOut.resolveResultExprInfo;
  auto &emitPrintArg = stateOut.emitPrintArg;
  auto &emitExpr = stateOut.emitExpr;
  auto &emitStatement = stateOut.emitStatement;
  auto &emitInlineDefinitionCall = stateOut.emitInlineDefinitionCall;
  auto &allocTempLocal = stateOut.allocTempLocal;
  auto &emitStructCopyFromPtrs = stateOut.emitStructCopyFromPtrs;
  auto &emitStructCopySlots = stateOut.emitStructCopySlots;
  auto &emitFileScopeCleanup = stateOut.emitFileScopeCleanup;
  auto &emitFileScopeCleanupAll = stateOut.emitFileScopeCleanupAll;
  auto &pushFileScope = stateOut.pushFileScope;
  auto &popFileScope = stateOut.popFileScope;
  auto &emitBlock = stateOut.emitBlock;

  activeInlineContext = nullptr;
  emitExpr = {};
  emitStatement = {};

  ir_lowerer::SumHelpersContext sumHelpers(setupStage, stateOut, callResolutionAdapters, error);

  const ir_lowerer::ScopeCleanupServices scopeCleanupServices{setupStage,
                                                              error,
                                                              sumHelpers,
                                                              resolveStructSlotLayout,
                                                              stateOut.allocTempLocal,
                                                              stateOut.emitInlineDefinitionCall};

  ir_lowerer::installEmitHelpers(
      {setupStage, stateOut, error, callResolutionAdapters, scopeCleanupServices});
  auto emitBuiltinVectorDrop = [&](const LowerSetupStageState::DropEntry &entry) -> bool {
    return ir_lowerer::emitBuiltinVectorDropEntry(entry, scopeCleanupServices);
  };
  auto emitDropEntryCleanup = [&](const LowerSetupStageState::DropEntry &entry) {
    return ir_lowerer::emitDropEntryCleanup(entry, scopeCleanupServices);
  };

  // `items[i]` of a builtin vector written inside a `/std/` namespace resolves to the stdlib vector `at` helper
  // (or `at_unsafe`, with a generated suffix); the lowerer emits it as the element's own address, so it is a place
  // that the vector keeps owning, not a temporary a read destroys.
  auto isBuiltinVectorElementHelperCall =
      [&](const Expr &callExpr, const Definition &callee, const LocalMap &locals) {
        if (callExpr.args().size() != 2) {
          return false;
        }
        std::string path = callee.fullPath;
        const size_t generated = path.find("__t");
        if (generated != std::string::npos) {
          path.resize(generated);
        }
        std::string borrowedAccessName;
        if (path != primec::collection_helpers::kCanonicalVectorAt &&
            path != primec::collection_helpers::kCanonicalVectorAtUnsafe &&
            !ir_lowerer::borrowedVectorElementAccessName(path, borrowedAccessName)) {
          return false;
        }
        // A local of the stdlib vector struct calls the helper, which returns a copy of the element.
        if (callExpr.args().front().kind() == Expr::Kind::Name) {
          const auto receiverLocal = locals.find(callExpr.args().front().name());
          // A `mut` parameter of the struct is a Reference to the caller's record.
          if (receiverLocal != locals.end() &&
              (receiverLocal->second.kind == LocalInfo::Kind::Value ||
               (receiverLocal->second.kind == LocalInfo::Kind::Reference &&
                !receiverLocal->second.referenceToArray &&
                !receiverLocal->second.referenceToVector &&
                !receiverLocal->second.referenceToBuffer)) &&
              !receiverLocal->second.structTypeName.empty()) {
            return false;
          }
        }
        // So does a field that holds the stdlib vector struct, spelled with the capital; a `vector<Item>` field
        // is the builtin vector.
        const Expr &receiver = callExpr.args().front();
        if (receiver.kind() == Expr::Kind::Call && receiver.isFieldAccess &&
            receiver.args().size() == 1) {
          const std::string ownerPath = inferStructExprPath(receiver.args().front(), locals);
          StructSlotFieldInfo fieldInfo;
          if (!ownerPath.empty() && resolveStructFieldSlot(ownerPath, receiver.name(), fieldInfo) &&
              ir_lowerer::isCollectionVectorRecordPath(fieldInfo.structPath)) {
            return false;
          }
        }
        // So does the stdlib vector record a reference holds (`dereference(r)`).
        if (receiver.kind() == Expr::Kind::Call && !receiver.isMethodCall &&
            receiver.args().size() == 1 && isSimpleCallName(receiver, "dereference") &&
            ir_lowerer::isCollectionVectorRecordPath(inferStructExprPath(receiver, locals))) {
          return false;
        }
        // So does the stdlib vector record a call returns by value: the call result is a temporary the
        // statement destroys, and the element read is a copy.
        if (receiver.kind() == Expr::Kind::Call && !receiver.isFieldAccess && !receiver.isBinding &&
            ir_lowerer::isCollectionVectorRecordPath(inferStructExprPath(receiver, locals))) {
          const Definition *receiverCallee = receiver.isMethodCall
                                                 ? resolveMethodCallDefinition(receiver, locals)
                                                 : resolveDefinitionCall(receiver);
          if (receiverCallee != nullptr && !ir_lowerer::isStructDefinition(*receiverCallee)) {
            return false;
          }
        }
        const auto receiverInfo = ir_lowerer::resolveArrayVectorAccessTargetInfo(
            callExpr.args().front(),
            locals,
            {},
            semanticProgram,
            &callResolutionAdapters.semanticProductTargets.semanticIndex);
        return receiverInfo.isVectorTarget && !receiverInfo.isSoaVector &&
               !receiverInfo.isArgsPackTarget;
      };

  // The struct path of the owning value a call produces when nobody binds it (a discarded
  // statement result, a field-access receiver): a definition returning a struct by value (not a
  // reference, pointer or constructor) that needs destroying.
  // With `allowSum`, a sum result counts too when its payloads need destroying.
  auto ownedTemporaryStructPath = [&](const Expr &callExpr,
                                      const LocalMap &locals,
                                      bool allowSum = false) {
    if (callExpr.kind() != Expr::Kind::Call || callExpr.isBinding || callExpr.isFieldAccess ||
        isReturnCall(callExpr)) {
      return std::string{};
    }
    const Definition *callee = callExpr.isMethodCall ? resolveMethodCallDefinition(callExpr, locals)
                                                     : resolveDefinitionCall(callExpr);
    if (callee == nullptr || ir_lowerer::isStructDefinition(*callee) ||
        isBuiltinVectorElementHelperCall(callExpr, *callee, locals)) {
      return std::string{};
    }
    ReturnInfo info;
    if (!getReturnInfo(callee->fullPath, info) || info.returnsVoid || info.returnsArray) {
      return std::string{};
    }
    for (const auto &transform : callee->transforms) {
      std::string base;
      std::string argText;
      if (transform.name == "return" && transform.templateArgs.size() == 1 &&
          splitTemplateTypeName(
              trimTemplateTypeText(transform.templateArgs.front()), base, argText)) {
        const std::string normalizedBase =
            normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
        if (normalizedBase == "Reference" || normalizedBase == "Pointer") {
          return std::string{};
        }
      }
    }
    std::string structPath = inferStructExprPath(callExpr, locals);
    if (!structPath.empty() && allowSum) {
      const Definition *sumDef = sumHelpers.resolveSumDefinitionByPath(structPath);
      if (sumDef == nullptr || !sumHelpers.sumPayloadsNeedDestroy(*sumDef)) {
        return std::string{};
      }
      return structPath;
    }
    if (structPath.empty() || sumHelpers.resolveSumDefinitionByPath(structPath) != nullptr ||
        !ir_lowerer::structNeedsDestroyHelpers(
            structPath,
            [&](const std::string &path) {
              return ir_lowerer::findStackDestroyHelper(defMap, path);
            },
            [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
              return resolveStructSlotLayout(path, layoutOut);
            })) {
      return std::string{};
    }
    return structPath;
  };

  // The struct path of the owning value a statement discards: a call result (above), or a
  // constructor such as `Named{...}` or a bindings-only definition called as `round()` (an
  // implicit struct), whose temporary is destroyed at the end of the statement
  // (docs/spec/value-lifecycle.md, Ownership).
  auto discardedTemporaryStructPath = [&](const Expr &stmtExpr, const LocalMap &locals) {
    if (std::string structPath = ownedTemporaryStructPath(stmtExpr, locals); !structPath.empty()) {
      return structPath;
    }
    // A definition returning a builtin `map<K, V>` by value: the discarded map owns two buffers.
    if (stmtExpr.kind() == Expr::Kind::Call && !stmtExpr.isBinding && !stmtExpr.isFieldAccess) {
      const Definition *mapCallee = stmtExpr.isMethodCall
                                        ? resolveMethodCallDefinition(stmtExpr, locals)
                                        : resolveDefinitionCall(stmtExpr);
      if (mapCallee != nullptr) {
        const std::string mapPath = ir_lowerer::builtinMapReturnTypeText(*mapCallee).empty()
                                        ? std::string{}
                                        : inferStructExprPath(stmtExpr, locals);
        if (!mapPath.empty() && ir_lowerer::structNeedsDestroyHelpers(
                                    mapPath,
                                    [&](const std::string &path) {
                                      return ir_lowerer::findStackDestroyHelper(defMap, path);
                                    },
                                    [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                                      return resolveStructSlotLayout(path, layoutOut);
                                    })) {
          return mapPath;
        }
      }
      // A definition returning a `soa<T>` by value: the discarded soa owns its column.
      if (ir_lowerer::isFreshSoaVectorExpr(
              stmtExpr,
              [&](const Expr &callExpr) {
                return callExpr.isMethodCall ? resolveMethodCallDefinition(callExpr, locals)
                                             : resolveDefinitionCall(callExpr);
              },
              &setupStage.inferredSoaResults)) {
        if (std::string soaPath = inferStructExprPath(stmtExpr, locals);
            !soaPath.empty() && ir_lowerer::structNeedsDestroyHelpers(
                                    soaPath,
                                    [&](const std::string &path) {
                                      return ir_lowerer::findStackDestroyHelper(defMap, path);
                                    },
                                    [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                                      return resolveStructSlotLayout(path, layoutOut);
                                    })) {
          return soaPath;
        }
      }
    }
    if (stmtExpr.kind() != Expr::Kind::Call || stmtExpr.isBinding ||
        !ir_lowerer::isStructConstructorCallShape(stmtExpr)) {
      return std::string{};
    }
    const Definition *callee = resolveDefinitionCall(stmtExpr);
    if (callee == nullptr || !ir_lowerer::isStructDefinition(*callee) ||
        sumHelpers.resolveSumDefinitionByPath(callee->fullPath) != nullptr ||
        !ir_lowerer::structNeedsDestroyHelpers(
            callee->fullPath,
            [&](const std::string &path) {
              return ir_lowerer::findStackDestroyHelper(defMap, path);
            },
            [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
              return resolveStructSlotLayout(path, layoutOut);
            })) {
      return std::string{};
    }
    return callee->fullPath;
  };

  // The sum path of a discarded call result whose active payload needs destroying (a
  // `Maybe<String>`, a user `[sum]` holding a struct with `Destroy`); empty otherwise.
  auto discardedTemporarySumPath = [&](const Expr &stmtExpr, const LocalMap &locals) {
    return ownedTemporaryStructPath(stmtExpr, locals, true);
  };

  // Gives a builtin vector pushed onto a `vector<vector<T>>` from a place a buffer of its own.
  auto emitPushedVectorCopy = [&](int32_t destPtrLocal,
                                  int32_t srcPtrLocal,
                                  const std::string &elementTypeText,
                                  const std::string &namespacePrefix,
                                  const LocalMap &locals) {
    std::string vectorElementPath;
    std::string innerElementPath;
    if (!ir_lowerer::resolveBuiltinVectorElementStructPath(
            elementTypeText,
            namespacePrefix,
            [&](const std::string &typeName, const std::string &prefix, std::string &pathOut) {
              return resolveStructTypeName(typeName, prefix, pathOut);
            },
            vectorElementPath) ||
        !ir_lowerer::isNestedBuiltinVectorElementPath(vectorElementPath, &innerElementPath)) {
      return false;
    }
    return ir_lowerer::emitBuiltinVectorCopyFromPtrs(
        destPtrLocal,
        srcPtrLocal,
        innerElementPath,
        [&](const std::string &path) -> const Definition * {
          auto copyIt = defMap.find(path + "/Copy");
          return copyIt == defMap.end() ? nullptr : copyIt->second;
        },
        [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
          return resolveStructSlotLayout(path, layoutOut);
        },
        [&]() { return allocTempLocal(); },
        function.instructions,
        locals,
        emitInlineDefinitionCall,
        error);
  };

  // After `init(slot, v)` slot-copied the five-slot record of a builtin vector into uninitialized storage: a named
  // owner (its drop flag is released at the call) and a temporary hand their buffer over, a place gets a copy of
  // its elements (docs/spec/value-lifecycle.md, Uninitialized Storage).
  auto emitBuiltinVectorSlotInit = [&](const Expr &valueExpr,
                                       const LocalMap &locals,
                                       int32_t destPtrLocal,
                                       int32_t srcPtrLocal,
                                       const std::string &elementStructPath) {
    if (valueExpr.kind() == Expr::Kind::Name) {
      const auto sourceIt = locals.find(valueExpr.name());
      if (sourceIt != locals.end() && sourceIt->second.dropFlagLocal >= 0) {
        return true;
      }
    }
    auto &instructions = function.instructions;
    if (stateOut.isTemporaryStructCopySource(valueExpr, locals)) {
      instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal)});
      instructions.push_back({IrOpcode::PushI64, 4 * IrSlotBytes});
      instructions.push_back({IrOpcode::AddI64, 0});
      instructions.push_back({IrOpcode::PushI32, 0});
      instructions.push_back({IrOpcode::StoreIndirect, 0});
      instructions.push_back({IrOpcode::Pop, 0});
      return true;
    }
    return ir_lowerer::emitBuiltinVectorCopyFromPtrs(
        destPtrLocal,
        srcPtrLocal,
        elementStructPath,
        [&](const std::string &path) -> const Definition * {
          auto copyIt = defMap.find(path + "/Copy");
          return copyIt == defMap.end() ? nullptr : copyIt->second;
        },
        [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
          return resolveStructSlotLayout(path, layoutOut);
        },
        [&]() { return allocTempLocal(); },
        instructions,
        locals,
        emitInlineDefinitionCall,
        error);
  };

  // The struct (or nested builtin vector) path of a vector element type that `pop` or `clear`
  // destroys when it drops an element; empty when the element owns nothing.
  auto resolveDroppedVectorElementStructPath = [&](const std::string &elementText,
                                                   const std::string &namespacePrefix,
                                                   std::string &structPathOut) {
    structPathOut.clear();
    std::string elementPath;
    if (!ir_lowerer::resolveBuiltinVectorElementStructPath(
            elementText,
            namespacePrefix,
            [&](const std::string &typeName, const std::string &prefix, std::string &pathOut) {
              return resolveStructTypeName(typeName, prefix, pathOut);
            },
            elementPath)) {
      return false;
    }
    if (!elementPath.empty() && ir_lowerer::structNeedsDestroyHelpers(
                                    elementPath,
                                    [&](const std::string &path) {
                                      return ir_lowerer::findStackDestroyHelper(defMap, path);
                                    },
                                    [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                                      return resolveStructSlotLayout(path, layoutOut);
                                    })) {
      structPathOut = elementPath;
    }
    return true;
  };

  // Destroys the value of `structPath` at the address in `valuePtrLocal`.
  auto emitStructDestroyFromPtr = [&](int32_t valuePtrLocal,
                                      const std::string &structPath,
                                      const LocalMap &locals) {
    return ir_lowerer::emitStructDestroyHelpersFromPtr(
        valuePtrLocal,
        structPath,
        [&](const std::string &path) { return ir_lowerer::findStackDestroyHelper(defMap, path); },
        [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
          return resolveStructSlotLayout(path, layoutOut);
        },
        [&]() { return allocTempLocal(); },
        function.instructions,
        locals,
        emitInlineDefinitionCall,
        error);
  };

  // Whether `callExpr` reads an element of a builtin vector in place: the stdlib `at` a builtin vector's `items[i]`
  // resolves to (`isBuiltinVectorElementHelperCall`). That element is a place the vector keeps owning, whatever
  // `at` it was spelled as; every decision between a place and a temporary asks this one predicate.
  stateOut.isBuiltinVectorElementPlace = [&](const Expr &callExpr, const LocalMap &locals) {
    if (callExpr.kind() != Expr::Kind::Call || callExpr.isBinding || callExpr.args().size() != 2) {
      return false;
    }
    const Definition *callee = callExpr.isMethodCall ? resolveMethodCallDefinition(callExpr, locals)
                                                     : resolveDefinitionCall(callExpr);
    return callee != nullptr && isBuiltinVectorElementHelperCall(callExpr, *callee, locals);
  };

  // Whether a struct value copied out of `sourceExpr` is a temporary the copy takes over (and
  // disarms) rather than a place that keeps owning it (an element access, unless a user `at`).
  // Every site that copies a struct asks this one predicate (docs/spec/value-lifecycle.md, Copies).
  stateOut.isTemporaryStructCopySource = [&](const Expr &sourceExpr, const LocalMap &locals) {
    if (stateOut.isBuiltinVectorElementPlace(sourceExpr, locals)) {
      return false;
    }
    return ir_lowerer::isTemporaryStructCopySourceExpr(sourceExpr, [&](const Expr &callExpr) {
      return callExpr.isMethodCall ? resolveMethodCallDefinition(callExpr, locals)
                                   : resolveDefinitionCall(callExpr);
    });
  };
  const auto &isTemporaryStructCopySource = stateOut.isTemporaryStructCopySource;

  emitInlineDefinitionCall = [&](const Expr &callExpr,
                                 const Definition &callee,
                                 const LocalMap &callerLocals,
                                 bool requireValue) -> bool {
    // The first inline call emitted owns the "give me the address" request of a consumer of a `Reference` result.
    const bool addressWanted = ir_lowerer::takeReferenceCallAddressWanted();
    const ir_lowerer::InlineExpansionScope expansionScope(
        setupStage.inlineExpansionCounter, callee.fullPath, [&]() {
          return setupStage.function.instructions.size();
        });
    const int32_t firstInlineSlot = setupStage.nextLocal;
    ++setupStage.inlineDebugDepth;
    const bool inlined = ir_lowerer::emitInlineDefinitionCallImpl(setupStage,
                                                                  stateOut,
                                                                  callResolutionAdapters,
                                                                  input.diagnosticInfo,
                                                                  input.onErrorByDef,
                                                                  callExpr,
                                                                  callee,
                                                                  callerLocals,
                                                                  requireValue,
                                                                  error);
    --setupStage.inlineDebugDepth;
    if (!inlined) {
      return false;
    }
    if (setupStage.userSourceColumns && setupStage.inlineDebugDepth == 0) {
      ir_lowerer::recordInlinedBodySlots(
          setupStage.function, callee.fullPath, firstInlineSlot, setupStage.nextLocal);
    }
    // A value read of a call that returns `Reference<T>` (T a scalar) loads the referent from the address the
    // call leaves; a consumer that wants the address kept it (ReferenceCallAddressScope).
    std::string referentType;
    if (requireValue && !addressWanted &&
        ir_lowerer::definitionReturnsReference(callee, referentType) &&
        valueKindFromTypeName(referentType) != LocalInfo::ValueKind::Unknown) {
      setupStage.function.instructions.push_back({IrOpcode::LoadIndirect, 0});
    }
    return true;
  };

  ir_lowerer::TailDispatchContext tailDispatchHelpers(
      setupStage, stateOut, callResolutionAdapters, error);
  const SemanticProductIndex *const tailDispatchSemanticIndexPtr =
      semanticProgram == nullptr ? nullptr
                                 : &callResolutionAdapters.semanticProductTargets.semanticIndex;
  const ir_lowerer::EmitTailRuleContext emitTailRuleContext{
      tailDispatchHelpers,
      function,
      error,
      defMap,
      semanticProgram,
      tailDispatchSemanticIndexPtr,
      [&](const Expr &e, const LocalMap &m) { return emitExpr(e, m); },
      [&](const Expr &e, const LocalMap &m) { return inferExprKind(e, m); },
      [&]() { return allocTempLocal(); },
      [&]() { emitArrayIndexOutOfBounds(); },
      [&](const Expr &e) { return resolveExprPath(e); },
      resolveStructTypeName,
      resolveStructSlotLayout};
  ir_lowerer::NativeTailArrayVectorServices nativeTailArrayVectorServices{
      tailDispatchHelpers,
      semanticProgram,
      tailDispatchSemanticIndexPtr,
      resolveDefinitionCall,
      resolveStructTypeName,
      resolveStructSlotLayout,
      resolveStructFieldSlot,
      inferStructExprPath};
  const ir_lowerer::TailCallServices tailCallServices{emitTailRuleContext,
                                                      nativeTailArrayVectorServices,
                                                      emitInlineDefinitionCall,
                                                      resolveMethodCallDefinition,
                                                      hasEntryArgs,
                                                      entryArgsName,
                                                      isEntryArgsName,
                                                      resolveStringTableTarget,
                                                      stringTable,
                                                      setupStage.allowDynamicStrings,
                                                      emitStringIndexOutOfBounds,
                                                      emitMapKeyNotFound};
  const ir_lowerer::ReturnPrepServices returnPrepServices{
      sumHelpers,
      defMap,
      resolveStructTypeName,
      resolveStructSlotLayout,
      emitStructCopySlots,
      emitStructCopyFromPtrs,
      [&]() { return allocTempLocal(); },
      emitInlineDefinitionCall,
      [&](const Expr &e, const LocalMap &m) { return emitExpr(e, m); },
      [&](const Expr &e, const LocalMap &m) { return isTemporaryStructCopySource(e, m); },
      [&](const Expr &e, const LocalMap &m) { return inferStructExprPath(e, m); }};

  const ir_lowerer::StructAssignServices structAssignServices{
      setupStage,
      sumHelpers,
      defMap,
      error,
      resolveStructSlotLayout,
      resolveStructFieldSlot,
      resolveDefinitionCall,
      resolveMethodCallDefinition,
      [&]() { return allocTempLocal(); },
      emitStructCopySlots,
      emitStructCopyFromPtrs,
      [&](const LowerSetupStageState::DropEntry &entry) { return emitBuiltinVectorDrop(entry); },
      emitInlineDefinitionCall,
      [&](const Expr &e, const LocalMap &m) { return isTemporaryStructCopySource(e, m); },
      [&]() { emitArrayIndexOutOfBounds(); }};

  // Lowers a scalar expression that runs conditionally or repeatedly inside one statement (a loop condition,
  // the right side of `and`/`or`) in a scope of its own, so the hidden locals it makes are destroyed each
  // time it has run instead of at the end of the statement.
  auto emitScopedValueExpr = [&](const Expr &valueExpr, const LocalMap &valueLocals) -> bool {
    pushFileScope();
    if (!emitExpr(valueExpr, valueLocals)) {
      return false;
    }
    if (!fileScopeStack.back().empty()) {
      const int32_t resultLocal = allocTempLocal();
      function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal)});
      emitFileScopeCleanup(fileScopeStack.back());
      function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal)});
    }
    popFileScope();
    return true;
  };

  const ir_lowerer::OperatorExprServices operatorExprServices{
      setupStage,
      error,
      &callResolutionAdapters.semanticProductTargets,
      structAssignServices,
      [&](const Expr &e, const LocalMap &m) { return emitExpr(e, m); },
      [&](const Expr &e, const LocalMap &m) { return emitScopedValueExpr(e, m); },
      [&](const Expr &e, LocalMap &m) { return emitStatement(e, m); },
      inferExprKind,
      inferStructExprPath,
      combineNumericKinds,
      emitCompareToZero,
      [&]() { return allocTempLocal(); },
      emitPowNegativeExponent,
      emitPointerIndexOutOfBounds,
      emitArrayIndexOutOfBounds,
      resolveStringTableTarget,
      valueKindFromTypeName,
      getMathConstantName,
      resolveStructTypeName,
      resolveStructSlotLayout,
      resolveStructFieldSlot,
      emitStructCopyFromPtrs,
      resolveDefinitionCall,
      [&]() {
        return activeInlineContext != nullptr ? activeInlineContext->defPath : function.name;
      },
      resolveExprPath,
      isBindingMutable,
      hasExplicitBindingTypeTransform,
      bindingKind,
      bindingValueKind,
      applyStructArrayInfo,
      applyStructValueInfo,
      [&]() { pushFileScope(); },
      [&]() { popFileScope(); },
      [&](const std::vector<int32_t> &scope) { emitFileScopeCleanup(scope); }};

#include "IrLowererLowerEmitExpr.h"

  ir_lowerer::StatementsExprContext statementsExprHelpers(setupStage, stateOut, callResolutionAdapters, error);
  const ir_lowerer::KeyValueCallServices keyValueCallServices{
      statementsExprHelpers,
      emitInlineDefinitionCall,
      [&](const Expr &e, const LocalMap &m) { return emitExpr(e, m); },
      [&](const Expr &e) { return resolveExprPath(e); },
      semanticProgram,
      &callResolutionAdapters.semanticProductTargets.semanticIndex};

  const ir_lowerer::DirectDefinitionCallServices directDefinitionCallServices{
      keyValueCallServices,
      defMap,
      function.instructions,
      error,
      resolveDefinitionCall,
      inferStructExprPath,
      resolveStructTypeName};

  const ir_lowerer::MethodDefinitionCallServices methodDefinitionCallServices{
      directDefinitionCallServices,
      resolveMethodCallDefinition,
      [&](const Expr &e, const LocalMap &m) { return readsStatementVectorTemporary(e, m); }};

  const ir_lowerer::CollectionAccessServices collectionAccessServices{
      keyValueCallServices,
      function.instructions,
      error,
      inferExprKind,
      inferStructExprPath,
      [&]() { return allocTempLocal(); },
      [&]() { emitArrayIndexOutOfBounds(); },
      [&]() { emitMapKeyNotFound(); },
      resolveStringTableTarget,
      resolveMethodCallDefinition,
      resolveDefinitionCall};

  const ir_lowerer::CountAccessServices countAccessServices{
      keyValueCallServices,
      function.instructions,
      error,
      inferExprKind,
      inferStructExprPath,
      valueKindFromTypeName,
      resolveStringTableTarget,
      resolveMethodCallDefinition,
      isArrayCountCall,
      isVectorCapacityCall,
      isStringCountCall,
      isEntryArgsName,
      [&]() { emitArrayIndexOutOfBounds(); },
      [&]() { return allocTempLocal(); },
      [&]() { emitStringIndexOutOfBounds(); }};

  const ir_lowerer::EmitExprServices emitExprServices{
      setupStage,
      error,
      emitExpr,
      emitMovePassthroughCall,
      emitFloatLiteral,
      statementTemporaryServices,
      nameLiteralServices,
      callHeadServices,
      fieldAccessServices,
      storageAccessServices,
      [&](const Expr &e, const LocalMap &m) {
        return tryLowerEmitExprTryHelper(
            setupStage, stateOut, callResolutionAdapters, sumHelpers, e, m, error);
      },
      resultCombinatorServices,
      resultFileCallServices,
      [&, semanticProgram](const Expr &e, const LocalMap &m) {
        return tryLowerEmitExprCollectionHelpers(defMap,
                                                 function,
                                                 nextLocal,
                                                 emitExpr,
                                                 allocTempLocal,
                                                 emitStructCopySlots,
                                                 resolveDefinitionCall,
                                                 resolveExprPath,
                                                 resolveStructSlotLayout,
                                                 inferExprKind,
                                                 inferStructExprPath,
                                                 emitArrayIndexOutOfBounds,
                                                 callResolutionAdapters,
                                                 semanticProgram,
                                                 e,
                                                 m,
                                                 error,
                                                 stateOut.isTemporaryStructCopySource);
      },
      tailCallServices,
      operatorExprServices,
      directDefinitionCallServices,
      countAccessServices,
      methodDefinitionCallServices,
      collectionAccessServices};
  emitExpr = [&](const Expr &e, const LocalMap &m) -> bool {
    return ir_lowerer::emitExprDispatch(emitExprServices, e, m);
  };

  emitPrintArg = [&](const Expr &printArgExpr, const LocalMap &printArgLocals,
                     const PrintBuiltin &printBuiltin) -> bool {
    return ir_lowerer::emitPrintArgImpl(setupStage, stateOut, callResolutionAdapters, printArgExpr,
                                        printArgLocals, printBuiltin, error);
  };

  const ir_lowerer::LoopStatementServices loopStatementServices{
      setupStage.function,
      error,
      emitExpr,
      [&](const Expr &e, const LocalMap &m) { return emitScopedValueExpr(e, m); },
      inferExprKind,
      allocTempLocal,
      emitLoopCountNegative,
      pushFileScope,
      popFileScope,
      emitFileScopeCleanup,
      fileScopeStack,
      emitStatement,
      nextLocal,
      callResolutionAdapters,
      activeInlineContext,
      isBindingMutable,
      bindingKind,
      hasExplicitBindingTypeTransform,
      bindingValueKind,
      inferStructExprPath,
      applyStructArrayInfo,
      applyStructValueInfo};

  const ir_lowerer::ExprStatementServices exprStatementServices{
      setupStage,
      error,
      sumHelpers,
      returnedArrayHoistInput,
      emitExpr,
      emitStatement,
      allocTempLocal,
      resolveDefinitionCall,
      emitInlineDefinitionCall,
      pushFileScope,
      popFileScope,
      emitFileScopeCleanup,
      resolveMethodCallDefinition,
      resolveExprPath,
      getReturnInfo,
      isArrayCountCall,
      isStringCountCall,
      isVectorCapacityCall,
      discardedTemporaryStructPath,
      discardedTemporarySumPath,
      resolveStructTypeName,
      resolveStructSlotLayout,
      emitBuiltinVectorDrop};

  const ir_lowerer::BindingLocalInfoServices bindingLocalInfoServices{
      callResolutionAdapters,
      error,
      defMap,
      isBindingMutable,
      hasExplicitBindingTypeTransform,
      resolveMethodCallDefinition,
      resolveDefinitionCall,
      getReturnInfo,
      inferExprKind,
      inferStructExprPath,
      resolveStructTypeName,
      resolveStructSlotLayout,
      setReferenceArrayInfo,
      applyStructArrayInfo,
      applyStructValueInfo,
      isFileErrorBinding,
      valueKindFromTypeName};
  const ir_lowerer::TaskSpawnBindingServices taskSpawnBindingServices{
      setupStage,
      error,
      sumHelpers,
      resolveDefinitionCall,
      resolveMethodCallDefinition,
      emitExpr,
      emitStatement,
      allocTempLocal,
      stateOut.isTemporaryStructCopySource,
      resolveStructSlotLayout};

#include "IrLowererLowerStatementsBindings.h"
#include "IrLowererLowerStatementsBindingsContinued.h"
#include "IrLowererLowerStatementsLoops.h"
  const bool lowered = ir_lowerer::runLowerStatementsCallsStep(
      {
          .semanticProgram = semanticProgram,
          .semanticIndex = &callResolutionAdapters.semanticProductTargets.semanticIndex,
          .inferExprKind =
              [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                return inferExprKind(valueExpr, valueLocals);
              },
          .inferStructExprPath =
              [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                return inferStructExprPath(valueExpr, valueLocals);
              },
          .emitExpr = [&](const Expr &valueExpr,
                          const LocalMap &valueLocals) { return emitExpr(valueExpr, valueLocals); },
          .allocTempLocal = [&]() { return allocTempLocal(); },
          .resolveExprPath = [&](const Expr &valueExpr) { return resolveExprPath(valueExpr); },
          .findDefinitionByPath = [&](const std::string &path) -> const Definition * {
            auto it = defMap.find(path);
            return it == defMap.end() ? nullptr : it->second;
          },
          .resolveDestroyHelperForStruct = [](const std::string &) -> const Definition * {
            return nullptr;
          },
          .resolveMoveHelperForStruct = [](const std::string &) -> const Definition * {
            return nullptr;
          },
          .isArrayCountCall =
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return isArrayCountCall(callExpr, callLocals);
              },
          .isStringCountCall =
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return isStringCountCall(callExpr, callLocals);
              },
          .isVectorCapacityCall =
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return isVectorCapacityCall(callExpr, callLocals);
              },
          .resolveStructSlotLayout =
              [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
                return resolveStructSlotLayout(structPath, layoutOut);
              },
          .resolveMethodCallDefinition =
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return resolveMethodCallDefinition(callExpr, callLocals);
              },
          .resolveDefinitionCall =
              [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
          .getReturnInfo =
              [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
                return getReturnInfo(definitionPath, returnInfo);
              },
          .emitInlineDefinitionCall =
              [&](const Expr &callExpr,
                  const Definition &callee,
                  const LocalMap &callLocals,
                  bool expectValue) {
                return emitInlineDefinitionCall(callExpr, callee, callLocals, expectValue);
              },
          .emitArrayIndexOutOfBounds = [&]() { emitArrayIndexOutOfBounds(); },
          .emitVectorCapacityExceeded = [&]() { emitVectorCapacityExceeded(); },
          .emitVectorPopOnEmpty = [&]() { emitVectorPopOnEmpty(); },
          .emitVectorIndexOutOfBounds = [&]() { emitVectorIndexOutOfBounds(); },
          .emitVectorReserveNegative = [&]() { emitVectorReserveNegative(); },
          .emitVectorReserveExceeded = [&]() { emitVectorReserveExceeded(); },
          .emitPushedVectorCopy = emitPushedVectorCopy,
          .emitPushedStructCopy =
              [&](int32_t destPtrLocal,
                  int32_t srcPtrLocal,
                  const std::string &structPath,
                  const LocalMap &callLocals) {
                bool ranCopyHelper = false;
                return ir_lowerer::emitStructCopyHelpersFromPtrs(
                    destPtrLocal,
                    srcPtrLocal,
                    structPath,
                    [&](const std::string &path) -> const Definition * {
                      auto copyIt = defMap.find(path + "/Copy");
                      return copyIt == defMap.end() ? nullptr : copyIt->second;
                    },
                    [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                      return resolveStructSlotLayout(path, layoutOut);
                    },
                    [&]() { return allocTempLocal(); },
                    function.instructions,
                    callLocals,
                    emitInlineDefinitionCall,
                    ranCopyHelper,
                    error);
              },
          .isResultOkSumArgument =
              [&](const Expr &valueExpr) { return sumHelpers.isLegacyResultOkCall(valueExpr); },
          .emitResultOkArgument = [&](const Expr &okArg,
                                      const std::string &structPath,
                                      const LocalMap &callLocals) -> std::optional<bool> {
            return sumHelpers.emitLegacyResultOkAsSumPointer(okArg, structPath, callLocals);
          },
          .isTemporaryStructSource =
              [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                return stateOut.isTemporaryStructCopySource(valueExpr, valueLocals);
              },
          .resolveDroppedVectorElementStructPath = resolveDroppedVectorElementStructPath,
          .emitStructDestroyFromPtr = emitStructDestroyFromPtr,
          .resolveVectorRecordElementTypeText = [&](const std::string &structPath) -> std::string {
            const auto recordIt = defMap.find(structPath);
            if (recordIt == defMap.end() || recordIt->second == nullptr ||
                recordIt->second->instanceOfTemplate != ir_lowerer::vectorBackingTypePath() ||
                recordIt->second->instanceTemplateArgs.size() != 1) {
              return {};
            }
            return recordIt->second->instanceTemplateArgs.front();
          },
          .instructions = &function.instructions,
      },
      stmt,
      localsIn,
      error);
  if (!lowered && error.empty()) {
    error = "IR lower return-emit statements call step failed without diagnostic";
  }
    return lowered;
  };

  // A statement destroys the hidden locals its expressions made (a vector temporary an element was read
  // from) once it is lowered; a scope that ended inside the statement has destroyed its own already. A
  // `return` leaves them to the scope: its exit path destroys them after the value is copied out.
  emitStatement = [&, emitStatementBody = std::move(emitStatement)](const Expr &stmt,
                                                                    LocalMap &localsIn) -> bool {
    const size_t firstTemporary = setupStage.statementTemporaryDrops.size();
    const size_t firstInstruction = function.instructions.size();
    const size_t firstDebugEntry = function.localDebugSlots.size();
    const int32_t firstStatementSlot = setupStage.nextLocal;
    // `return(c)` of an array local that owns a heap buffer, or of a call that returns one, passes the ownership on
    // to the caller (IrLowererReturnedArray.h).
    const bool returnsOwnedArray = isReturnCall(stmt) && stmt.args().size() == 1 &&
                                   activeInlineContext != nullptr &&
                                   activeInlineContext->ownedResultFlagLocal >= 0;
    // `return(value.field)` of an array field the expansion owns returns the field's buffer from a hidden local.
    std::optional<Expr> fieldReturn;
    LocalMap fieldReturnLocals;
    if (returnsOwnedArray) {
      const Expr &returned = stmt.args().front();
      const auto returnedIt =
          returned.kind() == Expr::Kind::Name ? localsIn.find(returned.name()) : localsIn.end();
      int32_t fieldArrayLocal = -1;
      if (returnedIt != localsIn.end()) {
        ir_lowerer::emitReturnedArrayHandoff(
            function.instructions, returnedIt->second, activeInlineContext->ownedResultFlagLocal);
        ir_lowerer::emitReturnedArrayViewHandoff(function.instructions,
                                                 localsIn,
                                                 returnedIt->second,
                                                 activeInlineContext->ownedResultFlagLocal);
      } else if (fieldArrayLocal = ir_lowerer::emitReturnedArrayFieldHandoff(
                     function.instructions,
                     [&]() { return allocTempLocal(); },
                     returned,
                     localsIn,
                     resolveStructSlotLayout,
                     activeInlineContext->ownedResultFlagLocal);
                 fieldArrayLocal >= 0) {
        LocalInfo fieldArrayInfo;
        fieldArrayInfo.kind = LocalInfo::Kind::Value;
        fieldArrayInfo.valueKind = LocalInfo::ValueKind::Int64;
        fieldArrayInfo.index = fieldArrayLocal;
        const std::string hiddenName = "__returned_field_array_" + std::to_string(fieldArrayLocal);
        fieldReturnLocals = localsIn;
        fieldReturnLocals.emplace(hiddenName, fieldArrayInfo);
        Expr nameExpr;
        nameExpr.setKind(Expr::Kind::Name);
        nameExpr.setName(hiddenName);
        fieldReturn = stmt;
        fieldReturn->mutableArgs().front() = std::move(nameExpr);
      } else if (activeInlineContext->resultOwnsLiteralElements &&
                 ir_lowerer::isArrayLiteralExpr(returned)) {
        // The literal's elements are temporaries of this expansion: the caller owns them with the frame array.
        function.instructions.push_back(
            {IrOpcode::PushI32, static_cast<uint64_t>(ir_lowerer::OwnedArrayLocalFlag::Elements)});
        function.instructions.push_back(
            {IrOpcode::StoreLocal,
             static_cast<uint64_t>(activeInlineContext->ownedResultFlagLocal)});
      } else if (returned.kind() == Expr::Kind::Call && !returned.isBinding &&
                 !returned.isMethodCall) {
        const Definition *returnedCallee = resolveDefinitionCall(returned);
        activeInlineContext->forwardDefPath =
            returnedCallee != nullptr ? returnedCallee->fullPath : std::string{};
      }
    }
    ++setupStage.statementNesting;
    const bool lowered = fieldReturn.has_value()
                             ? emitStatementBody(*fieldReturn, fieldReturnLocals)
                             : emitStatementBody(stmt, localsIn);
    --setupStage.statementNesting;
    if (returnsOwnedArray && activeInlineContext != nullptr) {
      activeInlineContext->forwardDefPath.clear();
    }
    if (lowered && stmt.isBinding && setupStage.userSourceColumns &&
        setupStage.inlineDebugDepth == 0) {
      recordBindingDebugSlots(function, stmt, localsIn, firstInstruction, resolveStructSlotLayout);
    }
    if (lowered && setupStage.userSourceColumns && setupStage.inlineDebugDepth == 0) {
      ir_lowerer::recordStatementTemporarySlots(
          function, firstDebugEntry, firstStatementSlot, setupStage.nextLocal);
    }
    while (setupStage.statementTemporaryDrops.size() > firstTemporary) {
      const int32_t scopeEntry = setupStage.statementTemporaryDrops.back();
      setupStage.statementTemporaryDrops.pop_back();
      if (!lowered || isReturnCall(stmt)) {
        continue;
      }
      for (auto &scope : fileScopeStack) {
        const auto found = std::find(scope.begin(), scope.end(), scopeEntry);
        if (found == scope.end()) {
          continue;
        }
        scope.erase(found);
        const LowerSetupStageState::DropEntry entry =
            setupStage.dropEntries[static_cast<size_t>(-scopeEntry - 1)];
        (void)emitDropEntryCleanup(entry);
        break;
      }
    }
    return lowered;
  };

  // Every failure names its expression, innermost first (the callers of `emitExpr` and `emitStatement` below reach
  // the wrapped functions through these variables).
  if (setupStage.errorLocator != nullptr) {
    emitExpr = [&, emitExprBody = std::move(emitExpr)](const Expr &expr,
                                                       const LocalMap &localsIn) -> bool {
      const bool lowered = emitExprBody(expr, localsIn);
      if (!lowered) {
        setupStage.errorLocator->noteFailure(expr, error);
      }
      return lowered;
    };
    emitStatement = [&, emitStatementBody = std::move(emitStatement)](const Expr &stmt,
                                                                      LocalMap &localsIn) -> bool {
      const bool lowered = emitStatementBody(stmt, localsIn);
      if (!lowered) {
        setupStage.errorLocator->noteFailure(stmt, error);
      }
      return lowered;
    };
  }

  if (input.consumeStage) {
    return input.consumeStage(stateOut, error);
  }

  return true;
}

} // namespace primec::ir_lowerer
