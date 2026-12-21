#include "WasmEmitterSsaTypes.h"

#include <algorithm>

namespace primec {

namespace {

constexpr size_t MaxRounds = 8;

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
        written_(function_.values.size(), WasmTypeUnknown) {
    for (const size_t start : structured.layout.blockStart) {
      reachable_.push_back(start != SsaPsirLayout::Absent);
    }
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
        switch (instruction.op) {
        case IrOpcode::LoadLocal:
        case IrOpcode::StoreLocal:
        case IrOpcode::Call:
        case IrOpcode::CallVoid:
        case IrOpcode::CallIndirect:
        case IrOpcode::CallIndirectVoid:
        case IrOpcode::LoadStringByte:
        case IrOpcode::LoadStringLength:
        case IrOpcode::FunctionAddress:
        case IrOpcode::HeapAlloc:
        case IrOpcode::HeapRealloc:
        case IrOpcode::HeapFree:
        case IrOpcode::HeapAllocBytes:
        case IrOpcode::LoadU8:
        case IrOpcode::StoreU8:
        case IrOpcode::LoadIndirect:
        case IrOpcode::StoreIndirect:
        case IrOpcode::AtomicLoad:
        case IrOpcode::AtomicStore:
        case IrOpcode::AtomicAdd:
        case IrOpcode::AtomicExchange:
        case IrOpcode::AtomicCompareExchange:
        case IrOpcode::MutexLock:
        case IrOpcode::MutexUnlock:
        case IrOpcode::ConditionWait:
        case IrOpcode::ConditionNotify:
          continue;
        case IrOpcode::AddressOfLocal:
        case IrOpcode::CallHost:
          return false;
        default: {
          std::vector<uint8_t> operands;
          uint8_t result = WasmTypeUnknown;
          if (!wasmOpSignature(instruction.op, operands, result)) {
            return false;
          }
        }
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
    return written_[value];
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
        const int64_t from = edge->args[index] < valueSlot_.size() ? valueSlot_[edge->args[index]] : -1;
        const int64_t to = target.params[index] < valueSlot_.size() ? valueSlot_[target.params[index]] : -1;
        if (to < 0 || from == to) {
          continue;
        }
        // The copy loads the argument from its slot and stores it to the parameter's.
        if (from < 0 || static_cast<size_t>(from) >= layout_.localTypes.size() ||
            !observeWasmLocalStore(layout_,
                                   static_cast<uint64_t>(to),
                                   layout_.localTypes[static_cast<size_t>(from)],
                                   error_,
                                   name_)) {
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
      return index < instruction.operands.size() ? read(instruction.operands[index]) : WasmTypeUnknown;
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
        if (blockId == 0 && instruction.operands.size() == 1 && isEntryParameter(instruction.operands[0]) &&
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
            if (!mergeWasmTypes(resultSeen ? resultType : WasmTypeUnknown, functionTypes_[f].results[0], merged)) {
              error_ = "wasm emitter indirect call reaches functions that return different kinds in function: " + name_;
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
      case IrOpcode::LoadStringByte:
        result = WasmTypeI32;
        break;
      case IrOpcode::LoadStringLength:
      case IrOpcode::FunctionAddress:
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
  // Indexed by block id: the block is written (a path from the entry reaches it).
  std::vector<bool> reachable_;
  // Indexed by value id: the type the value has when it is made.
  std::vector<uint8_t> written_;
};

} // namespace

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

} // namespace primec
