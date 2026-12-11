#include "inline/IrLowererInlineMapInsert.h"

#include "calls/IrLowererFunctionAddress.h"
#include "strings/IrLowererStringPushMarks.h"
#include "collections/IrLowererCollectionRecordShapes.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineCallContextHelpers.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "inline/IrLowererInlineStructArgHelpers.h"
#include "inline/IrLowererLowerInlineCallActiveContextStep.h"
#include "inline/IrLowererLowerInlineCallCleanupStep.h"
#include "inline/IrLowererLowerInlineCallContextSetupStep.h"
#include "inline/IrLowererLowerInlineCallGpuLocalsStep.h"
#include "inline/IrLowererLowerInlineCallReturnValueStep.h"
#include "inline/IrLowererLowerInlineCallStatementStep.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "collections/IrLowererVectorRecordLayoutHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/semantics/HostDefinitions.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "core/IrLowererLocalDebugNames.h"
#include "primec/support/SourceLocationMapper.h"

#include <limits>
#include <optional>

namespace primec::ir_lowerer {

namespace {

class GeneratedMapInsert : public InlineCallContext {
public:
  GeneratedMapInsert(const InlineCallContext &context,
                     LocalMap &calleeLocalsIn,
                     const std::vector<const Expr *> &orderedArgsIn,
                     const std::function<void()> &popInlineStackIn)
      : InlineCallContext(context), calleeLocals(calleeLocalsIn), orderedArgs(orderedArgsIn),
        popInlineStack(popInlineStackIn) {
  }

