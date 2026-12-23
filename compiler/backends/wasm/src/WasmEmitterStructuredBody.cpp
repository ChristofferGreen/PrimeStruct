#include "WasmEmitterStructured.h"
#include "WasmEmitterSsaTypes.h"
#include "WasmEmitterStructuredOps.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec {

namespace {

constexpr uint8_t WasmBlockTypeVoid = 0x40;
constexpr uint8_t WasmOpBlock = 0x02;
constexpr uint8_t WasmOpLoop = 0x03;
constexpr uint8_t WasmOpIf = 0x04;
constexpr uint8_t WasmOpElse = 0x05;
constexpr uint8_t WasmOpEnd = 0x0b;
constexpr uint8_t WasmOpBr = 0x0c;
constexpr uint8_t WasmOpCall = 0x10;
constexpr uint8_t WasmOpDrop = 0x1a;
constexpr uint8_t WasmOpLocalGet = 0x20;
constexpr uint8_t WasmOpLocalSet = 0x21;
constexpr uint8_t WasmOpLocalTee = 0x22;
constexpr uint8_t WasmOpI64Const = 0x42;
constexpr uint8_t WasmOpI64Ne = 0x52;
constexpr uint8_t WasmOpI32WrapI64 = 0xa7;
constexpr uint8_t WasmOpI64ExtendI32S = 0xac;

using Kind = SsaStructureNode::Kind;
using Nodes = std::vector<SsaStructureNode>;
constexpr uint32_t FallsThrough = UINT32_MAX;

bool isIntegerType(uint8_t type) {
  return type == WasmTypeI32 || type == WasmTypeI64;
}

bool isConvertibleType(uint8_t from, uint8_t to) {
  return (isIntegerType(from) && isIntegerType(to)) || from == WasmTypeSlot || to == WasmTypeSlot;
}

// Direct-SSA structured Wasm emitter: emits every opcode directly from `SsaFunction` and `WasmEmitterSsaTypes` without
// using `WasmLocalLayout::typeState.stack`, `WasmLocalLayout::typeState.scratch`, `coerceOperands`, `acquireScratch`,
// or `emitInstructionRange`.
class DirectSsaStructuredEmitter {
public:
  DirectSsaStructuredEmitter(const WasmStructuredFunction &structured,
                             const WasmLocalLayout &localLayout,
                             const std::vector<WasmFunctionType> &functionTypes,
                             const WasmRuntimeContext &runtime,
                             std::vector<uint8_t> &extraLocalTypes,
                             std::vector<uint8_t> &out,
                             std::string &error)
      : ssa_(structured.ssa), layout_(localLayout), functionTypes_(functionTypes),
        runtime_(runtime), extraLocalTypes_(extraLocalTypes), out_(out), error_(error) {
  }

  bool init() {
    if (!computeStructuredValueTypes(
            ssa_, layout_.localTypes, functionTypes_, runtime_, ssa_.name, valueTypes_, error_)) {
      return false;
    }

    reachable_ = computeSsaReachableBlocks(ssa_);
    castAlias_.assign(ssa_.values.size(), SsaNoValue);
    for (size_t v = 0; v < ssa_.values.size(); ++v) {
      castAlias_[v] = static_cast<SsaValueId>(v);
    }
    for (size_t b = 0; b < ssa_.blocks.size(); ++b) {
      if (!reachable_[b]) {
        continue;
      }
      for (const SsaInstruction &inst : ssa_.blocks[b].instructions) {
        if (inst.kind == SsaInstructionKind::Cast && !inst.operands.empty() &&
            inst.result != SsaNoValue && inst.result < castAlias_.size()) {
          castAlias_[inst.result] = inst.operands[0];
        }
      }
    }

    useCount_.assign(ssa_.values.size(), 0);
    usedOutsideBlock_.assign(ssa_.values.size(), false);
    entryPrologueCount_ = 0;

    // Identify entry parameter prologue copies (`StoreLocal k, %param_k`) to skip.
    if (!ssa_.blocks.empty()) {
      const SsaBlock &entry = ssa_.blocks[0];
      for (size_t i = 0; i < entry.instructions.size(); ++i) {
        const SsaInstruction &inst = entry.instructions[i];
        if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::StoreLocal &&
            inst.operands.size() == 1 && inst.imm < entry.params.size() &&
            resolve(inst.operands[0]) == entry.params[inst.imm]) {
          ++entryPrologueCount_;
        } else {
          break;
        }
      }
    }

    const auto markUse = [&](SsaValueId raw, SsaBlockId useBlock, bool isEdgeArg) {
      const SsaValueId v = resolve(raw);
      if (v >= useCount_.size()) {
        return;
      }
      ++useCount_[v];
      if (isEdgeArg || !ssa_.values[v].isBlockParam) {
        if (isEdgeArg || ssa_.values[v].block != useBlock) {
          usedOutsideBlock_[v] = true;
        }
      }
    };

    for (size_t b = 0; b < ssa_.blocks.size(); ++b) {
      if (!reachable_[b]) {
        continue;
      }
      const SsaBlock &block = ssa_.blocks[b];
      const SsaBlockId bid = static_cast<SsaBlockId>(b);
      for (size_t i = 0; i < block.instructions.size(); ++i) {
        if (b == 0 && i < entryPrologueCount_) {
          continue;
        }
        const SsaInstruction &inst = block.instructions[i];
        if (inst.kind == SsaInstructionKind::Cast) {
          continue;
        }
        for (const SsaValueId op : inst.operands) {
          markUse(op, bid, false);
        }
      }
      const SsaTerminator &term = block.terminator;
      if (term.kind == SsaTerminatorKind::CondBr || term.kind == SsaTerminatorKind::Ret) {
        if (term.value != SsaNoValue) {
          markUse(term.value, bid, false);
        }
      }
      for (const SsaBranchTarget *edge : {&term.onTrue, &term.onFalse}) {
        if (edge->block == SsaNoBlock) {
          continue;
        }
        for (const SsaValueId arg : edge->args) {
          markUse(arg, bid, true);
        }
      }
    }

