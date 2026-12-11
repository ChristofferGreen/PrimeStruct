#include "IrLowererBindingStatement.h"

#include "IrLowererStatementContext.h"
#include "IrLowererStructBinding.h"
#include "IrLowererSumBinding.h"
#include "IrLowererUninitializedBinding.h"
#include "IrLowererBindingCopyInit.h"
#include "IrLowererBindingInit.h"
#include "IrLowererBindingLocalInfo.h"
#include "IrLowererBindingTransformHelpers.h"
#include "IrLowererBindingTypeHelpers.h"
#include "IrLowererBindingValueInit.h"
#include "IrLowererBindingVectorTail.h"
#include "IrLowererHelpers.h"
#include "IrLowererSemanticProductTargetAdapters.h"
#include "IrLowererSemanticTypeText.h"
#include "IrLowererSetupTypeCollectionHelpers.h"
#include "IrLowererStatementBindingHelpers.h"
#include "IrLowererStatementCallHelpers.h"
#include "IrLowererReturnShapes.h"
#include "IrLowererStructInitializerCallee.h"
#include "IrLowererStructLayoutHelpers.h"
#include "IrLowererStructReturnPathHelpers.h"
#include "IrLowererStructTypeHelpers.h"
#include "IrLowererTaskSpawnBinding.h"
#include "IrLowererOwnedArrayLocal.h"
#include "IrLowererReturnedArray.h"
#include "IrLowererTemplateTypeParseHelpers.h"
#include "IrLowererUninitializedTypeHelpers.h"
#include "primec/ir/Ir.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

using StructSlotLayout = StructSlotLayoutInfo;

// The expression whose transforms spell the binding's type: the statement itself, or a copy that spells the type the
// semantic product recorded for a local declared `auto`. False with the error set when the product has no fact.
bool resolveBindingTypeExpr(const StatementServices &s,
                            const Expr &stmt,
                            Expr &semanticLocalAutoBindingExpr,
                            const Expr *&bindingTypeExpr) {
  auto isLocalAutoBindingCandidate = [&](const Expr &bindingExpr) {
    std::string explicitTypeName;
    std::vector<std::string> explicitTemplateArgs;
    if (!extractFirstBindingTypeTransform(bindingExpr, explicitTypeName, explicitTemplateArgs)) {
      return true;
    }
    return trimTemplateTypeText(explicitTypeName) == "auto";
  };
  bindingTypeExpr = &stmt;
  if (s.callResolutionAdapters.semanticProgram != nullptr && stmt.semanticNodeId != 0 &&
      isLocalAutoBindingCandidate(stmt)) {
    const SemanticProgramLocalAutoFact *localAutoFact =
        findSemanticProductLocalAutoFactBySemanticId(
            s.callResolutionAdapters.semanticProductTargets.semanticIndex, stmt);
    std::string bindingTypeText;
    if (localAutoFact != nullptr) {
      if (localAutoFact->bindingTypeTextId != InvalidSymbolId) {
        bindingTypeText = std::string(semanticProgramResolveCallTargetString(
            *s.callResolutionAdapters.semanticProgram, localAutoFact->bindingTypeTextId));
      }
      if (bindingTypeText.empty()) {
        bindingTypeText = localAutoFact->bindingTypeText;
      }
      bindingTypeText = trimTemplateTypeText(bindingTypeText);
    }
    if (bindingTypeText.empty()) {
      const std::string scopePath =
          s.activeInlineContext != nullptr ? s.activeInlineContext->defPath : s.function.name;
      s.error = "missing semantic-product local-auto fact: " + scopePath + " -> local " +
                (stmt.name().empty() ? std::string("<unnamed>") : stmt.name());
      return false;
    }
    semanticLocalAutoBindingExpr = stmt;
    semanticLocalAutoBindingExpr.semanticNodeId = 0;
    semanticLocalAutoBindingExpr.mutableTransforms().clear();
    Transform semanticTypeTransform;
    std::string semanticTypeBase;
    std::string semanticTypeArgList;
    if (splitTemplateTypeName(bindingTypeText, semanticTypeBase, semanticTypeArgList)) {
      semanticTypeTransform.name = trimTemplateTypeText(semanticTypeBase);
      if (!semanticTypeArgList.empty()) {
        if (!splitTemplateArgs(semanticTypeArgList, semanticTypeTransform.templateArgs)) {
          semanticTypeTransform.templateArgs.push_back(trimTemplateTypeText(semanticTypeArgList));
        }
      }
    } else {
      semanticTypeTransform.name = bindingTypeText;
    }
    semanticLocalAutoBindingExpr.mutableTransforms().push_back(std::move(semanticTypeTransform));
    bindingTypeExpr = &semanticLocalAutoBindingExpr;
  }
  return true;
}

