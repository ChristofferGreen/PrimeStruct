#include "core/IrLowererFunctionEmitter.h"
#include "statements/IrLowererReturnShapes.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererMadeStructNames.h"

#include "collections/IrLowererCollectionRecordShapes.h"
#include "inference/IrLowererLowerInferenceSharedHelpers.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "flow/IrLowererFlowHelpers.h"
#include "results/IrLowererResultHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/BuiltinGenericTypes.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

std::string packedResultStructValuePath(const HirDefinitionView &def,
                                        const std::unordered_set<std::string> &structNames) {
  for (const HirExprTransformView transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string base;
    std::string argText;
    std::vector<std::string> args;
    if (!splitTemplateTypeName(
            trimTemplateTypeText(transform.templateArgs.front()), base, argText) ||
        trimTemplateTypeText(base) != "Result" || !splitTopLevelTemplateArgs(argText, args) ||
        args.size() != 2) {
      return {};
    }
    const std::string value = trimTemplateTypeText(args.front());
    std::string path;
    std::string valueBase;
    std::string valueArgText;
    std::vector<std::string> valueArgs;
    if (splitTemplateTypeName(value, valueBase, valueArgText)) {
      // A generic struct (`Buffer<i32>`): the specialization is the struct whose path ends with the leaf of the
      // generic and the suffix of its type arguments.
      const std::string leaf =
          "/" + trimTemplateTypeText(valueBase.substr(valueBase.find_last_of('/') + 1));
      if (leaf == "/Buffer") {
        // A `Buffer` is an array of the producer's frame (count and elements), not a block of a fixed size.
        return {};
      }
      if (!splitTopLevelTemplateArgs(valueArgText, valueArgs)) {
        return {};
      }
      const std::string suffix = mangleTemplateTypeArgsSuffix(valueArgs);
      for (const std::string &candidate : structNames) {
        if (candidate.size() > suffix.size() + leaf.size() &&
            candidate.compare(candidate.size() - suffix.size(), suffix.size(), suffix) == 0 &&
            candidate.compare(candidate.size() - suffix.size() - leaf.size(), leaf.size(), leaf) ==
                0 &&
            (path.empty() || candidate < path)) {
          path = candidate;
        }
      }
    } else if (!isSupportedScalarTypeName(value)) {
      path = resolveStructTypeName(value, def.namespacePrefix, structNames);
    }
    return path.rfind(collection_helpers::kCanonicalCollectionsRoot, 0) == 0 ? std::string{} : path;
  }
  return {};
}

void materializePackedSingleSlotPayload(
    std::vector<IrInstruction> &instructions,
    const std::string &structType,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    int32_t &nextLocal,
    const Int32ProviderFn &allocTempLocal) {
  PackedResultStructPayloadInfo payloadInfo;
  if (!resolvePackedResultStructPayloadInfo(structType, resolveStructSlotLayout, payloadInfo) ||
      !payloadInfo.isPackedSingleSlot) {
    return;
  }
  const int32_t baseLocal = nextLocal;
  nextLocal += payloadInfo.slotCount;
  const int32_t ptrLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::PushI32,
            static_cast<uint64_t>(static_cast<int32_t>(payloadInfo.slotCount - 1)));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + payloadInfo.fieldOffset));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
}

void emitPackedResultBlockReturnValue(
    std::vector<IrInstruction> &instructions,
    int32_t valueLocal,
    int32_t callerBlockLocal,
    int32_t slots,
    const std::function<bool(int32_t, int32_t, int32_t)> &copyFromPtrs) {
  constexpr uint64_t HalfShift = 4294967296ull;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(valueLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valueLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valueLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, HalfShift);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::DivI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, HalfShift);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::SubI64, 0);
  const size_t jumpError = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  (void)copyFromPtrs(callerBlockLocal, valueLocal, slots);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(callerBlockLocal));
  const size_t jumpEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
  patchJumpToHere(instructions, jumpError);
  // The error is rebuilt from its code: the frame-address validation follows adds and subtracts only.
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valueLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, HalfShift);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::DivI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, HalfShift);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI64, 0);
  patchJumpToHere(instructions, jumpEnd);
}

ActionFn makePackedResultBlockReturnAdjust(
    int32_t slots,
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    int32_t callerBlockLocal,
    const std::function<bool(int32_t, int32_t, int32_t)> &copyFromPtrs) {
  if (slots <= 0) {
    return {};
  }
  return [&instructions, &allocTempLocal, &copyFromPtrs, slots, callerBlockLocal]() {
    emitPackedResultBlockReturnValue(
        instructions, allocTempLocal(), callerBlockLocal, slots, copyFromPtrs);
  };
}

int32_t
realCallPackedResultSlots(const HirDefinitionView &def,
                          const std::unordered_set<std::string> &structNames,
                          const std::function<bool(const std::string &, StructSlotLayoutInfo &)>
                              &resolveStructSlotLayout) {
  const std::string payloadPath = packedResultStructValuePath(def, structNames);
  if (payloadPath.empty()) {
    return 0;
  }
  PackedResultStructPayloadInfo payloadInfo;
  if (!resolvePackedResultStructPayloadInfo(payloadPath, resolveStructSlotLayout, payloadInfo) ||
      payloadInfo.isPackedSingleSlot) {
    return 0;
  }
  return payloadInfo.slotCount;
}