    // Check which IR locals are written inside each block (for LoadLocal rematerialization).
    localWrittenInBlock_.assign(ssa_.blocks.size(), {});
    for (size_t b = 0; b < ssa_.blocks.size(); ++b) {
      if (!reachable_[b]) {
        continue;
      }
      for (const SsaInstruction &inst : ssa_.blocks[b].instructions) {
        if (inst.kind == SsaInstructionKind::Op &&
            (inst.op == IrOpcode::StoreLocal || inst.op == IrOpcode::FileReadByte)) {
          localWrittenInBlock_[b][inst.imm] = true;
        }
      }
    }

    // Map entry parameters to wasm locals 0..parameterCount-1.
    persistentLocal_.assign(ssa_.values.size(), UINT32_MAX);
    if (!ssa_.blocks.empty()) {
      const SsaBlock &entry = ssa_.blocks[0];
      for (size_t k = 0; k < entry.params.size() && k < layout_.parameterCount; ++k) {
        if (entry.params[k] < persistentLocal_.size()) {
          persistentLocal_[entry.params[k]] = static_cast<uint32_t>(k);
        }
      }
    }
    return true;
  }

  bool emit(const Nodes &nodes) {
    for (size_t index = 0; index < nodes.size(); ++index) {
      const SsaStructureNode &node = nodes[index];
      if (node.edgeFrom != SsaNoBlock && !emitEdge(node.edgeFrom, node.edgeIsTrue)) {
        return false;
      }
      following_ = nullptr;
      for (size_t next = index + 1; next < nodes.size(); ++next) {
        const SsaStructureNode &candidate = nodes[next];
        if (!isEmptyCodeNode(candidate)) {
          following_ = &candidate;
          break;
        }
      }
      if (!emitNode(node)) {
        return false;
      }
    }
    return true;
  }

private:
  enum class Placement : uint8_t {
    Skip = 0,
    Drop,
    Remat,
    Stack,
    Tee,
    Local,
  };

  struct ScratchSlot {
    uint8_t type = WasmTypeI32;
    uint32_t index = 0;
    bool inUse = false;
  };

  struct BlockPlan {
    std::vector<Placement> placement;
    std::vector<uint8_t> convertAtDef;
    std::vector<size_t> firstOperandMatch; // how many leading operands are already on stack
    std::vector<bool> skipEmit;            // true when a Remat/Cast/dead-pure op is omitted at def
    bool termValueOnStack = false;
    bool yieldedParamConsumed = false;
  };

  SsaValueId resolve(SsaValueId v) const {
    size_t steps = 0;
    while (v < castAlias_.size() && castAlias_[v] != v && steps < castAlias_.size()) {
      v = castAlias_[v];
      ++steps;
    }
    return v;
  }

  uint8_t valueType(SsaValueId v) const {
    v = resolve(v);
    if (v >= valueTypes_.size()) {
      return WasmTypeUnknown;
    }
    return valueTypes_[v];
  }