// A `string` value local: the initializer is a literal, a string value or an entry argument.
bool lowerStringBinding(const StatementServices &s,
                        const Expr &stmt,
                        const Expr &init,
                        LocalMap &localsIn) {
  if (!ir_lowerer::emitStringStatementBindingInitializer(
          stmt,
          init,
          localsIn,
          s.nextLocal,
          s.function.instructions,
          [&](const Expr &bindingExpr) { return s.isBindingMutable(bindingExpr); },
          [&](const std::string &decoded) { return s.internString(decoded); },
          [&](const Expr &valueExpr, const LocalMap &valueLocals) {
            return s.emitExpr(valueExpr, valueLocals);
          },
          [&](const Expr &valueExpr, const LocalMap &valueLocals) {
            return s.inferExprKind(valueExpr, valueLocals);
          },
          [&]() { return s.allocTempLocal(); },
          [&](const Expr &entryArgsExpr, const LocalMap &valueLocals) {
            return s.isEntryArgsName(entryArgsExpr, valueLocals);
          },
          [&]() { s.emitArrayIndexOutOfBounds(); },
          s.error)) {
    return false;
  }
  return true;
}

// A struct whose fields are all one scalar kind lives as an array local, a pointer to its slots. Initialized from
// another such binding or from an element it gets slots of its own, so a write to either leaves the other intact;
// a temporary is taken over as is.
std::optional<bool> tryLowerScalarStructPlaceBinding(const StatementServices &s,
                                                     const Expr &stmt,
                                                     const Expr &init,
                                                     LocalInfo &info,
                                                     LocalMap &localsIn) {
  if (info.kind == LocalInfo::Kind::Array && info.structFieldCount > 0 &&
      !info.structTypeName.empty() &&
      ir_lowerer::isScalarStructPlaceSource(
          init, localsIn, info.structTypeName, s.isTemporaryStructCopySource(init, localsIn))) {
    StructSlotLayout layout;
    if (!s.resolveStructSlotLayout(info.structTypeName, layout)) {
      return false;
    }
    if (!s.emitExpr(init, localsIn)) {
      return false;
    }
    const int32_t srcPtrLocal = s.allocTempLocal();
    s.function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal)});
    const int32_t baseLocal = s.nextLocal;
    s.nextLocal += layout.totalSlots;
    if (!s.emitStructCopySlots(baseLocal, srcPtrLocal, layout.totalSlots)) {
      return false;
    }
    info.index = s.nextLocal++;
    s.function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
    s.function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
    localsIn.emplace(stmt.name(), info);
    return true;
  }
  return std::nullopt;
}

} // namespace

