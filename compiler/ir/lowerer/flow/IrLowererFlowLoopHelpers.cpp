#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererHelpers.h"
#include "bindings/IrLowererBindingAdapters.h"

// GPU builtin loads, counted loops and body/condition helpers of the flow lowering (split from
// IrLowererFlowControlHelpers.cpp).
namespace primec::ir_lowerer {

const char *resolveGpuBuiltinLocalName(const std::string &gpuBuiltin) {
  if (gpuBuiltin == "global_id_x") {
    return kGpuGlobalIdXName;
  }
  if (gpuBuiltin == "global_id_y") {
    return kGpuGlobalIdYName;
  }
  if (gpuBuiltin == "global_id_z") {
    return kGpuGlobalIdZName;
  }
  return nullptr;
}

bool emitGpuBuiltinLoad(
    const std::string &gpuBuiltin,
    const std::function<std::optional<int32_t>(const char *)> &resolveLocalIndex,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    std::string &error) {
  const char *localName = resolveGpuBuiltinLocalName(gpuBuiltin);
  if (!localName) {
    error = "native backend does not support gpu builtin: " + gpuBuiltin;
    return false;
  }

  const std::optional<int32_t> localIndex = resolveLocalIndex(localName);
  if (!localIndex.has_value()) {
    error = "gpu builtin requires dispatch context: " + gpuBuiltin;
    return false;
  }

  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(*localIndex));
  return true;
}

bool resolveCountedLoopKind(LocalInfo::ValueKind inferredKind,
                            bool allowBool,
                            const char *errorMessage,
                            LocalInfo::ValueKind &countKindOut,
                            std::string &error) {
  countKindOut = inferredKind;
  if (allowBool && countKindOut == LocalInfo::ValueKind::Bool) {
    countKindOut = LocalInfo::ValueKind::Int32;
  }
  if (countKindOut == LocalInfo::ValueKind::Int32 || countKindOut == LocalInfo::ValueKind::Int64 ||
      (countKindOut == LocalInfo::ValueKind::UInt64 ||
       countKindOut == LocalInfo::ValueKind::UInt8)) {
    return true;
  }
  error = errorMessage;
  return false;
}

bool emitCountedLoopPrologue(LocalInfo::ValueKind countKind,
                             const std::function<int32_t()> &allocTempLocal,
                             const std::function<size_t()> &instructionCount,
                             const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
                             const std::function<void(size_t, int32_t)> &patchInstructionImm,
                             const std::function<void()> &emitLoopCountNegative,
                             CountedLoopControl &out,
                             std::string &error) {
  if (countKind != LocalInfo::ValueKind::Int32 && countKind != LocalInfo::ValueKind::Int64 &&
      (countKind != LocalInfo::ValueKind::UInt64 && countKind != LocalInfo::ValueKind::UInt8)) {
    error = "counted loop requires integer count";
    return false;
  }

  out = CountedLoopControl{};
  out.counterLocal = allocTempLocal();
  out.countKind = countKind;
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(out.counterLocal));

  if (emitLoopCountNegative) {
    if (countKind == LocalInfo::ValueKind::Int32) {
      emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(out.counterLocal));
      emitInstruction(IrOpcode::PushI32, 0);
      emitInstruction(IrOpcode::CmpLtI32, 0);
      const size_t jumpNonNegative = instructionCount();
      emitInstruction(IrOpcode::JumpIfZero, 0);
      emitLoopCountNegative();
      const size_t nonNegativeIndex = instructionCount();
      patchInstructionImm(jumpNonNegative, static_cast<int32_t>(nonNegativeIndex));
    } else if (countKind == LocalInfo::ValueKind::Int64) {
      emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(out.counterLocal));
      emitInstruction(IrOpcode::PushI64, 0);
      emitInstruction(IrOpcode::CmpLtI64, 0);
      const size_t jumpNonNegative = instructionCount();
      emitInstruction(IrOpcode::JumpIfZero, 0);
      emitLoopCountNegative();
      const size_t nonNegativeIndex = instructionCount();
      patchInstructionImm(jumpNonNegative, static_cast<int32_t>(nonNegativeIndex));
    }
  }

  out.checkIndex = instructionCount();
  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(out.counterLocal));
  if (countKind == LocalInfo::ValueKind::Int32) {
    emitInstruction(IrOpcode::PushI32, 0);
    emitInstruction(IrOpcode::CmpGtI32, 0);
  } else if (countKind == LocalInfo::ValueKind::Int64) {
    emitInstruction(IrOpcode::PushI64, 0);
    emitInstruction(IrOpcode::CmpGtI64, 0);
  } else {
    emitInstruction(IrOpcode::PushI64, 0);
    emitInstruction(IrOpcode::CmpNeI64, 0);
  }
  out.jumpEndIndex = instructionCount();
  emitInstruction(IrOpcode::JumpIfZero, 0);
  return true;
}