  bool isEmptyCodeNode(const SsaStructureNode &node) const {
    if (node.kind != Kind::Code || node.edgeFrom != SsaNoBlock || node.block == 0 ||
        node.block >= ssa_.blocks.size()) {
      return false;
    }
    const SsaBlock &block = ssa_.blocks[node.block];
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind != SsaInstructionKind::Cast) {
        return false;
      }
    }
    return true;
  }

  // ---- Local allocation (independent of WasmLocalLayout::typeState) ----

  uint32_t allocNewLocal(uint8_t type) {
    const uint8_t byte = wasmValueTypeByte(type);
    const uint32_t index = layout_.totalLocals + static_cast<uint32_t>(extraLocalTypes_.size());
    extraLocalTypes_.push_back(byte);
    return index;
  }

  uint32_t acquireScratch(uint8_t type) {
    const uint8_t byte = wasmValueTypeByte(type);
    for (ScratchSlot &slot : scratchPool_) {
      if (!slot.inUse && slot.type == byte) {
        slot.inUse = true;
        return slot.index;
      }
    }
    const uint32_t index = allocNewLocal(byte);
    scratchPool_.push_back({byte, index, true});
    return index;
  }

  void releaseAllScratch() {
    for (ScratchSlot &slot : scratchPool_) {
      slot.inUse = false;
    }
  }

  uint32_t acquireBlockTemp(uint8_t type) {
    const uint8_t byte = wasmValueTypeByte(type);
    for (ScratchSlot &slot : blockTempPool_) {
      if (!slot.inUse && slot.type == byte) {
        slot.inUse = true;
        return slot.index;
      }
    }
    const uint32_t index = allocNewLocal(byte);
    blockTempPool_.push_back({byte, index, true});
    return index;
  }

  void releaseBlockTemps() {
    for (ScratchSlot &slot : blockTempPool_) {
      slot.inUse = false;
    }
  }

  uint32_t ensurePersistentLocal(SsaValueId v) {
    v = resolve(v);
    if (v >= persistentLocal_.size()) {
      return allocNewLocal(WasmTypeI32);
    }
    if (persistentLocal_[v] == UINT32_MAX) {
      persistentLocal_[v] = allocNewLocal(valueType(v));
    }
    return persistentLocal_[v];
  }

  uint32_t ensureValueLocal(SsaValueId v,
                            std::unordered_map<SsaValueId, uint32_t> &blockTempLocals) {
    v = resolve(v);
    if (v < persistentLocal_.size() && persistentLocal_[v] != UINT32_MAX) {
      return persistentLocal_[v];
    }
    if (v < ssa_.values.size() && (ssa_.values[v].isBlockParam || usedOutsideBlock_[v])) {
      return ensurePersistentLocal(v);
    }
    const auto it = blockTempLocals.find(v);
    if (it != blockTempLocals.end()) {
      return it->second;
    }
    const uint32_t local = acquireBlockTemp(valueType(v));
    blockTempLocals[v] = local;
    return local;
  }

  // ---- Peephole-aware local.get / local.set / raw bytecode helpers ----

  void resetPeephole() {
    lastSetOffset_ = SIZE_MAX;
    lastSetLocal_ = 0;
  }

  void emitByte(uint8_t b) {
    resetPeephole();
    out_.push_back(b);
  }

  void emitLocalSet(uint32_t local) {
    lastSetOffset_ = out_.size();
    lastSetLocal_ = local;
    out_.push_back(WasmOpLocalSet);
    appendU32Leb(local, out_);
  }

  void emitLocalTee(uint32_t local) {
    resetPeephole();
    out_.push_back(WasmOpLocalTee);
    appendU32Leb(local, out_);
  }

  void emitLocalGet(uint32_t local) {
    if (lastSetOffset_ != SIZE_MAX && lastSetLocal_ == local && local < 0x80 &&
        out_.size() == lastSetOffset_ + 2) {
      out_[lastSetOffset_] = WasmOpLocalTee;
      resetPeephole();
      return;
    }
    resetPeephole();
    out_.push_back(WasmOpLocalGet);
    appendU32Leb(local, out_);
  }

  bool emitConversion(uint8_t from, uint8_t to) {
    if (from == to || from == WasmTypeUnknown || to == WasmTypeUnknown) {
      return true;
    }
    if (!isConvertibleType(from, to)) {
      error_ = "wasm emitter value type mismatch in function: " + ssa_.name;
      return false;
    }
    resetPeephole();
    if (from == WasmTypeSlot || to == WasmTypeSlot) {
      emitWasmSlotConversion(from, to, out_);
      return true;
    }
    if (from == WasmTypeI64 && to == WasmTypeI32) {
      out_.push_back(WasmOpI32WrapI64);
      return true;
    }
    if (from == WasmTypeI32 && to == WasmTypeI64) {
      out_.push_back(WasmOpI64ExtendI32S);
      return true;
    }
    error_ = "wasm emitter value type mismatch in function: " + ssa_.name;
    return false;
  }

  bool getOpWantedTypes(const SsaInstruction &inst, std::vector<uint8_t> &wanted, uint8_t &result) {
    return getStructuredOpWantedTypes(
        inst, layout_, functionTypes_, runtime_, ssa_.name, wanted, result, error_);
  }

  bool emitRematValue(SsaValueId v) {
    v = resolve(v);
    if (v >= ssa_.values.size() || ssa_.values[v].isBlockParam) {
      return false;
    }
    const SsaValue &meta = ssa_.values[v];
    const SsaInstruction &def = ssa_.blocks[meta.block].instructions[meta.index];
    if (def.op == IrOpcode::FunctionAddress) {
      resetPeephole();
      out_.push_back(WasmOpI64Const);
      appendS64Leb(static_cast<int64_t>(def.imm) + 1, out_);
      return true;
    }
    if (def.op == IrOpcode::LoadLocal) {
      if (def.imm >= layout_.irLocalCount) {
        error_ = "wasm emitter local index out of range in function: " + ssa_.name;
        return false;
      }
      if (layout_.addressed) {
        resetPeephole();
        const uint8_t localType = layout_.localTypes[static_cast<size_t>(def.imm)];
        const uint8_t type = localType == WasmTypeUnknown ? WasmTypeSlot : localType;
        emitWasmFrameLoad(def.imm, layout_, out_);
        emitWasmSlotConversion(WasmTypeSlot, type, out_);
        return true;
      }
      emitLocalGet(static_cast<uint32_t>(def.imm));
      return true;
    }
    resetPeephole();
    IrInstruction ir;
    ir.op = def.op;
    ir.imm = def.imm;
    return emitSimpleInstruction(ir, layout_, functionTypes_, runtime_, out_, error_, ssa_.name);
  }

  bool isRematerializable(SsaValueId v, SsaBlockId currentBlock) const {
    v = resolve(v);
    if (v >= ssa_.values.size() || ssa_.values[v].isBlockParam) {
      return false;
    }
    const SsaValue &meta = ssa_.values[v];
    if (meta.block >= ssa_.blocks.size()) {
      return false;
    }
    const SsaInstruction &def = ssa_.blocks[meta.block].instructions[meta.index];
    if (def.kind != SsaInstructionKind::Op) {
      return false;
    }
    if (isStructuredPureConstant(def.op)) {
      return true;
    }
    if (!layout_.addressed && def.op == IrOpcode::LoadLocal && meta.block == currentBlock &&
        !usedOutsideBlock_[v]) {
      const auto &writes = localWrittenInBlock_[currentBlock];
      if (writes.find(def.imm) == writes.end()) {
        return true;
      }
    }
    return false;
  }

  bool emitOperand(SsaValueId raw,
                   uint8_t wantedType,
                   SsaBlockId currentBlock,
                   std::unordered_map<SsaValueId, uint32_t> &blockTempLocals) {
    const SsaValueId v = resolve(raw);
    if (isRematerializable(v, currentBlock) &&
        !(v < persistentLocal_.size() && persistentLocal_[v] != UINT32_MAX)) {
      if (!emitRematValue(v)) {
        return false;
      }
    } else {
      const uint32_t local = ensureValueLocal(v, blockTempLocals);
      emitLocalGet(local);
    }
    return emitConversion(valueType(v), wantedType);
  }

  // ---- Per-block planning (stack scheduling with zero tracked type stack) ----

  bool
  planBlock(SsaBlockId blockId, SsaValueId yieldedParam, bool includeTerminator, BlockPlan &plan) {
    const SsaBlock &block = ssa_.blocks[blockId];
    const size_t n = block.instructions.size();
    const size_t start = blockId == 0 ? entryPrologueCount_ : 0;

    // Identify pure constants and safe LoadLocals that can always be rematerialized when not on stack.
    std::vector<bool> forcedLocal(n, false);
    std::vector<bool> forcedRemat(n, false);
    for (size_t i = start; i < n; ++i) {
      const SsaInstruction &inst = block.instructions[i];
      if (inst.kind != SsaInstructionKind::Op || inst.result == SsaNoValue) {
        continue;
      }
      if (isStructuredPureConstant(inst.op)) {
        forcedRemat[i] = true;
      } else if (usedOutsideBlock_[inst.result]) {
        forcedLocal[i] = true;
      }
    }

    constexpr size_t MaxPlanIterations = 16;
    for (size_t iter = 0; iter < MaxPlanIterations; ++iter) {
      plan.placement.assign(n, Placement::Skip);
      plan.convertAtDef.assign(n, WasmTypeUnknown);
      plan.firstOperandMatch.assign(n, 0);
      plan.skipEmit.assign(n, false);
      plan.termValueOnStack = false;
      plan.yieldedParamConsumed = false;

      std::vector<SsaValueId> stack;
      std::vector<size_t> stackDefIdx;
      if (yieldedParam != SsaNoValue) {
        stack.push_back(resolve(yieldedParam));
        stackDefIdx.push_back(SIZE_MAX);
      }

      bool changed = false;
      for (size_t i = start; i < n; ++i) {
        const SsaInstruction &inst = block.instructions[i];
        if (inst.kind == SsaInstructionKind::Cast) {
          plan.skipEmit[i] = true;
          continue;
        }
        if (inst.result != SsaNoValue && useCount_[resolve(inst.result)] == 0 &&
            isStructuredPureOp(inst.op)) {
          plan.skipEmit[i] = true;
          continue;
        }

        std::vector<uint8_t> wanted;
        uint8_t resultType = WasmTypeUnknown;
        if (!getOpWantedTypes(inst, wanted, resultType)) {
          return false;
        }

        const size_t opCount = inst.operands.size();
        // Match the longest prefix of `operands` against the top of `stack` in exact order.
        size_t matched = 0;
        for (size_t m = std::min(opCount, stack.size()); m > 0; --m) {
          bool ok = true;
          for (size_t j = 0; j < m; ++j) {
            if (stack[stack.size() - m + j] != resolve(inst.operands[j])) {
              ok = false;
              break;
            }
          }
          if (ok) {
            matched = m;
            break;
          }
        }

        // Check conversions needed for matched operands that will sit BELOW later pushed operands.
        for (size_t j = 0; j < matched; ++j) {
          const SsaValueId v = stack[stack.size() - matched + j];
          const size_t defIdx = stackDefIdx[stack.size() - matched + j];
          const uint8_t want = j < wanted.size() ? wanted[j] : WasmTypeUnknown;
          const uint8_t actual = valueType(v);
          const bool needsConv =
              want != WasmTypeUnknown && actual != WasmTypeUnknown && actual != want;
          if (needsConv && (j + 1 < opCount || matched < opCount)) {
            // Cannot convert deep operand after later operands are pushed: either convert at def (if single-use
            // inline) or spill it to a local so `emitOperand` converts it on top.
            if (defIdx != SIZE_MAX && !forcedLocal[defIdx] && useCount_[v] == 1 &&
                isConvertibleType(actual, want)) {
              if (plan.convertAtDef[defIdx] == WasmTypeUnknown) {
                plan.convertAtDef[defIdx] = want;
              } else if (plan.convertAtDef[defIdx] != want) {
                forcedLocal[defIdx] = true;
                changed = true;
              }
            } else if (defIdx != SIZE_MAX) {
              forcedLocal[defIdx] = true;
              changed = true;
            } else {
              // Yielded param needs conversion below another operand: can only happen if matched < opCount.
              // If it's not convertible at top, we must spill? Yielded param has no local, so only handle
              // when matched == opCount and needsConv is on top operand.
              if (matched < opCount) {
                matched = j;
                break;
              }
            }
          }
        }

        // Pop matched values from simulated stack.
        for (size_t j = 0; j < matched; ++j) {
          if (stack.back() == resolve(yieldedParam) && yieldedParam != SsaNoValue) {
            plan.yieldedParamConsumed = true;
          }
          stack.pop_back();
          stackDefIdx.pop_back();
        }
        plan.firstOperandMatch[i] = matched;

        // If any unmatched operand is buried deeper in `stack`, force that def to Local so it's read safely.
        for (size_t j = matched; j < opCount; ++j) {
          const SsaValueId op = resolve(inst.operands[j]);
          for (size_t s = 0; s < stack.size(); ++s) {
            if (stack[s] == op && stackDefIdx[s] != SIZE_MAX && !forcedLocal[stackDefIdx[s]]) {
              forcedLocal[stackDefIdx[s]] = true;
              changed = true;
            }
          }
        }

        if (inst.result != SsaNoValue) {
          const SsaValueId r = resolve(inst.result);
          if (useCount_[r] == 0) {
            plan.placement[i] = Placement::Drop;
          } else if (forcedRemat[i]) {
            plan.placement[i] = Placement::Remat;
            plan.skipEmit[i] = true;
          } else if (forcedLocal[i]) {
            plan.placement[i] = Placement::Local;
          } else {
            plan.placement[i] = useCount_[r] == 1 ? Placement::Stack : Placement::Tee;
            stack.push_back(r);
            stackDefIdx.push_back(i);
          }
        } else {
          plan.placement[i] = Placement::Skip;
        }
      }

      // Check terminator value (`CondBr` or `Ret`).
      const SsaTerminator &term = block.terminator;
      if (includeTerminator &&
          (term.kind == SsaTerminatorKind::CondBr || term.kind == SsaTerminatorKind::Ret) &&
          term.value != SsaNoValue) {
        const SsaValueId tv = resolve(term.value);
        if (!stack.empty() && stack.back() == tv) {
          plan.termValueOnStack = true;
          if (tv == resolve(yieldedParam) && yieldedParam != SsaNoValue) {
            plan.yieldedParamConsumed = true;
          }
          stack.pop_back();
          stackDefIdx.pop_back();
        }
      }

      // Anything still left on the stack at block end must be spilled (or rematerialized if pure constant/LoadLocal).
      for (size_t s = 0; s < stack.size(); ++s) {
        const size_t defIdx = stackDefIdx[s];
        if (defIdx == SIZE_MAX) {
          continue;
        }
        const SsaInstruction &def = block.instructions[defIdx];
        if (isStructuredPureConstant(def.op) && !forcedRemat[defIdx]) {
          forcedRemat[defIdx] = true;
          changed = true;
        } else if (!forcedLocal[defIdx] && !forcedRemat[defIdx]) {
          forcedLocal[defIdx] = true;
          changed = true;
        }
      }

      if (!changed) {
        // Also ensure that if a yielded param was NOT consumed, we don't mistakenly try to use yielding if.
        return true;
      }
    }
    // Fallback: spill all non-skip defs to Local.
    plan.placement.assign(n, Placement::Skip);
    plan.convertAtDef.assign(n, WasmTypeUnknown);
    plan.firstOperandMatch.assign(n, 0);
    plan.skipEmit.assign(n, false);
    plan.termValueOnStack = false;
    for (size_t i = start; i < n; ++i) {
      const SsaInstruction &inst = block.instructions[i];
      if (inst.kind == SsaInstructionKind::Cast) {
        plan.skipEmit[i] = true;
      } else if (inst.result != SsaNoValue) {
        plan.placement[i] = useCount_[resolve(inst.result)] == 0
                                ? (isStructuredPureOp(inst.op) ? Placement::Skip : Placement::Drop)
                                : Placement::Local;
        if (plan.placement[i] == Placement::Skip) {
          plan.skipEmit[i] = true;
        }
      }
    }
    return true;
  }

  // ---- Direct opcode emission (all operands already on Wasm operand stack) ----

  bool emitInstructionOp(const SsaInstruction &inst) {
    return emitStructuredInstructionOp(
        inst,
        layout_,
        functionTypes_,
        runtime_,
        ssa_.name,
        [this](uint8_t type) { return acquireScratch(type); },
        [this]() { releaseAllScratch(); },
        [this]() { resetPeephole(); },
        [this](uint32_t local) { emitLocalGet(local); },
        [this](uint32_t local) { emitLocalSet(local); },
        out_,
        error_);
  }

  // ---- Block, Edge, and Node emission ----

  bool emitBlockCode(SsaBlockId blockId) {
    const SsaBlock &block = ssa_.blocks[blockId];
    const size_t start = blockId == 0 ? entryPrologueCount_ : 0;
    const SsaValueId yieldedParam = (yieldedTargetBlock_ == blockId) ? yieldedParam_ : SsaNoValue;
    if (yieldedTargetBlock_ == blockId) {
      yieldedTargetBlock_ = SsaNoBlock;
      yieldedParam_ = SsaNoValue;
    }

    BlockPlan plan;
    if (!planBlock(blockId, yieldedParam, true, plan)) {
      return false;
    }

    std::unordered_map<SsaValueId, uint32_t> blockTempLocals;
    bool ok = true;
    for (size_t i = start; i < block.instructions.size() && ok; ++i) {
      if (plan.skipEmit[i]) {
        continue;
      }
      const SsaInstruction &inst = block.instructions[i];
      std::vector<uint8_t> wanted;
      uint8_t resultType = WasmTypeUnknown;
      if (!getOpWantedTypes(inst, wanted, resultType)) {
        ok = false;
        break;
      }

      // Emit any operands not already matched on top of the Wasm operand stack.
      const size_t matched = plan.firstOperandMatch[i];
      for (size_t j = matched; j < inst.operands.size(); ++j) {
        uint8_t want = j < wanted.size() ? wanted[j] : WasmTypeUnknown;
        if (inst.op == IrOpcode::StoreIndirect && j == 1) {
          want = WasmTypeSlot;
        } else if ((inst.op == IrOpcode::AtomicStore || inst.op == IrOpcode::AtomicAdd ||
                    inst.op == IrOpcode::AtomicExchange) &&
                   j == 1) {
          want = WasmTypeSlot;
        } else if (inst.op == IrOpcode::AtomicCompareExchange && j >= 1) {
          want = WasmTypeSlot;
        }
        if (!emitOperand(inst.operands[j], want, blockId, blockTempLocals)) {
          ok = false;
          break;
        }
      }
      if (!ok) {
        break;
      }
      // If the single matched top operand needs conversion (for StoreIndirect/Atomic/etc. or normal op).
      if (matched > 0 && matched == inst.operands.size()) {
        const size_t last = matched - 1;
        uint8_t want = last < wanted.size() ? wanted[last] : WasmTypeUnknown;
        if ((inst.op == IrOpcode::StoreIndirect || inst.op == IrOpcode::AtomicStore ||
             inst.op == IrOpcode::AtomicAdd || inst.op == IrOpcode::AtomicExchange ||
             inst.op == IrOpcode::AtomicCompareExchange) &&
            last >= 1) {
          want = WasmTypeSlot;
        }
        const uint8_t actual = valueType(inst.operands[last]);
        if (actual != want && actual != WasmTypeUnknown && want != WasmTypeUnknown) {
          if (!emitConversion(actual, want)) {
            ok = false;
            break;
          }
        }
      }

      if (!emitInstructionOp(inst)) {
        ok = false;
        break;
      }

      if (inst.result != SsaNoValue) {
        const SsaValueId r = resolve(inst.result);
        switch (plan.placement[i]) {
        case Placement::Drop:
          emitByte(WasmOpDrop);
          break;
        case Placement::Local: {
          const uint32_t local = ensureValueLocal(r, blockTempLocals);
          emitLocalSet(local);
          break;
        }
        case Placement::Tee: {
          const uint32_t local = ensureValueLocal(r, blockTempLocals);
          emitLocalTee(local);
          if (plan.convertAtDef[i] != WasmTypeUnknown &&
              !emitConversion(valueType(r), plan.convertAtDef[i])) {
            ok = false;
          }
          break;
        }
        case Placement::Stack:
          if (plan.convertAtDef[i] != WasmTypeUnknown &&
              !emitConversion(valueType(r), plan.convertAtDef[i])) {
            ok = false;
          }
          break;
        default:
          break;
        }
      }
    }

    // If this block ends with a CondBr or Ret whose value wasn't left on the stack, emit it now.
    if (ok) {
      const SsaTerminator &term = block.terminator;
      if (term.kind == SsaTerminatorKind::CondBr && term.value != SsaNoValue) {
        if (!plan.termValueOnStack &&
            !emitOperand(term.value, WasmTypeUnknown, blockId, blockTempLocals)) {
          ok = false;
        }
        if (ok) {
          const uint8_t t = valueType(term.value);
          if (t == WasmTypeI64 || t == WasmTypeSlot) {
            resetPeephole();
            out_.push_back(WasmOpI64Const);
            appendS64Leb(0, out_);
            out_.push_back(WasmOpI64Ne);
          } else if (t == WasmTypeF32 || t == WasmTypeF64) {
            error_ = "wasm emitter value type mismatch in function: " + ssa_.name;
            ok = false;
          }
        }
      } else if (term.kind == SsaTerminatorKind::Ret && term.value != SsaNoValue) {
        if (!plan.termValueOnStack &&
            !emitOperand(term.value, WasmTypeUnknown, blockId, blockTempLocals)) {
          ok = false;
        }
      }
    }

    releaseBlockTemps();
    return ok;
  }

  bool emitEdge(SsaBlockId fromBlock, bool isTrue) {
    if (fromBlock >= ssa_.blocks.size()) {
      return true;
    }
    const SsaTerminator &term = ssa_.blocks[fromBlock].terminator;
    const SsaBranchTarget &edge = isTrue ? term.onTrue : term.onFalse;
    if (edge.block == SsaNoBlock || edge.block >= ssa_.blocks.size()) {
      return true;
    }
    const SsaBlock &target = ssa_.blocks[edge.block];
    struct Copy {
      SsaValueId arg;
      uint32_t destLocal;
      uint8_t destType;
    };
    std::vector<Copy> copies;
    for (size_t k = 0; k < target.params.size() && k < edge.args.size(); ++k) {
      const SsaValueId param = target.params[k];
      const SsaValueId arg = resolve(edge.args[k]);
      const uint32_t destLocal = ensurePersistentLocal(param);
      if (arg < persistentLocal_.size() && persistentLocal_[arg] == destLocal) {
        continue;
      }
      copies.push_back({arg, destLocal, valueType(param)});
    }
    if (copies.empty()) {
      return true;
    }
    std::unordered_map<SsaValueId, uint32_t> emptyTemps;
    if (copies.size() == 1) {
      if (!emitOperand(copies[0].arg, copies[0].destType, fromBlock, emptyTemps)) {
        return false;
      }
      emitLocalSet(copies[0].destLocal);
      return true;
    }
    // Parallel copy: push all sources onto the Wasm operand stack (converting each to its destination type), then pop
    // into destinations in reverse order. Zero scratch locals required.
    for (const Copy &copy : copies) {
      if (!emitOperand(copy.arg, copy.destType, fromBlock, emptyTemps)) {
        return false;
      }
    }
    for (size_t k = copies.size(); k-- > 0;) {
      emitLocalSet(copies[k].destLocal);
    }
    return true;
  }

  bool emitTerminator(SsaBlockId blockId) {
    const SsaTerminator &term = ssa_.blocks[blockId].terminator;
    if (yieldedTargetBlock_ == blockId) {
      yieldedTargetBlock_ = SsaNoBlock;
      yieldedParam_ = SsaNoValue;
      // The yielded value is already on top of the Wasm operand stack.
    }
    resetPeephole();
    switch (term.kind) {
    case SsaTerminatorKind::Ret: {
      uint8_t retType = WasmTypeUnknown;
      switch (ssa_.returnType) {
      case SsaType::I32:
      case SsaType::Bool:
        retType = WasmTypeI32;
        break;
      case SsaType::I64:
      case SsaType::U64:
      case SsaType::Ptr:
      case SsaType::U8:
        retType = WasmTypeI64;
        break;
      case SsaType::F32:
        retType = WasmTypeF32;
        break;
      case SsaType::F64:
        retType = WasmTypeF64;
        break;
      default:
        break;
      }
      if (term.value != SsaNoValue && retType != WasmTypeUnknown) {
        if (!emitConversion(valueType(term.value), retType)) {
          return false;
        }
      }
      if (layout_.addressed) {
        emitWasmFrameEpilogue(layout_, out_);
      }
      out_.push_back(0x0f); // return
      return true;
    }
    case SsaTerminatorKind::RetVoid:
      if (layout_.addressed) {
        emitWasmFrameEpilogue(layout_, out_);
      }
      out_.push_back(0x0f); // return
      return true;
    case SsaTerminatorKind::End:
      out_.push_back(0x00); // unreachable
      return true;
    case SsaTerminatorKind::Trap:
      if (runtime_.hasProcExit) {
        out_.push_back(0x41); // i32.const
        appendS32Leb(static_cast<int32_t>(term.imm), out_);
        out_.push_back(WasmOpCall);
        appendU32Leb(runtime_.procExitImportIndex, out_);
      }
      out_.push_back(0x00); // unreachable
      return true;
    default:
      error_ = "wasm emitter unsupported terminator in structured function: " + ssa_.name;
      return false;
    }
  }

  bool frame(uint8_t opcode, const Nodes &body) {
    resetPeephole();
    out_.push_back(opcode);
    out_.push_back(WasmBlockTypeVoid);
    const bool ok = emit(body);
    if (!ok) {
      return false;
    }
    resetPeephole();
    out_.push_back(WasmOpEnd);
    return true;
  }

  // ---- Value-yielding `if (result t)` ----

  SsaBlockId canYieldParam(const SsaStructureNode &node, SsaValueId &outParam) const {
    outParam = SsaNoValue;
    if (node.elseBody.empty() || following_ == nullptr || following_->edgeFrom != SsaNoBlock) {
      return SsaNoBlock;
    }
    if (following_->kind != Kind::Code && following_->kind != Kind::Terminate) {
      return SsaNoBlock;
    }
    const SsaBlockId mergeId = following_->block;
    if (mergeId >= ssa_.blocks.size()) {
      return SsaNoBlock;
    }
    const SsaBlock &merge = ssa_.blocks[mergeId];
    if (merge.params.size() != 1) {
      return SsaNoBlock;
    }
    const SsaValueId param = merge.params[0];
    if (param >= useCount_.size() || useCount_[param] != 1) {
      return SsaNoBlock;
    }
    const uint8_t type = valueType(param);
    if (type == WasmTypeUnknown) {
      return SsaNoBlock;
    }
    // Check that `param` is consumed as the very first operand of `merge` (either first non-Cast instruction's
    // operand 0, or terminator value when `merge` has no non-Cast instructions).
    bool hasNonCast = false;
    bool isFirst = false;
    for (const SsaInstruction &inst : merge.instructions) {
      if (inst.kind == SsaInstructionKind::Cast) {
        continue;
      }
      hasNonCast = true;
      isFirst = !inst.operands.empty() && resolve(inst.operands[0]) == param;
      break;
    }
    if (!hasNonCast && (merge.terminator.kind == SsaTerminatorKind::CondBr ||
                        merge.terminator.kind == SsaTerminatorKind::Ret)) {
      isFirst = resolve(merge.terminator.value) == param;
    }
    if (!isFirst) {
      return SsaNoBlock;
    }
    if (!armYieldsTo(node.body, mergeId) || !armYieldsTo(node.elseBody, mergeId)) {
      return SsaNoBlock;
    }
    outParam = param;
    return mergeId;
  }

  bool armYieldsTo(const Nodes &body, SsaBlockId mergeId) const {
    if (body.empty()) {
      return false;
    }
    const SsaStructureNode &last = body.back();
    if (last.kind == Kind::Branch) {
      if (last.depth != FallsThrough || last.target != mergeId) {
        return false;
      }
      const SsaTerminator &term = ssa_.blocks[last.block].terminator;
      const SsaBranchTarget &edge = last.trueEdge ? term.onTrue : term.onFalse;
      return edge.block == mergeId && edge.args.size() == 1;
    }
    if (last.kind == Kind::If && !last.elseBody.empty()) {
      return armYieldsTo(last.body, mergeId) && armYieldsTo(last.elseBody, mergeId);
    }
    return false;
  }

  bool emitYieldingArm(const Nodes &body, SsaBlockId mergeId, uint8_t yieldType) {
    for (size_t i = 0; i + 1 < body.size(); ++i) {
      const SsaStructureNode &node = body[i];
      if (node.edgeFrom != SsaNoBlock && !emitEdge(node.edgeFrom, node.edgeIsTrue)) {
        return false;
      }
      following_ = nullptr;
      if (!emitNode(node)) {
        return false;
      }
    }
    const SsaStructureNode &last = body.back();
    if (last.edgeFrom != SsaNoBlock && !emitEdge(last.edgeFrom, last.edgeIsTrue)) {
      return false;
    }
    if (last.kind == Kind::Branch) {
      const SsaTerminator &term = ssa_.blocks[last.block].terminator;
      const SsaBranchTarget &edge = last.trueEdge ? term.onTrue : term.onFalse;
      std::unordered_map<SsaValueId, uint32_t> emptyTemps;
      return emitOperand(edge.args[0], yieldType, last.block, emptyTemps);
    }
    if (last.kind == Kind::If) {
      resetPeephole();
      out_.push_back(WasmOpIf);
      out_.push_back(wasmValueTypeByte(yieldType));
      if (!emitYieldingArm(last.body, mergeId, yieldType)) {
        return false;
      }
      resetPeephole();
      out_.push_back(WasmOpElse);
      if (!emitYieldingArm(last.elseBody, mergeId, yieldType)) {
        return false;
      }
      resetPeephole();
      out_.push_back(WasmOpEnd);
      return true;
    }
    return false;
  }

  bool emitNode(const SsaStructureNode &node) {
    switch (node.kind) {
    case Kind::Code:
      return emitBlockCode(node.block);
    case Kind::Block:
      return frame(WasmOpBlock, node.body);
    case Kind::Loop:
      return frame(WasmOpLoop, node.body);
    case Kind::If: {
      SsaValueId yieldedParam = SsaNoValue;
      const SsaBlockId mergeId = canYieldParam(node, yieldedParam);
      if (mergeId != SsaNoBlock) {
        const uint8_t yieldType = valueType(yieldedParam);
        resetPeephole();
        out_.push_back(WasmOpIf);
        out_.push_back(wasmValueTypeByte(yieldType));
        if (!emitYieldingArm(node.body, mergeId, yieldType)) {
          return false;
        }
        resetPeephole();
        out_.push_back(WasmOpElse);
        if (!emitYieldingArm(node.elseBody, mergeId, yieldType)) {
          return false;
        }
        resetPeephole();
        out_.push_back(WasmOpEnd);
        yieldedTargetBlock_ = mergeId;
        yieldedParam_ = yieldedParam;
        return true;
      }
      resetPeephole();
      out_.push_back(WasmOpIf);
      out_.push_back(WasmBlockTypeVoid);
      bool ok = emit(node.body);
      if (ok && !node.elseBody.empty()) {
        const size_t elseAt = out_.size();
        resetPeephole();
        out_.push_back(WasmOpElse);
        ok = emit(node.elseBody);
        if (ok && out_.size() == elseAt + 1) {
          out_.pop_back(); // the other arm emitted nothing
        }
      }
      if (!ok) {
        return false;
      }
      resetPeephole();
      out_.push_back(WasmOpEnd);
      return true;
    }
    case Kind::Branch:
      if (!emitEdge(node.block, node.trueEdge)) {
        return false;
      }
      if (node.depth != FallsThrough) {
        resetPeephole();
        out_.push_back(WasmOpBr);
        appendU32Leb(node.depth, out_);
      }
      return true;
    case Kind::Terminate:
      return emitTerminator(node.block);
    }
    return true;
  }

  const SsaFunction &ssa_;
  const WasmLocalLayout &layout_;
  const std::vector<WasmFunctionType> &functionTypes_;
  const WasmRuntimeContext &runtime_;
  std::vector<uint8_t> &extraLocalTypes_;
  std::vector<uint8_t> &out_;
  std::string &error_;

  std::vector<bool> reachable_;
  std::vector<uint8_t> valueTypes_;
  std::vector<SsaValueId> castAlias_;
  std::vector<uint32_t> useCount_;
  std::vector<bool> usedOutsideBlock_;
  size_t entryPrologueCount_ = 0;
  std::vector<std::map<uint64_t, bool>> localWrittenInBlock_;

  std::vector<uint32_t> persistentLocal_;
  std::vector<ScratchSlot> blockTempPool_;
  std::vector<ScratchSlot> scratchPool_;

  const SsaStructureNode *following_ = nullptr;
  SsaBlockId yieldedTargetBlock_ = SsaNoBlock;
  SsaValueId yieldedParam_ = SsaNoValue;

  size_t lastSetOffset_ = SIZE_MAX;
  uint32_t lastSetLocal_ = 0;
};

} // namespace

bool emitStructuredBody(const IrFunction &function,
                        const WasmStructuredFunction &structured,
                        const WasmLocalLayout &localLayout,
                        const std::vector<WasmFunctionType> &functionTypes,
                        const WasmRuntimeContext &runtime,
                        std::vector<uint8_t> &extraLocalTypes,
                        std::vector<uint8_t> &out,
                        std::string &error,
                        bool *endsInReturn) {
  (void)function;
  DirectSsaStructuredEmitter emitter(
      structured, localLayout, functionTypes, runtime, extraLocalTypes, out, error);
  if (!emitter.init() || !emitter.emit(structured.structure.nodes)) {
    return false;
  }
  if (endsInReturn != nullptr) {
    const Nodes &nodes = structured.structure.nodes;
    *endsInReturn = !nodes.empty() && nodes.back().kind == Kind::Terminate;
  }
  return true;
}

} // namespace primec
