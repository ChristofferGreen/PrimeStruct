#include "primec/ir/IrValidation.h"

#include "primec/ir/IrCfg.h"
#include "IrForeignValidation.h"
#include "IrSimdValidation.h"
#include "IrTargetValidationHelpers.h"
#include "primec/ir/IrOpcodeTable.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec {
namespace {

constexpr uint64_t MaxValidationLocalSlots = 1ull << 20;
constexpr uint64_t MaxValidationLocalAnalysisBytes = 512ull * 1024ull * 1024ull;

bool exceedsValidationLocalBitBudget(size_t blockCount, uint64_t frameSlots) {
  if (frameSlots > MaxValidationLocalSlots) {
    return true;
  }
  if (frameSlots == 0 || blockCount == 0) {
    return false;
  }
  const uint64_t wordsPerBlock = (frameSlots + 63u) / 64u;
  const uint64_t bytesPerBlock = wordsPerBlock * sizeof(uint64_t);
  return static_cast<uint64_t>(blockCount) > MaxValidationLocalAnalysisBytes / bytesPerBlock;
}

bool validateFunction(const IrModule &module,
                      size_t functionIndex,
                      const IrFunction &function,
                      IrValidationTarget target,
                      std::string &error) {
  if (function.name.empty()) {
    return failTargetFunction(functionIndex, function.name, "empty function name", error);
  }
  if (function.instructions.empty()) {
    return failTargetFunction(functionIndex, function.name, "no instructions", error);
  }
  if (!validateTargetFunctionMetadata(
          functionIndex, function.name, function.metadata, target, error)) {
    return false;
  }

  for (size_t instructionIndex = 0; instructionIndex < function.instructions.size();
       ++instructionIndex) {
    const IrInstruction &inst = function.instructions[instructionIndex];
    if (!validateTargetInstructionCommon(functionIndex,
                                         function.name,
                                         instructionIndex,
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
    case IrOpcode::JumpIfZero:
    case IrOpcode::Jump:
      if (inst.imm > function.instructions.size()) {
        return failTargetInstruction(
            functionIndex, function.name, instructionIndex, "invalid jump target", error);
      }
      break;
    case IrOpcode::Call:
    case IrOpcode::CallVoid:
      if (inst.imm >= module.functions.size()) {
        return failTargetInstruction(
            functionIndex, function.name, instructionIndex, "invalid call target", error);
      }
      if (module.functions[static_cast<size_t>(inst.imm)].parameterCount >
          TargetMaxCallParameterCount) {
        return failTargetInstruction(functionIndex,
                                     function.name,
                                     instructionIndex,
                                     "call target parameter count exceeds supported limit",
                                     error);
      }
      break;
    case IrOpcode::FunctionAddress:
      if (inst.imm >= module.functions.size()) {
        return failTargetInstruction(functionIndex,
                                     function.name,
                                     instructionIndex,
                                     "invalid function address target",
                                     error);
      }
      break;
    case IrOpcode::TaskSpawn:
      if (inst.imm >= module.functions.size()) {
        return failTargetInstruction(
            functionIndex, function.name, instructionIndex, "invalid task function", error);
      }
      if (module.functions[static_cast<size_t>(inst.imm)].parameterCount >
          TargetMaxCallParameterCount) {
        return failTargetInstruction(functionIndex,
                                     function.name,
                                     instructionIndex,
                                     "task function parameter count exceeds supported limit",
                                     error);
      }
      break;
    default:
      break;
    }
  }
  return true;
}

// Every reachable instruction must find the operands it consumes, and paths that
// meet at a block must arrive with the same operand-stack depth. The shared CFG
// (IrCfg.h) propagates the depth from the entry, which starts at the function's
// parameter count; unreachable code is not analyzed.
// One bit per tracked local slot, 64 to a word: the frame-address and task-handle analyses merge whole local sets at
// every CFG edge, and a function inlined from a long body has thousands of locals and blocks. A bit past the end reads
// as clear, so a set grows only as far as the highest tracked slot it holds.
class LocalBits {
public:
  bool test(size_t index) const {
    const size_t word = index >> 6;
    return word < words_.size() && ((words_[word] >> (index & 63)) & 1u) != 0;
  }
  void set(size_t index, bool value) {
    const size_t word = index >> 6;
    if (word >= words_.size()) {
      if (!value) {
        return;
      }
      words_.resize(word + 1, 0);
    }
    const uint64_t mask = uint64_t{1} << (index & 63);
    if (value) {
      words_[word] |= mask;
    } else {
      words_[word] &= ~mask;
    }
  }
  // this |= other; true when a bit turned on.
  bool orWith(const LocalBits &other) {
    if (other.words_.size() > words_.size()) {
      words_.resize(other.words_.size(), 0);
    }
    uint64_t added = 0;
    for (size_t w = 0; w < other.words_.size(); ++w) {
      const uint64_t next = words_[w] | other.words_[w];
      added |= next ^ words_[w];
      words_[w] = next;
    }
    return added != 0;
  }
  // this &= other; true when a bit turned off.
  bool andWith(const LocalBits &other) {
    uint64_t removed = 0;
    for (size_t w = 0; w < words_.size(); ++w) {
      const uint64_t next = words_[w] & (w < other.words_.size() ? other.words_[w] : 0);
      removed |= next ^ words_[w];
      words_[w] = next;
    }
    return removed != 0;
  }

private:
  std::vector<uint64_t> words_;
};

// The local slots an analysis tracks, numbered in the order a tracked value (a frame address, a task handle) is first
// stored into one. A slot that never receives one always reads as untracked, so the bit sets of every block are as
// wide as the slots that matter, not as the frame (TODO-6931: a function of many inlined calls has thousands of slots
// and blocks, and a frame-wide set per block exceeded the analysis budget).
class TrackedSlots {
public:
  static constexpr size_t None = std::numeric_limits<size_t>::max();
  size_t find(uint64_t slot) const {
    const auto it = indices_.find(slot);
    return it == indices_.end() ? None : it->second;
  }
  size_t add(uint64_t slot) {
    return indices_.emplace(slot, indices_.size()).first->second;
  }
  size_t count() const {
    return indices_.size();
  }

private:
  std::unordered_map<uint64_t, size_t> indices_;
};

// Stores the top operand into a local slot of a tracking analysis: a tracked value makes the slot tracked. False when
// the tracked slots outgrow the analysis budget.
bool storeTrackedLocal(
    uint64_t slot, bool tracked, size_t blockCount, TrackedSlots &slots, LocalBits &locals) {
  size_t index = slots.find(slot);
  if (index == TrackedSlots::None) {
    if (!tracked) {
      return true;
    }
    index = slots.add(slot);
    if (exceedsValidationLocalBitBudget(blockCount, slots.count())) {
      return false;
    }
  }
  locals.set(index, tracked);
  return true;
}

bool loadTrackedLocal(uint64_t slot, const TrackedSlots &slots, const LocalBits &locals) {
  const size_t index = slots.find(slot);
  return index != TrackedSlots::None && locals.test(index);
}

// The blocks a forward dataflow analysis still has to visit, lowest index first. Blocks are numbered in code order, so
// a forward edge goes to a higher index: visiting the lowest pending block first lets every predecessor merge into a
// block before the block runs, and a block is revisited only when a loop edge changes its entry. A LIFO stack revisits
// blocks once per change that travels along each path, which is quadratic in a long function with many joins.
class BlockWorklist {
public:
  explicit BlockWorklist(size_t blockCount) : queued_(blockCount, false) {
  }
  bool empty() const {
    return pending_.empty();
  }
  void push(size_t block) {
    if (!queued_[block]) {
      queued_[block] = true;
      pending_.push(block);
    }
  }
  size_t pop() {
    const size_t block = pending_.top();
    pending_.pop();
    queued_[block] = false;
    return block;
  }

private:
  std::priority_queue<size_t, std::vector<size_t>, std::greater<size_t>> pending_;
  std::vector<bool> queued_;
};

bool validateStackBalance(const IrModule &module,
                          size_t functionIndex,
                          const IrFunction &function,
                          std::string &error) {
  IrCfg cfg;
  IrCfgError cfgError;
  if (buildIrCfg(function, module, cfg, cfgError)) {
    return true;
  }
  const char *message = "operand stack is inconsistent";
  switch (cfgError.kind) {
  case IrCfgErrorKind::StackUnderflow:
    message = "operand stack underflow";
    break;
  case IrCfgErrorKind::InvalidDup:
    message = "dup with an empty operand stack";
    break;
  case IrCfgErrorKind::InconsistentDepth:
    message = "paths reach this block with different operand stack depths";
    break;
  case IrCfgErrorKind::InvalidJumpTarget:
    message = "invalid jump target";
    break;
  case IrCfgErrorKind::UnsupportedOpcode:
    message = "unsupported opcode";
    break;
  case IrCfgErrorKind::None:
    break;
  }
  return failTargetInstruction(
      functionIndex, function.name, cfgError.instructionIndex, message, error);
}

// A called function's frame is gone once it returns, so an address of it must not be its result: a struct result goes
// back through the caller's block, whose address came in as a parameter (docs/spec/vm-design.md, Real calls). A
// forward analysis over the CFG marks every operand and local that may hold an address of this frame: an
// AddressOfLocal, copied through locals and Dup, and moved by any amount with AddI*/SubI*. A Return of such a value
// fails. Addresses stored in memory and read back are not followed; the lowering never stores a frame address into a
// struct result. Only functions that take an address are analyzed.
bool validateNoOwnFrameAddressReturn(const IrModule &module,
                                     size_t functionIndex,
                                     const IrFunction &function,
                                     std::string &error) {
  uint64_t frameSlots = 0;
  bool takesAddress = false;
  bool returnsValue = false;
  for (const IrInstruction &inst : function.instructions) {
    if (inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
      takesAddress = true;
    }
    returnsValue = returnsValue || inst.op == IrOpcode::ReturnI32 || inst.op == IrOpcode::ReturnI64;
    if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
        inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
      const uint64_t slotsNeeded = inst.imm == std::numeric_limits<uint64_t>::max()
                                       ? std::numeric_limits<uint64_t>::max()
                                       : inst.imm + 1;
      frameSlots = std::max(frameSlots, slotsNeeded);
    }
  }
  if (!takesAddress || !returnsValue) {
    return true;
  }
  IrCfg cfg;
  IrCfgError cfgError;
  if (!buildIrCfg(function, module, cfg, cfgError)) {
    return true; // validateStackBalance reports it
  }
  struct State {
    LocalBits locals;
    std::vector<bool> stack;
  };
  if (cfg.blocks.empty()) {
    return true;
  }
  if (frameSlots > MaxValidationLocalSlots) {
    return failTargetFunction(
        functionIndex, function.name, "local-slot analysis exceeds supported limit", error);
  }
  TrackedSlots slots;
  std::vector<State> entry(cfg.blocks.size());
  std::vector<bool> seen(cfg.blocks.size(), false);
  entry[0].stack.assign(function.parameterCount, false);
  seen[0] = true;
  BlockWorklist worklist(cfg.blocks.size());
  worklist.push(0);
  while (!worklist.empty()) {
    const size_t b = worklist.pop();
    State state = entry[b];
    const IrCfgBlock &block = cfg.blocks[b];
    for (size_t i = block.start; i < block.end; ++i) {
      const IrInstruction &inst = function.instructions[i];
      auto &stack = state.stack;
      switch (inst.op) {
      case IrOpcode::AddressOfLocal:
      case IrOpcode::AddressOfLocalBytes:
        stack.push_back(true);
        continue;
      case IrOpcode::LoadLocal:
        stack.push_back(loadTrackedLocal(inst.imm, slots, state.locals));
        continue;
      case IrOpcode::StoreLocal:
        if (!storeTrackedLocal(inst.imm, stack.back(), cfg.blocks.size(), slots, state.locals)) {
          return failTargetFunction(
              functionIndex, function.name, "local-slot analysis exceeds supported limit", error);
        }
        stack.pop_back();
        continue;
      case IrOpcode::Dup:
        stack.push_back(stack.back());
        continue;
      case IrOpcode::AddI32:
      case IrOpcode::AddI64:
      case IrOpcode::SubI32:
      case IrOpcode::SubI64: {
        const bool address = stack[stack.size() - 1] || stack[stack.size() - 2];
        stack.pop_back();
        stack.back() = address;
        continue;
      }
      case IrOpcode::ReturnI32:
      case IrOpcode::ReturnI64:
        if (stack.back()) {
          return failTargetInstruction(functionIndex,
                                       function.name,
                                       i,
                                       "a called function returns an address of its own frame",
                                       error);
        }
        break;
      default:
        break;
      }
      IrStackEffect effect;
      if (!computeIrStackEffect(inst, module, effect)) {
        return true;
      }
      stack.resize(stack.size() - effect.pops);
      stack.insert(stack.end(), effect.pushes, false);
    }
    for (const size_t successor : block.successors) {
      if (!seen[successor]) {
        entry[successor] = state;
        seen[successor] = true;
        worklist.push(successor);
        continue;
      }
      State &into = entry[successor];
      bool changed = false;
      changed = into.locals.orWith(state.locals);
      for (size_t k = 0; k < into.stack.size() && k < state.stack.size(); ++k) {
        if (state.stack[k] && !into.stack[k]) {
          into.stack[k] = true;
          changed = true;
        }
      }
      if (changed) {
        worklist.push(successor);
      }
    }
  }
  return true;
}

// A TaskWait consumes the handle a TaskSpawn pushed (docs/spec/vm-design.md, Tasks). A forward must-analysis over
// the CFG tracks which operands and locals hold a handle on every path: a TaskSpawn result, copied through locals and
// Dup. Any other value reaching a TaskWait fails. Only functions with a TaskWait are analyzed.
bool validateTaskWaitOperands(const IrModule &module,
                              size_t functionIndex,
                              const IrFunction &function,
                              std::string &error) {
  uint64_t frameSlots = 0;
  bool waits = false;
  for (const IrInstruction &inst : function.instructions) {
    waits = waits || inst.op == IrOpcode::TaskWait;
    if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
        inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
      const uint64_t slotsNeeded = inst.imm == std::numeric_limits<uint64_t>::max()
                                       ? std::numeric_limits<uint64_t>::max()
                                       : inst.imm + 1;
      frameSlots = std::max(frameSlots, slotsNeeded);
    }
  }
  if (!waits) {
    return true;
  }
  IrCfg cfg;
  IrCfgError cfgError;
  if (!buildIrCfg(function, module, cfg, cfgError) || cfg.blocks.empty()) {
    return true; // validateStackBalance reports it
  }
  if (frameSlots > MaxValidationLocalSlots) {
    return failTargetFunction(
        functionIndex, function.name, "local-slot analysis exceeds supported limit", error);
  }
  TrackedSlots slots;
  struct State {
    LocalBits locals;
    std::vector<bool> stack;
  };
  std::vector<State> entry(cfg.blocks.size());
  std::vector<bool> seen(cfg.blocks.size(), false);
  entry[0].stack.assign(function.parameterCount, false);
  seen[0] = true;
  BlockWorklist worklist(cfg.blocks.size());
  worklist.push(0);
  while (!worklist.empty()) {
    const size_t b = worklist.pop();
    State state = entry[b];
    const IrCfgBlock &block = cfg.blocks[b];
    for (size_t i = block.start; i < block.end; ++i) {
      const IrInstruction &inst = function.instructions[i];
      auto &stack = state.stack;
      switch (inst.op) {
      case IrOpcode::LoadLocal:
        stack.push_back(loadTrackedLocal(inst.imm, slots, state.locals));
        continue;
      case IrOpcode::StoreLocal:
        if (!storeTrackedLocal(inst.imm, stack.back(), cfg.blocks.size(), slots, state.locals)) {
          return failTargetFunction(
              functionIndex, function.name, "local-slot analysis exceeds supported limit", error);
        }
        stack.pop_back();
        continue;
      case IrOpcode::Dup:
        stack.push_back(stack.back());
        continue;
      case IrOpcode::TaskWait:
        if (!stack.back()) {
          return failTargetInstruction(
              functionIndex, function.name, i, "task wait operand is not a task handle", error);
        }
        stack.back() = false;
        continue;
      default:
        break;
      }
      IrStackEffect effect;
      if (!computeIrStackEffect(inst, module, effect)) {
        return true;
      }
      stack.resize(stack.size() - effect.pops);
      stack.insert(stack.end(), effect.pushes, inst.op == IrOpcode::TaskSpawn);
    }
    for (const size_t successor : block.successors) {
      if (!seen[successor]) {
        entry[successor] = state;
        seen[successor] = true;
        worklist.push(successor);
        continue;
      }
      // A value is a handle at a join only when it is one on every path into it.
      State &into = entry[successor];
      bool changed = false;
      changed = into.locals.andWith(state.locals);
      for (size_t k = 0; k < into.stack.size() && k < state.stack.size(); ++k) {
        if (into.stack[k] && !state.stack[k]) {
          into.stack[k] = false;
          changed = true;
        }
      }
      if (changed) {
        worklist.push(successor);
      }
    }
  }
  return true;
}

