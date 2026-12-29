#include "WasmEmitterSsaTypes.h"
#include "WasmEmitterStructuredSimd.h"

#include <algorithm>
#include <queue>

namespace primec {

namespace {

constexpr size_t MaxRounds = 16;

std::vector<bool> computeReachableBlocks(const SsaFunction &function) {
  std::vector<bool> reachable(function.blocks.size(), false);
  if (function.blocks.empty()) {
    return reachable;
  }
  std::queue<SsaBlockId> work;
  reachable[0] = true;
  work.push(0);
  while (!work.empty()) {
    const SsaBlockId id = work.front();
    work.pop();
    const SsaBlock &block = function.blocks[id];
    for (const SsaBlockId succ : ssaSuccessors(block)) {
      if (succ < reachable.size() && !reachable[succ]) {
        reachable[succ] = true;
        work.push(succ);
      }
    }
  }
  return reachable;
}

bool callHostTypeInfo(const SsaInstruction &instruction,
                      const WasmRuntimeContext &runtime,
                      const std::string &name,
                      uint8_t &result,
                      bool &hasResult,
                      std::vector<uint8_t> *wanted,
                      std::string &error) {
  result = WasmTypeUnknown;
  hasResult = false;
  const FloatTextHost floatKind = instruction.imm < runtime.floatHostKinds.size()
                                      ? runtime.floatHostKinds[static_cast<size_t>(instruction.imm)]
                                      : FloatTextHost::None;
  if (floatKind != FloatTextHost::None) {
    const bool isFormat = floatKind == FloatTextHost::Format;
    if (wanted != nullptr) {
      *wanted = isFormat ? std::vector<uint8_t>{WasmTypeF64,
                                                WasmTypeI64,
                                                WasmTypeI64,
                                                WasmTypeI64,
                                                WasmTypeI64}
                         : std::vector<uint8_t>{WasmTypeI64, WasmTypeI64};
    }
    const IrHostValueKind floatReturn =
        instruction.imm < runtime.textHostReturns.size()
            ? runtime.textHostReturns[static_cast<size_t>(instruction.imm)]
            : IrHostValueKind::I64;
    hasResult = true;
    if (floatKind == FloatTextHost::Parse) {
      result = WasmTypeF64;
    } else if (floatReturn == IrHostValueKind::I32 || floatReturn == IrHostValueKind::Bool) {
      result = WasmTypeI32;
    } else {
      result = WasmTypeI64;
    }
    return true;
  }

  const NativeTextHost textKind = instruction.imm < runtime.textHostKinds.size()
                                      ? runtime.textHostKinds[static_cast<size_t>(instruction.imm)]
                                      : NativeTextHost::NotText;
  bool isTextCall = true;
  bool arenaCall = false;
  bool threeOperands = false;
  bool voidLike = false;
  switch (textKind) {
  case NativeTextHost::Alloc:
  case NativeTextHost::TryAlloc:
  case NativeTextHost::Capacity:
  case NativeTextHost::Length:
  case NativeTextHost::Usable:
  case NativeTextHost::Literal:
  case NativeTextHost::Argument:
    break;
  case NativeTextHost::Free:
  case NativeTextHost::SetLimit:
    voidLike = true;
    break;
  case NativeTextHost::ArenaBegin:
  case NativeTextHost::ArenaEnd:
    arenaCall = true;
    voidLike = true;
    break;
  case NativeTextHost::Move:
  case NativeTextHost::Fill:
    threeOperands = true;
    voidLike = true;
    break;
  case NativeTextHost::Compare:
  case NativeTextHost::Find:
    threeOperands = true;
    break;
  default:
    isTextCall = false;
    break;
  }
  if (isTextCall && runtime.hasText) {
    if (wanted != nullptr) {
      const size_t operandCount = arenaCall ? 0u : (threeOperands ? 3u : 1u);
      wanted->assign(operandCount, WasmTypeI64);
    }
    const IrHostValueKind returnKind =
        instruction.imm < runtime.textHostReturns.size()
            ? runtime.textHostReturns[static_cast<size_t>(instruction.imm)]
            : IrHostValueKind::I64;
    if (voidLike) {
      if (returnKind != IrHostValueKind::Void) {
        hasResult = true;
        result = WasmTypeI64;
      }
    } else if (returnKind == IrHostValueKind::I32 || returnKind == IrHostValueKind::Bool) {
      hasResult = true;
      result = WasmTypeI32;
    } else {
      hasResult = true;
      result = WasmTypeI64;
    }
    return true;
  }

  if (instruction.imm >= runtime.statHostImports.size() ||
      !runtime.statHostImports[static_cast<size_t>(instruction.imm)]) {
    error = "wasm emitter host call that is not a string heap statistic in function: " + name;
    return false;
  }
  if (wanted != nullptr) {
    *wanted = {WasmTypeI64};
  }
  hasResult = true;
  result = WasmTypeI64;
  return true;
}

class StructuredTypes {
public:
  StructuredTypes(const WasmStructuredFunction &structured,
                  WasmLocalLayout &layout,
                  const std::vector<WasmFunctionType> &functionTypes,
                  const WasmRuntimeContext &runtime,
                  const std::string &functionName,
                  std::string &error)
      : function_(structured.ssa), valueSlot_(structured.layout.valueSlot), layout_(layout),
        functionTypes_(functionTypes), runtime_(runtime), name_(functionName), error_(error),
        reachable_(computeReachableBlocks(function_)),
        written_(function_.values.size(), WasmTypeUnknown) {
  }

