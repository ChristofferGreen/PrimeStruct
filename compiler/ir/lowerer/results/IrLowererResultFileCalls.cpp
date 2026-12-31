#include "core/IrLowererFunctionEmitter.h"
#include "primec/support/GpuMathOps.h"
#include "results/IrLowererResultFileCalls.h"
#include "core/IrLowererHirBindingTypes.h"
#include "core/IrLowererHirFacts.h"
#include "statements/IrLowererComputeLowerContext.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <vector>

#include "calls/IrLowererCallHelpers.h"
#include "calls/IrLowererFileWriteHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "results/IrLowererResultHelpers.h"
#include "core/IrLowererRuntimeErrorHelpers.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

EmitInstructionFn instructionEmitter(const ResultFileCallServices &s) {
  return [&s](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(s.setupStage.function.instructions).emit(op, imm);
  };
}

ExprLocalsPredicateFn expressionEmitter(const ResultFileCallServices &s) {
  return [&s](const HirExprView &valueExpr, const LocalMap &valueLocals) {
    return s.emitExpr(valueExpr, valueLocals);
  };
}

Int32ProviderFn tempAllocator(const ResultFileCallServices &s) {
  return [&s]() { return s.allocTempLocal(); };
}

ResolveCallDefinitionFn definitionResolver(const ResultFileCallServices &s) {
  return [&s](const HirExprView &valueExpr) { return s.resolveDefinitionCall(valueExpr); };
}

std::function<bool(const std::string &, StructSlotLayoutInfo &)>
layoutResolver(const ResultFileCallServices &s) {
  return [&s](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
    return s.queries.resolveStructSlotLayout(structPath, layoutOut);
  };
}

// A rule has handled the call when it emitted it or failed; every other outcome lets the next rule look at it.
RuleResult ruleResult(bool emitted, bool failed) {
  if (emitted) {
    return true;
  }
  if (failed) {
    return false;
  }
  return std::nullopt;
}

RuleResult
tryResultOk(const ResultFileCallServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const auto result = tryEmitResultOkCall(
      expr,
      localsIn,
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.queries.inferExprKind(valueExpr, valueLocals);
      },
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.queries.inferStructExprPath(valueExpr, valueLocals);
      },
      definitionResolver(s),
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return isFileHandleExpr(valueExpr, valueLocals);
      },
      expressionEmitter(s),
      tempAllocator(s),
      layoutResolver(s),
      instructionEmitter(s),
      s.error);
  return ruleResult(result == ResultOkMethodCallEmitResult::Emitted,
                    result == ResultOkMethodCallEmitResult::Error);
}

RuleResult
tryResultError(const ResultFileCallServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const auto result = tryEmitResultErrorCall(expr,
                                             localsIn,
                                             s.setupStage.defMap,
                                             s.resolveResultExprInfo,
                                             definitionResolver(s),
                                             expressionEmitter(s),
                                             tempAllocator(s),
                                             instructionEmitter(s),
                                             s.error);
  return ruleResult(result == ResultErrorMethodCallEmitResult::Emitted,
                    result == ResultErrorMethodCallEmitResult::Error);
}

RuleResult
tryResultWhy(const ResultFileCallServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const auto result = tryEmitResultWhyDispatchCall(
      expr,
      localsIn,
      s.setupStage.defMap,
      s.setupStage.onErrorTempCounter,
      s.resolveResultExprInfo,
      definitionResolver(s),
      expressionEmitter(s),
      tempAllocator(s),
      instructionEmitter(s),
      [&](const std::string &value) { return s.internString(value); },
      [&](const std::string &typeName, const std::string &nsPrefix, std::string &structPathOut) {
        return s.queries.resolveStructTypeName(typeName, nsPrefix, structPathOut);
      },
      [&](const std::string &definitionPath, ReturnInfo &returnInfoOut) {
        return s.getReturnInfo && s.getReturnInfo(definitionPath, returnInfoOut);
      },
      [&](const HirExprView &bindingExpr) { return s.bindingKind(bindingExpr); },
      layoutResolver(s),
      [&](const std::string &typeName) { return s.queries.valueKindFromTypeName(typeName); },
      [&](const HirExprView &callExpr,
          const HirDefinitionView &callee,
          const LocalMap &callLocals) {
        return s.emitInlineDefinitionCall(callExpr, callee, callLocals, true);
      },
      s.emitFileErrorWhy,
      &s.setupStage.function.instructions,
      s.error);
  return ruleResult(result == ResultWhyDispatchEmitResult::Emitted,
                    result == ResultWhyDispatchEmitResult::Error);
}

