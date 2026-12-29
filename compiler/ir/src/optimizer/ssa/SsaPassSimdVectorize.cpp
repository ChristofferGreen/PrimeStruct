#include "SsaPasses.h"

#include "SsaEditor.h"
#include "primec/ir/IrSimd.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <unordered_set>
#include <vector>

namespace primec::ir_opt {
namespace {

bool isSimdSsaType(SsaType type) {
  return type == SsaType::F32x4 || type == SsaType::I32x4 || type == SsaType::I16x8 ||
         type == SsaType::U8x16;
}

// Exact opcode set implemented in compiler/backends/native/src/NativeEmitterArm64Simd.cpp.
bool isNativeArm64SimdSupportedOpcode(IrOpcode op) {
  if (isSimdOpcode(op)) {
    return true;
  }
  switch (op) {
  case IrOpcode::PushI32:
  case IrOpcode::PushI64:
  case IrOpcode::PushF64:
  case IrOpcode::PushF32:
  case IrOpcode::SextI32:
  case IrOpcode::ZextU8:
  case IrOpcode::AddI32:
  case IrOpcode::SubI32:
  case IrOpcode::MulI32:
  case IrOpcode::AddI64:
  case IrOpcode::SubI64:
  case IrOpcode::MulI64:
  case IrOpcode::AndI32:
  case IrOpcode::OrI32:
  case IrOpcode::XorI32:
  case IrOpcode::AndI64:
  case IrOpcode::OrI64:
  case IrOpcode::XorI64:
  case IrOpcode::ShlI32:
  case IrOpcode::ShrI32:
  case IrOpcode::ShlI64:
  case IrOpcode::ShrI64:
  case IrOpcode::ShrU64:
  case IrOpcode::HeapAllocBytes:
  case IrOpcode::HeapFree:
  case IrOpcode::Trap:
  case IrOpcode::PrintI32:
  case IrOpcode::PrintI64:
  case IrOpcode::PrintU64:
    return true;
  default:
    return false;
  }
}

bool isNativeArm64SimdSupportedTerminator(SsaTerminatorKind kind) {
  switch (kind) {
  case SsaTerminatorKind::Br:
  case SsaTerminatorKind::CondBr:
  case SsaTerminatorKind::Ret:
  case SsaTerminatorKind::Trap:
    return true;
  default:
    return false;
  }
}

bool isNativeArm64SimdSupportedFunction(const SsaFunction &function) {
  if (isSimdSsaType(function.returnType)) {
    return false;
  }
  for (const SsaType paramType : function.parameterTypes) {
    if (isSimdSsaType(paramType)) {
      return false;
    }
  }
  for (const SsaBlock &block : function.blocks) {
    if (!isNativeArm64SimdSupportedTerminator(block.terminator.kind)) {
      return false;
    }
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Cast) {
        if (inst.operands.size() != 1 || inst.result == SsaNoValue) {
          return false;
        }
        continue;
      }
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }
      if (!isNativeArm64SimdSupportedOpcode(inst.op)) {
        return false;
      }
    }
  }
  return true;
}

bool hasScalarOnlySignature(const SsaFunction &function) {
  if (isSimdSsaType(function.returnType)) {
    return false;
  }
  for (const SsaType paramType : function.parameterTypes) {
    if (isSimdSsaType(paramType)) {
      return false;
    }
  }
  return true;
}

struct SimdBinMapping {
  SimdLaneType laneType;
  SimdBinaryOp op;
  SsaType scalarType;
  SsaType vectorType;
};

std::optional<SimdBinMapping> mapScalarBinaryToSimd(IrOpcode op) {
  switch (op) {
  case IrOpcode::AddI32:
    return SimdBinMapping{SimdLaneType::I32x4, SimdBinaryOp::Add, SsaType::I32, SsaType::I32x4};
  case IrOpcode::SubI32:
    return SimdBinMapping{SimdLaneType::I32x4, SimdBinaryOp::Sub, SsaType::I32, SsaType::I32x4};
  case IrOpcode::MulI32:
    return SimdBinMapping{SimdLaneType::I32x4, SimdBinaryOp::Mul, SsaType::I32, SsaType::I32x4};
  case IrOpcode::AndI32:
    return SimdBinMapping{SimdLaneType::I32x4, SimdBinaryOp::And, SsaType::I32, SsaType::I32x4};
  case IrOpcode::OrI32:
    return SimdBinMapping{SimdLaneType::I32x4, SimdBinaryOp::Or, SsaType::I32, SsaType::I32x4};
  case IrOpcode::XorI32:
    return SimdBinMapping{SimdLaneType::I32x4, SimdBinaryOp::Xor, SsaType::I32, SsaType::I32x4};
  case IrOpcode::AddF32:
    return SimdBinMapping{SimdLaneType::F32x4, SimdBinaryOp::Add, SsaType::F32, SsaType::F32x4};
  case IrOpcode::SubF32:
    return SimdBinMapping{SimdLaneType::F32x4, SimdBinaryOp::Sub, SsaType::F32, SsaType::F32x4};
  case IrOpcode::MulF32:
    return SimdBinMapping{SimdLaneType::F32x4, SimdBinaryOp::Mul, SsaType::F32, SsaType::F32x4};
  case IrOpcode::DivF32:
    return SimdBinMapping{SimdLaneType::F32x4, SimdBinaryOp::Div, SsaType::F32, SsaType::F32x4};
  default:
    return std::nullopt;
  }
}

