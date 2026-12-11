#include "IrLowererLowerInlineCalls.h"
#include "IrLowererInlineCallContext.h"
#include "IrLowererInlineHostCall.h"
#include "IrLowererInlineIntrinsicCalls.h"
#include "IrLowererInlineRealCall.h"
#include "IrLowererFunctionAddress.h"
#include "IrLowererStringPushMarks.h"
#include "IrLowererCollectionRecordShapes.h"
#include "IrLowererCountAccessClassifiers.h"
#include "IrLowererLowerSumHelpers.h"
#include "IrLowererFlowHelpers.h"
#include "IrLowererHelpers.h"
#include "IrLowererInlineCallContextHelpers.h"
#include "IrLowererInlineParamHelpers.h"
#include "IrLowererInlineStructArgHelpers.h"
#include "IrLowererLowerInlineCallActiveContextStep.h"
#include "IrLowererLowerInlineCallCleanupStep.h"
#include "IrLowererLowerInlineCallContextSetupStep.h"
#include "IrLowererLowerInlineCallGpuLocalsStep.h"
#include "IrLowererLowerInlineCallReturnValueStep.h"
#include "IrLowererLowerInlineCallStatementStep.h"
#include "IrLowererOwnedArrayLocal.h"
#include "IrLowererRecursionAnalysis.h"
#include "IrLowererRequirementContractHelpers.h"
#include "IrLowererSetupTypeCollectionHelpers.h"
#include "IrLowererSetupTypeHelpers.h"
#include "IrLowererStructLayoutHelpers.h"
#include "IrLowererTemplateTypeParseHelpers.h"
#include "IrLowererVectorRecordLayoutHelpers.h"
#include "primec/ir/StdlibCollectionPaths.h"
#include "primec/semantics/HostDefinitions.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "IrLowererLocalDebugNames.h"
#include "primec/support/SourceLocationMapper.h"

#include <limits>
#include <optional>