RuleResult tryFileErrorWhy(const ResultFileCallServices &s,
                           const HirExprView &expr,
                           const LocalMap &localsIn) {
  std::function<void(int32_t)> emitFileErrorWhyThunk;
  if (s.emitFileErrorWhy) {
    emitFileErrorWhyThunk = [&](int32_t errorLocal) { (void)s.emitFileErrorWhy(errorLocal); };
  }
  const auto result = tryEmitFileErrorWhyCall(expr,
                                              localsIn,
                                              expressionEmitter(s),
                                              tempAllocator(s),
                                              instructionEmitter(s),
                                              emitFileErrorWhyThunk,
                                              s.error);
  return ruleResult(result == FileErrorWhyCallEmitResult::Emitted,
                    result == FileErrorWhyCallEmitResult::Error);
}

// The slots of the `data` and `fieldLength` fields of the stdlib string view a file path is opened from.
bool resolveStringViewSlots(const ResultFileCallServices &s,
                            int32_t &dataSlotOut,
                            int32_t &lengthSlotOut) {
  StructSlotLayoutInfo viewLayout;
  if (!s.queries.resolveStructSlotLayout("/std/text/view/StringView", viewLayout)) {
    return false;
  }
  for (const StructSlotFieldInfo &field : viewLayout.fields) {
    if (field.name == "data") {
      dataSlotOut = field.slotOffset;
    } else if (field.name == "fieldLength") {
      lengthSlotOut = field.slotOffset;
    }
  }
  return dataSlotOut >= 0 && lengthSlotOut >= 0;
}

// The host import that opens a file from a string view, added to the module on first use.
uint64_t openByViewHostImportIndex(const ResultFileCallServices &s) {
  auto &imports = s.setupStage.outModule->hostImports;
  for (size_t i = 0; i < imports.size(); ++i) {
    if (imports[i].name == FileOpenByViewHostName) {
      return static_cast<uint64_t>(i);
    }
  }
  IrHostImport open;
  open.name = FileOpenByViewHostName;
  open.parameters = {IrHostValueKind::U64, IrHostValueKind::U64, IrHostValueKind::I32};
  open.returnKind = IrHostValueKind::U64;
  imports.push_back(std::move(open));
  return static_cast<uint64_t>(imports.size() - 1);
}

RuleResult tryFileOpenByView(const ResultFileCallServices &s,
                             const HirExprView &expr,
                             const LocalMap &localsIn) {
  const auto result = tryEmitFileOpenByViewCall(
      expr,
      localsIn,
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.queries.inferStructExprPath(valueExpr, valueLocals);
      },
      [&](int32_t &dataSlotOut, int32_t &lengthSlotOut) {
        return resolveStringViewSlots(s, dataSlotOut, lengthSlotOut);
      },
      expressionEmitter(s),
      tempAllocator(s),
      [&]() { return openByViewHostImportIndex(s); },
      instructionEmitter(s),
      s.error);
  return ruleResult(result == FileConstructorCallEmitResult::Emitted,
                    result == FileConstructorCallEmitResult::Error);
}

