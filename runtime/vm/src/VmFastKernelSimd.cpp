#include "VmFastKernelSimd.h"

#include "primec/ir/IrSimdSemantics.h"

#include <cstddef>
#include <limits>

namespace primec::vm_detail {

uint32_t SimdSsaSlots::ensureScratch() {
  if (scratchSlot != UINT32_MAX) {
    return scratchSlot;
  }
  scratchSlot = nextSlot++;
  return scratchSlot;
}

bool assignSimdSsaSlots(const SsaFunction &fn, SimdSsaSlots &slots) {
  slots = {};
  if (isSimdSsaType(fn.returnType)) {
    return false;
  }
  for (const SsaType paramType : fn.parameterTypes) {
    if (isSimdSsaType(paramType)) {
      return false;
    }
  }
  for (const SsaValue &value : fn.values) {
    if (isSimdSsaType(value.type)) {
      slots.hasSimd = true;
      break;
    }
  }
  if (!slots.hasSimd) {
    return true;
  }
  slots.reg.assign(fn.values.size(), UINT32_MAX);
  for (size_t v = 0; v < fn.values.size(); ++v) {
    if (isSimdSsaType(fn.values[v].type)) {
      if (slots.nextSlot == std::numeric_limits<uint32_t>::max()) {
        return false;
      }
      slots.reg[v] = slots.nextSlot++;
    }
  }
  return true;
}

bool hasSimdEdgeCopies(const SsaFunction &fn,
                       const SsaBranchTarget &edge,
                       const SimdSsaSlots &slots) {
  if (!slots.hasSimd) {
    return false;
  }
  const SsaBlock &target = fn.blocks[edge.block];
  for (size_t i = 0; i < edge.args.size(); ++i) {
    if (isSimdSsaType(fn.values[target.params[i]].type) &&
        slots.reg[target.params[i]] != slots.reg[edge.args[i]]) {
      return true;
    }
  }
  return false;
}

bool emitSimdParallelEdgeCopies(const SsaFunction &fn,
                                const SsaBranchTarget &edge,
                                SimdSsaSlots &slots,
                                FastFunction &out) {
  if (!slots.hasSimd) {
    return true;
  }
  struct Move {
    uint32_t dst;
    uint32_t src;
  };
  const SsaBlock &target = fn.blocks[edge.block];
  std::vector<Move> pending;
  for (size_t i = 0; i < edge.args.size(); ++i) {
    if (!isSimdSsaType(fn.values[target.params[i]].type)) {
      continue;
    }
    const uint32_t dst = slots.reg[target.params[i]];
    const uint32_t src = slots.reg[edge.args[i]];
    if (dst != src) {
      pending.push_back({dst, src});
    }
  }
  while (!pending.empty()) {
    size_t ready = pending.size();
    for (size_t i = 0; i < pending.size(); ++i) {
      bool isSource = false;
      for (size_t j = 0; j < pending.size(); ++j) {
        if (pending[j].src == pending[i].dst) {
          isSource = true;
          break;
        }
      }
      if (!isSource) {
        ready = i;
        break;
      }
    }
    if (ready < pending.size()) {
      emitSsaSimdCopy(pending[ready].src, pending[ready].dst, out);
      pending.erase(pending.begin() + static_cast<ptrdiff_t>(ready));
    } else {
      const uint32_t scratch = slots.ensureScratch();
      const uint32_t savedDst = pending.front().dst;
      emitSsaSimdCopy(savedDst, scratch, out);
      for (Move &move : pending) {
        if (move.src == savedDst) {
          move.src = scratch;
        }
      }
    }
  }
  return true;
}

void emitSsaSimdCopy(uint32_t src, uint32_t dst, FastFunction &out) {
  if (src == dst) {
    return;
  }
  FastInst copy;
  copy.op = FastOpSsaSimdCopy;
  copy.a = src;
  copy.b = dst;
  out.code.push_back(copy);
}

bool emitSsaSimdInstruction(const SsaFunction &fn,
                            const SsaInstruction &inst,
                            const std::vector<uint32_t> &scalarReg,
                            const SimdSsaSlots &slots,
                            FastFunction &out) {
  FastSimdDesc desc{};
  desc.op = inst.op;
  desc.encodedImm = inst.imm;

  const auto scalarSlot = [&](SsaValueId id, uint32_t &dst) -> bool {
    if (id == SsaNoValue || id >= scalarReg.size() || scalarReg[id] == UINT32_MAX ||
        isSimdSsaType(fn.values[id].type)) {
      return false;
    }
    dst = scalarReg[id];
    return true;
  };
  const auto simdSlot = [&](SsaValueId id, uint32_t &dst) -> bool {
    if (id == SsaNoValue || id >= slots.reg.size() || slots.reg[id] == UINT32_MAX ||
        !isSimdSsaType(fn.values[id].type)) {
      return false;
    }
    dst = slots.reg[id];
    return true;
  };

  switch (inst.op) {
  case IrOpcode::SimdSplat:
    if (inst.operands.size() != 1 || !scalarSlot(inst.operands[0], desc.src0) ||
        !simdSlot(inst.result, desc.dst)) {
      return false;
    }
    break;
  case IrOpcode::SimdExtractLane:
    if (inst.operands.size() != 1 || !simdSlot(inst.operands[0], desc.src0) ||
        !scalarSlot(inst.result, desc.dst)) {
      return false;
    }
    break;
  case IrOpcode::SimdReplaceLane:
    if (inst.operands.size() != 2 || !simdSlot(inst.operands[0], desc.src0) ||
        !scalarSlot(inst.operands[1], desc.src1) || !simdSlot(inst.result, desc.dst)) {
      return false;
    }
    break;
  case IrOpcode::SimdLoad:
    if (inst.operands.size() != 1 || !scalarSlot(inst.operands[0], desc.src0) ||
        !simdSlot(inst.result, desc.dst)) {
      return false;
    }
    break;
  case IrOpcode::SimdStore:
    if (inst.operands.size() != 2 || !scalarSlot(inst.operands[0], desc.src0) ||
        !simdSlot(inst.operands[1], desc.src1) || inst.result != SsaNoValue) {
      return false;
    }
    break;
  case IrOpcode::SimdUnary:
  case IrOpcode::SimdShuffle:
    if (inst.operands.size() != 1 || !simdSlot(inst.operands[0], desc.src0) ||
        !simdSlot(inst.result, desc.dst)) {
      return false;
    }
    break;
  case IrOpcode::SimdBinary:
  case IrOpcode::SimdCmp:
    if (inst.operands.size() != 2 || !simdSlot(inst.operands[0], desc.src0) ||
        !simdSlot(inst.operands[1], desc.src1) || !simdSlot(inst.result, desc.dst)) {
      return false;
    }
    break;
  case IrOpcode::SimdTernary:
  case IrOpcode::SimdSelect:
    if (inst.operands.size() != 3 || !simdSlot(inst.operands[0], desc.src0) ||
        !simdSlot(inst.operands[1], desc.src1) || !simdSlot(inst.operands[2], desc.src2) ||
        !simdSlot(inst.result, desc.dst)) {
      return false;
    }
    break;
  default:
    return false;
  }

  const uint64_t descIndex = out.simdDescs.size();
  out.simdDescs.push_back(desc);
  FastInst fast;
  fast.op = FastOpSsaSimd;
  fast.imm = descIndex;
  out.code.push_back(fast);
  return true;
}

bool executeFastSimdOp(const FastSimdDesc &desc,
                       uint64_t *locals,
                       Simd128 *simdLocals,
                       VmKernelHost &host,
                       std::vector<uint64_t> &noLocals,
                       std::string &error) {
  switch (desc.op) {
  case IrOpcode::SimdSplat: {
    SimdLaneType laneType = SimdLaneType::F32x4;
    if (!unpackSimdLaneTypeImm(desc.encodedImm, laneType)) {
      error = "invalid SIMD lane type immediate";
      return false;
    }
    simdLocals[desc.dst] = evalSimdSplat(laneType, locals[desc.src0]);
    return true;
  }
  case IrOpcode::SimdExtractLane: {
    SimdLaneImm laneImm{};
    if (!unpackSimdLaneImm(desc.encodedImm, laneImm)) {
      error = "invalid SIMD lane index immediate";
      return false;
    }
    locals[desc.dst] = evalSimdExtractLane(laneImm.laneType, laneImm.laneIndex, simdLocals[desc.src0]);
    return true;
  }
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm laneImm{};
    if (!unpackSimdLaneImm(desc.encodedImm, laneImm)) {
      error = "invalid SIMD lane index immediate";
      return false;
    }
    simdLocals[desc.dst] = evalSimdReplaceLane(
        laneImm.laneType, laneImm.laneIndex, simdLocals[desc.src0], locals[desc.src1]);
    return true;
  }
  case IrOpcode::SimdLoad: {
    SimdMemoryImm memImm{};
    if (!unpackSimdMemoryImm(desc.encodedImm, memImm)) {
      error = "invalid SIMD memory immediate";
      return false;
    }
    Simd128 value{};
    if (!host.loadHeapSimd128(locals[desc.src0], noLocals, memImm.alignExp, value, error)) {
      return false;
    }
    simdLocals[desc.dst] = value;
    return true;
  }
  case IrOpcode::SimdStore: {
    SimdMemoryImm memImm{};
    if (!unpackSimdMemoryImm(desc.encodedImm, memImm)) {
      error = "invalid SIMD memory immediate";
      return false;
    }
    return host.storeHeapSimd128(
        locals[desc.src0], noLocals, memImm.alignExp, simdLocals[desc.src1], error);
  }
  case IrOpcode::SimdUnary: {
    SimdOpImm<SimdUnaryOp> opImm{};
    if (!unpackSimdUnaryImm(desc.encodedImm, opImm)) {
      error = "invalid SIMD unary immediate";
      return false;
    }
    simdLocals[desc.dst] = evalSimdUnary(opImm.laneType, opImm.op, simdLocals[desc.src0]);
    return true;
  }
  case IrOpcode::SimdBinary: {
    SimdOpImm<SimdBinaryOp> opImm{};
    if (!unpackSimdBinaryImm(desc.encodedImm, opImm)) {
      error = "invalid SIMD binary immediate";
      return false;
    }
    simdLocals[desc.dst] =
        evalSimdBinary(opImm.laneType, opImm.op, simdLocals[desc.src0], simdLocals[desc.src1]);
    return true;
  }
  case IrOpcode::SimdTernary: {
    SimdOpImm<SimdTernaryOp> opImm{};
    if (!unpackSimdTernaryImm(desc.encodedImm, opImm)) {
      error = "invalid SIMD ternary immediate";
      return false;
    }
    simdLocals[desc.dst] = evalSimdTernary(opImm.laneType,
                                           opImm.op,
                                           simdLocals[desc.src0],
                                           simdLocals[desc.src1],
                                           simdLocals[desc.src2]);
    return true;
  }
  case IrOpcode::SimdCmp: {
    SimdOpImm<SimdCmpOp> opImm{};
    if (!unpackSimdCmpImm(desc.encodedImm, opImm)) {
      error = "invalid SIMD compare immediate";
      return false;
    }
    simdLocals[desc.dst] =
        evalSimdCmp(opImm.laneType, opImm.op, simdLocals[desc.src0], simdLocals[desc.src1]);
    return true;
  }
  case IrOpcode::SimdShuffle:
    simdLocals[desc.dst] = evalSimdShuffle(simdLocals[desc.src0], desc.encodedImm);
    return true;
  case IrOpcode::SimdSelect: {
    SimdLaneType laneType = SimdLaneType::F32x4;
    if (!unpackSimdLaneTypeImm(desc.encodedImm, laneType)) {
      error = "invalid SIMD lane type immediate";
      return false;
    }
    simdLocals[desc.dst] =
        evalSimdSelect(simdLocals[desc.src0], simdLocals[desc.src1], simdLocals[desc.src2]);
    return true;
  }
  default:
    error = "unsupported SIMD opcode in VM";
    return false;
  }
}

} // namespace primec::vm_detail
