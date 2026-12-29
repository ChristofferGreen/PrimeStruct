#include "primec/ir/ssa/SsaTargetValidation.h"

#include "../IrTargetValidationHelpers.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec {
namespace {

bool validateSsaFunction(const SsaModule &module,
                         size_t functionIndex,
                         const SsaFunction &function,
                         IrValidationTarget target,
                         std::string &error) {
  if (function.name.empty()) {
    return failTargetFunction(functionIndex, function.name, "empty function name", error);
  }
  if (function.blocks.empty()) {
    return failTargetFunction(functionIndex, function.name, "no instructions", error);
  }
  if (!validateTargetFunctionMetadata(
          functionIndex, function.name, function.metadata, target, error)) {
    return false;
  }

  size_t flatIndex = 0;
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Cast) {
        ++flatIndex;
        continue;
      }
      if (!validateTargetSimdOpcode(
              functionIndex, function.name, flatIndex, inst.op, inst.imm, target, error)) {
        return false;
      }
      if (!validateTargetInstructionCommon(functionIndex,
                                           function.name,
                                           flatIndex,
                                           inst.op,
                                           inst.imm,
                                           inst.isStringLiteral,
                                           module.stringTable.size(),
                                           module.hostImports,
                                           module.foreignImports,
                                           target,
                                           error)) {
        return false;
      }
      switch (inst.op) {
      case IrOpcode::Call:
      case IrOpcode::CallVoid:
        if (inst.imm >= module.functions.size()) {
          return failTargetInstruction(
              functionIndex, function.name, flatIndex, "invalid call target", error);
        }
        if (module.functions[static_cast<size_t>(inst.imm)].parameterTypes.size() >
            TargetMaxCallParameterCount) {
          return failTargetInstruction(functionIndex,
                                       function.name,
                                       flatIndex,
                                       "call target parameter count exceeds supported limit",
                                       error);
        }
        break;
      case IrOpcode::FunctionAddress:
        if (inst.imm >= module.functions.size()) {
          return failTargetInstruction(
              functionIndex, function.name, flatIndex, "invalid function address target", error);
        }
        break;
      case IrOpcode::TaskSpawn:
        if (inst.imm >= module.functions.size()) {
          return failTargetInstruction(
              functionIndex, function.name, flatIndex, "invalid task function", error);
        }
        if (module.functions[static_cast<size_t>(inst.imm)].parameterTypes.size() >
            TargetMaxCallParameterCount) {
          return failTargetInstruction(functionIndex,
                                       function.name,
                                       flatIndex,
                                       "task function parameter count exceeds supported limit",
                                       error);
        }
        break;
      default:
        break;
      }
      ++flatIndex;
    }
    if (block.terminator.kind == SsaTerminatorKind::Trap) {
      if (!validateTargetTrapAllowed(functionIndex, function.name, flatIndex, target, error)) {
        return false;
      }
    }
  }
  return true;
}

