#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererInlineBuiltinHelperCalls.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "collections/IrLowererCollectionTypeNames.h"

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
using count_access_detail::isCollectionVectorConstructor;
using count_access_detail::isInternalSoaMetadataInlineHelper;
using count_access_detail::isInternalSoaMetadataOwner;

namespace {

std::string extractCollectionParameterTypeName(const HirExprView &paramExpr) {
  for (const auto &transform : paramExpr.transforms()) {
    if (transform.name == "mut" || transform.name == "public" || transform.name == "private" ||
        transform.name == "static" || transform.name == "ctor_only" || transform.name == "shared" ||
        transform.name == "placement" || transform.name == "align" || transform.name == "packed" ||
        transform.name == "reflection" || transform.name == "effects" ||
        transform.name == "capabilities") {
      continue;
    }
    if (!transform.arguments.empty()) {
      continue;
    }
    if (transform.name == "args" && transform.templateArgs.size() == 1) {
      return trimTemplateTypeText(transform.templateArgs.front());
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

std::string extractCollectionReturnElementTypeName(const HirDefinitionView &definition,
                                                   const std::string &constructorCollectionName) {
  for (const auto &transform : definition.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(
            trimTemplateTypeText(transform.templateArgs.front()), base, argText) ||
        normalizeCollectionBindingTypeName(base) != constructorCollectionName) {
      continue;
    }
    std::vector<std::string> args;
    if (!splitTemplateArgs(argText, args) || args.size() != 1) {
      continue;
    }
    return trimTemplateTypeText(args.front());
  }
  return std::string{};
}

std::optional<bool> tryEmitCollectionVectorConstructorCall(const InlineCallContext &context) {
  const HirDefinitionView &callee = context.callee;
  const auto &callExpr = context.callExpr;
  const auto &callerLocals = context.callerLocals;
  auto &error = context.error;
  auto &function = context.function;
  auto &nextLocal = context.nextLocal;
  auto &resolveStringTableTarget = context.resolveStringTableTarget;
  auto &inferExprKind = context.inferExprKind;
  auto &resolveStructSlotLayout = context.resolveStructSlotLayout;
  auto &inferStructExprPath = context.inferStructExprPath;
  auto &emitExpr = context.emitExpr;
  if (isCollectionVectorConstructor(callee.fullPath)) {
    const std::string constructorCollectionName("vector");

    HirBuiltExpr collectionLiteralExpr = callExpr.toExpr();
    collectionLiteralExpr.setName(constructorCollectionName);
    collectionLiteralExpr.mutableNamespacePrefix().clear();
    collectionLiteralExpr.isMethodCall = false;
    collectionLiteralExpr.markRewritten();
    if (collectionLiteralExpr.templateArgs().empty() && !callee.parameters.empty()) {
      const std::string elementType = extractCollectionParameterTypeName(callee.parameters.front());
      if (!elementType.empty()) {
        collectionLiteralExpr.mutableTemplateArgs() = {elementType};
      }
    }
    if (collectionLiteralExpr.templateArgs().empty()) {
      const std::string elementType =
          extractCollectionReturnElementTypeName(callee, constructorCollectionName);
      if (!elementType.empty()) {
        collectionLiteralExpr.mutableTemplateArgs() = {elementType};
      }
    }
    std::string collectionName;
    if (getBuiltinCollectionName(collectionLiteralExpr, collectionName) &&
        collectionName == constructorCollectionName) {
      if (collectionLiteralExpr.templateArgs().size() != 1 &&
          !collectionLiteralExpr.args().empty()) {
        error = "collection literal requires exactly one template argument";
        return false;
      }
      LocalInfo::ValueKind elemKind =
          collectionLiteralExpr.templateArgs().size() == 1
              ? valueKindFromTypeName(collectionLiteralExpr.templateArgs().front())
              : LocalInfo::ValueKind::Unknown;
      if (elemKind == LocalInfo::ValueKind::Unknown && !collectionLiteralExpr.args().empty()) {
        elemKind = inferExprKind(collectionLiteralExpr.args().front(), callerLocals);
      }
      if (elemKind == LocalInfo::ValueKind::Unknown && !collectionLiteralExpr.args().empty()) {
        error = "native backend only supports numeric/bool/string collection literals";
        return false;
      }
      if (collectionLiteralExpr.args().size() >
          static_cast<size_t>(std::numeric_limits<int32_t>::max())) {
        error = "collection literal too large for native backend";
        return false;
      }
      const int32_t literalCount = static_cast<int32_t>(collectionLiteralExpr.args().size());
      StructSlotLayoutInfo vectorLayout;
      std::string vectorStructPath = inferStructExprPath(callExpr, callerLocals);
      if (vectorStructPath.empty()) {
        vectorStructPath = vectorBackingTypePath();
      }
      if (!resolveStructSlotLayout(vectorStructPath, vectorLayout)) {
        error = "native backend cannot resolve experimental collection record layout";
        return false;
      }
      VectorRecordFieldSlots vectorSlots;
      if (!resolveVectorRecordFieldSlotsFromLayout(vectorLayout, vectorSlots)) {
        error = "native backend cannot resolve experimental collection record fields";
        return false;
      }
      // A vector<u8> literal stores its elements packed, one byte each.
      const bool packedBytes = elemKind == LocalInfo::ValueKind::UInt8;
      const int32_t baseLocal = nextLocal;
      nextLocal += vectorSlots.totalSlots;
      emitVectorRecordHeader(function.instructions,
                             baseLocal,
                             vectorSlots,
                             literalCount,
                             literalCount,
                             literalCount,
                             literalCount == 0,
                             literalCount != 0,
                             packedBytes);

      for (size_t argIndex = 0; argIndex < collectionLiteralExpr.args().size(); ++argIndex) {
        const HirBuiltExpr &argExpr = collectionLiteralExpr.args()[argIndex];
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(baseLocal + vectorSlots.data));
        const uint64_t offsetBytes =
            static_cast<uint64_t>(argIndex) * (packedBytes ? 1u : IrSlotBytes);
        if (offsetBytes != 0) {
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI64, offsetBytes);
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
        }
        if (elemKind == LocalInfo::ValueKind::String) {
          int32_t stringIndex = -1;
          size_t length = 0;
          if (!resolveStringTableTarget(argExpr, callerLocals, stringIndex, length)) {
            error = "native backend requires collection literal string elements to "
                    "be string literals or literal-backed bindings";
            return false;
          }
          IrLowererFunctionEmitter(function.instructions)
              .emit(ir_lowerer::stringLiteralPushOp(IrOpcode::PushI32),
                    static_cast<uint64_t>(stringIndex));
        } else {
          const LocalInfo::ValueKind argKind = inferExprKind(argExpr, callerLocals);
          if (argKind == LocalInfo::ValueKind::Unknown || argKind == LocalInfo::ValueKind::String) {
            error = "native backend requires collection literal elements to be "
                    "numeric/bool values";
            return false;
          }
          if (argKind != elemKind) {
            error = "collection literal element type mismatch";
            return false;
          }
          if (!emitExpr(argExpr, callerLocals)) {
            return false;
          }
        }
        IrLowererFunctionEmitter(function.instructions)
            .emit(packedBytes ? IrOpcode::StoreU8 : IrOpcode::StoreIndirect, 0);
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Pop, 0);
      }
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
      return true;
    }
  }
  return std::nullopt;
}