SsaInstruction makeOp(IrOpcode op,
                      uint64_t imm,
                      std::vector<SsaValueId> operands,
                      SsaValueId result,
                      uint32_t debugId = 0) {
  SsaInstruction inst;
  inst.kind = SsaInstructionKind::Op;
  inst.op = op;
  inst.imm = imm;
  inst.debugId = debugId;
  inst.operands = std::move(operands);
  inst.result = result;
  return inst;
}

SsaInstruction makeCast(SsaValueId operand, SsaValueId result, uint32_t debugId = 0) {
  SsaInstruction inst;
  inst.kind = SsaInstructionKind::Cast;
  inst.op = IrOpcode::PushI32;
  inst.imm = 0;
  inst.debugId = debugId;
  inst.operands = {operand};
  inst.result = result;
  return inst;
}

bool matchConstantInt(const SsaFunction &function, SsaValueId value, uint64_t &out) {
  const SsaInstruction *def = ssaDefinition(function, value, true);
  if (def == nullptr) {
    return false;
  }
  return ssaConstantSlot(*def, out);
}

SsaValueId stripCasts(const SsaFunction &function, SsaValueId value) {
  SsaValueId cur = value;
  for (size_t steps = 0; steps < 8; ++steps) {
    const SsaInstruction *def = ssaDefinition(function, cur, false);
    if (def == nullptr || def->kind != SsaInstructionKind::Cast || def->operands.size() != 1) {
      break;
    }
    cur = def->operands[0];
  }
  return cur;
}

bool isTrappingOrSideEffectingOp(IrOpcode op) {
  switch (op) {
  case IrOpcode::DivI32:
  case IrOpcode::DivI64:
  case IrOpcode::DivU64:
  case IrOpcode::Call:
  case IrOpcode::CallVoid:
  case IrOpcode::CallHost:
  case IrOpcode::CallForeign:
  case IrOpcode::CallIndirect:
  case IrOpcode::CallIndirectVoid:
  case IrOpcode::PrintI32:
  case IrOpcode::PrintI64:
  case IrOpcode::PrintU64:
  case IrOpcode::PrintString:
  case IrOpcode::PrintStringDynamic:
  case IrOpcode::PrintArgv:
  case IrOpcode::PrintArgvUnsafe:
  case IrOpcode::FileOpenRead:
  case IrOpcode::FileOpenWrite:
  case IrOpcode::FileOpenAppend:
  case IrOpcode::FileOpenReadDynamic:
  case IrOpcode::FileOpenWriteDynamic:
  case IrOpcode::FileOpenAppendDynamic:
  case IrOpcode::FileReadByte:
  case IrOpcode::FileClose:
  case IrOpcode::FileFlush:
  case IrOpcode::FileWriteString:
  case IrOpcode::FileWriteNewline:
  case IrOpcode::FileWriteI32:
  case IrOpcode::FileWriteI64:
  case IrOpcode::FileWriteU64:
  case IrOpcode::FileWriteStringDynamic:
  case IrOpcode::FileWriteByte:
  case IrOpcode::Trap:
  case IrOpcode::AtomicLoad:
  case IrOpcode::AtomicStore:
  case IrOpcode::AtomicAdd:
  case IrOpcode::AtomicExchange:
  case IrOpcode::AtomicCompareExchange:
  case IrOpcode::MutexLock:
  case IrOpcode::MutexUnlock:
  case IrOpcode::ConditionWait:
  case IrOpcode::ConditionNotify:
  case IrOpcode::TaskSpawn:
  case IrOpcode::TaskWait:
  case IrOpcode::HeapAlloc:
  case IrOpcode::HeapAllocBytes:
  case IrOpcode::HeapFree:
  case IrOpcode::HeapRealloc:
    return true;
  default:
    return false;
  }
}