RuleResult tryFileConstructor(const ResultFileCallServices &s,
                              const HirExprView &expr,
                              const LocalMap &localsIn) {
  const auto result = tryEmitFileConstructorCall(
      expr,
      localsIn,
      [&](const HirExprView &valueExpr,
          const LocalMap &localMap,
          int32_t &stringIndexOut,
          size_t &lengthOut) {
        return s.resolveStringTableTarget(valueExpr, localMap, stringIndexOut, lengthOut);
      },
      [&](const HirExprView &valueExpr, const LocalMap &localMap) {
        return s.queries.inferExprKind(valueExpr, localMap);
      },
      expressionEmitter(s),
      [&](const HirExprView &valueExpr, const LocalMap &localMap) {
        return s.isEntryArgsName(valueExpr, localMap);
      },
      instructionEmitter(s),
      s.error);
  return ruleResult(result == FileConstructorCallEmitResult::Emitted,
                    result == FileConstructorCallEmitResult::Error);
}

// Whether `callExpr` resolves to the `write`, `write_line` or `close` method of a `File` (not a call inside the
// method itself, where `self` is a local).
bool isFileHandleMethodCall(const ResultFileCallServices &s,
                            const HirExprView &callExpr,
                            const LocalMap &localMap) {
  if (!callExpr.args().empty() && callExpr.args().front().kind() == HirExprKind::Name &&
      callExpr.args().front().name() == "self" && localMap.find("self") != localMap.end()) {
    return false;
  }
  HirDefinitionPtr callee = s.resolveMethodCallDefinition(callExpr, localMap);
  if (callee == nullptr) {
    return false;
  }
  return callee->fullPath.rfind("/File/write", 0) == 0 ||
         callee->fullPath.rfind("/File/write_line", 0) == 0 ||
         callee->fullPath.rfind("/File/close", 0) == 0;
}

