#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "bindings/IrLowererHirBindingFacts.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "collections/IrLowererReturnedArray.h"
#include "collections/IrLowererReturnedArrayHoist.h"
#include "strings/IrLowererStringPushMarks.h"
#include "primec/support/CollectionSpellingClassifier.h"

#include "primec/support/SoaPathHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/SourceLocationMapper.h"

#include "bindings/IrLowererBindingTypeHelpers.h"
#include "core/IrLowererHelpers.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "calls/IrLowererFileWriteHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "access/IrLowererIndexKindHelpers.h"
#include "inline/IrLowererInlineCallContextHelpers.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "inline/IrLowererInlineStructArgHelpers.h"
#include "bindings/IrLowererBindingCopyInit.h"
#include "bindings/IrLowererBindingInit.h"
#include "bindings/IrLowererBindingValueInit.h"
#include "statements/IrLowererStatementDispatch.h"
#include "statements/IrLowererStatementServices.h"
#include "statements/IrLowererReturnStatementPrep.h"
#include "collections/IrLowererKeyValueDirectHelper.h"
#include "emit/IrLowererEmitTailCallDispatch.h"
#include "emit/IrLowererEmitTailRules.h"
#include "bindings/IrLowererBindingLocalInfo.h"
#include "statements/IrLowererLoopStatements.h"
#include "flow/IrLowererScopeCleanup.h"
#include "calls/IrLowererTaskSpawnBinding.h"
#include "emit/IrLowererNativeTailArrayVectorTarget.h"
#include "collections/IrLowererBindingVectorTail.h"
#include "structs/IrLowererStructInitializerCallee.h"
#include "structs/IrLowererStructAssign.h"
#include "calls/IrLowererDirectDefinitionCall.h"
#include "access/IrLowererCountAccessCalls.h"
#include "access/IrLowererCollectionAccessCalls.h"
#include "calls/IrLowererMethodDefinitionCall.h"
#include "access/IrLowererFieldAccessEmit.h"
#include "results/IrLowererResultCombinators.h"
#include "results/IrLowererResultFileCalls.h"
#include "emit/IrLowererEmitExprDispatch.h"
#include "emit/IrLowererEmitHelpers.h"
#include "access/IrLowererBuiltinVectorElementHelper.h"
#include "statements/IrLowererExprStatements.h"
#include "access/IrLowererStorageAccess.h"
#include "results/IrLowererPackedResultPayload.h"
#include "calls/IrLowererCallHeadRules.h"
#include "emit/IrLowererNameLiteralEmit.h"
#include "core/IrLowererSemanticTypeText.h"
#include "statements/IrLowererStatementTemporaryReads.h"
#include "operators/IrLowererOperatorExprRules.h"
#include "collections/IrLowererLowerEmitExprCollectionHelpers.h"
#include "core/IrLowererLocalDebugNames.h"
#include "emit/IrLowererLowerEmitExprPrintArg.h"
#include "emit/IrLowererLowerEmitExprTailDispatchHelpers.h"
#include "flow/IrLowererLowerEmitExprTryHelpers.h"
#include "inline/IrLowererLowerInlineCallActiveContextStep.h"
#include "inline/IrLowererLowerInlineCalls.h"
#include "pipeline/IrLowererLowerStatementsExprHelpers.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "inline/IrLowererLowerInlineCallCleanupStep.h"
#include "inline/IrLowererLowerInlineCallContextSetupStep.h"
#include "inline/IrLowererLowerInlineCallGpuLocalsStep.h"
#include "inline/IrLowererLowerInlineCallReturnValueStep.h"
#include "inline/IrLowererLowerInlineCallStatementStep.h"
#include "pipeline/IrLowererLowerStatementsCallsStep.h"
#include "flow/IrLowererOnErrorHelpers.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "operators/IrLowererOperatorArithmeticHelpers.h"
#include "operators/IrLowererOperatorArcHyperbolicHelpers.h"
#include "operators/IrLowererOperatorClampMinMaxTrigHelpers.h"
#include "operators/IrLowererOperatorComparisonHelpers.h"
#include "operators/IrLowererOperatorConversionsAndCallsHelpers.h"
#include "operators/IrLowererOperatorPowAbsSignHelpers.h"
#include "operators/IrLowererOperatorSaturateRoundingRootsHelpers.h"
#include "calls/IrLowererReferenceCallAddress.h"
#include "inference/IrLowererReturnInferenceHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "operators/IrLowererSetupMathHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "structs/IrLowererStructFieldBindingHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "structs/IrLowererStructReturnPathHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "strings/IrLowererStringLiteralHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "calls/IrLowererTaskSpawn.h"
#include "statements/IrLowererReturnShapes.h"
#include "bindings/IrLowererUninitializedTypeHelpers.h"
#include "collections/IrLowererVectorRecordLayoutHelpers.h"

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
  IrFunction &function = setupStage.function;
  int32_t &nextLocal = setupStage.nextLocal;
  auto &instructionSourceRangesByFunction = setupStage.instructionSourceRangesByFunction;
  auto &fileScopeStack = setupStage.fileScopeStack;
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
  auto &emitLoopCountNegative = runtimeErrorEmitters.emitLoopCountNegative;
  auto &emitPowNegativeExponent = runtimeErrorEmitters.emitPowNegativeExponent;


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
  auto &bindingKind = bindingTypeAdapters.bindingKind;
  auto &hasExplicitBindingTypeTransform = stateOut.hasExplicitBindingTypeTransform;
  hasExplicitBindingTypeTransform = bindingTypeAdapters.hasExplicitBindingTypeTransform;
  if (!hasExplicitBindingTypeTransform) {
    hasExplicitBindingTypeTransform = [](const Expr &expr) {
      return ir_lowerer::hasExplicitBindingTypeTransform(expr);
    };
  }
  auto &bindingValueKind = bindingTypeAdapters.bindingValueKind;

  const auto &setupTypeAndStructTypeAdapters = setupLocalsOrchestration.setupTypeAndStructTypeAdapters;
  auto &valueKindFromTypeName = setupTypeAndStructTypeAdapters.valueKindFromTypeName;
  const auto &structTypeResolutionAdapters = setupTypeAndStructTypeAdapters.structTypeResolutionAdapters;
  auto &resolveStructTypeName = structTypeResolutionAdapters.resolveStructTypeName;

  const auto &structArrayInfoAdapters = setupLocalsOrchestration.structArrayInfoAdapters;
  auto &applyStructArrayInfo = structArrayInfoAdapters.applyStructArrayInfo;

  const auto &structSlotResolutionAdapters = setupLocalsOrchestration.structSlotResolutionAdapters;
  auto &resolveStructSlotLayout = structSlotResolutionAdapters.resolveStructSlotLayout;
  auto &resolveStructFieldSlot = structSlotResolutionAdapters.resolveStructFieldSlot;

  const auto &uninitializedResolutionAdapters = setupLocalsOrchestration.uninitializedResolutionAdapters;
  auto &resolveUninitializedStorage = uninitializedResolutionAdapters.resolveUninitializedStorage;
  auto &inferStructExprPath = uninitializedResolutionAdapters.inferStructExprPath;

  auto &applyStructValueInfo = setupLocalsOrchestration.applyStructValueInfo;
  stateOut.hasMathImport = setupStage.hasMathImport;
  auto &combineNumericKinds = setupTypeAndStructTypeAdapters.combineNumericKinds;
  auto &stringTable = setupStage.stringTable;

  auto &getReturnInfo = setupStage.inferenceSetupBootstrap.getReturnInfo;
  auto &inferExprKind = setupStage.inferenceSetupBootstrap.inferExprKind;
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
  auto &pushFileScope = stateOut.pushFileScope;
  auto &popFileScope = stateOut.popFileScope;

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

  // `items[i]` of a builtin vector written inside a `/std/` namespace resolves to the stdlib vector `at` helper
  // (or `at_unsafe`, with a generated suffix); the lowerer emits it as the element's own address, so it is a place
  // that the vector keeps owning, not a temporary a read destroys.
  const ir_lowerer::BuiltinVectorElementServices builtinVectorElementServices{
      inferStructExprPath,
      resolveStructFieldSlot,
      resolveMethodCallDefinition,
      resolveDefinitionCall,
      semanticProgram,
      &callResolutionAdapters.semanticProductTargets.semanticIndex};
  auto isBuiltinVectorElementHelperCall =
      [&](const Expr &callExpr, const Definition &callee, const LocalMap &locals) {
        return ir_lowerer::isBuiltinVectorElementHelperCall(
            builtinVectorElementServices, callExpr, callee, locals);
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
        const std::string mapPath = ir_lowerer::definitionReturnsBuiltinMap(*mapCallee)
                                        ? inferStructExprPath(stmtExpr, locals)
                                        : std::string{};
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

  emitFileErrorWhy = {};
  if (!ir_lowerer::runLowerReturnCallsSetup(
          {
              .function = &function,
              .internString = internString,
          },
          emitFileErrorWhy,
          error)) {
    return false;
  }
  emitMovePassthroughCall = {};
  emitUploadPassthroughCall = {};
  emitReadbackPassthroughCall = {};
  if (!ir_lowerer::runLowerExprEmitSetup({},
                                         emitMovePassthroughCall,
                                         emitUploadPassthroughCall,
                                         emitReadbackPassthroughCall,
                                         error)) {
    return false;
  }

  const ir_lowerer::ReturnedArrayHoistInput returnedArrayHoistInput{
      .setupStage = setupStage,
      .resolveDefinitionCall = resolveDefinitionCall,
      .getReturnInfo = getReturnInfo,
      .inferStructExprPath = inferStructExprPath,
      .allocTempLocal = [&]() { return allocTempLocal(); },
      .emitStatement =
          [&](const Expr &hiddenStmt, LocalMap &hiddenLocals) {
            return emitStatement(hiddenStmt, hiddenLocals);
          },
  };

  const ir_lowerer::StatementTemporaryServices statementTemporaryServices{
      setupStage,
      error,
      returnedArrayHoistInput,
      emitExpr,
      emitStatement,
      allocTempLocal,
      activeInlineContext,
      resolveDefinitionCall,
      resolveMethodCallDefinition,
      inferExprKind,
      inferStructExprPath,
      [&](const Expr &e, const LocalMap &m) { return ownedTemporaryStructPath(e, m); },
      stateOut.isTemporaryStructCopySource,
      pushFileScope,
      popFileScope,
      emitFileScopeCleanup};
  auto readsStatementVectorTemporary = [&](const Expr &candidate, const LocalMap &localsIn) {
    return ir_lowerer::readsStatementVectorTemporary(
        statementTemporaryServices, candidate, localsIn);
  };
  auto isPlaceInStatementVectorTemporary = [&](const Expr &place, const LocalMap &localsIn) {
    return ir_lowerer::isPlaceInStatementVectorTemporary(
        statementTemporaryServices, place, localsIn);
  };

  const ir_lowerer::FieldAccessServices fieldAccessServices{
      setupStage,
      callResolutionAdapters,
      error,
      nextLocal,
      emitExpr,
      emitStatement,
      allocTempLocal,
      emitInlineDefinitionCall,
      resolveStructTypeName,
      resolveStructSlotLayout,
      resolveStructFieldSlot,
      inferStructExprPath,
      [&](const Expr &e, const LocalMap &m) { return discardedTemporaryStructPath(e, m); },
      valueKindFromTypeName};

  const ir_lowerer::CallHeadServices callHeadServices{setupStage,
                                                      callResolutionAdapters,
                                                      error,
                                                      emitExpr,
                                                      resolveDefinitionCall,
                                                      sumHelpers,
                                                      readsStatementVectorTemporary};

  const ir_lowerer::NameLiteralServices nameLiteralServices{setupStage,
                                                            error,
                                                            allocTempLocal,
                                                            internString,
                                                            hasEntryArgs,
                                                            entryArgsName,
                                                            getMathConstantName};

  const ir_lowerer::PackedResultPayloadServices packedResultPayloadServices{
      function.name,
      error,
      callResolutionAdapters.semanticProductTargets,
      resolveExprPath,
      resolveDefinitionCall,
      inferExprKind,
      inferStructExprPath,
      valueKindFromTypeName,
      resolveStructTypeName,
      resolveStructSlotLayout};

  const ir_lowerer::ResultCombinatorServices resultCombinatorServices{setupStage,
                                                                      error,
                                                                      nextLocal,
                                                                      emitExpr,
                                                                      emitStatement,
                                                                      allocTempLocal,
                                                                      emitStructCopyFromPtrs,
                                                                      resolveResultExprInfo,
                                                                      resolveStructSlotLayout,
                                                                      packedResultPayloadServices};

  const ir_lowerer::ResultFileCallServices resultFileCallServices{setupStage,
                                                                  error,
                                                                  packedResultPayloadServices,
                                                                  emitExpr,
                                                                  allocTempLocal,
                                                                  resolveDefinitionCall,
                                                                  resolveResultExprInfo,
                                                                  emitInlineDefinitionCall,
                                                                  emitFileErrorWhy,
                                                                  emitUploadPassthroughCall,
                                                                  emitReadbackPassthroughCall,
                                                                  internString,
                                                                  getReturnInfo,
                                                                  bindingKind,
                                                                  resolveStringTableTarget,
                                                                  isEntryArgsName,
                                                                  resolveMethodCallDefinition};

  const ir_lowerer::StorageAccessServices storageAccessServices{setupStage,
                                                                nextLocal,
                                                                emitExpr,
                                                                emitStatement,
                                                                allocTempLocal,
                                                                emitStructCopyFromPtrs,
                                                                resolveUninitializedStorage,
                                                                resolveStructSlotLayout,
                                                                pushFileScope,
                                                                popFileScope,
                                                                emitFileScopeCleanup};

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

  const ir_lowerer::ExprStatementServices exprStatementServices{setupStage,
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

  const ir_lowerer::StatementServices statementServices{setupStage,
                                                        stateOut,
                                                        sumHelpers,
                                                        error,
                                                        {returnedArrayHoistInput,
                                                         scopeCleanupServices,
                                                         emitScopedValueExpr,
                                                         isPlaceInStatementVectorTemporary,
                                                         discardedTemporaryStructPath,
                                                         discardedTemporarySumPath,
                                                         emitBuiltinVectorDrop,
                                                         emitBuiltinVectorSlotInit,
                                                         emitPushedVectorCopy,
                                                         resolveDroppedVectorElementStructPath,
                                                         emitStructDestroyFromPtr}};

  emitStatement = [&](const Expr &stmt, LocalMap &localsIn) -> bool {
    return ir_lowerer::emitStatementWithTemporaries(statementServices, stmt, localsIn);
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