bool isMemoryStoreOp(IrOpcode op) {
  switch (op) {
  case IrOpcode::StoreIndirect:
  case IrOpcode::StoreWidth:
  case IrOpcode::StoreU8:
  case IrOpcode::StoreLocal:
  case IrOpcode::SimdStore:
    return true;
  default:
    return false;
  }
}

SsaValueId buildVec4(SsaEditor &editor,
                     SsaBlockId blockId,
                     size_t insertIndex,
                     SimdLaneType laneType,
                     SsaType vecType,
                     const SsaValueId lanes[4],
                     uint32_t debugId) {
  const uint64_t splatImm = packSimdLaneTypeImm(laneType);
  SsaValueId vec = editor.newValue(vecType);
  editor.insertBefore(
      blockId, insertIndex, makeOp(IrOpcode::SimdSplat, splatImm, {lanes[0]}, vec, debugId));
  for (uint8_t lane = 1; lane < 4; ++lane) {
    if (lanes[lane] == lanes[0]) {
      continue;
    }
    uint64_t laneImm = 0;
    packSimdLaneImm(laneType, lane, laneImm);
    SsaValueId next = editor.newValue(vecType);
    editor.insertBefore(blockId,
                        insertIndex,
                        makeOp(IrOpcode::SimdReplaceLane, laneImm, {vec, lanes[lane]}, next, debugId));
    vec = next;
  }
  return vec;
}

// Pattern A: Pack 4 isomorphic, independent scalar binary ops in a straight-line basic block
// into SimdSplat/SimdReplaceLane + SimdBinary + SimdExtractLane.
bool runSlpOnBlock(SsaEditor &editor,
                   SsaBlockId blockId,
                   const std::unordered_set<size_t> &skipIndices) {
  const SsaFunction &fn = editor.function();
  const SsaBlock &block = fn.blocks[blockId];
  bool changed = false;

  std::vector<uint8_t> packed(block.instructions.size(), 0);
  for (size_t i = 0; i < block.instructions.size(); ++i) {
    if (packed[i] || editor.erased(blockId, i) || skipIndices.count(i) != 0) {
      continue;
    }
    const SsaInstruction &first = block.instructions[i];
    if (first.kind != SsaInstructionKind::Op || first.operands.size() != 2 ||
        first.result == SsaNoValue) {
      continue;
    }
    const auto mapping = mapScalarBinaryToSimd(first.op);
    if (!mapping.has_value()) {
      continue;
    }
    if (fn.values[first.result].type != mapping->scalarType) {
      continue;
    }

    size_t group[4] = {i, 0, 0, 0};
    SsaValueId results[4] = {first.result, SsaNoValue, SsaNoValue, SsaNoValue};
    size_t count = 1;
    std::unordered_set<SsaValueId> groupResults = {first.result};

    for (size_t j = i + 1; j < block.instructions.size() && count < 4; ++j) {
      if (packed[j] || editor.erased(blockId, j) || skipIndices.count(j) != 0) {
        continue;
      }
      const SsaInstruction &cand = block.instructions[j];
      if (cand.kind != SsaInstructionKind::Op) {
        continue;
      }
      // Do not reorder across intervening traps, calls, I/O, or memory stores.
      if (isTrappingOrSideEffectingOp(cand.op) || isMemoryStoreOp(cand.op)) {
        break;
      }
      // Do not pack past any instruction that consumes an earlier result of this group.
      bool consumesGroup = false;
      for (const SsaValueId opnd : cand.operands) {
        if (groupResults.count(opnd) != 0) {
          consumesGroup = true;
          break;
        }
      }
      if (consumesGroup) {
        break;
      }
      if (cand.op != first.op || cand.operands.size() != 2 || cand.result == SsaNoValue ||
          fn.values[cand.result].type != mapping->scalarType) {
        continue;
      }
      group[count] = j;
      results[count] = cand.result;
      groupResults.insert(cand.result);
      ++count;
    }

    if (count != 4) {
      continue;
    }

    // Ensure all 8 operands are defined before group[3] (guaranteed since operands already
    // dominate their uses, and none of the group results appear as operands).
    SsaValueId lhs[4];
    SsaValueId rhs[4];
    for (size_t k = 0; k < 4; ++k) {
      const SsaInstruction &inst = block.instructions[group[k]];
      lhs[k] = inst.operands[0];
      rhs[k] = inst.operands[1];
    }

    const size_t insertAt = group[3];
    const uint32_t debugId = first.debugId;
    const SsaValueId lhsVec =
        buildVec4(editor, blockId, insertAt, mapping->laneType, mapping->vectorType, lhs, debugId);
    const SsaValueId rhsVec =
        buildVec4(editor, blockId, insertAt, mapping->laneType, mapping->vectorType, rhs, debugId);

    uint64_t binImm = 0;
    packSimdOpImm(mapping->laneType, mapping->op, binImm);
    const SsaValueId resVec = editor.newValue(mapping->vectorType);
    editor.insertBefore(blockId,
                        insertAt,
                        makeOp(IrOpcode::SimdBinary, binImm, {lhsVec, rhsVec}, resVec, debugId));

    for (uint8_t lane = 0; lane < 4; ++lane) {
      uint64_t laneImm = 0;
      packSimdLaneImm(mapping->laneType, lane, laneImm);
      const SsaValueId extracted = editor.newValue(mapping->scalarType);
      editor.insertBefore(blockId,
                          insertAt,
                          makeOp(IrOpcode::SimdExtractLane, laneImm, {resVec}, extracted, debugId));
      editor.replace(results[lane], extracted);
      editor.erase(blockId, group[lane]);
      packed[group[lane]] = 1;
    }
    editor.markChanged();
    changed = true;
  }
  return changed;
}

