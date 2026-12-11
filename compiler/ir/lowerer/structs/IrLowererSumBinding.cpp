#include "structs/IrLowererSumBinding.h"

#include "bindings/IrLowererBindingCopyInit.h"
#include "bindings/IrLowererBindingInit.h"
#include "bindings/IrLowererBindingLocalInfo.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "bindings/IrLowererBindingTypeHelpers.h"
#include "bindings/IrLowererBindingValueInit.h"
#include "collections/IrLowererBindingVectorTail.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "core/IrLowererSemanticTypeText.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "statements/IrLowererReturnShapes.h"
#include "structs/IrLowererStructInitializerCallee.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "structs/IrLowererStructReturnPathHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "calls/IrLowererTaskSpawnBinding.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "collections/IrLowererReturnedArray.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "bindings/IrLowererUninitializedTypeHelpers.h"
#include "primec/ir/Ir.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

void applyWrappedStdlibResultSumBindingInfo(const StatementServices &s,
                                            const Expr &stmt,
                                            const Expr &bindingTypeExprRef,
                                            LocalInfo &info) {
  if (info.kind != LocalInfo::Kind::Reference && info.kind != LocalInfo::Kind::Pointer) {
    return;
  }
  for (const auto &transform : bindingTypeExprRef.transforms()) {
    if ((info.kind == LocalInfo::Kind::Reference && transform.name != "Reference") ||
        (info.kind == LocalInfo::Kind::Pointer && transform.name != "Pointer") ||
        transform.templateArgs.size() != 1) {
      continue;
    }
    const std::string targetType = trimTemplateTypeText(transform.templateArgs.front());
    if (const Definition *sumDef =
            s.sumHelpers.resolveSumDefinitionForTypeText(targetType, stmt.namespacePrefix());
        sumDef != nullptr && s.sumHelpers.isStdlibResultSumDefinition(*sumDef)) {
      s.sumHelpers.applyStdlibResultSumInfoToLocal(*sumDef, info);
    }
    return;
  }
}

const Definition *resolveBindingSumDefinition(const StatementServices &s,
                                              const Expr &stmt,
                                              const Expr &init,
                                              const Expr &bindingTypeExprRef,
                                              const LocalInfo &info) {
  if (info.kind != LocalInfo::Kind::Value) {
    return nullptr;
  }
  if (const Definition *sumDef = s.sumHelpers.resolveSumDefinitionForTypeText(
          info.structTypeName, stmt.namespacePrefix())) {
    return sumDef;
  }
  auto resolveSemanticSumTypeText = [&](const std::string &typeText,
                                        SymbolId typeTextId) -> const Definition * {
    const auto &semanticTargets = s.callResolutionAdapters.semanticProductTargets;
    return s.sumHelpers.resolveSumDefinitionForTypeText(
        resolveSemanticProductTypeText(semanticTargets.semanticProgram, typeText, typeTextId),
        stmt.namespacePrefix());
  };
  for (const auto &transform : bindingTypeExprRef.transforms()) {
    if (transform.name == "effects" || transform.name == "capabilities" ||
        isBindingQualifierName(transform.name) || !transform.arguments.empty()) {
      continue;
    }
    std::string typeText = trimTemplateTypeText(transform.name);
    if (!transform.templateArgs.empty()) {
      typeText += "<" + joinTemplateArgsText(transform.templateArgs) + ">";
    }
    if (const Definition *sumDef =
            s.sumHelpers.resolveSumDefinitionForTypeText(typeText, stmt.namespacePrefix())) {
      return sumDef;
    }
    break;
  }
  const auto &semanticTargets = s.callResolutionAdapters.semanticProductTargets;
  if (semanticTargets.hasSemanticProduct) {
    const SemanticProgramBindingFact *bindingFact = nullptr;
    if (stmt.semanticNodeId != 0) {
      bindingFact = findSemanticProductBindingFact(semanticTargets, stmt);
    }
    if (bindingFact != nullptr) {
      if (const Definition *sumDef = resolveSemanticSumTypeText(bindingFact->bindingTypeText,
                                                                bindingFact->bindingTypeTextId)) {
        return sumDef;
      }
    }
    if (const SemanticProgramBindingFact *initBindingFact =
            findSemanticProductBindingFact(semanticTargets, init);
        initBindingFact != nullptr) {
      if (const Definition *sumDef = resolveSemanticSumTypeText(
              initBindingFact->bindingTypeText, initBindingFact->bindingTypeTextId)) {
        return sumDef;
      }
    }
    if (const SemanticProgramQueryFact *initQueryFact =
            findSemanticProductQueryFact(semanticTargets, init);
        initQueryFact != nullptr) {
      if (const Definition *sumDef = resolveSemanticSumTypeText(initQueryFact->bindingTypeText,
                                                                initQueryFact->bindingTypeTextId)) {
        return sumDef;
      }
      if (const Definition *sumDef = resolveSemanticSumTypeText(initQueryFact->queryTypeText,
                                                                initQueryFact->queryTypeTextId)) {
        return sumDef;
      }
    }
  }
  return nullptr;
}