  // False when the function has an instruction the pass does not know, or on an error.
  bool run(bool &supported) {
    supported = true;
    if (!known()) {
      supported = false;
      return true;
    }
    for (size_t round = 0; round < MaxRounds; ++round) {
      const std::vector<uint8_t> previousTypes = written_;
      const std::vector<uint8_t> previousLocals = layout_.localTypes;
      for (size_t block = 0; block < function_.blocks.size(); ++block) {
        if (block < reachable_.size() && !reachable_[block]) {
          continue;
        }
        if (!walkBlock(static_cast<SsaBlockId>(block))) {
          return false;
        }
      }
      if (previousTypes == written_ && previousLocals == layout_.localTypes) {
        return true;
      }
    }
    error_ = "wasm emitter could not infer local types: the type inference did not converge";
    return false;
  }

private:
  // The instructions the pass has a type effect for.
  bool known() const {
    for (const SsaBlock &block : function_.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.kind == SsaInstructionKind::Cast) {
          continue;
        }
        if (!isWasmSupportedOpcode(instruction.op)) {
          return false;
        }
      }
    }
    return true;
  }

  // The type a value has where an instruction reads it: the type of its slot when it lives in one, else the type it
  // was made with.
  uint8_t read(SsaValueId value) const {
    const int64_t slot = value < valueSlot_.size() ? valueSlot_[value] : -1;
    if (slot >= 0 && static_cast<size_t>(slot) < layout_.localTypes.size()) {
      return layout_.localTypes[static_cast<size_t>(slot)];
    }
    return value < written_.size() ? written_[value] : WasmTypeUnknown;
  }

  bool isEntryParameter(SsaValueId value) const {
    return value < function_.values.size() && function_.values[value].isBlockParam &&
           function_.values[value].block == 0;
  }

  // The store a value's slot gets where the value is made.
  bool store(SsaValueId value, uint8_t type) {
    written_[value] = type;
    const int64_t slot = value < valueSlot_.size() ? valueSlot_[value] : -1;
    if (slot < 0 || isEntryParameter(value)) {
      return true;
    }
    return observeWasmLocalStore(layout_, static_cast<uint64_t>(slot), type, error_, name_);
  }

