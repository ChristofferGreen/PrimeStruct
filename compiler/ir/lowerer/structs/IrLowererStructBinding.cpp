#include "structs/IrLowererStructBinding.h"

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

using StructSlotLayout = StructSlotLayoutInfo;

void inferBindingStructType(const StatementServices &s,
                            const Expr &stmt,
                            const Expr &init,
                            const Expr &bindingTypeExprRef,
                            LocalInfo &info) {
  if (info.kind == LocalInfo::Kind::Value && info.valueKind == LocalInfo::ValueKind::Unknown &&
      info.structTypeName.empty()) {
    if (init.kind() == Expr::Kind::Call) {
      if (const Definition *initCallee = s.resolveDefinitionCall(init);
          initCallee != nullptr && ir_lowerer::isStructDefinition(*initCallee)) {
        info.structTypeName = initCallee->fullPath;
        info.valueKind = LocalInfo::ValueKind::Int64;
      }
    }
    if (info.structTypeName.empty()) {
      for (const auto &transform : bindingTypeExprRef.transforms()) {
        if (transform.name == "effects" || transform.name == "capabilities" ||
            isBindingQualifierName(transform.name) || !transform.arguments.empty()) {
          continue;
        }
        std::string resolvedStructPath;
        if (s.resolveStructTypeName(transform.name, stmt.namespacePrefix(), resolvedStructPath)) {
          info.structTypeName = std::move(resolvedStructPath);
        } else if (transform.name == "ImageError" || transform.name == "/std/image/ImageError") {
          info.structTypeName = "/std/image/ImageError";
        } else if (transform.name == "ContainerError" ||
                   transform.name == primec::collection_helpers::kCanonicalContainerErrorType) {
          info.structTypeName = primec::collection_helpers::kCanonicalContainerErrorType;
        } else if (transform.name == "GfxError" || transform.name == "/std/gfx/GfxError" ||
                   transform.name == "/std/gfx/experimental/GfxError") {
          info.structTypeName = transform.name == "/std/gfx/experimental/GfxError"
                                    ? "/std/gfx/experimental/GfxError"
                                    : "/std/gfx/GfxError";
        }
        break;
      }
      if (!info.structTypeName.empty()) {
        info.valueKind = LocalInfo::ValueKind::Int64;
      }
    }
  }
}