bool matchWordWidth(uint64_t imm, SimdLaneType &laneType) {
  const auto kind = static_cast<IrForeignValueKind>(imm);
  if (kind == IrForeignValueKind::F32) {
    laneType = SimdLaneType::F32x4;
    return true;
  }
  if (kind == IrForeignValueKind::I32) {
    laneType = SimdLaneType::I32x4;
    return true;
  }
  return false;
}

// Match addr = base + iv * 4 (with optional Casts).
bool matchIndexedAddress(const SsaFunction &function,
                         SsaValueId ptrVal,
                         SsaValueId iv,
                         SsaValueId &baseOut) {
  const SsaValueId stripped = stripCasts(function, ptrVal);
  const SsaInstruction *add = ssaDefinition(function, stripped, false);
  if (add == nullptr || add->kind != SsaInstructionKind::Op ||
      (add->op != IrOpcode::AddI64 && add->op != IrOpcode::AddI32) || add->operands.size() != 2) {
    return false;
  }
  for (size_t side = 0; side < 2; ++side) {
    const SsaValueId offCand = stripCasts(function, add->operands[side]);
    const SsaInstruction *offInst = ssaDefinition(function, offCand, false);
    if (offInst == nullptr || offInst->kind != SsaInstructionKind::Op ||
        offInst->operands.size() != 2) {
      continue;
    }
    bool stride4 = false;
    if (offInst->op == IrOpcode::MulI64 || offInst->op == IrOpcode::MulI32) {
      uint64_t c0 = 0, c1 = 0;
      const SsaValueId lhs = stripCasts(function, offInst->operands[0]);
      const SsaValueId rhs = stripCasts(function, offInst->operands[1]);
      if (lhs == iv && matchConstantInt(function, rhs, c1) && c1 == 4) {
        stride4 = true;
      } else if (rhs == iv && matchConstantInt(function, lhs, c0) && c0 == 4) {
        stride4 = true;
      }
    } else if (offInst->op == IrOpcode::ShlI64 || offInst->op == IrOpcode::ShlI32) {
      uint64_t sh = 0;
      const SsaValueId lhs = stripCasts(function, offInst->operands[0]);
      if (lhs == iv && matchConstantInt(function, offInst->operands[1], sh) && sh == 2) {
        stride4 = true;
      }
    }
    if (stride4) {
      baseOut = stripCasts(function, add->operands[1 - side]);
      return true;
    }
  }
  return false;
}

bool isHeapAllocBase(const SsaFunction &function, SsaValueId base) {
  const SsaInstruction *def = ssaDefinition(function, stripCasts(function, base), false);
  return def != nullptr && def->kind == SsaInstructionKind::Op &&
         def->op == IrOpcode::HeapAllocBytes;
}

bool isDefinedOutsideBlocks(const SsaFunction &function,
                            SsaValueId value,
                            SsaBlockId header,
                            SsaBlockId body) {
  if (value == SsaNoValue || value >= function.values.size()) {
    return false;
  }
  const SsaBlockId defBlock = function.values[value].block;
  return defBlock != header && defBlock != body;
}

