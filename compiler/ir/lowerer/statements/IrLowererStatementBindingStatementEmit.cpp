#include "core/IrLowererFunctionEmitter.h"
#include "statements/IrLowererStatementBindingInternal.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererSharedTypes.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "access/IrLowererIndexKindHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "strings/IrLowererStringCallHelpers.h"
#include "strings/IrLowererStringLiteralHelpers.h"
#include "bindings/IrLowererStorageResolution.h"

#include <optional>

namespace primec::ir_lowerer {

bool emitStringStatementBindingInitializer(
    const HirExprView &stmt,
    const HirExprView &init,
    LocalMap &localsIn,
    int32_t &nextLocal,
    std::vector<IrInstruction> &instructions,
    const ExprPredicateFn &isBindingMutable,
    const std::function<int32_t(const std::string &)> &internString,
    const ExprLocalsPredicateFn &emitExpr,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<int32_t()> &allocTempLocal,
    const ExprLocalsPredicateFn &isEntryArgsName,
    const std::function<void()> &emitArrayIndexOutOfBounds,
    std::string &error) {
  int32_t index = -1;
  LocalInfo::StringSource source = LocalInfo::StringSource::None;
  bool argvChecked = true;
  if (!emitStringValueForCallFromLocals(
          init,
          localsIn,
          internString,
          [&](IrOpcode op, uint64_t imm) { IrLowererFunctionEmitter(instructions).emit(op, imm); },
          [&](const HirExprView &expr, std::string &accessName) {
            if (getBuiltinArrayAccessName(expr, accessName)) {
              return true;
            }
            if (expr.name() == "at" || expr.name() == "/at") {
              accessName = "at";
              return true;
            }
            if (expr.name() == "at_unsafe" || expr.name() == "/at_unsafe") {
              accessName = "at_unsafe";
              return true;
            }
            return false;
          },
          [&](const HirExprView &expr) { return isEntryArgsName(expr, localsIn); },
          [&](const HirExprView &indexExpr,
              const std::string &accessName,
              StringIndexOps &ops,
              std::string &errorOut) {
            LocalInfo::ValueKind indexKind = normalizeIndexKind(inferExprKind(indexExpr, localsIn));
            if (!isSupportedIndexKind(indexKind)) {
              errorOut = "native backend requires integer indices for " + accessName;
              return false;
            }
            ops.pushZero = pushZeroForIndex(indexKind);
            ops.cmpLt = cmpLtForIndex(indexKind);
            ops.cmpGe = cmpGeForIndex(indexKind);
            ops.skipNegativeCheck = ((indexKind == LocalInfo::ValueKind::UInt64 || indexKind == LocalInfo::ValueKind::UInt8));
            return true;
          },
          [&](const HirExprView &expr) { return emitExpr(expr, localsIn); },
          [&](const HirExprView &expr) {
            return inferExprKind(expr, localsIn) == LocalInfo::ValueKind::String;
          },
          [&](const HirExprView &expr) { return inferExprKind(expr, localsIn); },
          allocTempLocal,
          [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
          [&](size_t indexToPatch, int32_t target) {
            patchJumpTarget(instructions, indexToPatch, static_cast<uint64_t>(target));
          },
          emitArrayIndexOutOfBounds,
          source,
          index,
          argvChecked,
          error)) {
    return false;
  }

  LocalInfo info;
  info.index = nextLocal++;
  info.isMutable = isBindingMutable(stmt);
  info.kind = LocalInfo::Kind::Value;
  info.valueKind = LocalInfo::ValueKind::String;
  info.stringSource = source;
  info.stringIndex = index;
  info.argvChecked = argvChecked;

  localsIn.emplace(stmt.name(), info);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(info.index));
  return true;
}

UninitializedStorageInitDropEmitResult tryEmitUninitializedStorageInitDropStatement(
    const HirExprView &stmt,
    LocalMap &localsIn,
    std::vector<IrInstruction> &instructions,
    const ResolveUninitializedStorageForStatementFn &resolveUninitializedStorage,
    const ExprLocalsPredicateFn &emitExpr,
    const ResolveStructSlotLayoutForStatementFn &resolveStructSlotLayout,
    const std::function<int32_t()> &allocTempLocal,
    const EmitStructCopyFromPtrsForStatementFn &emitStructCopyFromPtrs,
    const ResolveDefinitionCallForStatementFn &resolveDefinitionCall,
    std::string &error,
    const EmitUninitializedStorageDropFromPtrForStatementFn &emitDropFromPtr,
    const EmitBuiltinVectorSlotInitForStatementFn &emitBuiltinVectorSlotInit) {
  (void)resolveDefinitionCall;
  if (stmt.kind() != HirExprKind::Call || stmt.isMethodCall ||
      (!isSimpleCallName(stmt, "init") && !isSimpleCallName(stmt, "drop"))) {
    return UninitializedStorageInitDropEmitResult::NotMatched;
  }

  const bool isInit = isSimpleCallName(stmt, "init");
  const size_t expectedArgs = isInit ? 2 : 1;
  if (stmt.args().size() != expectedArgs) {
    error = std::string(isInit ? "init" : "drop") + " requires exactly " + std::to_string(expectedArgs) + " argument" +
            (expectedArgs == 1 ? "" : "s");
    return UninitializedStorageInitDropEmitResult::Error;
  }

  UninitializedStorageAccessInfo access;
  bool resolved = false;
  if (!resolveUninitializedStorage(stmt.args().front(), localsIn, access, resolved)) {
    return UninitializedStorageInitDropEmitResult::Error;
  }
  if (!resolved) {
    error = std::string(isInit ? "init" : "drop") + " requires uninitialized storage";
    return UninitializedStorageInitDropEmitResult::Error;
  }

  auto emitFieldPointer = [&](const HirExprView &receiver,
                              const LocalInfo *receiverLocal,
                              const StructSlotFieldInfo &field,
                              int32_t ptrLocal) -> bool {
    if (receiverLocal != nullptr) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(receiverLocal->index));
    } else {
      if (!emitExpr(receiver, localsIn)) {
        return false;
      }
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
    // `ptrLocal` ends up holding the field's address, and nothing stays on the operand stack.
    const uint64_t offsetBytes = static_cast<uint64_t>(field.slotOffset) * IrSlotBytes;
    if (offsetBytes != 0) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, offsetBytes);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
    }
    return true;
  };
  auto emitIndirectPointer = [&](const HirExprView &pointerExpr, int32_t ptrLocal) -> bool {
    if (pointerExpr.kind() == HirExprKind::Name) {
      auto it = localsIn.find(pointerExpr.name());
      if (it != localsIn.end() &&
          (it->second.kind == LocalInfo::Kind::Pointer || it->second.kind == LocalInfo::Kind::Reference)) {
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
        return true;
      }
    }
    if (!emitExpr(pointerExpr, localsIn)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
    return true;
  };
  auto emitDropFromValuePointer = [&](int32_t valuePtrLocal) -> UninitializedStorageInitDropEmitResult {
    if (!emitDropFromPtr) {
      return UninitializedStorageInitDropEmitResult::Emitted;
    }
    bool handled = false;
    if (!emitDropFromPtr(access, valuePtrLocal, handled)) {
      return UninitializedStorageInitDropEmitResult::Error;
    }
    return UninitializedStorageInitDropEmitResult::Emitted;
  };
  auto shouldEmitDropFromValuePointer = [&]() -> std::optional<bool> {
    if (!emitDropFromPtr) {
      return false;
    }
    bool handled = false;
    if (!emitDropFromPtr(access, -1, handled)) {
      return std::nullopt;
    }
    return handled;
  };

  if (!isInit) {
    if (access.location == UninitializedStorageAccessInfo::Location::Local) {
      return emitDropFromValuePointer(access.local != nullptr ? access.local->index : -1);
    }
    std::optional<bool> shouldEmitDrop = shouldEmitDropFromValuePointer();
    if (!shouldEmitDrop.has_value()) {
      return UninitializedStorageInitDropEmitResult::Error;
    }
    if (!*shouldEmitDrop) {
      return UninitializedStorageInitDropEmitResult::Emitted;
    }
    if (access.location == UninitializedStorageAccessInfo::Location::Field) {
      const HirExprView receiver = stmt.args().front().args().front();
      const int32_t ptrLocal = allocTempLocal();
      if (!emitFieldPointer(receiver, access.receiver, access.fieldSlot, ptrLocal)) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      return emitDropFromValuePointer(ptrLocal);
    }
    if (access.location == UninitializedStorageAccessInfo::Location::Indirect) {
      if (access.pointerExpr == nullptr) {
        error = "native backend could not resolve uninitialized pointer target";
        return UninitializedStorageInitDropEmitResult::Error;
      }
      const int32_t ptrLocal = allocTempLocal();
      if (!emitIndirectPointer(*access.pointerExpr, ptrLocal)) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      return emitDropFromValuePointer(ptrLocal);
    }
    return UninitializedStorageInitDropEmitResult::Emitted;
  }

  const HirExprView valueExpr = stmt.args().back();
  // A builtin `vector<T>` slot holds the whole five-slot record: copy it, then settle who owns the buffer.
  auto emitStructOrVectorCopy = [&](int32_t destPtrLocal,
                                    int32_t srcPtrLocal,
                                    int32_t slotCount,
                                    const std::string &structPath,
                                    const std::string &fieldElementPath) -> bool {
    if (!emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount)) {
      return false;
    }
    std::string elementPath = fieldElementPath;
    const bool isVectorSlot = emitBuiltinVectorSlotInit && slotCount == 5 &&
                              (isNestedBuiltinVectorElementPath(structPath, &elementPath) ||
                               structPath == vectorBuiltinStructNormalizedPath());
    return !isVectorSlot ||
           emitBuiltinVectorSlotInit(valueExpr, localsIn, destPtrLocal, srcPtrLocal, elementPath);
  };

  if (access.location == UninitializedStorageAccessInfo::Location::Local) {
    const LocalInfo &storageInfo = *access.local;
    if (!storageInfo.isFileHandle && !storageInfo.structTypeName.empty()) {
      StructSlotLayoutInfo layout;
      if (!resolveStructSlotLayout(storageInfo.structTypeName, layout)) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      if (!emitExpr(valueExpr, localsIn)) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      const int32_t srcPtrLocal = allocTempLocal();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
      const int32_t destPtrLocal = allocTempLocal();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(storageInfo.index));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
      if (!emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, layout.totalSlots)) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      return UninitializedStorageInitDropEmitResult::Emitted;
    }
    if (!emitExpr(valueExpr, localsIn)) {
      return UninitializedStorageInitDropEmitResult::Error;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(storageInfo.index));
    return UninitializedStorageInitDropEmitResult::Emitted;
  }

  if (access.location == UninitializedStorageAccessInfo::Location::Field) {
    const HirExprView receiver = stmt.args().front().args().front();
    const StructSlotFieldInfo &field = access.fieldSlot;
    const int32_t ptrLocal = allocTempLocal();
    if (!emitFieldPointer(receiver, access.receiver, field, ptrLocal)) {
      return UninitializedStorageInitDropEmitResult::Error;
    }
    if (!field.structPath.empty()) {
      if (!emitExpr(valueExpr, localsIn)) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      const int32_t srcPtrLocal = allocTempLocal();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
      if (!emitStructOrVectorCopy(ptrLocal,
                                  srcPtrLocal,
                                  field.slotCount,
                                  field.structPath,
                                  field.builtinVectorElementStructPath)) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      return UninitializedStorageInitDropEmitResult::Emitted;
    }
    if (!emitExpr(valueExpr, localsIn)) {
      return UninitializedStorageInitDropEmitResult::Error;
    }
    const int32_t valueLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(valueLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valueLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    return UninitializedStorageInitDropEmitResult::Emitted;
  }

  if (access.location == UninitializedStorageAccessInfo::Location::Indirect) {
    if (access.pointerExpr == nullptr) {
      error = "native backend could not resolve uninitialized pointer target";
      return UninitializedStorageInitDropEmitResult::Error;
    }
    const int32_t ptrLocal = allocTempLocal();
    if (!emitIndirectPointer(*access.pointerExpr, ptrLocal)) {
      return UninitializedStorageInitDropEmitResult::Error;
    }
    if (!(access.pointer != nullptr && access.pointer->isFileHandle) &&
        !access.typeInfo.structPath.empty()) {
      StructSlotLayoutInfo layout;
      if (!resolveStructSlotLayout(access.typeInfo.structPath, layout)) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      if (!emitExpr(valueExpr, localsIn)) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      const int32_t srcPtrLocal = allocTempLocal();
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
      if (!emitStructOrVectorCopy(
              ptrLocal, srcPtrLocal, layout.totalSlots, access.typeInfo.structPath, "")) {
        return UninitializedStorageInitDropEmitResult::Error;
      }
      return UninitializedStorageInitDropEmitResult::Emitted;
    }
    if (!emitExpr(valueExpr, localsIn)) {
      return UninitializedStorageInitDropEmitResult::Error;
    }
    const int32_t valueLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(valueLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valueLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    return UninitializedStorageInitDropEmitResult::Emitted;
  }

  return UninitializedStorageInitDropEmitResult::Emitted;
}

UninitializedStorageTakeEmitResult tryEmitUninitializedStorageTakeStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    std::vector<IrInstruction> &instructions,
    const ResolveUninitializedStorageForStatementFn &resolveUninitializedStorage,
    const ExprLocalsPredicateFn &emitExpr) {
  if (stmt.kind() != HirExprKind::Call || stmt.isMethodCall || !isSimpleCallName(stmt, "take") ||
      stmt.args().size() != 1) {
    return UninitializedStorageTakeEmitResult::NotMatched;
  }

  UninitializedStorageAccessInfo access;
  bool resolved = false;
  if (!resolveUninitializedStorage(stmt.args().front(), localsIn, access, resolved)) {
    return UninitializedStorageTakeEmitResult::Error;
  }
  if (!resolved) {
    return UninitializedStorageTakeEmitResult::NotMatched;
  }
  if (!emitExpr(stmt, localsIn)) {
    return UninitializedStorageTakeEmitResult::Error;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  return UninitializedStorageTakeEmitResult::Emitted;
}

StatementPrintPathSpaceEmitResult tryEmitPrintPathSpaceStatementBuiltin(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const EmitPrintArgForStatementFn &emitPrintArg,
    const ResolveDefinitionCallForStatementFn &resolveDefinitionCall,
    const ExprLocalsPredicateFn &emitExpr,
    std::vector<IrInstruction> &instructions,
    std::string &error) {
  PrintBuiltin printBuiltin;
  if (stmt.kind() == HirExprKind::Call && getPrintBuiltin(stmt, printBuiltin)) {
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      error = printBuiltin.name + " does not support body arguments";
      return StatementPrintPathSpaceEmitResult::Error;
    }
    if (stmt.args().size() != 1) {
      error = printBuiltin.name + " requires exactly one argument";
      return StatementPrintPathSpaceEmitResult::Error;
    }
    if (!emitPrintArg(stmt.args().front(), localsIn, printBuiltin)) {
      return StatementPrintPathSpaceEmitResult::Error;
    }
    return StatementPrintPathSpaceEmitResult::Emitted;
  }

  PathSpaceBuiltin pathSpaceBuiltin;
  if (stmt.kind() == HirExprKind::Call && getPathSpaceBuiltin(stmt, pathSpaceBuiltin) &&
      !resolveDefinitionCall(stmt)) {
    if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
      error = pathSpaceBuiltin.name + " does not support body arguments";
      return StatementPrintPathSpaceEmitResult::Error;
    }
    if (!stmt.templateArgs().empty()) {
      error = pathSpaceBuiltin.name + " does not support template arguments";
      return StatementPrintPathSpaceEmitResult::Error;
    }
    if (stmt.args().size() != pathSpaceBuiltin.argumentCount) {
      error = pathSpaceBuiltin.name + " requires exactly " + std::to_string(pathSpaceBuiltin.argumentCount) +
              " argument" + (pathSpaceBuiltin.argumentCount == 1 ? "" : "s");
      return StatementPrintPathSpaceEmitResult::Error;
    }
    for (const auto &arg : stmt.args()) {
      if (arg.kind() == HirExprKind::StringLiteral) {
        continue;
      }
      if (!emitExpr(arg, localsIn)) {
        return StatementPrintPathSpaceEmitResult::Error;
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    }
    return StatementPrintPathSpaceEmitResult::Emitted;
  }

  return StatementPrintPathSpaceEmitResult::NotMatched;
}