  static std::string extractParameterTypeName(const Expr &paramExpr) {
    for (const auto &transform : paramExpr.transforms()) {
      if (transform.name == "mut" || transform.name == "public" || transform.name == "private" ||
          transform.name == "static" || transform.name == "ctor_only" ||
          transform.name == "shared" || transform.name == "placement" ||
          transform.name == "align" || transform.name == "packed" ||
          transform.name == "reflection" || transform.name == "effects" ||
          transform.name == "capabilities") {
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
  }

  bool inferValueKindFromTypeText(std::string typeText, LocalInfo::ValueKind &kindOut) {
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
  }

  bool inferMapKindsFromTypeText(const std::string &typeText,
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
    const bool isMapBase = isBuiltinCollectionTypeName(normalizedBase, "map") ||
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
  }

  std::string resolveSemanticTypeText(SymbolId typeTextId, const std::string &typeText) {
    if (callResolutionAdapters.semanticProgram != nullptr && typeTextId != InvalidSymbolId) {
      const std::string resolvedText = std::string(semanticProgramResolveCallTargetString(
          *callResolutionAdapters.semanticProgram, typeTextId));
      if (!resolvedText.empty()) {
        return trimTemplateTypeText(resolvedText);
      }
    }
    return trimTemplateTypeText(typeText);
  }

  bool tryApplySemanticMapTypeText(SymbolId typeTextId,
                                   const std::string &typeText,
                                   LocalInfo &infoOut) {
    LocalInfo::ValueKind keyKind = LocalInfo::ValueKind::Unknown;
    LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
    if (!inferMapKindsFromTypeText(
            resolveSemanticTypeText(typeTextId, typeText), keyKind, valueKind)) {
      return false;
    }
    infoOut.keyValueKeyKind = keyKind;
    infoOut.keyValueValueKind = valueKind;
    return true;
  }

  bool tryApplySemanticCollectionSpecialization(const Expr &receiverExpr, LocalInfo &infoOut) {
    const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
    if (!semanticTargets.hasSemanticProduct || receiverExpr.semanticNodeId == 0) {
      return false;
    }
    const auto *collectionFact =
        findSemanticProductCollectionSpecialization(semanticTargets.semanticIndex, receiverExpr);
    if (collectionFact == nullptr) {
      return false;
    }
    const std::string collectionFamily = resolveSemanticTypeText(collectionFact->collectionFamilyId,
                                                                 collectionFact->collectionFamily);
    if (!isBuiltinCollectionTypeName(collectionFamily, "map")) {
      return false;
    }
    const LocalInfo::ValueKind keyKind = valueKindFromTypeName(
        resolveSemanticTypeText(collectionFact->keyTypeTextId, collectionFact->keyTypeText));
    const LocalInfo::ValueKind valueKind = valueKindFromTypeName(
        resolveSemanticTypeText(collectionFact->valueTypeTextId, collectionFact->valueTypeText));
    if (keyKind == LocalInfo::ValueKind::Unknown || valueKind == LocalInfo::ValueKind::Unknown) {
      return false;
    }
    infoOut.keyValueKeyKind = keyKind;
    infoOut.keyValueValueKind = valueKind;
    return true;
  }

  bool tryPopulateMapKindsFromSemanticReceiver(const Expr &receiverExpr, LocalInfo &infoOut) {
    const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
    if (!semanticTargets.hasSemanticProduct || callResolutionAdapters.semanticProgram == nullptr ||
        receiverExpr.semanticNodeId == 0) {
      return false;
    }
    if (tryApplySemanticCollectionSpecialization(receiverExpr, infoOut)) {
      return true;
    }
    if (const auto *queryFact = findSemanticProductQueryFact(
            callResolutionAdapters.semanticProgram, semanticTargets.semanticIndex, receiverExpr);
        queryFact != nullptr) {
      if (tryApplySemanticMapTypeText(
              queryFact->bindingTypeTextId, queryFact->bindingTypeText, infoOut) ||
          tryApplySemanticMapTypeText(
              queryFact->queryTypeTextId, queryFact->queryTypeText, infoOut) ||
          tryApplySemanticMapTypeText(
              queryFact->receiverBindingTypeTextId, queryFact->receiverBindingTypeText, infoOut)) {
        return true;
      }
    }
    if (const auto *bindingFact =
            findSemanticProductBindingFact(semanticTargets.semanticIndex, receiverExpr);
        bindingFact != nullptr && tryApplySemanticMapTypeText(bindingFact->bindingTypeTextId,
                                                              bindingFact->bindingTypeText,
                                                              infoOut)) {
      return true;
    }
    if (const auto *localAutoFact = findSemanticProductLocalAutoFact(
            callResolutionAdapters.semanticProgram, semanticTargets.semanticIndex, receiverExpr);
        localAutoFact != nullptr && tryApplySemanticMapTypeText(localAutoFact->bindingTypeTextId,
                                                                localAutoFact->bindingTypeText,
                                                                infoOut)) {
      return true;
    }
    return false;
  }

  bool isExperimentalMapStructPath(const std::string &structPath) {
    const std::string experimentalMapType = keyValueStorageStructRootPath();
    return structPath == experimentalMapType ||
           structPath.rfind(experimentalMapType + "__", 0) == 0;
  }

  static bool isDirectMapStorageLocal(const LocalInfo &info) {
    return info.kind == LocalInfo::Kind::Value && hasKeyValueKinds(info);
  }

  // nullopt when the receiver is an experimental map struct, whose real helper body is expanded instead.
  std::optional<bool> run() {

    auto valuesIt = calleeLocals.find("values");
    if (valuesIt == calleeLocals.end()) {
      valuesIt = calleeLocals.find("entries");
    }
    auto keyIt = calleeLocals.find("key");
    auto valueIt = calleeLocals.find("value");
    if (valuesIt == calleeLocals.end() || keyIt == calleeLocals.end() ||
        valueIt == calleeLocals.end()) {
      error =
          "builtin canonical map insert lowering requires values or entries plus key/value locals";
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
        if (inferValueKindFromTypeText(extractParameterTypeName(callee.parameters[1]),
                                       inferredKeyKind) &&
            inferValueKindFromTypeText(extractParameterTypeName(callee.parameters[2]),
                                       inferredValueKind)) {
          valuesIt->second.keyValueKeyKind = inferredKeyKind;
          valuesIt->second.keyValueValueKind = inferredValueKind;
        }
      }
      if (valuesIt->second.keyValueKeyKind == LocalInfo::ValueKind::Unknown) {
        error = "builtin canonical map insert lowering requires typed map bindings";
        popInlineStack();
        return false;
      }

      int32_t valuesLocal = isDirectMapStorageLocal(valuesIt->second) ? valuesIt->second.index : -1;
      int32_t valuesWrapperLocal = -1;
      int32_t ptrLocal = valuesIt->second.index;
      if (originalValuesArg != nullptr) {
        if (originalValuesArg->kind() == Expr::Kind::Name) {
          auto callerValuesIt = callerLocals.find(originalValuesArg->name());
          if (callerValuesIt != callerLocals.end()) {
            if (isDirectMapStorageLocal(callerValuesIt->second)) {
              valuesLocal = callerValuesIt->second.index;
            } else if (hasWrappedKeyValueKinds(callerValuesIt->second,
                                               callerValuesIt->second.kind)) {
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
          function.instructions.push_back(
              {IrOpcode::LoadLocal, static_cast<uint64_t>(valuesIt->second.index)});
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
              [&](size_t indexToPatch, uint64_t target) {
                function.instructions[indexToPatch].imm = target;
              })) {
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
    return std::nullopt;
  }

private:
  LocalMap &calleeLocals;
  const std::vector<const Expr *> &orderedArgs;
  const std::function<void()> &popInlineStack;
};

} // namespace

bool isGeneratedMapInsertHelper(const Definition &callee) {
  return callee.fullPath ==
             collection_paths::memberPath(collection_paths::kMapFolder, "insertImpl") ||
         callee.fullPath.rfind(
             collection_paths::specializedTypePrefix(collection_paths::kMapFolder, "insertImpl"),
             0) == 0 ||
         callee.fullPath ==
             collection_paths::memberPath(collection_paths::kMapFolder, "insertRefImpl") ||
         callee.fullPath.rfind(
             collection_paths::specializedTypePrefix(collection_paths::kMapFolder, "insertRefImpl"),
             0) == 0;
}

std::optional<bool> tryEmitGeneratedMapInsert(const InlineCallContext &context,
                                              LocalMap &calleeLocals,
                                              const std::vector<const Expr *> &orderedArgs,
                                              const std::function<void()> &popInlineStack) {
  GeneratedMapInsert insert(context, calleeLocals, orderedArgs, popInlineStack);
  return insert.run();
}

} // namespace primec::ir_lowerer