struct LoopCandidate {
  SsaBlockId preBlock = SsaNoBlock;
  SsaBlockId headerBlock = SsaNoBlock;
  SsaBlockId bodyBlock = SsaNoBlock;
  SsaBlockId exitBlock = SsaNoBlock;
  SsaValueId ivParam = SsaNoValue;
  SsaValueId lenValue = SsaNoValue;
  SsaValueId baseDst = SsaNoValue;
  SsaValueId baseA = SsaNoValue;
  SsaValueId baseB = SsaNoValue; // SsaNoValue if scalar RHS
  SsaValueId scalarRhs = SsaNoValue;
  bool preViaFalse = false;
  SimdBinMapping mapping{};
  bool isI32Iv = false;
};

bool tryFindLoopCandidate(const SsaFunction &function,
                          SsaBlockId headerId,
                          LoopCandidate &out) {
  const SsaBlock &header = function.blocks[headerId];
  // Require exactly one loop-carried block parameter (the induction variable). No reductions!
  if (header.params.size() != 1) {
    return false;
  }
  const SsaValueId iv = header.params[0];
  const SsaType ivType = function.values[iv].type;
  if (ivType != SsaType::I64 && ivType != SsaType::I32) {
    return false;
  }
  if (header.terminator.kind != SsaTerminatorKind::CondBr || header.instructions.empty()) {
    return false;
  }
  const SsaInstruction &cmp = header.instructions.back();
  if (cmp.kind != SsaInstructionKind::Op || cmp.result != header.terminator.value ||
      cmp.operands.size() != 2) {
    return false;
  }
  const bool validCmp = (ivType == SsaType::I64 &&
                         (cmp.op == IrOpcode::CmpLtI64 || cmp.op == IrOpcode::CmpLtU64)) ||
                        (ivType == SsaType::I32 && cmp.op == IrOpcode::CmpLtI32);
  if (!validCmp || stripCasts(function, cmp.operands[0]) != iv) {
    return false;
  }
  const SsaValueId len = cmp.operands[1];
  const SsaBlockId bodyId = header.terminator.onTrue.block;
  const SsaBlockId exitId = header.terminator.onFalse.block;
  if (bodyId == headerId || bodyId == exitId || exitId == headerId ||
      !header.terminator.onTrue.args.empty() || !header.terminator.onFalse.args.empty()) {
    return false;
  }
  const SsaBlock &body = function.blocks[bodyId];
  if (!body.params.empty() || body.terminator.kind != SsaTerminatorKind::Br ||
      body.terminator.onTrue.block != headerId || body.terminator.onTrue.args.size() != 1) {
    return false;
  }
  // Find the unique preheader outside {headerId, bodyId}.
  SsaBlockId preId = SsaNoBlock;
  bool preViaFalse = false;
  for (SsaBlockId b = 0; b < function.blocks.size(); ++b) {
    if (b == bodyId) {
      continue;
    }
    const SsaTerminator &t = function.blocks[b].terminator;
    if (t.kind == SsaTerminatorKind::Br && t.onTrue.block == headerId) {
      if (preId != SsaNoBlock || t.onTrue.args.size() != 1) {
        return false;
      }
      preId = b;
      preViaFalse = false;
    } else if (t.kind == SsaTerminatorKind::CondBr) {
      const bool hitTrue = t.onTrue.block == headerId;
      const bool hitFalse = t.onFalse.block == headerId;
      if (hitTrue && hitFalse) {
        return false;
      }
      if (hitTrue || hitFalse) {
        if (preId != SsaNoBlock) {
          return false;
        }
        const auto &edge = hitTrue ? t.onTrue : t.onFalse;
        if (edge.args.size() != 1) {
          return false;
        }
        preId = b;
        preViaFalse = hitFalse;
      }
    }
  }
  if (preId == SsaNoBlock || !isDefinedOutsideBlocks(function, len, headerId, bodyId)) {
    return false;
  }
  // Header must have only the comparison (no side effects).
  if (header.instructions.size() != 1) {
    return false;
  }
  // Check iv starts at 0 in the preheader (ensures 16-byte aligned vector iterations).
  const auto &preEdge = preViaFalse ? function.blocks[preId].terminator.onFalse
                                    : function.blocks[preId].terminator.onTrue;
  uint64_t initVal = 1;
  if (!matchConstantInt(function, preEdge.args[0], initVal) || initVal != 0) {
    return false;
  }
  // Check step is iv + 1.
  const SsaInstruction *step = ssaDefinition(function, body.terminator.onTrue.args[0], true);
  if (step == nullptr || step->kind != SsaInstructionKind::Op ||
      (step->op != IrOpcode::AddI64 && step->op != IrOpcode::AddI32) || step->operands.size() != 2) {
    return false;
  }
  uint64_t stepConst = 0;
  const bool stepOk =
      (stripCasts(function, step->operands[0]) == iv &&
       matchConstantInt(function, step->operands[1], stepConst) && stepConst == 1) ||
      (stripCasts(function, step->operands[1]) == iv &&
       matchConstantInt(function, step->operands[0], stepConst) && stepConst == 1);
  if (!stepOk) {
    return false;
  }

  // Scan body: reject trapping/side-effecting ops, find exactly 1 StoreWidth and 1-2 LoadWidth.
  std::vector<const SsaInstruction *> loads;
  std::vector<const SsaInstruction *> stores;
  for (const SsaInstruction &inst : body.instructions) {
    if (inst.kind != SsaInstructionKind::Op) {
      continue;
    }
    if (isTrappingOrSideEffectingOp(inst.op)) {
      return false;
    }
    if (inst.op == IrOpcode::LoadWidth) {
      loads.push_back(&inst);
    } else if (inst.op == IrOpcode::StoreWidth) {
      stores.push_back(&inst);
    } else if (isMemoryStoreOp(inst.op) || inst.op == IrOpcode::LoadIndirect ||
               inst.op == IrOpcode::LoadU8) {
      return false;
    }
  }
  if (stores.size() != 1 || loads.empty() || loads.size() > 2) {
    return false;
  }

  const SsaInstruction &store = *stores[0];
  SimdLaneType storeLane{};
  if (store.operands.size() != 2 || !matchWordWidth(store.imm, storeLane)) {
    return false;
  }
  SsaValueId baseDst = SsaNoValue;
  if (!matchIndexedAddress(function, store.operands[0], iv, baseDst)) {
    return false;
  }
  if (!isHeapAllocBase(function, baseDst) ||
      !isDefinedOutsideBlocks(function, baseDst, headerId, bodyId)) {
    return false;
  }

  const SsaInstruction *arith = ssaDefinition(function, store.operands[1], true);
  if (arith == nullptr || arith->kind != SsaInstructionKind::Op || arith->operands.size() != 2) {
    return false;
  }
  const auto mapping = mapScalarBinaryToSimd(arith->op);
  if (!mapping.has_value() || mapping->laneType != storeLane) {
    return false;
  }

  const SsaInstruction *loadA = ssaDefinition(function, arith->operands[0], true);
  SimdLaneType loadALane{};
  if (loadA == nullptr || loadA->kind != SsaInstructionKind::Op ||
      loadA->op != IrOpcode::LoadWidth || loadA->operands.size() != 1 ||
      !matchWordWidth(loadA->imm, loadALane) || loadALane != storeLane) {
    return false;
  }
  SsaValueId baseA = SsaNoValue;
  if (!matchIndexedAddress(function, loadA->operands[0], iv, baseA) ||
      !isDefinedOutsideBlocks(function, baseA, headerId, bodyId)) {
    return false;
  }
  // Aliasing proof: baseA must be a distinct HeapAllocBytes or identical to baseDst (in-place).
  if (!isHeapAllocBase(function, baseA) && baseA != baseDst) {
    return false;
  }

  SsaValueId baseB = SsaNoValue;
  SsaValueId scalarRhs = SsaNoValue;
  const SsaInstruction *loadB = ssaDefinition(function, arith->operands[1], true);
  if (loadB != nullptr && loadB->kind == SsaInstructionKind::Op &&
      loadB->op == IrOpcode::LoadWidth && loadB->operands.size() == 1) {
    SimdLaneType loadBLane{};
    if (!matchWordWidth(loadB->imm, loadBLane) || loadBLane != storeLane) {
      return false;
    }
    if (!matchIndexedAddress(function, loadB->operands[0], iv, baseB) ||
        !isDefinedOutsideBlocks(function, baseB, headerId, bodyId)) {
      return false;
    }
    if (!isHeapAllocBase(function, baseB) && baseB != baseDst) {
      return false;
    }
  } else if (isDefinedOutsideBlocks(function, arith->operands[1], headerId, bodyId) &&
             function.values[arith->operands[1]].type == mapping->scalarType) {
    scalarRhs = arith->operands[1];
  } else {
    return false;
  }

  out.preBlock = preId;
  out.headerBlock = headerId;
  out.bodyBlock = bodyId;
  out.exitBlock = exitId;
  out.ivParam = iv;
  out.lenValue = len;
  out.baseDst = baseDst;
  out.baseA = baseA;
  out.baseB = baseB;
  out.scalarRhs = scalarRhs;
  out.preViaFalse = preViaFalse;
  out.mapping = *mapping;
  out.isI32Iv = (ivType == SsaType::I32);
  return true;
}