ReturnStatementEmitResult tryEmitReturnStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    std::vector<IrInstruction> &instructions,
    const std::optional<ReturnStatementInlineContext> &inlineContext,
    bool declaredReturnIsReferenceHandle,
    const std::optional<ResultReturnInfo> &resultReturnInfo,
    bool definitionReturnsVoid,
    bool &sawReturn,
    const ExprLocalsPredicateFn &emitExpr,
    const ExprLocalsValueKindFn &inferExprKind,
    const ResolveResultExprInfoWithLocalsFn &resolveResultExprInfo,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)>
        &inferArrayElementKind,
    const std::function<void()> &emitFileScopeCleanupAll,
    std::string &error,
    const SharedReturnExitFn &emitSharedReturn,
    const ActionFn &adjustReturnValue) {
  if (!isReturnCall(stmt)) {
    return ReturnStatementEmitResult::NotMatched;
  }

  auto isSupportedScalarKind = [](LocalInfo::ValueKind kind) {
    return kind == LocalInfo::ValueKind::Int64 || (kind == LocalInfo::ValueKind::UInt64 || kind == LocalInfo::ValueKind::UInt8) ||
           kind == LocalInfo::ValueKind::Int32 || kind == LocalInfo::ValueKind::Bool ||
           kind == LocalInfo::ValueKind::Float32 || kind == LocalInfo::ValueKind::Float64 ||
           kind == LocalInfo::ValueKind::String;
  };

  auto shouldPackResultErrorReturn = [&](const HirExprView &valueExpr) {
    if (!resultReturnInfo.has_value() || !resultReturnInfo->isResult || !resultReturnInfo->hasValue) {
      return false;
    }
    if (isExplicitPackedResultReturnExpr(valueExpr)) {
      return false;
    }
    if (valueExpr.kind() == HirExprKind::Call) {
      std::string normalizedReturnName = valueExpr.name();
      if (const size_t specializationMarker = normalizedReturnName.rfind("__t");
          specializationMarker != std::string::npos) {
        normalizedReturnName.erase(specializationMarker);
      }
      if (const size_t overloadMarker = normalizedReturnName.rfind("__ov");
          overloadMarker != std::string::npos) {
        normalizedReturnName.erase(overloadMarker);
      }
      std::string normalizedReturnSourceName = valueExpr.sourceName();
      if (const size_t specializationMarker = normalizedReturnSourceName.rfind("__t");
          specializationMarker != std::string::npos) {
        normalizedReturnSourceName.erase(specializationMarker);
      }
      if (const size_t overloadMarker = normalizedReturnSourceName.rfind("__ov");
          overloadMarker != std::string::npos) {
        normalizedReturnSourceName.erase(overloadMarker);
      }
      if (normalizedReturnName == "ok" ||
          normalizedReturnName == "/result/ok" ||
          normalizedReturnName == "/std/result/ok" ||
          normalizedReturnName == "Result.ok" ||
          normalizedReturnSourceName == "ok" ||
          normalizedReturnSourceName == "/result/ok" ||
          normalizedReturnSourceName == "/std/result/ok" ||
          normalizedReturnSourceName == "Result.ok") {
        return false;
      }
    }
    if (valueExpr.kind() == HirExprKind::Call && valueExpr.args().size() == 1 &&
        inferExprKind(valueExpr, localsIn) == LocalInfo::ValueKind::Int64) {
      return false;
    }
    if (!resolveResultExprInfo) {
      return true;
    }
    ResultExprInfo resultExprInfo;
    return !(resolveResultExprInfo(valueExpr, localsIn, resultExprInfo) && resultExprInfo.isResult);
  };

  auto emitPackedResultErrorReturn = [&]() {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 4294967296ull);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::MulI64, 0);
  };

  if (inlineContext.has_value()) {
    const ReturnStatementInlineContext &context = *inlineContext;
    if (stmt.args().empty()) {
      if (!context.returnsVoid) {
        error = "return requires exactly one argument";
        return ReturnStatementEmitResult::Error;
      }
      const size_t jumpIndex = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
      if (context.returnJumps) {
        context.returnJumps->push_back(jumpIndex);
      }
      return ReturnStatementEmitResult::Emitted;
    }
    if (stmt.args().size() != 1) {
      error = "return requires exactly one argument";
      return ReturnStatementEmitResult::Error;
    }
    if (context.returnsVoid) {
      error = "return value not allowed for void definition";
      return ReturnStatementEmitResult::Error;
    }
    if (context.returnLocal < 0) {
      error = "native backend missing inline return local";
      return ReturnStatementEmitResult::Error;
    }

    const HirExprView valueExpr = stmt.args().front();
    auto emitOpaqueReturnHandle = [&](const HirExprView &exprIn) -> bool {
      if (context.returnsArray || exprIn.kind() != HirExprKind::Name) {
        return false;
      }
      auto it = localsIn.find(exprIn.name());
      if (it == localsIn.end()) {
        return false;
      }
      const LocalInfo &info = it->second;
      const bool isOpaqueHandle =
          info.kind == LocalInfo::Kind::Pointer ||
          (declaredReturnIsReferenceHandle && info.kind == LocalInfo::Kind::Reference) ||
          info.kind == LocalInfo::Kind::Array || info.kind == LocalInfo::Kind::Vector ||
          hasKeyValueKinds(info) || info.kind == LocalInfo::Kind::Buffer ||
          !info.structTypeName.empty() || info.referenceToArray || info.pointerToArray ||
          info.referenceToVector || info.pointerToVector || info.referenceToBuffer || info.pointerToBuffer ||
          info.isFileHandle || info.isResult;
      if (!isOpaqueHandle) {
        return false;
      }
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(info.index));
      return true;
    };

    if (!emitOpaqueReturnHandle(valueExpr) && !emitExpr(valueExpr, localsIn)) {
      if (error.empty()) {
        error = "return expression failed to lower without diagnostic: " + valueExpr.name();
      }
      return ReturnStatementEmitResult::Error;
    }
    if (shouldPackResultErrorReturn(valueExpr)) {
      emitPackedResultErrorReturn();
    }

    if (context.returnsArray) {
      LocalInfo::ValueKind arrayKind = inferArrayElementKind(valueExpr, localsIn);
      if (arrayKind == LocalInfo::ValueKind::Unknown) {
        arrayKind = context.returnKind;
      }
      if (arrayKind == LocalInfo::ValueKind::Unknown) {
        const LocalInfo::ValueKind scalarKind = inferExprKind(valueExpr, localsIn);
        const bool isOpaqueAggregateHandle =
            scalarKind == LocalInfo::ValueKind::Int64 || (scalarKind == LocalInfo::ValueKind::UInt64 || scalarKind == LocalInfo::ValueKind::UInt8);
        if (isSupportedScalarKind(scalarKind) && !isOpaqueAggregateHandle) {
          error = "native backend only supports returning array values"
                  " [inline scalar=" + typeNameForValueKind(scalarKind) +
                  ", declared=" + typeNameForValueKind(context.returnKind) + "]";
          return ReturnStatementEmitResult::Error;
        }
      } else if (arrayKind == LocalInfo::ValueKind::String) {
        error = "native backend does not support string array return types";
        return ReturnStatementEmitResult::Error;
      }
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(context.returnLocal));
      const size_t jumpIndex = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
      if (context.returnJumps) {
        context.returnJumps->push_back(jumpIndex);
      }
      return ReturnStatementEmitResult::Emitted;
    }

    const LocalInfo::ValueKind returnKind = inferExprKind(valueExpr, localsIn);
    if (!isSupportedScalarKind(returnKind)) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(context.returnLocal));
      const size_t jumpIndex = IrLowererFunctionEmitter(instructions).currentPosition();
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
      if (context.returnJumps) {
        context.returnJumps->push_back(jumpIndex);
      }
      return ReturnStatementEmitResult::Emitted;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(context.returnLocal));
    const size_t jumpIndex = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
    if (context.returnJumps) {
      context.returnJumps->push_back(jumpIndex);
    }
    return ReturnStatementEmitResult::Emitted;
  }

  if (stmt.args().empty()) {
    if (!definitionReturnsVoid) {
      error = "return requires exactly one argument";
      return ReturnStatementEmitResult::Error;
    }
    if (!emitSharedReturn || !emitSharedReturn(IrOpcode::ReturnVoid, -1)) {
      if (emitFileScopeCleanupAll) {
        emitFileScopeCleanupAll();
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::ReturnVoid, 0);
    }
    sawReturn = true;
    return ReturnStatementEmitResult::Emitted;
  }
  if (stmt.args().size() != 1) {
    error = "return requires exactly one argument";
    return ReturnStatementEmitResult::Error;
  }
  if (definitionReturnsVoid) {
    error = "return value not allowed for void definition";
    return ReturnStatementEmitResult::Error;
  }

  const HirExprView valueExpr = stmt.args().front();
  auto emitOpaqueReturnHandle = [&](const HirExprView &exprIn) -> bool {
    if (exprIn.kind() != HirExprKind::Name) {
      return false;
    }
    auto it = localsIn.find(exprIn.name());
    if (it == localsIn.end()) {
      return false;
    }
    const LocalInfo &info = it->second;
    const bool isOpaqueHandle =
        info.kind == LocalInfo::Kind::Pointer ||
        (declaredReturnIsReferenceHandle && info.kind == LocalInfo::Kind::Reference) ||
        info.kind == LocalInfo::Kind::Array || info.kind == LocalInfo::Kind::Vector ||
        hasKeyValueKinds(info) || info.kind == LocalInfo::Kind::Buffer || !info.structTypeName.empty() ||
        info.referenceToArray || info.pointerToArray || info.referenceToVector || info.pointerToVector ||
        info.referenceToBuffer || info.pointerToBuffer ||
        info.isFileHandle || info.isResult;
    if (!isOpaqueHandle) {
      return false;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(info.index));
    return true;
  };

  if (!emitOpaqueReturnHandle(valueExpr) && !emitExpr(valueExpr, localsIn)) {
    if (error.empty()) {
      error = "return expression failed to lower without diagnostic: " + valueExpr.name();
    }
    return ReturnStatementEmitResult::Error;
  }
  if (shouldPackResultErrorReturn(valueExpr)) {
    emitPackedResultErrorReturn();
  }
  // The opcode first: an exit that shares its cleanup (SharedReturnExits) stores the value and jumps instead.
  IrOpcode returnOp = IrOpcode::ReturnI64;
  const LocalInfo::ValueKind arrayKind = inferArrayElementKind(valueExpr, localsIn);
  if (arrayKind != LocalInfo::ValueKind::Unknown) {
    if (arrayKind == LocalInfo::ValueKind::String) {
      if (emitFileScopeCleanupAll) {
        emitFileScopeCleanupAll();
      }
      error = "native backend does not support string array return types";
      return ReturnStatementEmitResult::Error;
    }
  } else {
    const LocalInfo::ValueKind returnKind = inferExprKind(valueExpr, localsIn);
    if (returnKind == LocalInfo::ValueKind::Int32 || returnKind == LocalInfo::ValueKind::Bool) {
      returnOp = IrOpcode::ReturnI32;
    } else if (returnKind == LocalInfo::ValueKind::Float32) {
      returnOp = IrOpcode::ReturnF32;
    } else if (returnKind == LocalInfo::ValueKind::Float64) {
      returnOp = IrOpcode::ReturnF64;
    }
  }
  if (adjustReturnValue) {
    adjustReturnValue();
  }
  if (!emitSharedReturn || !emitSharedReturn(returnOp, -1)) {
    if (emitFileScopeCleanupAll) {
      emitFileScopeCleanupAll();
    }
    IrLowererFunctionEmitter(instructions).emit(returnOp, 0);
  }

  sawReturn = true;
  return ReturnStatementEmitResult::Emitted;
}