// GLSL/shader targets fundamentally forbid recursive function calls (direct
// or mutual) - unlike the VM/native/C++/wasm backends, there is no call-stack
// mechanism to bound recursion depth. Detects a cycle in the Call/CallVoid
// graph iteratively (no native recursion, consistent with this codebase's
// stack-overflow-safety convention for compiler-internal graph walks).
bool findGlslRecursionCycle(const IrModule &module, std::string &error) {
  std::vector<std::vector<size_t>> calleesOf(module.functions.size());
  for (size_t caller = 0; caller < module.functions.size(); ++caller) {
    for (const IrInstruction &inst : module.functions[caller].instructions) {
      if ((inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) &&
          inst.imm < module.functions.size()) {
        calleesOf[caller].push_back(static_cast<size_t>(inst.imm));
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

bool irTargetRunsIndirectCalls(IrValidationTarget target) {
  switch (target) {
  case IrValidationTarget::Any:
  case IrValidationTarget::Serialized:
  case IrValidationTarget::Vm:
  case IrValidationTarget::OptCpp:
  case IrValidationTarget::Cpp:
  case IrValidationTarget::Wasm:
  case IrValidationTarget::WasmBrowser:
    return true;
  case IrValidationTarget::Native:
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    return true;
#else
    return false;
#endif
  default:
    return false;
  }
}

bool validateIrModule(const IrModule &module,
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

  if (!validateImportTables(module, error)) {
    return false;
  }

  // Checked before anything else about a function, so the message names the backend rather than an effect bit.
  if (const char *backendName = atomicRejectingBackendName(target)) {
    // A channel is built from a lock and conditions: a module with a condition opcode is rejected as one with
    // channels, wherever its first lock operation is.
    for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
      const IrFunction &function = module.functions[functionIndex];
      for (size_t instructionIndex = 0; instructionIndex < function.instructions.size();
           ++instructionIndex) {
        const IrOpcode conditionOp = function.instructions[instructionIndex].op;
        if (isConditionOpcode(conditionOp) && !validateTargetConcurrencyOpcode(functionIndex,
                                                                               function.name,
                                                                               instructionIndex,
                                                                               conditionOp,
                                                                               target,
                                                                               backendName,
                                                                               error)) {
          return false;
        }
      }
    }
    for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
      const IrFunction &function = module.functions[functionIndex];
      for (size_t instructionIndex = 0; instructionIndex < function.instructions.size();
           ++instructionIndex) {
        const IrOpcode op = function.instructions[instructionIndex].op;
        if ((isAtomicOpcode(op) || isMutexOpcode(op)) &&
            !validateTargetConcurrencyOpcode(
                functionIndex, function.name, instructionIndex, op, target, backendName, error)) {
          return false;
        }
      }
    }
  }

  std::unordered_set<std::string> functionNames;
  functionNames.reserve(module.functions.size());
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    const IrFunction &function = module.functions[functionIndex];
    if (!functionNames.insert(function.name).second) {
      error = "duplicate IR function name: " + function.name;
      return false;
    }
    if (function.isImport && allowImports) {
      continue;
    }
    if (function.isImport) {
      // An import has no body; linking (primec/ir/IrLinker.h) replaces it, and nothing runs a module that has one.
      error = "IR function " + function.name + " is an import of library " +
              function.importLibrary + " that was not linked";
      return false;
    }
    if (!validateSimdFunction(functionIndex, function, target, error) ||
        !validateFunction(module, functionIndex, function, target, error)) {
      return false;
    }
    if (!validateStackBalance(module, functionIndex, function, error)) {
      return false;
    }
    if (!validateTaskWaitOperands(module, functionIndex, function, error)) {
      return false;
    }
  }

  std::vector<bool> called(module.functions.size(), false);
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &inst : function.instructions) {
      if ((inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid ||
           inst.op == IrOpcode::TaskSpawn || inst.op == IrOpcode::FunctionAddress) &&
          inst.imm < module.functions.size()) {
        called[static_cast<size_t>(inst.imm)] = true;
      }
    }
  }
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    if (called[functionIndex] &&
        !validateNoOwnFrameAddressReturn(
            module, functionIndex, module.functions[functionIndex], error)) {
      return false;
    }
  }

  if (isGlslTarget(target) && findGlslRecursionCycle(module, error)) {
    return false;
  }

  return true;
}

} // namespace primec