void emitCountedLoopIterationStep(const CountedLoopControl &control,
                                  const std::function<void(IrOpcode, uint64_t)> &emitInstruction) {
  emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(control.counterLocal));
  if (control.countKind == LocalInfo::ValueKind::Int32) {
    emitInstruction(IrOpcode::PushI32, 1);
    emitInstruction(IrOpcode::SubI64, 0);
  } else {
    emitInstruction(IrOpcode::PushI64, 1);
    emitInstruction(IrOpcode::SubI64, 0);
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(control.counterLocal));
  emitInstruction(IrOpcode::Jump, static_cast<uint64_t>(control.checkIndex));
}

void patchCountedLoopEnd(const CountedLoopControl &control,
                         const std::function<size_t()> &instructionCount,
                         const std::function<void(size_t, int32_t)> &patchInstructionImm) {
  const size_t endIndex = instructionCount();
  patchInstructionImm(control.jumpEndIndex, static_cast<int32_t>(endIndex));
}

bool emitBodyStatements(const HirExprViewRange &bodyStatements,
                        const LocalMap &localsIn,
                        const std::function<bool(const HirExprView &, LocalMap &)> &emitStatement) {
  LocalMap bodyLocals = localsIn;
  for (const auto &bodyStmt : bodyStatements) {
    if (!emitStatement(bodyStmt, bodyLocals)) {
      return false;
    }
  }
  return true;
}

bool emitBodyStatementsWithFileScope(
    const HirExprViewRange &bodyStatements,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, LocalMap &)> &emitStatement,
    const std::function<bool()> &emitAfterBody,
    const std::function<void()> &pushFileScope,
    const std::function<void()> &emitCurrentFileScopeCleanup,
    const std::function<void()> &popFileScope) {
  pushFileScope();
  if (!emitBodyStatements(bodyStatements, localsIn, emitStatement)) {
    return false;
  }
  if (emitAfterBody && !emitAfterBody()) {
    return false;
  }
  emitCurrentFileScopeCleanup();
  popFileScope();
  return true;
}

bool declareForConditionBinding(
    const HirExprView &binding,
    LocalMap &locals,
    int32_t &nextLocal,
    const std::function<bool(const HirExprView &)> &isBindingMutable,
    const std::function<LocalInfo::Kind(const HirExprView &)> &bindingKind,
    const std::function<LocalInfo::ValueKind(const HirExprView &, LocalInfo::Kind)>
        &bindingValueKind,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath,
    const std::function<void(const HirExprView &, LocalInfo &)> &applyStructArrayInfo,
    const std::function<void(const HirExprView &, LocalInfo &)> &applyStructValueInfo,
    std::string &error) {
  if (binding.args().size() != 1) {
    error = "binding requires exactly one argument";
    return false;
  }
  if (locals.count(binding.name()) > 0) {
    error = "binding redefines existing name: " + binding.name();
    return false;
  }

  LocalInfo info;
  info.index = nextLocal++;
  info.isMutable = isBindingMutable(binding);
  info.kind = bindingKind(binding);
  info.valueKind = LocalInfo::ValueKind::Unknown;
  info.keyValueKeyKind = LocalInfo::ValueKind::Unknown;
  info.keyValueValueKind = LocalInfo::ValueKind::Unknown;
  if (bindingSpellsTypeInHir(binding)) {
    info.valueKind = bindingValueKind(binding, info.kind);
  } else if (info.kind == LocalInfo::Kind::Value) {
    info.valueKind = inferExprKind(binding.args().front(), locals);
    if (info.valueKind == LocalInfo::ValueKind::Unknown) {
      std::string builtinComparison;
      if (getBuiltinComparisonName(binding.args().front(), builtinComparison)) {
        info.valueKind = LocalInfo::ValueKind::Bool;
      }
    }
    if (info.valueKind == LocalInfo::ValueKind::Unknown) {
      std::string inferredStruct = inferStructExprPath(binding.args().front(), locals);
      if (!inferredStruct.empty()) {
        info.structTypeName = inferredStruct;
      } else {
        info.valueKind = LocalInfo::ValueKind::Int32;
      }
    }
  }
  applyStructArrayInfo(binding, info);
  applyStructValueInfo(binding, info);
  if (info.structTypeName.empty() && info.kind == LocalInfo::Kind::Value) {
    std::string inferredStruct = inferStructExprPath(binding.args().front(), locals);
    if (!inferredStruct.empty()) {
      info.structTypeName = inferredStruct;
    }
  }
  if (info.kind == LocalInfo::Kind::Value && !info.structTypeName.empty()) {
    info.valueKind = LocalInfo::ValueKind::Int64;
  }
  locals.emplace(binding.name(), info);
  return true;
}

bool emitForConditionBindingInit(
    const HirExprView &binding,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    std::string &error) {
  if (binding.args().size() != 1) {
    error = "binding requires exactly one argument";
    return false;
  }
  auto it = localsIn.find(binding.name());
  if (it == localsIn.end()) {
    error = "binding missing local: " + binding.name();
    return false;
  }
  if (!emitExpr(binding.args().front(), localsIn)) {
    return false;
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(it->second.index));
  return true;
}

} // namespace primec::ir_lowerer
