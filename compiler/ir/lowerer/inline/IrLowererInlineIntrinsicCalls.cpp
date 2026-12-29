#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererInlineIntrinsicCalls.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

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

namespace {

// The arguments of the intrinsic in the parameter order of its definition.
bool orderIntrinsicArguments(const InlineCallContext &context,
                             std::vector<HirExprPtr> &orderedArgs,
                             std::vector<HirExprPtr> &packedArgs) {
  HirParameterList params;
  size_t packedParamIndex = 0;
  return ir_lowerer::buildInlineCallOrderedArguments(context.callExpr,
                                                     context.callee,
                                                     context.structNames,
                                                     context.callerLocals,
                                                     params,
                                                     orderedArgs,
                                                     packedArgs,
                                                     packedParamIndex,
                                                     context.error);
}

std::optional<bool> tryEmitAtomicIntrinsicCall(const InlineCallContext &context) {
  const HirDefinitionView &callee = context.callee;
  if (!isHostDefinition(callee) || !isAtomicIntrinsicHostPath(callee.fullPath)) {
    return std::nullopt;
  }
  const auto &callerLocals = context.callerLocals;
  const bool requireValue = context.requireValue;
  auto &error = context.error;
  auto &function = context.function;
  auto &emitExpr = context.emitExpr;
  // An atomic operation of /std/sync: the cell address and the values on the stack, then one Atomic* opcode
  // whose imm is the width (docs/spec/vm-design.md, Atomics).
  std::string_view operation =
      std::string_view(callee.fullPath).substr(std::string_view("/std/sync/__psatomic_").size());
  uint64_t width = 0;
  if (operation.ends_with("_i32")) {
    width = 32;
  } else if (operation.ends_with("_i64")) {
    width = 64;
  }
  if (width != 0) {
    operation.remove_suffix(4);
  }
  std::optional<IrOpcode> opcode;
  size_t operandCount = 0;
  if (operation == "load") {
    opcode = IrOpcode::AtomicLoad;
    operandCount = 1;
  } else if (operation == "store") {
    opcode = IrOpcode::AtomicStore;
    operandCount = 2;
  } else if (operation == "add") {
    opcode = IrOpcode::AtomicAdd;
    operandCount = 2;
  } else if (operation == "exchange") {
    opcode = IrOpcode::AtomicExchange;
    operandCount = 2;
  } else if (operation == "compare_exchange") {
    opcode = IrOpcode::AtomicCompareExchange;
    operandCount = 3;
  }
  if (width == 0 || !opcode.has_value()) {
    error = "unknown atomic operation: " + callee.fullPath;
    return false;
  }
  std::vector<HirExprPtr> atomicOrderedArgs;
  std::vector<HirExprPtr> atomicPackedArgs;
  if (!orderIntrinsicArguments(context, atomicOrderedArgs, atomicPackedArgs)) {
    return false;
  }
  if (!atomicPackedArgs.empty() || atomicOrderedArgs.size() != operandCount ||
      callee.parameters.size() != operandCount) {
    error = "atomic operation argument mismatch for " + callee.fullPath;
    return false;
  }
  for (HirExprPtr argExpr : atomicOrderedArgs) {
    if (argExpr == nullptr) {
      error = "internal error: missing argument for atomic operation " + callee.fullPath;
      return false;
    }
    if (!emitExpr(*argExpr, callerLocals)) {
      return false;
    }
  }
  IrLowererFunctionEmitter(function.instructions).emit(*opcode, width);
  if (!requireValue && *opcode != IrOpcode::AtomicStore) {
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Pop, 0);
  }
  return true;
}

