#include "core/IrLowererFunctionEmitter.h"
#include "structs/IrLowererCLayoutStruct.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "bindings/IrLowererBindingStatement.h"

#include "statements/IrLowererStatementContext.h"
#include "structs/IrLowererStructBinding.h"
#include "structs/IrLowererSumBinding.h"
#include "bindings/IrLowererStorageBinding.h"
#include "bindings/IrLowererBindingCopyInit.h"
#include "bindings/IrLowererBindingInit.h"
#include "bindings/IrLowererBindingLocalInfo.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "bindings/IrLowererBindingValueInit.h"
#include "collections/IrLowererBindingVectorTail.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirBindingTypes.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererSemanticTypeRef.h"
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
#include "bindings/IrLowererStorageResolution.h"
#include "primec/ir/Ir.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

using StructSlotLayout = StructSlotLayoutInfo;

// The expression whose transforms spell the binding's type: the statement itself, or a copy that spells the type the
// semantic product recorded for a local declared `auto`. False with the error set when the product has no fact.
bool resolveBindingTypeExpr(const StatementServices &s,
                            const HirExprView &stmt,
                            HirBuiltExpr &semanticLocalAutoBindingExpr,
                            HirExprPtr &bindingTypeExpr) {
  auto isLocalAutoBindingCandidate = [&](const HirExprView &bindingExpr) {
    std::string explicitTypeName;
    std::vector<std::string> explicitTemplateArgs;
    if (!extractFirstBindingTypeTransform(bindingExpr, explicitTypeName, explicitTemplateArgs)) {
      return true;
    }
    return trimTemplateTypeText(explicitTypeName) == "auto";
  };
  bindingTypeExpr = HirExprPtr(stmt);
  if (hasHirPublishedFacts() && stmt.semanticNodeId != 0 && isLocalAutoBindingCandidate(stmt)) {
    std::string bindingTypeText;
    findHirLocalAutoTypeText(stmt, bindingTypeText);
    if (bindingTypeText.empty()) {
      const std::string scopePath =
          s.activeInlineContext != nullptr ? s.activeInlineContext->defPath : s.function.name;
      s.error = "missing semantic-product local-auto fact: " + scopePath + " -> local " +
                (stmt.name().empty() ? std::string("<unnamed>") : stmt.name());
      return false;
    }
    semanticLocalAutoBindingExpr = stmt.toExpr();
    semanticLocalAutoBindingExpr.markRewritten();
    semanticLocalAutoBindingExpr.mutableTransforms().clear();
    HirBuiltTransform semanticTypeTransform =
        makeSemanticTypeTransform(InvalidTypeId, bindingTypeText);
    semanticLocalAutoBindingExpr.mutableTransforms().push_back(std::move(semanticTypeTransform));
    bindingTypeExpr = &semanticLocalAutoBindingExpr;
  }
  return true;
}

// A `string` value local: the initializer is a literal, a string value or an entry argument.
bool lowerStringBinding(const StatementServices &s,
                        const HirExprView &stmt,
                        const HirExprView &init,
                        LocalMap &localsIn) {
  if (!ir_lowerer::emitStringStatementBindingInitializer(
          stmt,
          init,
          localsIn,
          s.nextLocal,
          s.function.instructions,
          [&](const HirExprView &bindingExpr) { return s.isBindingMutable(bindingExpr); },
          [&](const std::string &decoded) { return s.internString(decoded); },
          [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
            return s.emitExpr(valueExpr, valueLocals);
          },
          [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
            return s.inferExprKind(valueExpr, valueLocals);
          },
          [&]() { return s.allocTempLocal(); },
          [&](const HirExprView &entryArgsExpr, const LocalMap &valueLocals) {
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
                                                     const HirExprView &stmt,
                                                     const HirExprView &init,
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
    IrLowererFunctionEmitter(s.function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
    const int32_t baseLocal = s.nextLocal;
    s.nextLocal += layout.totalSlots;
    if (!s.emitStructCopySlots(baseLocal, srcPtrLocal, layout.totalSlots)) {
      return false;
    }
    info.index = s.nextLocal++;
    IrLowererFunctionEmitter(s.function.instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
    IrLowererFunctionEmitter(s.function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(info.index));
    localsIn.emplace(stmt.name(), info);
    return true;
  }
  return std::nullopt;
}

} // namespace

std::optional<bool>
tryLowerBindingStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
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
  const HirExprView init = stmt.args().front();
  if (const std::optional<bool> uninitialized =
          tryLowerUninitializedBinding(s, stmt, init, localsIn);
      uninitialized.has_value()) {
    return uninitialized;
  }
  HirBuiltExpr semanticLocalAutoBindingExpr;
  HirExprPtr bindingTypeExpr = HirExprPtr(stmt);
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
      s.bindingKind,
      s.bindingValueKind,
      s.inferExprKind,
      [&](const HirExprView &callExpr) { return s.resolveDefinitionCall(callExpr); });
  LocalInfo::Kind kind = bindingTypeInfo.kind;
  LocalInfo::ValueKind valueKind = bindingTypeInfo.valueKind;
  std::string structTypeName = bindingTypeInfo.structTypeName;
  LocalInfo info;
  if (!ir_lowerer::buildBindingLocalInfo(
          {stmt, *bindingTypeExpr, init, localsIn, bindingTypeExpr != HirExprPtr(stmt)},
          bindingTypeInfo,
          s.bindingLocalInfoServices,
          info)) {
    return false;
  }
  valueKind = info.valueKind;
  const HirExprView bindingTypeExprRef = *bindingTypeExpr;
  applyWrappedStdlibResultSumBindingInfo(s, stmt, bindingTypeExprRef, info);
  if (HirDefinitionPtr sumDef =
          resolveBindingSumDefinition(s, stmt, init, bindingTypeExprRef, info)) {
    return lowerSumBinding(s, stmt, init, *sumDef, info, localsIn);
  }
  inferBindingStructType(s, stmt, init, bindingTypeExprRef, info);
  if (const std::optional<bool> cLayout =
          tryLowerCLayoutStructBinding(s, stmt, init, info, localsIn);
      cLayout.has_value()) {
    return cLayout;
  }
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
          [&](const HirExprView &e, const LocalMap &m) { return s.emitExpr(e, m); },
          [&](const HirExprView &e) { return s.resolveDefinitionCall(e); },
          [&](const HirExprView &e, const LocalMap &m) {
            return s.resolveMethodCallDefinition(e, m);
          },
          [&](const HirExprView &e, const LocalMap &m) {
            return s.isTemporaryStructCopySource(e, m);
          },
          [&]() { return s.allocTempLocal(); },
          [&](const LocalInfo &i, const HirExprView &e) {
            return initializerMakesFreshSoa(s, i, e, localsIn);
          },
          [&](const LocalInfo &i, const HirExprView &e) {
            return initializerMakesFreshBuiltinVector(s, i, e, localsIn);
          },
          ir_lowerer::BuiltinVectorBindingServices{s.defMap,
                                                   s.resolveStructTypeName,
                                                   s.resolveStructSlotLayout,
                                                   s.emitStructCopySlots,
                                                   [&]() { return s.allocTempLocal(); },
                                                   s.emitInlineDefinitionCall,
                                                   [&](const HirExprView &e, const LocalMap &m) {
                                                     return s.isTemporaryStructCopySource(e, m);
                                                   },
                                                   [&](const HirExprView &e, const LocalMap &m) {
                                                     return s.isPlaceInStatementVectorTemporary(e,
                                                                                                m);
                                                   }}},
      s.error);
}

} // namespace primec::ir_lowerer