namespace primec::ir_lowerer {
using count_access_detail::isCollectionVectorConstructor;
using count_access_detail::isInternalSoaMetadataInlineHelper;
using count_access_detail::isInternalSoaMetadataOwner;

bool emitInlineDefinitionCallImpl(LowerSetupStageState &setupStage,
                                  LowerReturnEmitStageState &stateOut,
                                  const CallResolutionAdapters &callResolutionAdapters,
                                  DiagnosticSinkReport *diagnosticInfo,
                                  OnErrorByDefinition *onErrorByDefPtr,
                                  const Expr &callExpr,
                                  const Definition &callee,
                                  const LocalMap &callerLocals,
                                  bool requireValue,
                                  std::string &error) {
  using InlineContext = LowerReturnEmitInlineContext;
  DiagnosticSink diagnosticSink(diagnosticInfo);
  auto captureLoweringDiagnosticPrimarySpan = [&](const Expr &expr) {
    if (expr.sourceLine <= 0 || expr.sourceColumn <= 0) {
      return;
    }
    DiagnosticSpan span;
    span.line = expr.sourceLine;
    span.column = expr.sourceColumn;
    span.endLine = expr.sourceLine;
    span.endColumn = expr.sourceColumn;
    if (setupStage.expandedSource != nullptr) {
      span = mapDiagnosticSpanToSourceUnit(*setupStage.expandedSource, span);
    }
    diagnosticSink.capturePrimarySpanIfUnset(span);
  };
  InlineCallContext callContext(setupStage,
                            stateOut,
                            callResolutionAdapters,
                            onErrorByDefPtr,
                            callExpr,
                            callee,
                            callerLocals,
                            requireValue,
                            error);
  auto &onErrorByDef = callContext.onErrorByDef;
  auto *&activeInlineContext = callContext.activeInlineContext;
  auto &inlineStack = callContext.inlineStack;
  auto &function = callContext.function;
  auto &nextLocal = callContext.nextLocal;
  auto &structNames = callContext.structNames;
  auto &fileScopeStack = callContext.fileScopeStack;
  auto &currentOnError = callContext.currentOnError;
  auto &currentReturnResult = callContext.currentReturnResult;
  auto &internString = callContext.internString;
  auto &resolveStringTableTarget = callContext.resolveStringTableTarget;
  auto &emitArrayIndexOutOfBounds = callContext.emitArrayIndexOutOfBounds;
  auto &isBindingMutable = callContext.isBindingMutable;
  auto &setReferenceArrayInfo = callContext.setReferenceArrayInfo;
  auto &bindingKind = callContext.bindingKind;
  auto &hasExplicitBindingTypeTransform = callContext.hasExplicitBindingTypeTransform;
  auto &isStringBinding = callContext.isStringBinding;
  auto &isFileErrorBinding = callContext.isFileErrorBinding;
  auto &bindingValueKind = callContext.bindingValueKind;
  auto &applyStructArrayInfo = callContext.applyStructArrayInfo;
  auto &applyStructValueInfo = callContext.applyStructValueInfo;
  auto &getReturnInfo = callContext.getReturnInfo;
  auto &resolveMethodCallDefinition = callContext.resolveMethodCallDefinition;
  auto &inferExprKind = callContext.inferExprKind;
  auto &appendInstructionSourceRange = callContext.appendInstructionSourceRange;
  auto &pushFileScope = callContext.pushFileScope;
  auto &popFileScope = callContext.popFileScope;
  auto &resolveStructSlotLayout = callContext.resolveStructSlotLayout;
  auto &inferStructExprPath = callContext.inferStructExprPath;
  auto &emitExpr = callContext.emitExpr;
  auto &emitStatement = callContext.emitStatement;
  auto &emitStringValueForCall = callContext.emitStringValueForCall;
  auto &allocTempLocal = callContext.allocTempLocal;
  auto &resolveDefinitionCall = callContext.resolveDefinitionCall;
  auto &resolveStructTypeName = callContext.resolveStructTypeName;
  auto &emitStructCopySlots = callContext.emitStructCopySlots;
  auto &emitFileScopeCleanup = callContext.emitFileScopeCleanup;
  if (isFunctionAddressDefinition(callee)) {
    return lowerFunctionAddressCall(callee, setupStage, function.instructions, requireValue, error);
  }
  if (const std::optional<bool> emitted = tryEmitInlineIntrinsicCall(callContext); emitted.has_value()) {
    return *emitted;
  }
  if (isHostDefinition(callee)) {
    return emitInlineHostCall(callContext);
  }
  std::optional<uint64_t> addressAbiCallImm;
  if (!prepareRealCall(callContext, addressAbiCallImm)) {
    return false;
  }
  if (const std::optional<bool> emitted = tryEmitScalarAbiRealCall(callContext, addressAbiCallImm); emitted.has_value()) {
    return *emitted;
  }
  const auto callLeafName = [](const Expr &expr) {
    return ir_lowerer::callLeafNameWithoutSuffix(expr);
  };
#include "IrLowererLowerInlineCallsBody.h"
    if (addressAbiCallImm.has_value()) {
      for (const Expr &param : callParams) {
        const auto paramIt = calleeLocals.find(param.name());
        if (paramIt == calleeLocals.end() || paramIt->second.index < 0) {
          error = "internal error: real-call parameter is not bound: " + param.name() + " of " +
                  callee.fullPath;
          popInlineStack();
          return false;
        }
        function.instructions.push_back(
            {IrOpcode::LoadLocal, static_cast<uint64_t>(paramIt->second.index)});
      }
      // A struct result is written into a block of this frame, whose address is the last argument; the callee
      // returns that address, the value an inlined call leaves. A builtin vector is a 5-slot record the same way.
      constexpr int32_t VectorRecordSlots = 5;
      int32_t resultSlots = 0;
      if (const std::string resultStructPath =
              returnInfo.returnsVoid ? std::string{}
                                     : ir_lowerer::realCallStructReturnPath(
                                           callee, structNames, setupStage.defMap, true);
          !resultStructPath.empty()) {
        StructSlotLayoutInfo resultLayout;
        if (!resolveStructSlotLayout(resultStructPath, resultLayout) ||
            resultLayout.totalSlots <= 0) {
          error = "internal error: no struct layout for the result of real-call target " +
                  callee.fullPath;
          popInlineStack();
          return false;
        }
        resultSlots = resultLayout.totalSlots;
      } else if (!returnInfo.returnsVoid &&
                 !ir_lowerer::declaredBuiltinVectorReturnElementText(callee).empty()) {
        resultSlots = VectorRecordSlots;
      }
      if (resultSlots == 0 && !returnInfo.returnsVoid) {
        resultSlots =
            ir_lowerer::realCallPackedResultSlots(callee, structNames, resolveStructSlotLayout);
      }
      const bool structResult = resultSlots > 0;
      if (structResult) {
        const int32_t blockBase = nextLocal;
        nextLocal += resultSlots;
        function.instructions.push_back(
            {IrOpcode::AddressOfLocal, static_cast<uint64_t>(blockBase)});
      }
      const uint32_t pushedArgSlots =
          static_cast<uint32_t>(callParams.size()) + (structResult ? 1u : 0u);
      setupStage.placeholderCallPopsByInstruction[function.instructions.size()] = pushedArgSlots;
      function.instructions.push_back(
          {returnInfo.returnsVoid ? IrOpcode::CallVoid : IrOpcode::Call, *addressAbiCallImm});
      // Temporaries the parameters own (a call result or constructor passed as an argument) end with the call; the
      // result waits in a local while they are destroyed. A frame's size is its highest local index, so the address of
      // a result block (a discarded one too) goes into a local allocated after it, which keeps the block in the frame.
      const bool ownsTemporaries = !fileScopeStack.back().empty();
      int32_t resultLocal = -1;
      if (!returnInfo.returnsVoid && (ownsTemporaries || !requireValue || structResult)) {
        if (requireValue || structResult) {
          resultLocal = allocTempLocal();
          function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal)});
        } else {
          function.instructions.push_back({IrOpcode::Pop, 0});
        }
      }
      emitFileScopeCleanup(fileScopeStack.back());
      popFileScope();
      popInlineStack();
      if (resultLocal >= 0 && requireValue) {
        function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal)});
      }
      return true;
    }
    if (!ir_lowerer::runLowerInlineCallGpuLocalsStep(
            {
                .callerLocals = &callerLocals,
                .calleeLocals = &calleeLocals,
            },
            error)) {
      popInlineStack();
      return false;
    }
    if (!ir_lowerer::emitRequirementContractChecks(
            callee,
            function,
            [&](const Expr &predicateExpr) {
              return emitExpr(predicateExpr, calleeLocals);
            },
            internString,
            error)) {
      popInlineStack();
      return false;
    }

    const bool isGeneratedMapInsertHelper =
        callee.fullPath == collection_paths::memberPath(collection_paths::kMapFolder, "insertImpl") ||
        callee.fullPath.rfind(collection_paths::specializedTypePrefix(collection_paths::kMapFolder, "insertImpl"), 0) == 0 ||
        callee.fullPath == collection_paths::memberPath(collection_paths::kMapFolder, "insertRefImpl") ||
        callee.fullPath.rfind(collection_paths::specializedTypePrefix(collection_paths::kMapFolder, "insertRefImpl"), 0) == 0;
    if (isGeneratedMapInsertHelper) {
      auto extractParameterTypeName = [](const Expr &paramExpr) {
        for (const auto &transform : paramExpr.transforms()) {
          if (transform.name == "mut" || transform.name == "public" ||
              transform.name == "private" || transform.name == "static" ||
              transform.name == "ctor_only" || transform.name == "shared" ||
              transform.name == "placement" || transform.name == "align" ||
              transform.name == "packed" || transform.name == "reflection" ||
              transform.name == "effects" || transform.name == "capabilities") {
            continue;
          }
          if (!transform.arguments.empty()) {
            continue;
          }
          std::string typeName = transform.name;
          if (!transform.templateArgs.empty()) {
            typeName += "<";
            for (size_t index = 0; index < transform.templateArgs.size(); ++index) {
              if (index != 0) {
                typeName += ", ";
              }
              typeName += trimTemplateTypeText(transform.templateArgs[index]);
            }
            typeName += ">";
          }
          return typeName;
        }
        return std::string{};
      };
      auto inferValueKindFromTypeText = [&](std::string typeText,
                                            LocalInfo::ValueKind &kindOut) {
        kindOut = LocalInfo::ValueKind::Unknown;
        typeText = trimTemplateTypeText(typeText);
        while (!typeText.empty()) {
          kindOut = valueKindFromTypeName(typeText);
          if (kindOut != LocalInfo::ValueKind::Unknown) {
            return true;
          }

          std::string base;
          std::string argText;
          if (!splitTemplateTypeName(typeText, base, argText)) {
            return false;
          }

          const std::string normalizedBase = trimTemplateTypeText(base);
          if ((normalizedBase == "Reference" || normalizedBase == "Pointer") && !argText.empty()) {
            typeText = trimTemplateTypeText(argText);
            continue;
          }
          return false;
        }
        return false;
      };
      std::function<bool(const std::string &,
                         LocalInfo::ValueKind &,
                         LocalInfo::ValueKind &)> inferMapKindsFromTypeText;
      inferMapKindsFromTypeText = [&](const std::string &typeText,
                                      LocalInfo::ValueKind &keyKindOut,
                                      LocalInfo::ValueKind &valueKindOut) {
        keyKindOut = LocalInfo::ValueKind::Unknown;
        valueKindOut = LocalInfo::ValueKind::Unknown;

        std::string base;
        std::string argText;
        if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText)) {
          return false;
        }

        const std::string normalizedBase = trimTemplateTypeText(base);
        if (normalizedBase == "Reference" || normalizedBase == "Pointer") {
          return inferMapKindsFromTypeText(argText, keyKindOut, valueKindOut);
        }
        const bool isMapBase =
            isBuiltinCollectionTypeName(normalizedBase, "map") ||
            isExperimentalCollectionTypeName(normalizedBase, "map", "Map");
        if (!isMapBase) {
          return false;
        }

        std::vector<std::string> mapArgs;
        if (!splitTemplateArgs(argText, mapArgs) || mapArgs.size() != 2) {
          return false;
        }
        keyKindOut = valueKindFromTypeName(trimTemplateTypeText(mapArgs.front()));
        valueKindOut = valueKindFromTypeName(trimTemplateTypeText(mapArgs.back()));
        return keyKindOut != LocalInfo::ValueKind::Unknown &&
               valueKindOut != LocalInfo::ValueKind::Unknown;
      };
      auto resolveSemanticTypeText = [&](SymbolId typeTextId,
                                         const std::string &typeText) {
        if (callResolutionAdapters.semanticProgram != nullptr &&
            typeTextId != InvalidSymbolId) {
          const std::string resolvedText =
              std::string(semanticProgramResolveCallTargetString(
                  *callResolutionAdapters.semanticProgram,
                  typeTextId));
          if (!resolvedText.empty()) {
            return trimTemplateTypeText(resolvedText);
          }
        }
        return trimTemplateTypeText(typeText);
      };
      auto tryApplySemanticMapTypeText = [&](SymbolId typeTextId,
                                             const std::string &typeText,
                                             LocalInfo &infoOut) {
        LocalInfo::ValueKind keyKind = LocalInfo::ValueKind::Unknown;
        LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
        if (!inferMapKindsFromTypeText(resolveSemanticTypeText(typeTextId, typeText),
                                       keyKind,
                                       valueKind)) {
          return false;
        }
        infoOut.keyValueKeyKind = keyKind;
        infoOut.keyValueValueKind = valueKind;
        return true;
      };
      auto tryApplySemanticCollectionSpecialization = [&](const Expr &receiverExpr,
                                                         LocalInfo &infoOut) {
        const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
        if (!semanticTargets.hasSemanticProduct || receiverExpr.semanticNodeId == 0) {
          return false;
        }
        const auto *collectionFact =
            findSemanticProductCollectionSpecialization(semanticTargets.semanticIndex,
                                                        receiverExpr);
        if (collectionFact == nullptr) {
          return false;
        }
        const std::string collectionFamily =
            resolveSemanticTypeText(collectionFact->collectionFamilyId,
                                    collectionFact->collectionFamily);
        if (!isBuiltinCollectionTypeName(collectionFamily, "map")) {
          return false;
        }
        const LocalInfo::ValueKind keyKind = valueKindFromTypeName(
            resolveSemanticTypeText(collectionFact->keyTypeTextId,
                                    collectionFact->keyTypeText));
        const LocalInfo::ValueKind valueKind = valueKindFromTypeName(
            resolveSemanticTypeText(collectionFact->valueTypeTextId,
                                    collectionFact->valueTypeText));
        if (keyKind == LocalInfo::ValueKind::Unknown ||
            valueKind == LocalInfo::ValueKind::Unknown) {
          return false;
        }
        infoOut.keyValueKeyKind = keyKind;
        infoOut.keyValueValueKind = valueKind;
        return true;
      };
      auto tryPopulateMapKindsFromSemanticReceiver = [&](const Expr &receiverExpr,
                                                        LocalInfo &infoOut) {
        const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
        if (!semanticTargets.hasSemanticProduct ||
            callResolutionAdapters.semanticProgram == nullptr ||
            receiverExpr.semanticNodeId == 0) {
          return false;
        }
        if (tryApplySemanticCollectionSpecialization(receiverExpr, infoOut)) {
          return true;
        }
        if (const auto *queryFact =
                findSemanticProductQueryFact(callResolutionAdapters.semanticProgram,
                                             semanticTargets.semanticIndex,
                                             receiverExpr);
            queryFact != nullptr) {
          if (tryApplySemanticMapTypeText(queryFact->bindingTypeTextId,
                                          queryFact->bindingTypeText,
                                          infoOut) ||
              tryApplySemanticMapTypeText(queryFact->queryTypeTextId,
                                          queryFact->queryTypeText,
                                          infoOut) ||
              tryApplySemanticMapTypeText(queryFact->receiverBindingTypeTextId,
                                          queryFact->receiverBindingTypeText,
                                          infoOut)) {
            return true;
          }
        }
        if (const auto *bindingFact =
                findSemanticProductBindingFact(semanticTargets.semanticIndex,
                                               receiverExpr);
            bindingFact != nullptr &&
            tryApplySemanticMapTypeText(bindingFact->bindingTypeTextId,
                                        bindingFact->bindingTypeText,
                                        infoOut)) {
          return true;
        }
        if (const auto *localAutoFact =
                findSemanticProductLocalAutoFact(callResolutionAdapters.semanticProgram,
                                                 semanticTargets.semanticIndex,
                                                 receiverExpr);
            localAutoFact != nullptr &&
            tryApplySemanticMapTypeText(localAutoFact->bindingTypeTextId,
                                        localAutoFact->bindingTypeText,
                                        infoOut)) {
          return true;
        }
        return false;
      };
      auto valuesIt = calleeLocals.find("values");
      if (valuesIt == calleeLocals.end()) {
        valuesIt = calleeLocals.find("entries");
      }
      auto keyIt = calleeLocals.find("key");
      auto valueIt = calleeLocals.find("value");
      if (valuesIt == calleeLocals.end() || keyIt == calleeLocals.end() || valueIt == calleeLocals.end()) {
        error = "builtin canonical map insert lowering requires values or entries plus key/value locals";
        popInlineStack();
        return false;
      }
      const Expr *originalValuesArg = nullptr;
      if (!orderedArgs.empty() && orderedArgs.front() != nullptr) {
        originalValuesArg = orderedArgs.front();
        if (originalValuesArg->kind() == Expr::Kind::Call &&
            isSimpleCallName(*originalValuesArg, "dereference") &&
            originalValuesArg->args().size() == 1 &&
            originalValuesArg->args().front().kind() == Expr::Kind::Name) {
          originalValuesArg = &originalValuesArg->args().front();
        }
        tryPopulateMapKindsFromSemanticReceiver(*originalValuesArg, valuesIt->second);
        if (originalValuesArg->kind() == Expr::Kind::Name) {
          auto callerValuesIt = callerLocals.find(originalValuesArg->name());
          if (callerValuesIt != callerLocals.end() &&
              valuesIt->second.keyValueKeyKind == LocalInfo::ValueKind::Unknown &&
              callerValuesIt->second.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
              callerValuesIt->second.keyValueValueKind != LocalInfo::ValueKind::Unknown) {
            valuesIt->second.keyValueKeyKind = callerValuesIt->second.keyValueKeyKind;
            valuesIt->second.keyValueValueKind = callerValuesIt->second.keyValueValueKind;
          }
        }
      }
      auto isExperimentalMapStructPath = [&](const std::string &structPath) {
        const std::string experimentalMapType =
            keyValueStorageStructRootPath();
        return structPath == experimentalMapType ||
               structPath.rfind(experimentalMapType + "__", 0) == 0;
      };
      bool receiverUsesExperimentalMapStruct =
          isExperimentalMapStructPath(valuesIt->second.structTypeName);
      if (!receiverUsesExperimentalMapStruct && originalValuesArg != nullptr &&
          originalValuesArg->kind() == Expr::Kind::Name) {
        auto callerValuesIt = callerLocals.find(originalValuesArg->name());
        if (callerValuesIt != callerLocals.end()) {
          receiverUsesExperimentalMapStruct =
              isExperimentalMapStructPath(callerValuesIt->second.structTypeName);
        }
      }
      if (receiverUsesExperimentalMapStruct) {
        // Experimental-map receivers still need the real stdlib helper body,
        // because this helper path mutates the flat map storage layout, not
        // the struct-backed experimental map layout.
      } else {
        if (valuesIt->second.keyValueKeyKind == LocalInfo::ValueKind::Unknown &&
            callee.parameters.size() >= 3) {
          LocalInfo::ValueKind inferredKeyKind = LocalInfo::ValueKind::Unknown;
          LocalInfo::ValueKind inferredValueKind = LocalInfo::ValueKind::Unknown;
          if (inferValueKindFromTypeText(extractParameterTypeName(callee.parameters[1]), inferredKeyKind) &&
              inferValueKindFromTypeText(extractParameterTypeName(callee.parameters[2]), inferredValueKind)) {
            valuesIt->second.keyValueKeyKind = inferredKeyKind;
            valuesIt->second.keyValueValueKind = inferredValueKind;
          }
        }
        if (valuesIt->second.keyValueKeyKind == LocalInfo::ValueKind::Unknown) {
          error = "builtin canonical map insert lowering requires typed map bindings";
          popInlineStack();
          return false;
        }
        auto isDirectMapStorageLocal = [](const LocalInfo &info) {
          return info.kind == LocalInfo::Kind::Value && hasKeyValueKinds(info);
        };
        int32_t valuesLocal =
            isDirectMapStorageLocal(valuesIt->second) ? valuesIt->second.index : -1;
        int32_t valuesWrapperLocal = -1;
        int32_t ptrLocal = valuesIt->second.index;
        if (originalValuesArg != nullptr) {
          if (originalValuesArg->kind() == Expr::Kind::Name) {
            auto callerValuesIt = callerLocals.find(originalValuesArg->name());
            if (callerValuesIt != callerLocals.end()) {
              if (isDirectMapStorageLocal(callerValuesIt->second)) {
                valuesLocal = callerValuesIt->second.index;
              } else if (hasWrappedKeyValueKinds(callerValuesIt->second, callerValuesIt->second.kind)) {
                valuesWrapperLocal = callerValuesIt->second.index;
              }
            }
          }
        }
        if (valuesIt->second.kind == LocalInfo::Kind::Reference ||
            valuesIt->second.kind == LocalInfo::Kind::Pointer) {
          if (hasKeyValueKinds(valuesIt->second)) {
            valuesWrapperLocal = valuesIt->second.index;
            ptrLocal = allocTempLocal();
            function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(valuesIt->second.index)});
            function.instructions.push_back({IrOpcode::LoadIndirect, 0});
            function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
          } else {
            ptrLocal = valuesIt->second.index;
          }
        }
        if (!ir_lowerer::emitBuiltinCanonicalMapInsertOverwriteOrGrow(
                valuesLocal,
                valuesWrapperLocal,
                ptrLocal,
                keyIt->second.index,
                valueIt->second.index,
                valuesIt->second.keyValueKeyKind,
                [&]() { return allocTempLocal(); },
                [&]() { return function.instructions.size(); },
                [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
                [&](size_t indexToPatch, uint64_t target) { function.instructions[indexToPatch].imm = target; })) {
          error = "failed to lower builtin canonical map insert helper";
          popInlineStack();
          return false;
        }
        if (requireValue) {
          function.instructions.push_back({IrOpcode::PushI32, 0});
        }
        emitFileScopeCleanup(fileScopeStack.back());
        popFileScope();
        popInlineStack();
        return true;
      }
    }

    InlineContext context;
    context.defPath = callee.fullPath;
    // An array literal returned with elements that need copy or destroy code hands those elements to the caller.
    context.resultOwnsLiteralElements =
        returnInfo.returnsArray &&
        !ir_lowerer::returnedArrayLifecycleElement(
             callee,
             resolveStructTypeName,
             resolveStructSlotLayout,
             [&](const std::string &path) { return setupStage.defMap.count(path) > 0; })
             .empty();
    ir_lowerer::LowerInlineCallContextSetupStepOutput contextSetup;
    if (!ir_lowerer::runLowerInlineCallContextSetupStep(
            {
                .function = &function,
                .returnInfo = &returnInfo,
                .allocTempLocal = [&]() { return allocTempLocal(); },
                .allocateOwnedResultFlag = mayReturnOwnedArray(
                    callee, returnInfo, resolveDefinitionCall, setupStage.returnedArrayResult),
            },
            contextSetup,
            error)) {
      popInlineStack();
      return false;
    }
    context.returnsVoid = contextSetup.returnsVoid;
    context.returnsArray = contextSetup.returnsArray;
    context.returnKind = contextSetup.returnKind;
    context.returnLocal = contextSetup.returnLocal;
    context.ownedResultFlagLocal = contextSetup.ownedResultFlagLocal;
    context.bodyScopeDepth = fileScopeStack.size();

    InlineContext *prevContext = activeInlineContext;
    if (!ir_lowerer::runLowerInlineCallActiveContextStep(
            {
                .callee = &callee,
                .structDefinition = structDef,
                .definitionReturnsVoid = context.returnsVoid,
                .activateInlineContext =
                    [&]() {
                      context.bodyStartInstructionIndex = function.instructions.size();
                      activeInlineContext = &context;
                    },
                .restoreInlineContext = [&]() { activeInlineContext = prevContext; },
                .emitInlineStatement =
                    [&](const Expr &stmt) {
                      return ir_lowerer::runLowerInlineCallStatementStep(
                          {
                              .function = &function,
                              .emitStatement =
                                  [&](const Expr &inlineStmt) {
                                    return emitStatement(inlineStmt, calleeLocals);
                                  },
                              .appendInstructionSourceRange =
                                  [&](const std::string &functionName,
                                      const Expr &inlineStmt,
                                      size_t beginIndex,
                                      size_t endIndex) {
                                    appendInstructionSourceRange(
                                        functionName, inlineStmt, beginIndex, endIndex);
                                  },
                          },
                          stmt,
                          error);
                    },
                .runInlineCleanup =
                    [&]() {
                      return ir_lowerer::runLowerInlineCallCleanupStep(
                          {
                              .function = &function,
                              .returnJumps = &context.returnJumps,
                              .emitCurrentFileScopeCleanup =
                                  [&]() { emitFileScopeCleanup(fileScopeStack.back()); },
                              .popFileScope = [&]() { popFileScope(); },
                          },
                          error);
                    },
            },
            error)) {
      popInlineStack();
      return false;
    }
    if (!ir_lowerer::lowerEnsureContracts(
            callee,
            calleeLocals,
            context.returnsVoid ? -1 : context.returnLocal,
            context.returnKind,
            function,
            [&](const Expr &predicateExpr) { return emitExpr(predicateExpr, calleeLocals); },
            internString,
            error)) {
      popInlineStack();
      return false;
    }
    if (!ir_lowerer::runLowerInlineCallReturnValueStep(
            {
                .function = &function,
                .returnsVoid = context.returnsVoid,
                .returnLocal = context.returnLocal,
                .structDefinition = structDef,
                .requireValue = requireValue,
            },
            error)) {
      popInlineStack();
      return false;
    }
    if (requireValue && context.returnsVoid && !structDef && isGeneratedMapInsertHelper) {
      function.instructions.push_back({IrOpcode::PushI32, 0});
    }
    publishReturnedArrayResult(
        function.instructions, setupStage.returnedArrayResult, context, prevContext);
    popInlineStack();
    return true;
}

} // namespace primec::ir_lowerer