std::optional<bool>
tryLowerBindingStatement(const StatementServices &s, const Expr &stmt, LocalMap &localsIn) {
  if (!stmt.isBinding) {
    return std::nullopt;
  }
  if (stmt.args().size() != 1) {
    s.error = "binding requires exactly one argument";
    return false;
  }
  if (localsIn.count(stmt.name()) > 0) {
    s.error = "binding redefines existing name: " + stmt.name();
    return false;
  }
  const Expr &init = stmt.args().front();
  if (const std::optional<bool> uninitialized =
          tryLowerUninitializedBinding(s, stmt, init, localsIn);
      uninitialized.has_value()) {
    return uninitialized;
  }
  Expr semanticLocalAutoBindingExpr;
  const Expr *bindingTypeExpr = &stmt;
  if (!resolveBindingTypeExpr(s, stmt, semanticLocalAutoBindingExpr, bindingTypeExpr)) {
    return false;
  }
  if (const std::optional<bool> taskSpawnResult = ir_lowerer::tryLowerTaskSpawnBinding(
          stmt, *bindingTypeExpr, init, localsIn, s.taskSpawnBindingServices);
      taskSpawnResult.has_value()) {
    return *taskSpawnResult;
  }
  const StatementBindingTypeInfo bindingTypeInfo = inferStatementBindingTypeInfo(
      *bindingTypeExpr,
      init,
      localsIn,
      s.hasExplicitBindingTypeTransform,
      s.bindingKind,
      s.bindingValueKind,
      s.inferExprKind,
      [&](const Expr &callExpr) { return s.resolveDefinitionCall(callExpr); },
      s.callResolutionAdapters.semanticProgram,
      &s.callResolutionAdapters.semanticProductTargets.semanticIndex);
  LocalInfo::Kind kind = bindingTypeInfo.kind;
  LocalInfo::ValueKind valueKind = bindingTypeInfo.valueKind;
  std::string structTypeName = bindingTypeInfo.structTypeName;
  LocalInfo info;
  if (!ir_lowerer::buildBindingLocalInfo(
          {stmt, *bindingTypeExpr, init, localsIn, bindingTypeExpr != &stmt},
          bindingTypeInfo,
          s.bindingLocalInfoServices,
          info)) {
    return false;
  }
  valueKind = info.valueKind;
  const Expr &bindingTypeExprRef = *bindingTypeExpr;
  applyWrappedStdlibResultSumBindingInfo(s, stmt, bindingTypeExprRef, info);
  if (const Definition *sumDef =
          resolveBindingSumDefinition(s, stmt, init, bindingTypeExprRef, info)) {
    return lowerSumBinding(s, stmt, init, *sumDef, info, localsIn);
  }
  inferBindingStructType(s, stmt, init, bindingTypeExprRef, info);
  if (info.kind == LocalInfo::Kind::Value && !info.structTypeName.empty()) {
    return lowerStructBinding(s, stmt, init, info, localsIn);
  }
  if (valueKind == LocalInfo::ValueKind::String && kind == LocalInfo::Kind::Value) {
    return lowerStringBinding(s, stmt, init, localsIn);
  }
  if (valueKind == LocalInfo::ValueKind::Unknown && !hasKeyValueKinds(info) &&
      kind != LocalInfo::Kind::Array && kind != LocalInfo::Kind::Vector &&
      info.structTypeName.empty() && !info.isSoaVector && info.kind != LocalInfo::Kind::Pointer &&
      info.kind != LocalInfo::Kind::Reference) {
    s.error = "native backend requires typed bindings";
    return false;
  }
  if (const std::optional<bool> scalarStruct =
          tryLowerScalarStructPlaceBinding(s, stmt, init, info, localsIn);
      scalarStruct.has_value()) {
    return scalarStruct;
  }
  return ir_lowerer::lowerValueBindingInit(
      stmt,
      init,
      bindingTypeExprRef,
      info,
      localsIn,
      s.setupStage,
      ir_lowerer::ValueBindingServices{
          [&](const Expr &e, const LocalMap &m) { return s.emitExpr(e, m); },
          [&](const Expr &e) { return s.resolveDefinitionCall(e); },
          [&](const Expr &e, const LocalMap &m) { return s.resolveMethodCallDefinition(e, m); },
          [&](const Expr &e, const LocalMap &m) { return s.isTemporaryStructCopySource(e, m); },
          [&]() { return s.allocTempLocal(); },
          [&](const LocalInfo &i, const Expr &e) {
            return initializerMakesFreshSoa(s, i, e, localsIn);
          },
          [&](const LocalInfo &i, const Expr &e) {
            return initializerMakesFreshBuiltinVector(s, i, e, localsIn);
          },
          ir_lowerer::BuiltinVectorBindingServices{
              s.defMap,
              s.resolveStructTypeName,
              s.resolveStructSlotLayout,
              s.emitStructCopySlots,
              [&]() { return s.allocTempLocal(); },
              s.emitInlineDefinitionCall,
              [&](const Expr &e, const LocalMap &m) { return s.isTemporaryStructCopySource(e, m); },
              [&](const Expr &e, const LocalMap &m) {
                return s.isPlaceInStatementVectorTemporary(e, m);
              }}},
      s.error);
}

} // namespace primec::ir_lowerer