RuleResult tryFileHandleMethod(const ResultFileCallServices &s,
                               const HirExprView &expr,
                               const LocalMap &localsIn) {
  auto &instructions = s.setupStage.function.instructions;
  const auto result = tryEmitFileHandleMethodCall(
      expr,
      localsIn,
      [&](const HirExprView &callExpr, const LocalMap &localMap) {
        return isFileHandleMethodCall(s, callExpr, localMap);
      },
      [&](const HirExprView &valueExpr,
          const LocalMap &localMap,
          int32_t &stringIndexOut,
          size_t &lengthOut) {
        return s.resolveStringTableTarget(valueExpr, localMap, stringIndexOut, lengthOut);
      },
      [&](const HirExprView &valueExpr, const LocalMap &localMap) {
        return s.queries.inferExprKind(valueExpr, localMap);
      },
      expressionEmitter(s),
      tempAllocator(s),
      instructionEmitter(s),
      [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
      [&](size_t instructionIndex, int32_t imm) {
        patchJumpTarget(instructions, instructionIndex, static_cast<uint64_t>(imm));
      },
      s.error);
  return ruleResult(result == FileHandleMethodCallEmitResult::Emitted,
                    result == FileHandleMethodCallEmitResult::Error);
}

// A gpu builtin (`global_id` and the like) reads the local that holds its value.
RuleResult
tryGpuBuiltin(const ResultFileCallServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  std::string gpuBuiltin;
  if (!getBuiltinGpuName(expr, gpuBuiltin)) {
    return std::nullopt;
  }
  return emitGpuBuiltinLoad(
      gpuBuiltin,
      [&](const char *localName) -> std::optional<int32_t> {
        auto it = localsIn.find(localName);
        if (it == localsIn.end()) {
          return std::nullopt;
        }
        return it->second.index;
      },
      instructionEmitter(s),
      s.error);
}

RuleResult tryUploadReadback(const ResultFileCallServices &s,
                             const HirExprView &expr,
                             const LocalMap &localsIn) {
  auto isVectorUploadArg = [&](const HirExprView &arg) -> bool {
    if (arg.kind() == HirExprKind::Name) {
      auto it = localsIn.find(arg.name());
      if (it != localsIn.end() && it->second.kind == LocalInfo::Kind::Vector) {
        return true;
      }
    }
    if (arg.kind() == HirExprKind::Call) {
      std::string collection;
      if (getBuiltinCollectionName(arg, collection) && collection == "vector") {
        return true;
      }
    }
    if (hasHirPublishedFacts() && arg.semanticNodeId != 0) {
      std::string factTypeText;
      if (findHirBindingFactTypeText(arg, factTypeText) ||
          findHirLocalAutoTypeText(arg, factTypeText)) {
        const std::string trimmed = trimTemplateTypeText(factTypeText);
        if (trimmed.rfind("vector<", 0) == 0 || trimmed.rfind("/std/collections/vector<", 0) == 0 ||
            trimmed.rfind("std/collections/vector<", 0) == 0) {
          return true;
        }
      }
    }
    return false;
  };

  auto emitLoopCopySlots = [&](int32_t srcBaseLocal,
                               int32_t srcOffsetSlots,
                               int32_t dstBaseLocal,
                               int32_t dstOffsetSlots,
                               int32_t countLocal) {
    auto emit = instructionEmitter(s);
    auto allocTemp = tempAllocator(s);
    const int32_t idxLocal = allocTemp();
    emit(IrOpcode::PushI32, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(idxLocal));
    const size_t checkPos = s.setupStage.function.instructions.size();
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(idxLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    emit(IrOpcode::CmpLtI32, 0);
    const size_t exitJumpPos = s.setupStage.function.instructions.size();
    emit(IrOpcode::JumpIfZero, 0);

    // dst[dstOffset + idx] = src[srcOffset + idx]
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dstBaseLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(idxLocal));
    if (dstOffsetSlots != 0) {
      emit(IrOpcode::PushI32, static_cast<uint64_t>(dstOffsetSlots));
      emit(IrOpcode::AddI32, 0);
    }
    emit(IrOpcode::PushI32, static_cast<uint64_t>(IrSlotBytesI32));
    emit(IrOpcode::MulI32, 0);
    emit(IrOpcode::AddI64, 0);

    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcBaseLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(idxLocal));
    if (srcOffsetSlots != 0) {
      emit(IrOpcode::PushI32, static_cast<uint64_t>(srcOffsetSlots));
      emit(IrOpcode::AddI32, 0);
    }
    emit(IrOpcode::PushI32, static_cast<uint64_t>(IrSlotBytesI32));
    emit(IrOpcode::MulI32, 0);
    emit(IrOpcode::AddI64, 0);
    emit(IrOpcode::LoadIndirect, 0);
    emit(IrOpcode::StoreIndirect, 0);
    emit(IrOpcode::Pop, 0);

    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(idxLocal));
    emit(IrOpcode::PushI32, 1);
    emit(IrOpcode::AddI32, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(idxLocal));
    emit(IrOpcode::Jump, static_cast<uint64_t>(checkPos));
    const size_t endPos = s.setupStage.function.instructions.size();
    s.setupStage.function.instructions[exitJumpPos].imm =
        static_cast<uint64_t>(static_cast<int32_t>(endPos));
  };

  if (expr.kind() == HirExprKind::Call && isSimpleCallName(expr, "upload") &&
      expr.args().size() == 1 && isVectorUploadArg(expr.args().front())) {
    auto emit = instructionEmitter(s);
    auto allocTemp = tempAllocator(s);
    const int32_t vecPtrLocal = allocTemp();
    if (!expressionEmitter(s)(expr.args().front(), localsIn)) {
      return false;
    }
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(vecPtrLocal));

    // vector<T> layout: slot 1 = count, slot 2 = capacity, slot 3 = data, slot 4 = ownsData
    const int32_t countLocal = allocTemp();
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(vecPtrLocal));
    emit(IrOpcode::PushI64, static_cast<uint64_t>(IrSlotBytes));
    emit(IrOpcode::AddI64, 0);
    emit(IrOpcode::LoadIndirect, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));

    const int32_t srcDataLocal = allocTemp();
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(vecPtrLocal));
    emit(IrOpcode::PushI64, static_cast<uint64_t>(3 * IrSlotBytes));
    emit(IrOpcode::AddI64, 0);
    emit(IrOpcode::LoadIndirect, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcDataLocal));

    const int32_t bufPtrLocal = allocTemp();
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    emit(IrOpcode::PushI32, 1);
    emit(IrOpcode::AddI32, 0);
    emit(IrOpcode::HeapAlloc, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(bufPtrLocal));

    // Write Buffer count header at slot 0.
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    emit(IrOpcode::StoreIndirect, 0);
    emit(IrOpcode::Pop, 0);

    emitLoopCopySlots(srcDataLocal, 0, bufPtrLocal, 1, countLocal);
    if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
      ctx->usedInvalidateBuffer = true;
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
      emit(IrOpcode::CallVoid, taggedGpuCallImm(GpuInvalidateBufferCallTag));
    }
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
    return true;
  }

  if (expr.kind() == HirExprKind::Call && isSimpleCallName(expr, "readback_vector") &&
      expr.args().size() == 1) {
    auto emit = instructionEmitter(s);
    auto allocTemp = tempAllocator(s);
    const int32_t bufPtrLocal = allocTemp();
    if (!expressionEmitter(s)(expr.args().front(), localsIn)) {
      return false;
    }
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(bufPtrLocal));

    if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
      ctx->usedGpuSync = true;
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
      emit(IrOpcode::CallVoid, taggedGpuCallImm(GpuSyncCallTag));
    }

    const int32_t countLocal = allocTemp();
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
    emit(IrOpcode::LoadIndirect, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));

    const int32_t dstDataLocal = allocTemp();
    emit(IrOpcode::PushI64, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(dstDataLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    emit(IrOpcode::PushI32, 0);
    emit(IrOpcode::CmpGtI32, 0);
    const size_t skipAllocJump = s.setupStage.function.instructions.size();
    emit(IrOpcode::JumpIfZero, 0);
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    emit(IrOpcode::HeapAlloc, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(dstDataLocal));
    const size_t afterAllocPos = s.setupStage.function.instructions.size();
    s.setupStage.function.instructions[skipAllocJump].imm =
        static_cast<uint64_t>(static_cast<int32_t>(afterAllocPos));

    emitLoopCopySlots(bufPtrLocal, 1, dstDataLocal, 0, countLocal);

    // Construct 5-slot vector<T> record: slot 1 = count, 2 = capacity, 3 = data, 4 = ownsData.
    const int32_t vecBaseLocal = s.setupStage.nextLocal;
    s.setupStage.nextLocal += 5;
    emit(IrOpcode::PushI32, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(vecBaseLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(vecBaseLocal + 1));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(vecBaseLocal + 2));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dstDataLocal));
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(vecBaseLocal + 3));
    emit(IrOpcode::PushI32, 1);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(vecBaseLocal + 4));
    emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(vecBaseLocal));
    return true;
  }

  if (expr.kind() == HirExprKind::Call && isSimpleCallName(expr, "has_raytracing") &&
      expr.args().empty()) {
    auto emit = instructionEmitter(s);
    if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
      ctx->usedHasRaytracing = true;
      emit(IrOpcode::Call, taggedGpuCallImm(GpuHasRaytracingCallTag));
    } else {
      emit(IrOpcode::PushI32, 0);
    }
    return true;
  }

  if (expr.kind() == HirExprKind::Call && !expr.isMethodCall) {
    if (const auto gpuMath = matchGpuMathCallName(expr.name(), expr.namespacePrefix())) {
      if (expr.args().size() != gpuMath->arity) {
        s.error = std::string(gpuMath->stdPath) + " requires " + std::to_string(gpuMath->arity) +
                  " argument(s)";
        return false;
      }
      for (const HirExprView &arg : expr.args()) {
        if (!expressionEmitter(s)(arg, localsIn)) {
          return false;
        }
      }
      auto emit = instructionEmitter(s);
      if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
        ctx->markGpuMathUsed(gpuMath->op);
        emit(IrOpcode::Call, taggedGpuCallImm(GpuMathCallTag, static_cast<uint64_t>(gpuMath->op)));
        return true;
      }
      s.error = std::string(gpuMath->stdPath) + " requires an active compute lowering context";
      return false;
    }
  }

  if (expr.kind() == HirExprKind::Call && isSimpleCallName(expr, "upload") &&
      expr.args().size() == 1) {
    if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
      auto emit = instructionEmitter(s);
      auto allocTemp = tempAllocator(s);
      const int32_t bufPtrLocal = allocTemp();
      if (!expressionEmitter(s)(expr.args().front(), localsIn)) {
        return false;
      }
      emit(IrOpcode::StoreLocal, static_cast<uint64_t>(bufPtrLocal));
      ctx->usedInvalidateBuffer = true;
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
      emit(IrOpcode::CallVoid, taggedGpuCallImm(GpuInvalidateBufferCallTag));
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
      return true;
    }
  }

  if (expr.kind() == HirExprKind::Call && isSimpleCallName(expr, "readback") &&
      expr.args().size() == 1) {
    if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
      auto emit = instructionEmitter(s);
      auto allocTemp = tempAllocator(s);
      const int32_t bufPtrLocal = allocTemp();
      if (!expressionEmitter(s)(expr.args().front(), localsIn)) {
        return false;
      }
      emit(IrOpcode::StoreLocal, static_cast<uint64_t>(bufPtrLocal));
      ctx->usedGpuSync = true;
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
      emit(IrOpcode::CallVoid, taggedGpuCallImm(GpuSyncCallTag));
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufPtrLocal));
      return true;
    }
  }

  const auto result = runLowerExprEmitUploadReadbackPassthroughStep(expr,
                                                                    localsIn,
                                                                    s.emitUploadPassthroughCall,
                                                                    s.emitReadbackPassthroughCall,
                                                                    expressionEmitter(s),
                                                                    s.error);
  if (result == UnaryPassthroughCallResult::NotMatched) {
    return std::nullopt;
  }
  return result == UnaryPassthroughCallResult::Emitted;
}