void emitVectorizedLoop(SsaFunction &fn, const LoopCandidate &c) {
  const SsaType ivType = c.isI32Iv ? SsaType::I32 : SsaType::I64;
  const IrOpcode pushOp = c.isI32Iv ? IrOpcode::PushI32 : IrOpcode::PushI64;
  const IrOpcode andOp = c.isI32Iv ? IrOpcode::AndI32 : IrOpcode::AndI64;
  const IrOpcode cmpOp = c.isI32Iv ? IrOpcode::CmpLtI32 : IrOpcode::CmpLtI64;
  const IrOpcode addOp = c.isI32Iv ? IrOpcode::AddI32 : IrOpcode::AddI64;
  const uint64_t maskVec = c.isI32Iv ? uint64_t{0xFFFFFFFCu} : ~uint64_t{3};

  const SsaBlockId vecHeaderId = static_cast<SsaBlockId>(fn.blocks.size());
  fn.blocks.emplace_back();
  const SsaBlockId vecBodyId = static_cast<SsaBlockId>(fn.blocks.size());
  fn.blocks.emplace_back();

  auto &pre = fn.blocks[c.preBlock];
  auto &vecHeader = fn.blocks[vecHeaderId];
  auto &vecBody = fn.blocks[vecBodyId];

  // Compute vecEnd = len & ~3 in the preheader.
  const SsaValueId maskVal = fn.addValue(ivType, false, 0, 0);
  pre.instructions.push_back(makeOp(pushOp, maskVec, {}, maskVal));
  const SsaValueId vecEndVal = fn.addValue(ivType, false, 0, 0);
  pre.instructions.push_back(makeOp(andOp, 0, {c.lenValue, maskVal}, vecEndVal));

  // Redirect preheader branch to vecHeader(0).
  auto &preEdge = c.preViaFalse ? pre.terminator.onFalse : pre.terminator.onTrue;
  const SsaValueId initArg = preEdge.args[0];
  preEdge.block = vecHeaderId;
  preEdge.args = {initArg};

  // vecHeader(iv): cond = iv < vecEnd; cond_br cond, vecBody, scalarHeader(iv)
  const SsaValueId vIv = fn.addValue(ivType, true, vecHeaderId, 0);
  vecHeader.params.push_back(vIv);
  const SsaValueId vCond = fn.addValue(SsaType::Bool, false, 0, 0);
  vecHeader.instructions.push_back(makeOp(cmpOp, 0, {vIv, vecEndVal}, vCond));
  vecHeader.terminator.kind = SsaTerminatorKind::CondBr;
  vecHeader.terminator.value = vCond;
  vecHeader.terminator.onTrue = {vecBodyId, {}};
  vecHeader.terminator.onFalse = {c.headerBlock, {vIv}};

  // Helper to emit basePtr + (vIv * 4) as Ptr.
  const auto emitVecAddr = [&](SsaValueId basePtr, SsaValueId byteOff) -> SsaValueId {
    const SsaValueId baseI64 = fn.addValue(SsaType::I64, false, 0, 0);
    vecBody.instructions.push_back(makeCast(basePtr, baseI64));
    const SsaValueId sumI64 = fn.addValue(SsaType::I64, false, 0, 0);
    vecBody.instructions.push_back(makeOp(IrOpcode::AddI64, 0, {baseI64, byteOff}, sumI64));
    const SsaValueId outPtr = fn.addValue(SsaType::Ptr, false, 0, 0);
    vecBody.instructions.push_back(makeCast(sumI64, outPtr));
    return outPtr;
  };

  // byteOff = (i64)vIv * 4
  SsaValueId ivI64 = vIv;
  if (c.isI32Iv) {
    ivI64 = fn.addValue(SsaType::I64, false, 0, 0);
    vecBody.instructions.push_back(makeCast(vIv, ivI64));
  }
  const SsaValueId fourI64 = fn.addValue(SsaType::I64, false, 0, 0);
  vecBody.instructions.push_back(makeOp(IrOpcode::PushI64, 4, {}, fourI64));
  const SsaValueId byteOff = fn.addValue(SsaType::I64, false, 0, 0);
  vecBody.instructions.push_back(makeOp(IrOpcode::MulI64, 0, {ivI64, fourI64}, byteOff));

  // HeapAllocBytes guarantees 8-byte alignment (alignExp = 3), not 16-byte.
  constexpr uint8_t HeapAllocAlignExp = 3;
  uint64_t memImm = 0;
  packSimdMemoryImm(c.mapping.laneType, HeapAllocAlignExp, memImm);
  const SsaValueId ptrA = emitVecAddr(c.baseA, byteOff);
  const SsaValueId vecA = fn.addValue(c.mapping.vectorType, false, 0, 0);
  vecBody.instructions.push_back(makeOp(IrOpcode::SimdLoad, memImm, {ptrA}, vecA));

  SsaValueId vecB = SsaNoValue;
  if (c.baseB != SsaNoValue) {
    const SsaValueId ptrB = emitVecAddr(c.baseB, byteOff);
    vecB = fn.addValue(c.mapping.vectorType, false, 0, 0);
    vecBody.instructions.push_back(makeOp(IrOpcode::SimdLoad, memImm, {ptrB}, vecB));
  } else {
    const uint64_t splatImm = packSimdLaneTypeImm(c.mapping.laneType);
    vecB = fn.addValue(c.mapping.vectorType, false, 0, 0);
    vecBody.instructions.push_back(makeOp(IrOpcode::SimdSplat, splatImm, {c.scalarRhs}, vecB));
  }

  uint64_t binImm = 0;
  packSimdOpImm(c.mapping.laneType, c.mapping.op, binImm);
  const SsaValueId vecRes = fn.addValue(c.mapping.vectorType, false, 0, 0);
  vecBody.instructions.push_back(makeOp(IrOpcode::SimdBinary, binImm, {vecA, vecB}, vecRes));

  const SsaValueId ptrDst =
      (c.baseDst == c.baseA) ? ptrA : emitVecAddr(c.baseDst, byteOff);
  vecBody.instructions.push_back(makeOp(IrOpcode::SimdStore, memImm, {ptrDst, vecRes}, SsaNoValue));

  const SsaValueId fourStep = fn.addValue(ivType, false, 0, 0);
  vecBody.instructions.push_back(makeOp(pushOp, 4, {}, fourStep));
  const SsaValueId ivNext = fn.addValue(ivType, false, 0, 0);
  vecBody.instructions.push_back(makeOp(addOp, 0, {vIv, fourStep}, ivNext));

  vecBody.terminator.kind = SsaTerminatorKind::Br;
  vecBody.terminator.onTrue = {vecHeaderId, {ivNext}};
}

} // namespace