bool validateSsaNoOwnFrameAddressReturn(size_t functionIndex,
                                        const SsaFunction &function,
                                        std::string &error) {
  bool takesAddress = false;
  bool returnsValue = false;
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Op &&
          (inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes)) {
        takesAddress = true;
      }
    }
    if (block.terminator.kind == SsaTerminatorKind::Ret &&
        (function.returnType == SsaType::I32 || function.returnType == SsaType::I64 ||
         function.returnType == SsaType::Ptr)) {
      returnsValue = true;
    }
  }
  if (!takesAddress || !returnsValue || function.blocks.empty()) {
    return true;
  }

  // Forward may-analysis over SSA values and local slots.
  std::vector<bool> taintedValue(function.values.size(), false);
  std::unordered_map<uint64_t, bool> taintedLocal;
  std::vector<bool> inQueue(function.blocks.size(), false);
  std::priority_queue<SsaBlockId, std::vector<SsaBlockId>, std::greater<SsaBlockId>> worklist;
  worklist.push(0);
  inQueue[0] = true;

  const auto markValue = [&](SsaValueId v, bool tainted) {
    if (tainted && v != SsaNoValue && v < taintedValue.size() && !taintedValue[v]) {
      taintedValue[v] = true;
      return true;
    }
    return false;
  };
  const auto isValueTainted = [&](SsaValueId v) {
    return v != SsaNoValue && v < taintedValue.size() && taintedValue[v];
  };

  while (!worklist.empty()) {
    const SsaBlockId blockId = worklist.top();
    worklist.pop();
    inQueue[blockId] = false;
    const SsaBlock &block = function.blocks[blockId];
    bool changed = false;
    size_t flatIndex = 0;
    for (SsaBlockId prev = 0; prev < blockId; ++prev) {
      flatIndex += function.blocks[prev].instructions.size();
    }
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Cast) {
        if (!inst.operands.empty() && isValueTainted(inst.operands[0])) {
          changed |= markValue(inst.result, true);
        }
        ++flatIndex;
        continue;
      }
      switch (inst.op) {
      case IrOpcode::AddressOfLocal:
      case IrOpcode::AddressOfLocalBytes:
        changed |= markValue(inst.result, true);
        break;
      case IrOpcode::LoadLocal: {
        const auto it = taintedLocal.find(inst.imm);
        if (it != taintedLocal.end() && it->second) {
          changed |= markValue(inst.result, true);
        }
        break;
      }
      case IrOpcode::StoreLocal:
        if (!inst.operands.empty() && isValueTainted(inst.operands[0])) {
          bool &slot = taintedLocal[inst.imm];
          if (!slot) {
            slot = true;
            changed = true;
          }
        }
        break;
      case IrOpcode::AddI32:
      case IrOpcode::AddI64:
      case IrOpcode::SubI32:
      case IrOpcode::SubI64:
        for (const SsaValueId op : inst.operands) {
          if (isValueTainted(op)) {
            changed |= markValue(inst.result, true);
            break;
          }
        }
        break;
      default:
        break;
      }
      ++flatIndex;
    }

    const SsaTerminator &term = block.terminator;
    if (term.kind == SsaTerminatorKind::Ret && isValueTainted(term.value)) {
      return failTargetInstruction(functionIndex,
                                   function.name,
                                   flatIndex,
                                   "a called function returns an address of its own frame",
                                   error);
    }

    const auto propagateTarget = [&](const SsaBranchTarget &edge) {
      if (edge.block == SsaNoBlock || edge.block >= function.blocks.size()) {
        return;
      }
      const SsaBlock &targetBlock = function.blocks[edge.block];
      bool targetChanged = false;
      const size_t argCount = std::min(edge.args.size(), targetBlock.params.size());
      for (size_t i = 0; i < argCount; ++i) {
        if (isValueTainted(edge.args[i])) {
          targetChanged |= markValue(targetBlock.params[i], true);
        }
      }
      if ((targetChanged || changed) && !inQueue[edge.block]) {
        inQueue[edge.block] = true;
        worklist.push(edge.block);
      }
    };
    if (term.kind == SsaTerminatorKind::Br) {
      propagateTarget(term.onTrue);
    } else if (term.kind == SsaTerminatorKind::CondBr) {
      propagateTarget(term.onTrue);
      propagateTarget(term.onFalse);
    }
  }
  return true;
}