RuleResult tryBufferBuiltin(const ResultFileCallServices &s,
                            const HirExprView &expr,
                            const LocalMap &localsIn) {
  const auto result = tryEmitBufferBuiltinDispatchWithLocals(
      expr,
      localsIn,
      [&](const std::string &typeName) { return s.queries.valueKindFromTypeName(typeName); },
      [&](const HirExprView &valueExpr, const LocalMap &localMap) {
        return s.queries.inferExprKind(valueExpr, localMap);
      },
      [&](int32_t localCount) {
        const int32_t baseLocal = s.setupStage.nextLocal;
        s.setupStage.nextLocal += localCount;
        return baseLocal;
      },
      tempAllocator(s),
      expressionEmitter(s),
      instructionEmitter(s),
      s.error);
  if (result == BufferBuiltinDispatchResult::NotHandled) {
    return std::nullopt;
  }
  return result == BufferBuiltinDispatchResult::Emitted;
}

using Rule = RuleResult (*)(const ResultFileCallServices &, const HirExprView &, const LocalMap &);

constexpr Rule Rules[] = {tryResultOk,
                          tryResultError,
                          tryResultWhy,
                          tryFileErrorWhy,
                          tryFileOpenByView,
                          tryFileConstructor,
                          tryFileHandleMethod,
                          tryGpuBuiltin,
                          tryUploadReadback,
                          tryBufferBuiltin};

} // namespace

std::optional<bool> tryEmitResultFileCall(const ResultFileCallServices &services,
                                          const HirExprView &expr,
                                          const LocalMap &localsIn) {
  for (const Rule rule : Rules) {
    if (const RuleResult result = rule(services, expr, localsIn); result.has_value()) {
      return result;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