bool isBuiltinFilePackedResultCall(const HirExprView &expr, const LocalMap &locals) {
  if (expr.kind() != HirExprKind::Call) {
    return false;
  }
  if (!expr.isMethodCall) {
    return expr.args().size() == 1 &&
           isBuiltinFileHandleCall(expr.templateArgs().size(),
                                   expr.name() == "File" ? "/File" : expr.name());
  }
  if (expr.args().empty() || expr.args().front().kind() != HirExprKind::Name ||
      !isInferenceFileHandleMethodName(expr.name())) {
    return false;
  }
  const auto receiverIt = locals.find(expr.args().front().name());
  return receiverIt != locals.end() && receiverIt->second.isFileHandle;
}

bool isPackedResultReturnValue(
    const HirExprView &valueExpr,
    const LocalMap &locals,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const HirDefinitionView &)> &returnsStdlibResultSum,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructPath,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferKind) {
  if (valueExpr.kind() == HirExprKind::Name) {
    const auto localIt = locals.find(valueExpr.name());
    if (localIt == locals.end() || !localIt->second.structTypeName.empty() ||
        localIt->second.kind != LocalInfo::Kind::Value) {
      return false;
    }
    if (localIt->second.isResult) {
      return true;
    }
  } else if (valueExpr.kind() == HirExprKind::Call) {
    if (isBuiltinFilePackedResultCall(valueExpr, locals)) {
      return true;
    }
    if (HirDefinitionPtr callee = resolveDefinitionCall(valueExpr);
        callee != nullptr && returnsStdlibResultSum(*callee)) {
      return false;
    }
  } else if (valueExpr.kind() != HirExprKind::Literal) {
    return false;
  }
  if (!inferStructPath(valueExpr, locals).empty()) {
    return false;
  }
  const LocalInfo::ValueKind kind = inferKind(valueExpr, locals);
  return kind == LocalInfo::ValueKind::Int32 || kind == LocalInfo::ValueKind::Int64 ||
         (kind == LocalInfo::ValueKind::UInt64 || kind == LocalInfo::ValueKind::UInt8);
}

bool isTaskVectorWait(const HirExprView &expr, const LocalMap &locals) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || expr.name() != "wait" ||
      expr.args().size() != 1 || expr.args().front().kind() != HirExprKind::Name) {
    return false;
  }
  const auto handleIt = locals.find(expr.args().front().name());
  return handleIt != locals.end() && !handleIt->second.taskResultVectorElementText.empty();
}

bool definitionReturnsBuiltinVector(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                                    const std::string &path) {
  const auto it = defMap.find(path);
  return it != defMap.end() && it->second != nullptr &&
         !declaredBuiltinVectorReturnElementText(*it->second).empty();
}

bool emitRealCallVectorReturn(
    const HirExprView &returnStmt,
    const LocalMap &locals,
    int32_t resultBlockLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    HirBuiltExpr &rewrittenStmt,
    LocalMap &rewrittenLocals,
    std::string &error) {
  constexpr int32_t VectorRecordSlots = 5;
  const HirExprView valueExpr = returnStmt.args().front();
  const auto vectorIt =
      valueExpr.kind() == HirExprKind::Name ? locals.find(valueExpr.name()) : locals.end();
  if (vectorIt == locals.end() || vectorIt->second.kind != LocalInfo::Kind::Vector ||
      vectorIt->second.dropFlagLocal < 0) {
    error = "a real call that returns a vector returns a local vector that owns its buffer";
    return false;
  }
  const int32_t srcPtrLocal = allocTempLocal();
  if (!emitExpr(valueExpr, locals)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
  if (!emitStructCopyFromPtrs(instructions, resultBlockLocal, srcPtrLocal, VectorRecordSlots)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(vectorIt->second.dropFlagLocal));
  rewrittenLocals = locals;
  LocalInfo returnInfo;
  returnInfo.kind = LocalInfo::Kind::Value;
  returnInfo.valueKind = LocalInfo::ValueKind::Int64;
  returnInfo.index = resultBlockLocal;
  const std::string tempName = "__native_return_vector_" + std::to_string(srcPtrLocal);
  rewrittenLocals.emplace(tempName, returnInfo);
  rewrittenStmt = returnStmt.toExpr();
  HirBuiltExpr nameExpr;
  nameExpr.setKind(HirExprKind::Name);
  nameExpr.setName(tempName);
  markLowererMadeLocalName(nameExpr, rewrittenLocals);
  rewrittenStmt.mutableArgs().front() = std::move(nameExpr);
  return true;
}

bool emitSumStorageReturn(int32_t ptrLocal,
                          int32_t totalSlots,
                          int32_t realCallResultBlockLocal,
                          const std::optional<ReturnStatementInlineContext> &inlineContext,
                          std::vector<IrInstruction> &instructions,
                          const std::function<bool(int32_t, int32_t, int32_t)> &copyFromPtrs,
                          const SharedReturnExitFn &emitSharedReturn,
                          const std::function<void()> &cleanupAll,
                          bool &sawReturn,
                          std::string &error) {
  if (realCallResultBlockLocal >= 0 && !inlineContext.has_value()) {
    if (!copyFromPtrs(realCallResultBlockLocal, ptrLocal, totalSlots)) {
      return false;
    }
    ptrLocal = realCallResultBlockLocal;
  }
  if (inlineContext.has_value()) {
    if (inlineContext->returnLocal < 0) {
      error = "native backend missing inline return local";
      return false;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(inlineContext->returnLocal));
    const size_t jumpIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
    if (inlineContext->returnJumps != nullptr) {
      inlineContext->returnJumps->push_back(jumpIndex);
    }
    return true;
  }
  if (!emitSharedReturn(IrOpcode::ReturnI64, ptrLocal)) {
    cleanupAll();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ReturnI64, 0);
  }
  sawReturn = true;
  return true;
}

} // namespace primec::ir_lowerer