bool validateSsaTaskWaitOperands(size_t functionIndex,
                                 const SsaFunction &function,
                                 std::string &error) {
  bool waits = false;
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::TaskWait) {
        waits = true;
        break;
      }
    }
    if (waits) {
      break;
    }
  }
  if (!waits || function.blocks.empty()) {
    return true;
  }

  // Forward must-analysis: a value is a task handle iff every reaching path is
  // derived from `TaskSpawn` (propagated through `Cast`, flow-sensitive locals, and block params).
  std::unordered_map<uint64_t, size_t> localIndex;
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Op &&
          (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal)) {
        if (localIndex.find(inst.imm) == localIndex.end()) {
          const size_t nextIdx = localIndex.size();
          localIndex.emplace(inst.imm, nextIdx);
        }
      }
    }
  }
  const size_t localCount = localIndex.size();
  const size_t blockCount = function.blocks.size();
  // 0=unknown, 1=handle, 2=non-handle
  std::vector<uint8_t> valueState(function.values.size(), 0);
  std::vector<std::vector<uint8_t>> localIn(blockCount, std::vector<uint8_t>(localCount, 0));
  std::vector<bool> visited(blockCount, false);
  visited[0] = true;
  std::fill(localIn[0].begin(), localIn[0].end(), uint8_t{2});

  auto meet = [](uint8_t cur, uint8_t incoming) -> uint8_t {
    if (cur == 0) {
      return incoming;
    }
    if (incoming == 0) {
      return cur;
    }
    return (cur == 1 && incoming == 1) ? 1 : 2;
  };
  auto evalValue = [&](SsaValueId v) -> uint8_t {
    if (v == SsaNoValue || v >= valueState.size()) {
      return 2;
    }
    return valueState[v] == 0 ? 2 : valueState[v];
  };

  for (const SsaValueId param : function.blocks[0].params) {
    if (param < valueState.size()) {
      valueState[param] = 2;
    }
  }

  std::vector<uint8_t> curLocals(localCount, 2);
  bool progress = true;
  const size_t maxRounds = blockCount * 2 + 4;
  for (size_t round = 0; round < maxRounds && progress; ++round) {
    progress = false;
    for (size_t blockId = 0; blockId < blockCount; ++blockId) {
      if (!visited[blockId]) {
        continue;
      }
      const SsaBlock &block = function.blocks[blockId];
      for (size_t i = 0; i < localCount; ++i) {
        curLocals[i] = localIn[blockId][i] == 0 ? 2 : localIn[blockId][i];
      }
      for (const SsaInstruction &inst : block.instructions) {
        uint8_t next = 2;
        if (inst.kind == SsaInstructionKind::Cast) {
          next = inst.operands.empty() ? 2 : evalValue(inst.operands[0]);
        } else if (inst.op == IrOpcode::TaskSpawn) {
          next = 1;
        } else if (inst.op == IrOpcode::LoadLocal) {
          const auto it = localIndex.find(inst.imm);
          next = it != localIndex.end() ? curLocals[it->second] : 2;
        } else if (inst.op == IrOpcode::StoreLocal) {
          if (!inst.operands.empty()) {
            const auto it = localIndex.find(inst.imm);
            if (it != localIndex.end()) {
              curLocals[it->second] = evalValue(inst.operands[0]);
            }
          }
          continue;
        } else if (inst.op == IrOpcode::TaskWait) {
          next = 2;
        }
        if (inst.result != SsaNoValue && inst.result < valueState.size()) {
          const uint8_t merged = meet(valueState[inst.result], next);
          if (merged != valueState[inst.result]) {
            valueState[inst.result] = merged;
            progress = true;
          }
        }
      }
      const auto propEdge = [&](const SsaBranchTarget &edge) {
        if (edge.block == SsaNoBlock || edge.block >= blockCount) {
          return;
        }
        if (!visited[edge.block]) {
          visited[edge.block] = true;
          progress = true;
        }
        for (size_t i = 0; i < localCount; ++i) {
          const uint8_t merged = meet(localIn[edge.block][i], curLocals[i]);
          if (merged != localIn[edge.block][i]) {
            localIn[edge.block][i] = merged;
            progress = true;
          }
        }
        const SsaBlock &dst = function.blocks[edge.block];
        const size_t count = std::min(edge.args.size(), dst.params.size());
        for (size_t i = 0; i < count; ++i) {
          const SsaValueId param = dst.params[i];
          if (param < valueState.size()) {
            const uint8_t merged = meet(valueState[param], evalValue(edge.args[i]));
            if (merged != valueState[param]) {
              valueState[param] = merged;
              progress = true;
            }
          }
        }
      };
      if (block.terminator.kind == SsaTerminatorKind::Br) {
        propEdge(block.terminator.onTrue);
      } else if (block.terminator.kind == SsaTerminatorKind::CondBr) {
        propEdge(block.terminator.onTrue);
        propEdge(block.terminator.onFalse);
      }
    }
  }

  size_t flatIndex = 0;
  for (size_t blockId = 0; blockId < blockCount; ++blockId) {
    const SsaBlock &block = function.blocks[blockId];
    for (const SsaInstruction &inst : block.instructions) {
      if (visited[blockId] && inst.kind == SsaInstructionKind::Op &&
          inst.op == IrOpcode::TaskWait) {
        if (inst.operands.empty() || evalValue(inst.operands[0]) != 1) {
          return failTargetInstruction(
              functionIndex, function.name, flatIndex, "task wait operand is not a task handle", error);
        }
      }
      ++flatIndex;
    }
  }
  return true;
}

