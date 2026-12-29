#include "core/IrLowererFunctionEmitter.h"
#include "bindings/IrLowererStorageBinding.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "bindings/IrLowererBindingCopyInit.h"
#include "bindings/IrLowererBindingInit.h"
#include "bindings/IrLowererBindingLocalInfo.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "bindings/IrLowererBindingValueInit.h"
#include "collections/IrLowererBindingVectorTail.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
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

using StructSlotLayout = StructSlotLayoutInfo;

std::optional<bool> tryLowerUninitializedBinding(const StatementServices &s,
                                                 const HirExprView &stmt,
                                                 const HirExprView &init,
                                                 LocalMap &localsIn) {
  std::string uninitializedType;
  if (!extractUninitializedTemplateArg(stmt, uninitializedType) &&
      init.kind() == HirExprKind::Call && !init.isMethodCall &&
      isSimpleCallName(init, "uninitialized") && init.templateArgs().size() == 1) {
    uninitializedType = trimTemplateTypeText(init.templateArgs().front());
  }
  if (!uninitializedType.empty()) {
    if (HirDefinitionPtr sumDef = s.sumHelpers.resolveSumDefinitionForTypeText(
            uninitializedType, stmt.namespacePrefix())) {
      int32_t totalSlots = 0;
      if (!s.sumHelpers.loweredSumSlotCount(*sumDef, totalSlots)) {
        if (!s.error.empty()) {
          return false;
        }
        if (const HirSumVariant *unsupportedVariant =
                s.sumHelpers.firstUnsupportedSumPayloadVariant(*sumDef);
            unsupportedVariant != nullptr) {
          s.error = s.sumHelpers.unsupportedSumPayloadError(*sumDef, *unsupportedVariant);
        } else {
          s.error = "native backend does not support sum payload type on " + sumDef->fullPath;
        }
        return false;
      }
      LocalInfo info;
      info.isMutable = s.isBindingMutable(stmt);
      info.isUninitializedStorage = true;
      info.kind = LocalInfo::Kind::Value;
      info.structTypeName = sumDef->fullPath;
      info.structSlotCount = totalSlots;
      const int32_t baseLocal = s.nextLocal;
      s.nextLocal += totalSlots;
      info.index = s.nextLocal++;
      s.sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
      IrLowererFunctionEmitter(s.function.instructions)
          .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
      IrLowererFunctionEmitter(s.function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(info.index));
      localsIn.emplace(stmt.name(), info);
      return true;
    }
    UninitializedTypeInfo uninitInfo;
    if (!s.resolveUninitializedTypeInfo(uninitializedType, stmt.namespacePrefix(), uninitInfo)) {
      if (s.error.empty()) {
        s.error =
            "native backend does not support uninitialized storage for type: " + uninitializedType;
      }
      return false;
    }
    LocalInfo info;
    info.isMutable = s.isBindingMutable(stmt);
    info.isUninitializedStorage = true;
    info.kind = uninitInfo.kind;
    info.valueKind = uninitInfo.valueKind;
    info.keyValueKeyKind = uninitInfo.keyValueKeyKind;
    info.keyValueValueKind = uninitInfo.keyValueValueKind;
    info.structTypeName = uninitInfo.structPath;
    if (info.kind == LocalInfo::Kind::Value && !info.structTypeName.empty()) {
      StructSlotLayout layout;
      if (!s.resolveStructSlotLayout(info.structTypeName, layout)) {
        return false;
      }
      const int32_t baseLocal = s.nextLocal;
      s.nextLocal += layout.totalSlots;
      info.index = s.nextLocal++;
      IrLowererFunctionEmitter(s.function.instructions)
          .emit(IrOpcode::PushI32,
                static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1)));
      IrLowererFunctionEmitter(s.function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
      IrLowererFunctionEmitter(s.function.instructions)
          .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
      IrLowererFunctionEmitter(s.function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(info.index));
      localsIn.emplace(stmt.name(), info);
      return true;
    }
    info.index = s.nextLocal++;
    IrOpcode zeroOp = IrOpcode::PushI32;
    uint64_t zeroImm = 0;
    if (!selectUninitializedStorageZeroInstruction(
            info.kind, info.valueKind, stmt.name(), zeroOp, zeroImm, s.error)) {
      return false;
    }
    IrLowererFunctionEmitter(s.function.instructions).emit(zeroOp, zeroImm);
    IrLowererFunctionEmitter(s.function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(info.index));
    localsIn.emplace(stmt.name(), info);
    return true;
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