std::optional<bool> tryEmitVectorFieldAccessorCall(const InlineCallContext &context) {
  const HirDefinitionView &callee = context.callee;
  const auto &callExpr = context.callExpr;
  const auto &callerLocals = context.callerLocals;
  const bool requireValue = context.requireValue;
  auto &function = context.function;
  auto &resolveStructSlotLayout = context.resolveStructSlotLayout;
  const std::optional<HirExprView> soleArgument =
      callExpr.args().size() == 1 ? std::optional<HirExprView>(callExpr.args().front())
                                  : std::nullopt;
  if (soleArgument.has_value() && soleArgument->kind() == HirExprKind::Name) {
    // `field_count` and `field_capacity` of a `Vector` read one field of the receiver record, which a local
    // of this frame holds by address: load that field instead of expanding the accessor body.
    const std::string_view accessorField = vectorFieldAccessorField(callee);
    const auto receiverIt = callerLocals.find(soleArgument->name());
    StructSlotLayoutInfo accessorLayout;
    const size_t ownerEnd = callee.fullPath.find_last_of('/');
    if (!accessorField.empty() && receiverIt != callerLocals.end() &&
        (receiverIt->second.kind == LocalInfo::Kind::Reference ||
         (receiverIt->second.kind == LocalInfo::Kind::Value &&
          !receiverIt->second.structTypeName.empty())) &&
        resolveStructSlotLayout(callee.fullPath.substr(0, ownerEnd), accessorLayout)) {
      int32_t fieldSlot = -1;
      for (const StructSlotFieldInfo &field : accessorLayout.fields) {
        if (field.name == accessorField) {
          fieldSlot = field.slotOffset;
        }
      }
      if (fieldSlot >= 0) {
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(receiverIt->second.index));
        if (fieldSlot != 0) {
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::PushI64, static_cast<uint64_t>(fieldSlot) * IrSlotBytes);
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
        }
        IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::LoadIndirect, 0);
        if (!requireValue) {
          IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Pop, 0);
        }
        return true;
      }
    }
  }
  return std::nullopt;
}