bool findSsaGlslRecursionCycle(const SsaModule &module, std::string &error) {
  std::vector<std::vector<size_t>> calleesOf(module.functions.size());
  for (size_t caller = 0; caller < module.functions.size(); ++caller) {
    for (const SsaBlock &block : module.functions[caller].blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.kind == SsaInstructionKind::Op &&
            (inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) &&
            inst.imm < module.functions.size()) {
          calleesOf[caller].push_back(static_cast<size_t>(inst.imm));
        }
      }
    }
  }

  enum class VisitState : uint8_t { Unvisited, OnStack, Done };
  std::vector<VisitState> state(module.functions.size(), VisitState::Unvisited);
  for (size_t start = 0; start < module.functions.size(); ++start) {
    if (state[start] != VisitState::Unvisited) {
      continue;
    }
    std::vector<std::pair<size_t, size_t>> frames;
    frames.push_back({start, 0});
    state[start] = VisitState::OnStack;
    while (!frames.empty()) {
      const size_t node = frames.back().first;
      size_t &nextEdge = frames.back().second;
      if (nextEdge < calleesOf[node].size()) {
        const size_t callee = calleesOf[node][nextEdge];
        ++nextEdge;
        if (state[callee] == VisitState::OnStack) {
          failTargetFunction(node,
                             module.functions[node].name,
                             "glsl target does not support recursive function calls (calls " +
                                 module.functions[callee].name + ")",
                             error);
          return true;
        }
        if (state[callee] == VisitState::Unvisited) {
          state[callee] = VisitState::OnStack;
          frames.push_back({callee, 0});
        }
      } else {
        state[node] = VisitState::Done;
        frames.pop_back();
      }
    }
  }
  return false;
}

} // namespace

bool validateSsaModuleForTarget(const SsaModule &module,
                                IrValidationTarget target,
                                std::string &error,
                                bool allowImports) {
  error.clear();

  if (module.entryIndex < 0 || static_cast<size_t>(module.entryIndex) >= module.functions.size()) {
    error = "invalid IR entry index";
    return false;
  }
  if (target == IrValidationTarget::Native &&
      module.stringTable.size() > static_cast<size_t>(std::numeric_limits<uint32_t>::max())) {
    error = "native string table exceeds 32-bit limit";
    return false;
  }

  if (!validateTargetImportTables(module.hostImports, module.foreignImports, error)) {
    return false;
  }

  if (const char *backendName = atomicRejectingBackendName(target)) {
    for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
      const SsaFunction &function = module.functions[functionIndex];
      size_t flatIndex = 0;
      for (const SsaBlock &block : function.blocks) {
        for (const SsaInstruction &inst : block.instructions) {
          if (inst.kind == SsaInstructionKind::Op && isConditionOpcode(inst.op) &&
              !validateTargetConcurrencyOpcode(
                  functionIndex, function.name, flatIndex, inst.op, target, backendName, error)) {
            return false;
          }
          ++flatIndex;
        }
      }
    }
    for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
      const SsaFunction &function = module.functions[functionIndex];
      size_t flatIndex = 0;
      for (const SsaBlock &block : function.blocks) {
        for (const SsaInstruction &inst : block.instructions) {
          if (inst.kind == SsaInstructionKind::Op &&
              (isAtomicOpcode(inst.op) || isMutexOpcode(inst.op)) &&
              !validateTargetConcurrencyOpcode(
                  functionIndex, function.name, flatIndex, inst.op, target, backendName, error)) {
            return false;
          }
          ++flatIndex;
        }
      }
    }
  }

  std::unordered_set<std::string> functionNames;
  functionNames.reserve(module.functions.size());
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    const SsaFunction &function = module.functions[functionIndex];
    if (!functionNames.insert(function.name).second) {
      error = "duplicate IR function name: " + function.name;
      return false;
    }
    if (function.isImport && allowImports) {
      continue;
    }
    if (function.isImport) {
      error = "IR function " + function.name + " is an import of library " +
              function.importLibrary + " that was not linked";
      return false;
    }
    if (!validateSsaFunction(module, functionIndex, function, target, error)) {
      return false;
    }
    if (!validateSsaTaskWaitOperands(functionIndex, function, error)) {
      return false;
    }
  }

  std::vector<bool> called(module.functions.size(), false);
  for (const SsaFunction &function : module.functions) {
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.kind == SsaInstructionKind::Op &&
            (inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid ||
             inst.op == IrOpcode::TaskSpawn || inst.op == IrOpcode::FunctionAddress) &&
            inst.imm < module.functions.size()) {
          called[static_cast<size_t>(inst.imm)] = true;
        }
      }
    }
  }
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    if (called[functionIndex] &&
        !validateSsaNoOwnFrameAddressReturn(
            functionIndex, module.functions[functionIndex], error)) {
      return false;
    }
  }

  if (isGlslTarget(target) && findSsaGlslRecursionCycle(module, error)) {
    return false;
  }

  if (!verifySsaModule(module, error)) {
    return false;
  }

  return true;
}

} // namespace primec