bool runSimdVectorizeSsa(SsaFunction &function,
                         const SsaModule &,
                         const IrPassContext &context,
                         bool &changed,
                         std::string &error) {
  changed = false;
  if (!hasScalarOnlySignature(function)) {
    return true;
  }

  // Pattern B: unit-stride 4-element inner-loop vectorization with scalar epilogue.
  // Supported on Native via NativeEmitterArm64SimdTemplate mixed-function lowering.
  {
    const size_t originalBlockCount = function.blocks.size();
    for (SsaBlockId b = 0; b < originalBlockCount; ++b) {
      LoopCandidate candidate;
      if (tryFindLoopCandidate(function, b, candidate)) {
        emitVectorizedLoop(function, candidate);
        changed = true;
        SsaEditor editor(function);
        editor.markChanged();
        return editor.apply(error);
      }
    }
  }

  // Pattern A: 4-lane straight-line SLP.
  // On Native, run on a tentative copy and commit only if every remaining instruction and
  // terminator is supported by NativeEmitterArm64Simd.
  SsaFunction tentative =
      context.target == IrValidationTarget::Native ? function : SsaFunction{};
  SsaFunction &targetFn =
      context.target == IrValidationTarget::Native ? tentative : function;
  SsaEditor editor(targetFn);
  std::unordered_set<size_t> emptySkip;
  bool localChanged = false;
  for (SsaBlockId b = 0; b < targetFn.blocks.size(); ++b) {
    if (runSlpOnBlock(editor, b, emptySkip)) {
      localChanged = true;
    }
  }
  if (!localChanged) {
    return true;
  }
  if (!editor.apply(error)) {
    return false;
  }
  if (context.target == IrValidationTarget::Native) {
    if (!isNativeArm64SimdSupportedFunction(targetFn)) {
      return true;
    }
    function = std::move(targetFn);
  }
  changed = true;
  return true;
}

} // namespace primec::ir_opt