std::optional<bool> tryEmitSoaMetadataReadCall(const InlineCallContext &context) {
  const HirDefinitionView &callee = context.callee;
  const auto &callExpr = context.callExpr;
  const auto &callerLocals = context.callerLocals;
  auto &function = context.function;
  auto &emitExpr = context.emitExpr;
  const auto callLeafName = [](const HirExprView &expr) {
    return ir_lowerer::callLeafNameWithoutSuffix(expr);
  };
  if (callExpr.args().size() == 1 &&
      (isInternalSoaMetadataInlineHelper(callee.fullPath, "field_count") ||
       isInternalSoaMetadataInlineHelper(callee.fullPath, "field_capacity") ||
       (isInternalSoaMetadataOwner(callee.fullPath) &&
        (callLeafName(callExpr) == "field_count" || callLeafName(callExpr) == "field_capacity")))) {
    const HirExprView receiver = callExpr.args().front();
    if (receiver.kind() == HirExprKind::Name) {
      auto localIt = callerLocals.find(receiver.name());
      if (localIt != callerLocals.end()) {
        IrLowererFunctionEmitter(function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index));
      } else if (!emitExpr(receiver, callerLocals)) {
        return false;
      }
    } else if (!emitExpr(receiver, callerLocals)) {
      return false;
    }
    const uint64_t fieldOffset =
        (isInternalSoaMetadataInlineHelper(callee.fullPath, "field_capacity") ||
         callLeafName(callExpr) == "field_capacity")
            ? IrSlotBytes * 2
            : IrSlotBytes;
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI64, fieldOffset);
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::LoadIndirect, 0);
    return true;
  }
  return std::nullopt;
}

std::optional<bool> tryEmitSoaMetadataWriteCall(const InlineCallContext &context) {
  const HirDefinitionView &callee = context.callee;
  const auto &callExpr = context.callExpr;
  const auto &callerLocals = context.callerLocals;
  const bool requireValue = context.requireValue;
  auto &function = context.function;
  auto &emitArrayIndexOutOfBounds = context.emitArrayIndexOutOfBounds;
  auto &emitExpr = context.emitExpr;
  const auto callLeafName = [](const HirExprView &expr) {
    return ir_lowerer::callLeafNameWithoutSuffix(expr);
  };
  if (callExpr.args().size() == 2 &&
      (isInternalSoaMetadataInlineHelper(callee.fullPath, "set_field_count") ||
       isInternalSoaMetadataInlineHelper(callee.fullPath, "set_field_capacity") ||
       (isInternalSoaMetadataOwner(callee.fullPath) &&
        (callLeafName(callExpr) == "set_field_count" ||
         callLeafName(callExpr) == "set_field_capacity")))) {
    const HirExprView receiver = callExpr.args().front();
    const HirExprView value = callExpr.args()[1];
    auto emitBoundsTrapIfStackTrue = [&]() {
      const size_t okJump = IrLowererFunctionEmitter(function.instructions).currentPosition();
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);
      emitArrayIndexOutOfBounds();
      patchJumpToHere(function, okJump);
    };
    auto emitReceiverAddress = [&](uint64_t slotOffset) {
      if (receiver.kind() == HirExprKind::Name) {
        auto localIt = callerLocals.find(receiver.name());
        if (localIt != callerLocals.end()) {
          IrLowererFunctionEmitter(function.instructions)
              .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index));
        } else if (!emitExpr(receiver, callerLocals)) {
          return false;
        }
      } else if (!emitExpr(receiver, callerLocals)) {
        return false;
      }
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI64, slotOffset);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
      return true;
    };
    auto emitReceiverLoad = [&](uint64_t slotOffset) {
      if (!emitReceiverAddress(slotOffset)) {
        return false;
      }
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::LoadIndirect, 0);
      return true;
    };

    if (!emitExpr(value, callerLocals)) {
      return false;
    }
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CmpLtI32, 0);
    emitBoundsTrapIfStackTrue();

    if (isInternalSoaMetadataInlineHelper(callee.fullPath, "set_field_count") ||
        callLeafName(callExpr) == "set_field_count") {
      if (!emitExpr(value, callerLocals) || !emitReceiverLoad(IrSlotBytes * 2)) {
        return false;
      }
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CmpGtI32, 0);
      emitBoundsTrapIfStackTrue();
      if (!emitReceiverAddress(IrSlotBytes) || !emitExpr(value, callerLocals)) {
        return false;
      }
    } else {
      if (!emitReceiverLoad(IrSlotBytes) || !emitExpr(value, callerLocals)) {
        return false;
      }
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CmpGtI32, 0);
      emitBoundsTrapIfStackTrue();
      if (!emitExpr(value, callerLocals)) {
        return false;
      }
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 1073741823);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CmpGtI32, 0);
      emitBoundsTrapIfStackTrue();
      if (!emitReceiverAddress(IrSlotBytes * 2) || !emitExpr(value, callerLocals)) {
        return false;
      }
    }
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::StoreIndirect, 0);
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Pop, 0);
    if (requireValue) {
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI32, 0);
    }
    return true;
  }
  return std::nullopt;
}

} // namespace

std::optional<bool> tryEmitInlineBuiltinHelperCall(const InlineCallContext &context) {
  using Rule = std::optional<bool> (*)(const InlineCallContext &);
  static const Rule Rules[] = {tryEmitCollectionVectorConstructorCall,
                               tryEmitVectorFieldAccessorCall,
                               tryEmitSoaMetadataReadCall,
                               tryEmitSoaMetadataWriteCall};
  for (const Rule rule : Rules) {
    if (const std::optional<bool> emitted = rule(context); emitted.has_value()) {
      return emitted;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
