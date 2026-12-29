#include "core/IrLowererFunctionEmitter.h"
#include "emit/IrLowererNameLiteralEmit.h"
#include "core/IrLowererHirExprView.h"

#include <cstring>
#include <limits>

#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "strings/IrLowererStringLiteralHelpers.h"
#include "strings/IrLowererStringPushMarks.h"

namespace primec::ir_lowerer {

namespace {

using TaskSpawnSite = LowerSetupStageState::TaskSpawnSite;

// The wait of a task whose structs crossed in a heap block (LowerSetupStageState::TaskSpawnSite) hands the arguments
// it lent back to their owners and frees the block.
void emitTaskBlockRelease(std::vector<IrInstruction> &instructions, const TaskSpawnSite &site) {
  for (const int32_t dropFlagLocal : site.lentArgumentDropFlags) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(dropFlagLocal));
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(site.blockLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::HeapFree, 0);
}

// A struct result: the task wrote it at the block's start, and the binding's own block takes it over.
bool emitTaskStructResultTakeOver(const NameLiteralServices &s,
                                  const LocalInfo &local,
                                  const TaskSpawnSite &site) {
  auto &instructions = s.setupStage.function.instructions;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(site.handleLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::TaskWait, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  if (!emitStructCopyFromPtrs(instructions, local.index, site.blockLocal, site.resultSlots)) {
    return false;
  }
  if (local.dropFlagLocal >= 0) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(local.dropFlagLocal));
  }
  emitTaskBlockRelease(instructions, site);
  return true;
}

// A vector result: the task copied the record into the block; it moves to a record of this frame, whose address is
// the value, and the waiter owns the vector it holds.
bool emitTaskVectorResultWait(const NameLiteralServices &s, const TaskSpawnSite &vectorSite) {
  auto &instructions = s.setupStage.function.instructions;
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::TaskWait, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  const int32_t destPtrLocal = s.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(vectorSite.resultRecordLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
  if (!emitStructCopyFromPtrs(
          instructions, destPtrLocal, vectorSite.blockLocal, vectorSite.resultSlots, [&]() {
            return s.allocTempLocal();
          })) {
    return false;
  }
  emitTaskBlockRelease(instructions, vectorSite);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(vectorSite.resultRecordLocal));
  return true;
}

// The only read of a task handle the checker allows is a wait (`wait(t)`, or a name in a multi-wait tuple), and it
// consumes the handle. A `Task<void>` wait pushes 0, which its statement pops.
bool emitTaskHandleWait(const NameLiteralServices &s, const LocalInfo &local) {
  auto &instructions = s.setupStage.function.instructions;
  if (local.taskSpawnSite >= 0) {
    const TaskSpawnSite &vectorSite =
        s.setupStage.taskSpawnSites[static_cast<size_t>(local.taskSpawnSite)];
    if (vectorSite.resultIsVector) {
      return emitTaskVectorResultWait(s, vectorSite);
    }
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::TaskWait, 0);
  if (local.taskSpawnSite >= 0) {
    emitTaskBlockRelease(instructions,
                         s.setupStage.taskSpawnSites[static_cast<size_t>(local.taskSpawnSite)]);
  }
  return true;
}

bool emitLocalRead(const NameLiteralServices &s, const LocalInfo &local) {
  auto &instructions = s.setupStage.function.instructions;
  if (local.taskSpawnSite >= 0 && !local.isTaskHandle) {
    const TaskSpawnSite &site =
        s.setupStage.taskSpawnSites[static_cast<size_t>(local.taskSpawnSite)];
    if (!emitTaskStructResultTakeOver(s, local, site)) {
      return false;
    }
  }
  if (local.cLayout != nullptr) {
    s.error = "a layout(c) struct in C layout is read through its fields and location only for now "
              "(whole-value uses other than copies, passing and returning are not built)";
    return false;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(local.index));
  if (local.isTaskHandle) {
    return emitTaskHandleWait(s, local);
  }
  const bool isAggregateReference =
      local.kind == LocalInfo::Kind::Reference &&
      (!local.structTypeName.empty() || local.referenceToArray || local.referenceToVector ||
       hasKeyValueKinds(local) || local.referenceToBuffer);
  if (local.kind == LocalInfo::Kind::Reference && !isAggregateReference) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  }
  return true;
}

} // namespace

bool emitIntegerLiteral(const NameLiteralServices &s, const HirExprView &expr) {
  auto &instructions = s.setupStage.function.instructions;
  // A u16 literal is an i32 slot value; the other unsigned widths and i64 push 64 bits.
  if (expr.intWidth == 64 || (expr.isUnsigned && expr.intWidth != 16)) {
    IrInstruction inst;
    inst.op = IrOpcode::PushI64;
    inst.imm = expr.literalValue();
    IrLowererFunctionEmitter(instructions).emit(inst);
    return true;
  }
  int64_t value = static_cast<int64_t>(expr.literalValue());
  if (value < std::numeric_limits<int32_t>::min() || value > std::numeric_limits<int32_t>::max()) {
    s.error = "i32 literal out of range for native backend";
    return false;
  }
  IrInstruction inst;
  inst.op = IrOpcode::PushI32;
  inst.imm = static_cast<int32_t>(value);
  IrLowererFunctionEmitter(instructions).emit(inst);
  return true;
}

bool emitStringLiteral(const NameLiteralServices &s, const HirExprView &expr) {
  std::string decoded;
  if (!parseLowererStringLiteral(expr.stringValue(), decoded, s.error)) {
    return false;
  }
  int32_t index = s.internString(decoded);
  IrLowererFunctionEmitter(s.setupStage.function.instructions)
      .emit(stringLiteralPushOp(IrOpcode::PushI64), static_cast<uint64_t>(index));
  return true;
}

bool emitBoolLiteral(const NameLiteralServices &s, const HirExprView &expr) {
  IrInstruction inst;
  inst.op = IrOpcode::PushI32;
  inst.imm = expr.boolValue ? 1 : 0;
  IrLowererFunctionEmitter(s.setupStage.function.instructions).emit(inst);
  return true;
}

bool emitNameExpr(const NameLiteralServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  auto it = localsIn.find(expr.name());
  if (it != localsIn.end()) {
    return emitLocalRead(s, it->second);
  }
  if (s.hasEntryArgs && expr.name() == s.entryArgsName) {
    s.error = "native backend only supports count() on entry arguments";
    return false;
  }
  std::string mathConst;
  if (s.getMathConstantName(expr.name(), mathConst)) {
    double value = 0.0;
    if (mathConst == "pi") {
      value = 3.14159265358979323846;
    } else if (mathConst == "tau") {
      value = 6.28318530717958647692;
    } else if (mathConst == "e") {
      value = 2.71828182845904523536;
    }
    uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    IrLowererFunctionEmitter(s.setupStage.function.instructions).emit(IrOpcode::PushF64, bits);
    return true;
  }
  s.error = "native backend does not know identifier: " + expr.name();
  return false;
}

} // namespace primec::ir_lowerer