std::optional<bool> tryEmitMutexIntrinsicCall(const InlineCallContext &context) {
  const HirDefinitionView &callee = context.callee;
  if (!isHostDefinition(callee) || !isMutexIntrinsicHostPath(callee.fullPath)) {
    return std::nullopt;
  }
  const auto &callerLocals = context.callerLocals;
  auto &error = context.error;
  auto &function = context.function;
  auto &emitExpr = context.emitExpr;
  // A lock operation of a /std/sync Mutex: the lock slot address on the stack, then MutexLock or MutexUnlock
  // (docs/spec/vm-design.md, Mutexes).
  const std::string_view operation =
      std::string_view(callee.fullPath).substr(std::string_view("/std/sync/__psmutex_").size());
  std::optional<IrOpcode> opcode;
  if (operation == "lock") {
    opcode = IrOpcode::MutexLock;
  } else if (operation == "unlock") {
    opcode = IrOpcode::MutexUnlock;
  }
  if (!opcode.has_value()) {
    error = "unknown mutex operation: " + callee.fullPath;
    return false;
  }
  std::vector<HirExprPtr> mutexOrderedArgs;
  std::vector<HirExprPtr> mutexPackedArgs;
  if (!orderIntrinsicArguments(context, mutexOrderedArgs, mutexPackedArgs)) {
    return false;
  }
  if (!mutexPackedArgs.empty() || mutexOrderedArgs.size() != 1 || callee.parameters.size() != 1 ||
      mutexOrderedArgs.front() == nullptr) {
    error = "mutex operation argument mismatch for " + callee.fullPath;
    return false;
  }
  if (!emitExpr(*mutexOrderedArgs.front(), callerLocals)) {
    return false;
  }
  IrLowererFunctionEmitter(function.instructions).emit(*opcode, 0);
  return true;
}

std::optional<bool> tryEmitChannelIntrinsicCall(const InlineCallContext &context) {
  const HirDefinitionView &callee = context.callee;
  if (!isHostDefinition(callee) || !isChannelIntrinsicHostPath(callee.fullPath)) {
    return std::nullopt;
  }
  const auto &callerLocals = context.callerLocals;
  auto &error = context.error;
  auto &function = context.function;
  auto &internString = context.internString;
  auto &emitExpr = context.emitExpr;
  // What a /std/sync Channel is built from besides its lock (docs/spec/vm-design.md, Conditions): the condition
  // slot address (and for a wait the lock slot address after it) on the stack, then the opcode; or the runtime
  // error of a send on a closed channel.
  const std::string_view operation =
      std::string_view(callee.fullPath).substr(std::string_view("/std/sync/").size());
  std::optional<IrOpcode> opcode;
  size_t operandCount = 0;
  if (operation == "__pscondition_wait") {
    opcode = IrOpcode::ConditionWait;
    operandCount = 2;
  } else if (operation == "__pscondition_notify") {
    opcode = IrOpcode::ConditionNotify;
    operandCount = 1;
  } else if (operation != "__pschannel_send_closed") {
    error = "unknown channel operation: " + callee.fullPath;
    return false;
  }
  std::vector<HirExprPtr> channelOrderedArgs;
  std::vector<HirExprPtr> channelPackedArgs;
  if (!orderIntrinsicArguments(context, channelOrderedArgs, channelPackedArgs)) {
    return false;
  }
  if (!channelPackedArgs.empty() || channelOrderedArgs.size() != operandCount ||
      callee.parameters.size() != operandCount) {
    error = "channel operation argument mismatch for " + callee.fullPath;
    return false;
  }
  for (HirExprPtr argExpr : channelOrderedArgs) {
    if (argExpr == nullptr) {
      error = "internal error: missing argument for channel operation " + callee.fullPath;
      return false;
    }
    if (!emitExpr(*argExpr, callerLocals)) {
      return false;
    }
  }
  if (opcode.has_value()) {
    IrLowererFunctionEmitter(function.instructions).emit(*opcode, 0);
  } else {
    ir_lowerer::emitSendOnClosedChannel(function, internString);
  }
  return true;
}

} // namespace

std::optional<bool> tryEmitInlineIntrinsicCall(const InlineCallContext &context) {
  using Rule = std::optional<bool> (*)(const InlineCallContext &);
  static const Rule Rules[] = {
      tryEmitAtomicIntrinsicCall, tryEmitMutexIntrinsicCall, tryEmitChannelIntrinsicCall};
  for (const Rule rule : Rules) {
    if (const std::optional<bool> emitted = rule(context); emitted.has_value()) {
      return emitted;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