bool lowerStructBinding(const StatementServices &s,
                        const Expr &stmt,
                        const Expr &init,
                        LocalInfo &info,
                        LocalMap &localsIn) {
  std::string initStruct = s.inferStructExprPath(init, localsIn);
  const Definition *initCallee = nullptr;
  if (init.kind() == Expr::Kind::Call) {
    initCallee = s.resolveDefinitionCall(init);
  }
  if (!ir_lowerer::resolveStructInitializerSurface(
          stmt,
          init,
          std::move(initStruct),
          ir_lowerer::StructInitializerServices{
              s.structNames, s.defMap, s.resolveStructTypeName, s.resolveExprPath},
          initCallee,
          info,
          s.error)) {
    return false;
  }
  // An owning struct local is destroyed when its scope ends unless it was moved out
  // (docs/spec/value-lifecycle.md): set its drop flag and register it with the scope.
  const auto registerOwnedStructLocal = [&](LocalInfo &ownedInfo) {
    ir_lowerer::registerOwnedStructLocal(
        s.setupStage,
        s.defMap,
        [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
          return s.resolveStructSlotLayout(path, layoutOut);
        },
        [&]() { return s.allocTempLocal(); },
        ownedInfo);
  };
  const std::function<void(LocalInfo &)> registerOwnedStruct = registerOwnedStructLocal;
  const ir_lowerer::BindingInitContext bindingInit{stmt,
                                                   init,
                                                   initCallee,
                                                   info,
                                                   localsIn,
                                                   s.nextLocal,
                                                   s.function.instructions,
                                                   s.emitExpr,
                                                   registerOwnedStruct};
  const ir_lowerer::BindingInitOutcome mapLikeOutcome =
      ir_lowerer::lowerMapLikeBindingInit(bindingInit);
  if (mapLikeOutcome == ir_lowerer::BindingInitOutcome::Failed) {
    return false;
  }
  if (mapLikeOutcome == ir_lowerer::BindingInitOutcome::Lowered) {
    return true;
  }
  StructSlotLayout layout;
  if (!s.resolveStructSlotLayout(info.structTypeName, layout)) {
    return false;
  }
  const int32_t baseLocal = s.nextLocal;
  s.nextLocal += layout.totalSlots;
  info.index = s.nextLocal++;
  s.function.instructions.push_back(
      {IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1))});
  s.function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});
  s.function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
  s.function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
  if (ir_lowerer::isOwnStructBraceConstructorInit(bindingInit)) {
    const ir_lowerer::BraceConstructorServices braceServices{
        s.structNames,
        [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
          return s.resolveStructSlotLayout(structPath, layoutOut);
        },
        [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
          return s.inferExprKind(candidateExpr, candidateLocals);
        },
        [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
          return s.inferStructExprPath(candidateExpr, candidateLocals);
        },
        [&](const Expr &fieldParam,
            const LocalMap &fieldLocals,
            LocalInfo &infoOut,
            std::string &errorOut) {
          return ir_lowerer::inferCallParameterLocalInfo(
              fieldParam,
              fieldLocals,
              s.isBindingMutable,
              s.hasExplicitBindingTypeTransform,
              s.bindingKind,
              s.bindingValueKind,
              s.inferExprKind,
              s.isFileErrorBinding,
              s.setReferenceArrayInfo,
              s.applyStructArrayInfo,
              s.applyStructValueInfo,
              s.isStringBinding,
              infoOut,
              errorOut,
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return s.resolveMethodCallDefinition(callExpr, callLocals);
              },
              [&](const Expr &callExpr) { return s.resolveDefinitionCall(callExpr); },
              [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
                return s.getReturnInfo(definitionPath, returnInfo);
              },
              s.callResolutionAdapters.semanticProgram,
              &s.callResolutionAdapters.semanticProductTargets.semanticIndex);
        },
        [&](int32_t destBase, int32_t srcPtrLocal, int32_t slotCount) {
          return s.emitStructCopySlots(destBase, srcPtrLocal, slotCount);
        },
        [&]() { return s.allocTempLocal(); },
        [&](const std::string &path) -> const Definition * {
          auto copyIt = s.defMap.find(path + "/Copy");
          return copyIt == s.defMap.end() ? nullptr : copyIt->second;
        },
        s.emitInlineDefinitionCall,
        [&](const Expr &argExpr, const LocalMap &argLocals) {
          return s.isTemporaryStructCopySource(argExpr, argLocals);
        },
        ir_lowerer::makeReturnedArrayFieldInit(s.function.instructions,
                                               s.allocTempLocal,
                                               s.setupStage.returnedArrayResult,
                                               s.resolveDefinitionCall)};
    return ir_lowerer::lowerBraceConstructorBindingInit(
        bindingInit, braceServices, baseLocal, s.error);
  }
  const ir_lowerer::StructCopyServices copyServices{
      [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
        return s.resolveStructSlotLayout(structPath, layoutOut);
      },
      [&](const Expr &valueExpr, const LocalMap &valueLocals) {
        return s.inferExprKind(valueExpr, valueLocals);
      },
      [&]() { return s.allocTempLocal(); },
      [&](int32_t destBase, int32_t srcPtrLocal, int32_t slotCount) {
        return s.emitStructCopySlots(destBase, srcPtrLocal, slotCount);
      },
      [&]() { s.emitArrayIndexOutOfBounds(); },
      [&](const std::string &path) -> const Definition * {
        auto copyIt = s.defMap.find(path + "/Copy");
        return copyIt == s.defMap.end() ? nullptr : copyIt->second;
      },
      s.emitInlineDefinitionCall,
      [&](const Expr &argExpr, const LocalMap &argLocals) {
        return s.isTemporaryStructCopySource(argExpr, argLocals);
      },
      [&](const Expr &callExpr, const LocalMap &callLocals) {
        return s.resolveMethodCallDefinition(callExpr, callLocals);
      },
      [&](const Expr &callExpr) { return s.resolveDefinitionCall(callExpr); },
      [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
        return s.getReturnInfo(definitionPath, returnInfo);
      },
      s.callResolutionAdapters.semanticProgram,
      &s.callResolutionAdapters.semanticProductTargets.semanticIndex};
  return ir_lowerer::lowerStructCopyBindingInit(
      bindingInit, copyServices, layout.totalSlots, baseLocal, s.error);
}

} // namespace primec::ir_lowerer