ReturnStatementEmitResult tryEmitReturnStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    std::vector<IrInstruction> &instructions,
    const std::optional<ReturnStatementInlineContext> &inlineContext,
    const std::optional<ResultReturnInfo> &resultReturnInfo,
    bool definitionReturnsVoid,
    bool &sawReturn,
    const ExprLocalsPredicateFn &emitExpr,
    const ExprLocalsValueKindFn &inferExprKind,
    const ResolveResultExprInfoWithLocalsFn &resolveResultExprInfo,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)>
        &inferArrayElementKind,
    const std::function<void()> &emitFileScopeCleanupAll,
    std::string &error) {
  return tryEmitReturnStatement(stmt,
                                localsIn,
                                instructions,
                                inlineContext,
                                false,
                                resultReturnInfo,
                                definitionReturnsVoid,
                                sawReturn,
                                emitExpr,
                                inferExprKind,
                                resolveResultExprInfo,
                                inferArrayElementKind,
                                emitFileScopeCleanupAll,
                                error);
}

StatementMatchIfEmitResult tryEmitMatchIfStatement(const HirExprView &stmt,
                                                   LocalMap &localsIn,
                                                   const ExprLocalsPredicateFn &emitExpr,
                                                   const ExprLocalsValueKindFn &inferExprKind,
                                                   const EmitBlockForBindingFn &emitBlock,
                                                   const EmitStatementForBindingFn &emitStatement,
                                                   std::vector<IrInstruction> &instructions,
                                                   std::string &error) {
  if (isMatchCall(stmt)) {
    HirBuiltExpr expanded;
    if (!lowerMatchToIf(stmt, expanded, error)) {
      return StatementMatchIfEmitResult::Error;
    }
    if (!emitStatement(expanded, localsIn)) {
      return StatementMatchIfEmitResult::Error;
    }
    return StatementMatchIfEmitResult::Emitted;
  }

  if (!isIfCall(stmt)) {
    return StatementMatchIfEmitResult::NotMatched;
  }

  if (stmt.args().size() != 3) {
    error = "if requires condition, then, else";
    return StatementMatchIfEmitResult::Error;
  }
  if (stmt.hasBodyArguments || !stmt.bodyArguments().empty()) {
    error = "if does not accept trailing block arguments";
    return StatementMatchIfEmitResult::Error;
  }
  if (!emitExpr(stmt.args()[0], localsIn)) {
    return StatementMatchIfEmitResult::Error;
  }
  LocalInfo::ValueKind condKind = inferExprKind(stmt.args()[0], localsIn);
  if (condKind == LocalInfo::ValueKind::Unknown) {
    std::string builtinComparison;
    if (getBuiltinComparisonName(stmt.args()[0], builtinComparison)) {
      condKind = LocalInfo::ValueKind::Bool;
    }
  }
  const bool isIntegralCondition =
      condKind == LocalInfo::ValueKind::Int32 || condKind == LocalInfo::ValueKind::Int64 ||
      (condKind == LocalInfo::ValueKind::UInt64 || condKind == LocalInfo::ValueKind::UInt8);
  if (condKind != LocalInfo::ValueKind::Bool && !isIntegralCondition) {
    error = "if condition requires bool";
    return StatementMatchIfEmitResult::Error;
  }

  const HirExprView thenArg = stmt.args()[1];
  const HirExprView elseArg = stmt.args()[2];
  auto isIfBlockEnvelope = [&](const HirExprView &candidate) -> bool {
    if (candidate.kind() != HirExprKind::Call || candidate.isBinding || candidate.isMethodCall) {
      return false;
    }
    if (!candidate.args().empty() || !candidate.templateArgs().empty() ||
        hasNamedArguments(candidate.argNames())) {
      return false;
    }
    if (!candidate.hasBodyArguments && candidate.bodyArguments().empty()) {
      return false;
    }
    return true;
  };
  if (!isIfBlockEnvelope(thenArg) || !isIfBlockEnvelope(elseArg)) {
    error = "if branches require block envelopes";
    return StatementMatchIfEmitResult::Error;
  }

  auto emitBranch = [&](const HirExprView &branch, LocalMap &branchLocals) -> bool {
    return emitBlock(branch, branchLocals);
  };
  const size_t jumpIfZeroIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  LocalMap thenLocals = localsIn;
  if (!emitBranch(thenArg, thenLocals)) {
    return StatementMatchIfEmitResult::Error;
  }
  const size_t jumpIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
  const size_t elseIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(
      instructions, jumpIfZeroIndex, static_cast<uint64_t>(static_cast<int32_t>(elseIndex)));
  LocalMap elseLocals = localsIn;
  if (!emitBranch(elseArg, elseLocals)) {
    return StatementMatchIfEmitResult::Error;
  }
  const size_t endIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, jumpIndex, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
  return StatementMatchIfEmitResult::Emitted;
}

} // namespace primec::ir_lowerer