bool lowerSumBinding(const StatementServices &s,
                     const Expr &stmt,
                     const Expr &init,
                     const Definition &sumDefRef,
                     LocalInfo &info,
                     LocalMap &localsIn) {
  const Definition *sumDef = &sumDefRef;
  int32_t totalSlots = 0;
  if (!s.sumHelpers.loweredSumSlotCount(*sumDef, totalSlots)) {
    if (!s.error.empty()) {
      return false;
    }
    LoweredSumVariantSelection selection;
    const bool selectedForDiagnostic =
        s.sumHelpers.selectSumVariantForInitializer(init, *sumDef, localsIn, selection);
    if (!selectedForDiagnostic && !s.error.empty()) {
      return false;
    }
    if (selectedForDiagnostic && selection.variant != nullptr) {
      s.error = s.sumHelpers.unsupportedSumPayloadError(*sumDef, *selection.variant);
    } else if (const SumVariant *unsupportedVariant =
                   s.sumHelpers.firstUnsupportedSumPayloadVariant(*sumDef);
               unsupportedVariant != nullptr) {
      s.error = s.sumHelpers.unsupportedSumPayloadError(*sumDef, *unsupportedVariant);
    } else {
      s.error = "native backend does not support sum payload type on " + sumDef->fullPath;
    }
    return false;
  }
  const int32_t baseLocal = s.nextLocal;
  s.nextLocal += totalSlots;
  info.kind = LocalInfo::Kind::Value;
  info.valueKind = LocalInfo::ValueKind::Int64;
  info.structTypeName = sumDef->fullPath;
  info.structSlotCount = totalSlots;
  s.sumHelpers.applyStdlibResultSumInfoToLocal(*sumDef, info);
  info.index = s.nextLocal++;
  s.sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
  s.function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
  s.function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
  bool emittedSumMove = false;
  if (!s.sumHelpers.tryEmitLoweredSumMoveIntoLocal(
          baseLocal, *sumDef, init, localsIn, emittedSumMove)) {
    return false;
  }
  if (!emittedSumMove &&
      !s.sumHelpers.emitLoweredSumConstructionIntoLocal(baseLocal, *sumDef, init, localsIn)) {
    return false;
  }
  // A sum local built from a fresh value owns its payload and destroys it at scope end. A `mut` one
  // built from a place only stands for that place's value until an assignment gives it one of its own.
  const bool ownsFreshSum = !emittedSumMove && init.kind() == Expr::Kind::Call &&
                            !init.isFieldAccess && s.isTemporaryStructCopySource(init, localsIn);
  // `move(other)` hands over what `other` owned.
  int32_t movedFromDropFlagLocal = -1;
  if (emittedSumMove) {
    if (const auto movedIt = localsIn.find(init.args().front().name()); movedIt != localsIn.end()) {
      movedFromDropFlagLocal = movedIt->second.dropFlagLocal;
    }
  }
  if (!s.fileScopeStack.empty() &&
      (ownsFreshSum || info.isMutable || movedFromDropFlagLocal >= 0) &&
      s.sumHelpers.sumPayloadsNeedDestroy(*sumDef)) {
    info.dropFlagLocal = s.allocTempLocal();
    if (movedFromDropFlagLocal >= 0) {
      s.function.instructions.push_back(
          {IrOpcode::LoadLocal, static_cast<uint64_t>(movedFromDropFlagLocal)});
      s.function.instructions.push_back({IrOpcode::PushI32, 0});
      s.function.instructions.push_back(
          {IrOpcode::StoreLocal, static_cast<uint64_t>(movedFromDropFlagLocal)});
    } else {
      s.function.instructions.push_back({IrOpcode::PushI32, ownsFreshSum ? 1u : 0u});
    }
    s.function.instructions.push_back(
        {IrOpcode::StoreLocal, static_cast<uint64_t>(info.dropFlagLocal)});
    LowerSetupStageState::DropEntry entry{info.index, info.dropFlagLocal, sumDef->fullPath};
    entry.sumDef = sumDef;
    s.setupStage.dropEntries.push_back(std::move(entry));
    s.fileScopeStack.back().push_back(-static_cast<int32_t>(s.setupStage.dropEntries.size()));
  }
  localsIn.emplace(stmt.name(), info);
  return true;
}

} // namespace primec::ir_lowerer