  bool walkBlock(SsaBlockId blockId) {
    const SsaBlock &block = function_.blocks[blockId];
    for (const SsaValueId param : block.params) {
      if (blockId == 0 && param < function_.values.size()) {
        const int64_t slot = param < valueSlot_.size() ? valueSlot_[param] : -1;
        written_[param] = slot >= 0 && static_cast<size_t>(slot) < layout_.localTypes.size()
                              ? layout_.localTypes[static_cast<size_t>(slot)]
                              : WasmTypeUnknown;
      }
    }
    for (const SsaInstruction &instruction : block.instructions) {
      if (!walkInstruction(blockId, instruction)) {
        return false;
      }
    }
    for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
      if (edge->block == SsaNoBlock || edge->block >= function_.blocks.size()) {
        continue;
      }
      const SsaBlock &target = function_.blocks[edge->block];
      for (size_t index = 0; index < target.params.size() && index < edge->args.size(); ++index) {
        const SsaValueId arg = edge->args[index];
        const int64_t from = arg < valueSlot_.size() ? valueSlot_[arg] : -1;
        const int64_t to =
            target.params[index] < valueSlot_.size() ? valueSlot_[target.params[index]] : -1;
        if (to < 0 || from == to) {
          continue;
        }
        uint8_t argType = WasmTypeUnknown;
        if (from >= 0 && static_cast<size_t>(from) < layout_.localTypes.size()) {
          argType = layout_.localTypes[static_cast<size_t>(from)];
        } else if (arg < function_.values.size() && !function_.values[arg].isBlockParam &&
                   ssaIsTrivialConstant(function_.blocks[function_.values[arg].block]
                                            .instructions[function_.values[arg].index])) {
          const IrOpcode op = function_.blocks[function_.values[arg].block]
                                  .instructions[function_.values[arg].index]
                                  .op;
          switch (op) {
          case IrOpcode::PushI32:
            argType = WasmTypeI32;
            break;
          case IrOpcode::PushI64:
            argType = WasmTypeI64;
            break;
          case IrOpcode::PushF32:
            argType = WasmTypeF32;
            break;
          case IrOpcode::PushF64:
            argType = WasmTypeF64;
            break;
          default:
            break;
          }
        } else {
          error_ = "wasm emitter an edge argument is not in a slot in function: " + name_;
          return false;
        }
        // The copy loads the argument from its slot (or rematerializes a constant) and stores it to the parameter's.
        if (!observeWasmLocalStore(layout_, static_cast<uint64_t>(to), argType, error_, name_)) {
          if (error_.empty()) {
            error_ = "wasm emitter an edge argument is not in a slot in function: " + name_;
          }
          return false;
        }
      }
    }
    return true;
  }

  bool observeCallArgument(std::vector<uint8_t> &observed, size_t position, uint8_t type) {
    uint8_t merged = WasmTypeUnknown;
    if (!mergeWasmTypes(observed[position], type, merged)) {
      error_ = "wasm emitter call passes values of different kinds in function: " + name_;
      return false;
    }
    if (merged != observed[position]) {
      observed[position] = merged;
      layout_.typeState.changed = true;
    }
    return true;
  }

  bool walkInstruction(SsaBlockId blockId, const SsaInstruction &instruction) {
    const auto operandType = [&](size_t index) {
      return index < instruction.operands.size() ? read(instruction.operands[index])
                                                 : WasmTypeUnknown;
    };
    uint8_t result = WasmTypeUnknown;
    if (instruction.kind == SsaInstructionKind::Cast) {
      result = operandType(0);
    } else {
      switch (instruction.op) {
      case IrOpcode::LoadLocal:
        if (instruction.imm >= layout_.localTypes.size()) {
          error_ = "wasm emitter local index out of range in function: " + name_;
          return false;
        }
        result = layout_.localTypes[static_cast<size_t>(instruction.imm)];
        break;
      case IrOpcode::StoreLocal:
        if (instruction.imm >= layout_.irLocalCount) {
          error_ = "wasm emitter local index out of range in function: " + name_;
          return false;
        }
        if (blockId == 0 && instruction.operands.size() == 1 &&
            isEntryParameter(instruction.operands[0]) &&
            valueSlot_[instruction.operands[0]] == static_cast<int64_t>(instruction.imm)) {
          return true; // a parameter copied to the local it already is
        }
        return observeWasmLocalStore(layout_, instruction.imm, operandType(0), error_, name_);
      case IrOpcode::Call:
      case IrOpcode::CallVoid: {
        if (instruction.imm >= functionTypes_.size()) {
          error_ = "wasm emitter invalid call target in function: " + name_;
          return false;
        }
        const WasmFunctionType &callee = functionTypes_[static_cast<size_t>(instruction.imm)];
        std::vector<std::vector<uint8_t>> *observedParams = layout_.typeState.observedParams;
        if (observedParams != nullptr) {
          std::vector<uint8_t> &observed = (*observedParams)[static_cast<size_t>(instruction.imm)];
          for (size_t k = 0; k < callee.params.size() && k < observed.size(); ++k) {
            if (!observeCallArgument(observed, k, operandType(k))) {
              return false;
            }
          }
        }
        if (instruction.op == IrOpcode::Call && !callee.results.empty()) {
          result = callee.results[0];
        }
        break;
      }
      case IrOpcode::CallIndirect:
      case IrOpcode::CallIndirectVoid: {
        const size_t count = static_cast<size_t>(instruction.imm);
        const bool returnsValue = instruction.op == IrOpcode::CallIndirect;
        uint8_t resultType = WasmTypeI64;
        bool resultSeen = false;
        for (size_t f = 0; f < functionTypes_.size() && f < runtime_.addressTaken.size(); ++f) {
          if (!runtime_.addressTaken[f] || functionTypes_[f].params.size() != count) {
            continue;
          }
          std::vector<std::vector<uint8_t>> *observedParams = layout_.typeState.observedParams;
          if (observedParams != nullptr) {
            std::vector<uint8_t> &observed = (*observedParams)[f];
            for (size_t k = 0; k < count && k < observed.size(); ++k) {
              if (!observeCallArgument(observed, k, operandType(1 + k))) {
                return false;
              }
            }
          }
          if (returnsValue && !functionTypes_[f].results.empty()) {
            uint8_t merged = WasmTypeUnknown;
            if (!mergeWasmTypes(resultSeen ? resultType : WasmTypeUnknown,
                                functionTypes_[f].results[0],
                                merged)) {
              error_ = "wasm emitter indirect call reaches functions that return different kinds "
                       "in function: " +
                       name_;
              return false;
            }
            resultType = merged;
            resultSeen = true;
          }
        }
        if (returnsValue) {
          result = resultType;
        }
        break;
      }
      case IrOpcode::CallHost: {
        bool hasResult = false;
        if (!callHostTypeInfo(instruction, runtime_, name_, result, hasResult, nullptr, error_)) {
          return false;
        }
        break;
      }
      case IrOpcode::LoadStringByte:
        result = WasmTypeI32;
        break;
      case IrOpcode::LoadStringLength:
      case IrOpcode::FunctionAddress:
      case IrOpcode::AddressOfLocal:
      case IrOpcode::HeapAlloc:
      case IrOpcode::HeapRealloc:
      case IrOpcode::HeapAllocBytes:
      case IrOpcode::LoadU8:
      case IrOpcode::StoreU8:
        result = WasmTypeI64;
        break;
      case IrOpcode::HeapFree:
      case IrOpcode::AtomicStore:
      case IrOpcode::MutexLock:
      case IrOpcode::MutexUnlock:
      case IrOpcode::ConditionWait:
      case IrOpcode::ConditionNotify:
        break;
      case IrOpcode::LoadIndirect:
      case IrOpcode::StoreIndirect:
      case IrOpcode::AtomicLoad:
      case IrOpcode::AtomicAdd:
      case IrOpcode::AtomicExchange:
        result = WasmTypeSlot;
        break;
      case IrOpcode::AtomicCompareExchange:
        result = WasmTypeI32;
        break;
      default: {
        if (isWasmSimdOpcode(instruction.op)) {
          std::vector<uint8_t> wanted;
          if (!getStructuredSimdWantedTypes(instruction, wanted, result, error_)) {
            return false;
          }
          break;
        }
        std::vector<uint8_t> operands;
        if (!wasmOpSignature(instruction.op, operands, result)) {
          error_ = "wasm emitter type inference does not know an opcode in function: " + name_;
          return false;
        }
        if (instruction.op == IrOpcode::FileReadByte && instruction.imm < layout_.irLocalCount &&
            !observeWasmLocalStore(layout_, instruction.imm, WasmTypeI32, error_, name_)) {
          return false;
        }
        break;
      }
      }
    }
    if (instruction.result != SsaNoValue) {
      return store(instruction.result, result);
    }
    return true;
  }

  const SsaFunction &function_;
  const std::vector<int64_t> &valueSlot_;
  WasmLocalLayout &layout_;
  const std::vector<WasmFunctionType> &functionTypes_;
  const WasmRuntimeContext &runtime_;
  const std::string &name_;
  std::string &error_;
  // Indexed by block id: the block is reachable from the entry.
  std::vector<bool> reachable_;
  // Indexed by value id: the type the value has when it is made.
  std::vector<uint8_t> written_;
};

} // namespace

std::vector<bool> computeSsaReachableBlocks(const SsaFunction &function) {
  return computeReachableBlocks(function);
}

bool wasmCallHostTypeInfo(const SsaInstruction &instruction,
                          const WasmRuntimeContext &runtime,
                          const std::string &name,
                          uint8_t &result,
                          bool &hasResult,
                          std::vector<uint8_t> *wanted,
                          std::string &error) {
  return callHostTypeInfo(instruction, runtime, name, result, hasResult, wanted, error);
}

bool inferStructuredLocalTypes(const WasmStructuredFunction &structured,
                               WasmLocalLayout &layout,
                               const std::vector<WasmFunctionType> &functionTypes,
                               const WasmRuntimeContext &runtime,
                               const std::string &functionName,
                               std::string &error,
                               bool &supported) {
  StructuredTypes types(structured, layout, functionTypes, runtime, functionName, error);
  return types.run(supported);
}

bool computeStructuredValueTypes(const SsaFunction &function,
                                 const std::vector<uint8_t> &localTypes,
                                 const std::vector<WasmFunctionType> &functionTypes,
                                 const WasmRuntimeContext &runtime,
                                 const std::string &functionName,
                                 std::vector<uint8_t> &valueTypes,
                                 std::string &error) {
  valueTypes.assign(function.values.size(), WasmTypeUnknown);
  const std::vector<bool> reachable = computeReachableBlocks(function);

  // Entry parameters have the finalized wasm parameter types.
  if (!function.blocks.empty()) {
    const SsaBlock &entry = function.blocks[0];
    for (size_t k = 0; k < entry.params.size(); ++k) {
      const SsaValueId param = entry.params[k];
      if (param < valueTypes.size()) {
        valueTypes[param] = k < localTypes.size() ? localTypes[k] : WasmTypeI32;
      }
    }
  }

  for (size_t round = 0; round < MaxRounds; ++round) {
    const std::vector<uint8_t> prev = valueTypes;
    for (size_t blockId = 0; blockId < function.blocks.size(); ++blockId) {
      if (!reachable[blockId]) {
        continue;
      }
      const SsaBlock &block = function.blocks[blockId];
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.result == SsaNoValue || instruction.result >= valueTypes.size()) {
          continue;
        }
        uint8_t result = WasmTypeUnknown;
        if (instruction.kind == SsaInstructionKind::Cast) {
          if (!instruction.operands.empty() && instruction.operands[0] < valueTypes.size()) {
            result = valueTypes[instruction.operands[0]];
          }
        } else {
          switch (instruction.op) {
          case IrOpcode::LoadLocal:
            if (instruction.imm >= localTypes.size()) {
              error = "wasm emitter local index out of range in function: " + functionName;
              return false;
            }
            result = localTypes[static_cast<size_t>(instruction.imm)];
            break;
          case IrOpcode::StoreLocal:
            break;
          case IrOpcode::Call:
            if (instruction.imm >= functionTypes.size()) {
              error = "wasm emitter invalid call target in function: " + functionName;
              return false;
            }
            if (!functionTypes[static_cast<size_t>(instruction.imm)].results.empty()) {
              result = functionTypes[static_cast<size_t>(instruction.imm)].results[0];
            }
            break;
          case IrOpcode::CallVoid:
            break;
          case IrOpcode::CallIndirect: {
            const size_t count = static_cast<size_t>(instruction.imm);
            uint8_t resultType = WasmTypeI64;
            bool resultSeen = false;
            for (size_t f = 0; f < functionTypes.size() && f < runtime.addressTaken.size(); ++f) {
              if (!runtime.addressTaken[f] || functionTypes[f].params.size() != count ||
                  functionTypes[f].results.empty()) {
                continue;
              }
              uint8_t merged = WasmTypeUnknown;
              if (!mergeWasmTypes(resultSeen ? resultType : WasmTypeUnknown,
                                  functionTypes[f].results[0],
                                  merged)) {
                error = "wasm emitter indirect call reaches functions that return different kinds "
                        "in function: " +
                        functionName;
                return false;
              }
              resultType = merged;
              resultSeen = true;
            }
            result = resultType;
            break;
          }
          case IrOpcode::CallIndirectVoid:
            break;
          case IrOpcode::CallHost: {
            bool hasResult = false;
            if (!callHostTypeInfo(
                    instruction, runtime, functionName, result, hasResult, nullptr, error)) {
              return false;
            }
            break;
          }
          case IrOpcode::LoadStringByte:
            result = WasmTypeI32;
            break;
          case IrOpcode::LoadStringLength:
          case IrOpcode::FunctionAddress:
          case IrOpcode::AddressOfLocal:
          case IrOpcode::HeapAlloc:
          case IrOpcode::HeapRealloc:
          case IrOpcode::HeapAllocBytes:
          case IrOpcode::LoadU8:
          case IrOpcode::StoreU8:
            result = WasmTypeI64;
            break;
          case IrOpcode::HeapFree:
          case IrOpcode::AtomicStore:
          case IrOpcode::MutexLock:
          case IrOpcode::MutexUnlock:
          case IrOpcode::ConditionWait:
          case IrOpcode::ConditionNotify:
            break;
          case IrOpcode::LoadIndirect:
          case IrOpcode::StoreIndirect:
          case IrOpcode::AtomicLoad:
          case IrOpcode::AtomicAdd:
          case IrOpcode::AtomicExchange:
            result = WasmTypeSlot;
            break;
          case IrOpcode::AtomicCompareExchange:
            result = WasmTypeI32;
            break;
          default: {
            if (isWasmSimdOpcode(instruction.op)) {
              std::vector<uint8_t> wanted;
              if (!getStructuredSimdWantedTypes(instruction, wanted, result, error)) {
                return false;
              }
              break;
            }
            std::vector<uint8_t> operands;
            if (!wasmOpSignature(instruction.op, operands, result)) {
              error = "wasm emitter unsupported opcode in function: " + functionName;
              return false;
            }
            break;
          }
          }
        }
        valueTypes[instruction.result] = result;
      }

      for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
        if (edge->block == SsaNoBlock || edge->block >= function.blocks.size() ||
            !reachable[edge->block]) {
          continue;
        }
        const SsaBlock &target = function.blocks[edge->block];
        for (size_t index = 0; index < target.params.size() && index < edge->args.size(); ++index) {
          const SsaValueId param = target.params[index];
          const SsaValueId arg = edge->args[index];
          if (param >= valueTypes.size() || arg >= valueTypes.size()) {
            continue;
          }
          uint8_t merged = WasmTypeUnknown;
          if (!mergeWasmTypes(valueTypes[param], valueTypes[arg], merged)) {
            error =
                "wasm emitter block parameter receives values of different kinds in function: " +
                functionName;
            return false;
          }
          valueTypes[param] = merged;
        }
      }
    }
    if (valueTypes == prev) {
      return true;
    }
  }
  error = "wasm emitter could not compute SSA value types: did not converge in function: " +
          functionName;
  return false;
}

} // namespace primec
