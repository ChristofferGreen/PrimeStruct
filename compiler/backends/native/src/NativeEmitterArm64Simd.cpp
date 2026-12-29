#include "NativeEmitterArm64Simd.h"

#include "NativeEmitterInternals.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/IrSimdSemantics.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace primec::native_emitter {

namespace {

constexpr uint32_t MaxTrackedAllocs = 32;

bool isSimdSsaType(SsaType type) {
  return type == SsaType::F32x4 || type == SsaType::I32x4 || type == SsaType::I16x8 ||
         type == SsaType::U8x16;
}

uint32_t neonSizeCode(SimdLaneType laneType) {
  switch (laneType) {
  case SimdLaneType::U8x16:
    return 0;
  case SimdLaneType::I16x8:
    return 1;
  case SimdLaneType::I32x4:
  case SimdLaneType::F32x4:
    return 2;
  }
  return 2;
}

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))

class Arm64SimdAsm {
public:
  explicit Arm64SimdAsm(Arm64Emitter &emitter) : em_(emitter) {
  }

  size_t pos() const {
    return em_.currentWordIndex();
  }
  void word(uint32_t w) {
    em_.emitWordPublic(w);
  }
  void patch(size_t idx, uint32_t w) {
    em_.patchWordPublic(idx, w);
  }

  void movImm64(uint8_t rd, uint64_t val) {
    em_.emitMovImm64Public(rd, val);
  }

  void movReg(uint8_t rd, uint8_t rm) {
    word(0xAA0003E0u | (static_cast<uint32_t>(rm) << 16) | rd);
  }

  void addImm(uint8_t rd, uint8_t rn, uint32_t imm12) {
    word(0x91000000u | ((imm12 & 0xFFFu) << 10) | (static_cast<uint32_t>(rn) << 5) | rd);
  }

  void subImm(uint8_t rd, uint8_t rn, uint32_t imm12) {
    word(0xD1000000u | ((imm12 & 0xFFFu) << 10) | (static_cast<uint32_t>(rn) << 5) | rd);
  }

  void addSubSp(bool isSub, uint64_t bytes) {
    uint64_t rem = bytes;
    while (rem > 0) {
      if (rem >= 4096) {
        const uint64_t hi = std::min<uint64_t>(rem >> 12, 0xFFFu);
        const uint32_t base = isSub ? 0xD14003FFu : 0x914003FFu;
        word(base | (static_cast<uint32_t>(hi) << 10));
        rem -= hi << 12;
      } else {
        const uint32_t base = isSub ? 0xD10003FFu : 0x910003FFu;
        word(base | (static_cast<uint32_t>(rem) << 10));
        rem = 0;
      }
    }
  }

  // Compute address of frame slot into scratch reg (always x9).
  void slotAddr(uint8_t addrReg, uint64_t offset) {
    // offset is positive bytes BELOW x29.
    movReg(addrReg, 29);
    uint64_t rem = offset;
    while (rem > 0) {
      if (rem >= 4096) {
        const uint64_t hi = std::min<uint64_t>(rem >> 12, 0xFFFu);
        word(0xD1400000u | (static_cast<uint32_t>(hi) << 10) |
             (static_cast<uint32_t>(addrReg) << 5) | addrReg);
        rem -= hi << 12;
      } else {
        subImm(addrReg, addrReg, static_cast<uint32_t>(rem));
        rem = 0;
      }
    }
  }

  void loadScalar(uint8_t rt, uint64_t slotOffset) {
    slotAddr(15, slotOffset);
    word(0xF9400000u | (15u << 5) | rt); // LDR xRt, [x15]
  }

  void storeScalar(uint8_t rt, uint64_t slotOffset) {
    slotAddr(15, slotOffset);
    word(0xF9000000u | (15u << 5) | rt); // STR xRt, [x15]
  }

  void loadVec(uint8_t vt, uint64_t slotOffset) {
    slotAddr(15, slotOffset);
    word(0x3DC00000u | (15u << 5) | vt); // LDR qVt, [x15]
  }

  void storeVec(uint8_t vt, uint64_t slotOffset) {
    slotAddr(15, slotOffset);
    word(0x3D800000u | (15u << 5) | vt); // STR qVt, [x15]
  }

  void loadVecReg(uint8_t vt, uint8_t rn) {
    word(0x3DC00000u | (static_cast<uint32_t>(rn) << 5) | vt);
  }

  void storeVecReg(uint8_t vt, uint8_t rn) {
    word(0x3D800000u | (static_cast<uint32_t>(rn) << 5) | vt);
  }

  size_t emitB() {
    const size_t at = pos();
    word(0x14000000u);
    return at;
  }

  void patchB(size_t at, size_t target) {
    const int32_t delta = static_cast<int32_t>(target) - static_cast<int32_t>(at);
    patch(at, 0x14000000u | (static_cast<uint32_t>(delta) & 0x03FFFFFFu));
  }

  size_t emitBCond(uint8_t cond) {
    const size_t at = pos();
    word(0x54000000u | cond);
    return at;
  }

  void patchBCond(size_t at, size_t target, uint8_t cond) {
    const int32_t delta = static_cast<int32_t>(target) - static_cast<int32_t>(at);
    patch(at, 0x54000000u | ((static_cast<uint32_t>(delta) & 0x7FFFFu) << 5) | cond);
  }

  size_t emitCbz(uint8_t rt) {
    const size_t at = pos();
    word(0xB4000000u | rt);
    return at;
  }

  void patchCbz(size_t at, size_t target, uint8_t rt) {
    const int32_t delta = static_cast<int32_t>(target) - static_cast<int32_t>(at);
    patch(at, 0xB4000000u | ((static_cast<uint32_t>(delta) & 0x7FFFFu) << 5) | rt);
  }

  // Condition codes
  static constexpr uint8_t CondEq = 0x0;
  static constexpr uint8_t CondNe = 0x1;
  static constexpr uint8_t CondHs = 0x2;
  static constexpr uint8_t CondLo = 0x3;
  static constexpr uint8_t CondHi = 0x8;

  // NEON helpers
  void dupVec(SimdLaneType laneType, uint8_t vd, uint8_t wn) {
    const uint32_t imm5 = laneType == SimdLaneType::U8x16   ? 0x01u
                          : laneType == SimdLaneType::I16x8 ? 0x02u
                                                            : 0x04u;
    word(0x4E000C00u | (imm5 << 16) | (static_cast<uint32_t>(wn) << 5) | vd);
  }

  void dupImm32(uint8_t vd, uint32_t val, uint8_t scratchGpr = 12) {
    movImm64(scratchGpr, val);
    dupVec(SimdLaneType::I32x4, vd, scratchGpr);
  }

  void not16b(uint8_t vd, uint8_t vn) {
    word(0x6E205800u | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  void and16b(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x4E201C00u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  void bic16b(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x4E601C00u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  void orr16b(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x4EA01C00u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  void eor16b(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x6E201C00u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  // BSL vd, vn, vm: vd = (vn & vd) | (vm & ~vd)
  void bsl16b(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x6E601C00u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  void tbl16b(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x4E000000u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }

  void fcmeq4s(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x4E20E400u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  void fcmgt4s(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x6EA0E400u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  void fcmge4s(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x6E20E400u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }

  // Canonicalize NaN lanes in vd to 0x7FC00000u using v4, v5 as scratch.
  void canonicalizeF32x4(uint8_t vd) {
    fcmeq4s(4, vd, vd);            // v4 = (vd == vd) ? all1 : 0
    dupImm32(5, SimdCanonicalF32NaNBits);
    bsl16b(4, vd, 5);              // v4 = v4 ? vd : canonNaN
    orr16b(vd, 4, 4);              // mov vd, v4
  }

  void emitExitWithCode(uint32_t code) {
    movImm64(0, code);
    movImm64(16, 0x2000001ull); // macOS ARM64 SYS_exit
    word(0xD4001001u);          // SVC #0x80
  }

  void emitHeapAllocCall() {
    em_.recordHeapAllocCallPublic(pos());
    word(0x94000000u); // BL placeholder
  }

  void emitHeapFreeCall() {
    em_.recordHeapFreeCallPublic(pos());
    word(0x94000000u); // BL placeholder
  }

private:
  Arm64Emitter &em_;
};

#endif // defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))

} // namespace

bool arm64FunctionUsesSimd(const SsaFunction &function) {
  if (isSimdSsaType(function.returnType)) {
    return true;
  }
  for (const SsaType pt : function.parameterTypes) {
    if (isSimdSsaType(pt)) {
      return true;
    }
  }
  for (const SsaValue &v : function.values) {
    if (isSimdSsaType(v.type)) {
      return true;
    }
  }
  for (const SsaBlock &b : function.blocks) {
    for (const SsaInstruction &inst : b.instructions) {
      if (inst.kind == SsaInstructionKind::Op && isSimdOpcode(inst.op)) {
        return true;
      }
    }
  }
  return false;
}

bool validateArm64SimdAbi(const SsaModule &ssa, std::string &error) {
  for (const SsaFunction &fn : ssa.functions) {
    if (isSimdSsaType(fn.returnType)) {
      error = "native arm64 backend does not support SIMD return types in " + fn.name;
      return false;
    }
    for (const SsaType pt : fn.parameterTypes) {
      if (isSimdSsaType(pt)) {
        error = "native arm64 backend does not support SIMD parameters in " + fn.name;
        return false;
      }
    }
  }
  return true;
}

bool emitArm64SimdFunction(Arm64Emitter &emitter,
                           const SsaFunction &fn,
                           bool isEntryFunction,
                           std::string &error) {
#if !(defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__)))
  (void)emitter;
  (void)fn;
  (void)isEntryFunction;
  error = "native arm64 SIMD emitter requires macOS ARM64";
  return false;
#else
  if (isSimdSsaType(fn.returnType)) {
    error = "native arm64 backend does not support SIMD return types in " + fn.name;
    return false;
  }
  for (const SsaType pt : fn.parameterTypes) {
    if (isSimdSsaType(pt)) {
      error = "native arm64 backend does not support SIMD parameters in " + fn.name;
      return false;
    }
  }

  Arm64SimdAsm a(emitter);

  // Frame layout (all offsets below x29, 16-byte aligned):
  //   - Each SSA value v gets a 16-byte slot at offset (v + 1) * 16.
  //   - Allocation tracker table: MaxTrackedAllocs * 16 bytes (base, size)
  //   - allocCount slot: 16 bytes
  const uint64_t valSlotsBytes = static_cast<uint64_t>(fn.values.size() + 1) * 16;
  const uint64_t allocTableOffset = valSlotsBytes + MaxTrackedAllocs * 16;
  const uint64_t allocCountOffset = allocTableOffset + 16;
  const uint64_t frameSize = (allocCountOffset + 15) & ~uint64_t{15};

  const auto valOffset = [](SsaValueId v) -> uint64_t {
    return static_cast<uint64_t>(v + 1) * 16;
  };
  const auto valType = [&](SsaValueId v) -> SsaType {
    return v < fn.values.size() ? fn.values[v].type : SsaType::Void;
  };

  // Prologue: save x29, x30 and establish frame.
  a.word(0xA9BF7BFDu); // STP x29, x30, [sp, #-16]!
  a.word(0x910003FDu); // MOV x29, sp
  a.addSubSp(true, frameSize);

  // Zero allocCount.
  a.movImm64(0, 0);
  a.storeScalar(0, allocCountOffset);

  // Capture entry scalar parameters from x0..x7 (non-entry functions).
  if (!isEntryFunction && !fn.blocks.empty()) {
    for (size_t i = 0; i < fn.parameterTypes.size() && i < fn.blocks[0].params.size() && i < 8;
         ++i) {
      a.storeScalar(static_cast<uint8_t>(i), valOffset(fn.blocks[0].params[i]));
    }
  }

  std::vector<size_t> blockStart(fn.blocks.size(), 0);
  std::vector<std::pair<size_t, SsaBlockId>> branchFixups;
  std::vector<std::tuple<size_t, SsaBlockId, uint8_t>> cbzFixups;
  std::vector<size_t> epilogueFixups;
  std::vector<size_t> faultFixups;
  std::vector<std::pair<size_t, uint8_t>> cbzFaultFixups;

  const auto emitCheckSimdAddr = [&](uint8_t addrReg, uint8_t alignExp) {
    // 1. NullPointer
    cbzFaultFixups.emplace_back(a.emitCbz(addrReg), addrReg);
    // 2. Misaligned
    const uint64_t alignMask = (uint64_t{1} << alignExp) - 1;
    if (alignMask != 0) {
      a.movImm64(11, alignMask);
      a.word(0xEA00001Fu | (11u << 16) | (static_cast<uint32_t>(addrReg) << 5)); // TST addr, mask
      const size_t okAlign = a.emitBCond(Arm64SimdAsm::CondEq);
      faultFixups.push_back(a.emitB());
      a.patchBCond(okAlign, a.pos(), Arm64SimdAsm::CondEq);
    }
    // 3. Bounds check against tracked allocations: base <= addr && (addr-base) <= size && (size-(addr-base)) >= 16
    a.loadScalar(11, allocCountOffset); // x11 = count
    a.movImm64(12, 0);                  // x12 = idx
    const size_t loopHead = a.pos();
    a.word(0xEB00001Fu | (11u << 16) | (12u << 5)); // CMP x12, x11
    const size_t loopDone = a.emitBCond(Arm64SimdAsm::CondHs);

    // x13 = slot address = allocTableBase + x12 * 16 (growing upward from x29 - allocTableOffset)
    a.slotAddr(13, allocTableOffset);
    a.word(0x8B0C11ADu); // ADD x13, x13, x12, LSL #4
    a.word(0xF94001AEu); // LDR x14, [x13, #0] (base)
    a.word(0xF94005B0u); // LDR x16, [x13, #8] (size)
    // Skip if base == 0
    const size_t nextEmpty = a.emitCbz(14);
    // Skip if addr < base
    a.word(0xEB00001Fu | (14u << 16) | (static_cast<uint32_t>(addrReg) << 5));
    const size_t nextBelow = a.emitBCond(Arm64SimdAsm::CondLo);
    // x17 = offset = addr - base
    a.word(0xCB000011u | (14u << 16) | (static_cast<uint32_t>(addrReg) << 5));
    // Skip if offset > size
    a.word(0xEB00001Fu | (16u << 16) | (17u << 5));
    const size_t nextPast = a.emitBCond(Arm64SimdAsm::CondHi);
    // x17 = size - offset
    a.word(0xCB110211u); // SUB x17, x16, x17
    // If remaining >= 16 -> OK
    a.movImm64(14, 16);
    a.word(0xEB0E023Fu); // CMP x17, x14
    const size_t foundOk = a.emitBCond(Arm64SimdAsm::CondHs);

    const size_t nextIter = a.pos();
    a.patchCbz(nextEmpty, nextIter, 14);
    a.patchBCond(nextBelow, nextIter, Arm64SimdAsm::CondLo);
    a.patchBCond(nextPast, nextIter, Arm64SimdAsm::CondHi);
    a.addImm(12, 12, 1);
    const size_t backBr = a.emitB();
    a.patchB(backBr, loopHead);

    a.patchBCond(loopDone, a.pos(), Arm64SimdAsm::CondHs);
    faultFixups.push_back(a.emitB());
    a.patchBCond(foundOk, a.pos(), Arm64SimdAsm::CondHs);
  };

  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    blockStart[b] = a.pos();
    const SsaBlock &block = fn.blocks[b];
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Cast) {
        if (inst.operands.size() != 1 || inst.result == SsaNoValue) {
          error = "native arm64 simd: invalid Cast in " + fn.name;
          return false;
        }
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.storeScalar(0, valOffset(inst.result));
        continue;
      }
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }
      switch (inst.op) {
      case IrOpcode::PushI32:
        a.movImm64(0, static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(inst.imm))));
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::PushI64:
      case IrOpcode::PushF64:
        a.movImm64(0, inst.imm);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::PushF32:
        a.movImm64(0, inst.imm & 0xFFFFFFFFull);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::SextI32:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.word(0x93407C00u); // SXTW x0, w0
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::ZextU8:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.word(0xD3401C00u); // UXTB x0, w0
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::AddI32:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x0B010000u); // ADD w0, w0, w1
        a.word(0x93407C00u); // SXTW x0, w0
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::SubI32:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x4B010000u);
        a.word(0x93407C00u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::MulI32:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x1B017C00u);
        a.word(0x93407C00u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::AddI64:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x8B010000u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::SubI64:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0xCB010000u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::MulI64:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x9B017C00u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::AndI32:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x0A010000u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::OrI32:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x2A010000u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::XorI32:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x4A010000u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::AndI64:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x8A010000u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::OrI64:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0xAA010000u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::XorI64:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0xCA010000u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::ShlI32:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x1AC12000u);
        a.word(0x93407C00u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::ShrI32:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x1AC12800u);
        a.word(0x93407C00u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::ShlI64:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x9AC12000u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::ShrI64:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x9AC12800u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::ShrU64:
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.loadScalar(1, valOffset(inst.operands[1]));
        a.word(0x9AC12400u);
        a.storeScalar(0, valOffset(inst.result));
        break;
      case IrOpcode::HeapAllocBytes: {
        // Save requested byte size in x19 (callee-saved? No, use a stack slot via x12).
        a.loadScalar(1, valOffset(inst.operands[0]));
        a.storeScalar(1, valOffset(inst.result)); // temp save requested size
        // Convert bytes to 16-byte slots: (bytes + 15) >> 4
        a.addImm(1, 1, 15);
        a.word(0xD344FC21u); // LSR x1, x1, #4
        a.movImm64(2, HeapHeaderMagicBytes);
        a.emitHeapAllocCall();
        // Reload requested size into x1, store (x0, x1) into allocTable if count < MaxTrackedAllocs.
        a.loadScalar(1, valOffset(inst.result));
        a.loadScalar(11, allocCountOffset);
        a.movImm64(12, MaxTrackedAllocs);
        a.word(0xEB0C017Fu); // CMP x11, x12
        const size_t skipRec = a.emitBCond(Arm64SimdAsm::CondHs);
        a.slotAddr(13, allocTableOffset);
        a.word(0x8B0B11ADu); // ADD x13, x13, x11, LSL #4
        a.word(0xF90001A0u); // STR x0, [x13, #0]
        a.word(0xF90005A1u); // STR x1, [x13, #8]
        a.addImm(11, 11, 1);
        a.storeScalar(11, allocCountOffset);
        a.patchBCond(skipRec, a.pos(), Arm64SimdAsm::CondHs);
        a.storeScalar(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::HeapFree: {
        a.loadScalar(0, valOffset(inst.operands[0]));
        // Clear matching entry from allocTable.
        a.loadScalar(11, allocCountOffset);
        a.movImm64(12, 0);
        const size_t freeLoop = a.pos();
        a.word(0xEB0B019Fu); // CMP x12, x11
        const size_t freeDone = a.emitBCond(Arm64SimdAsm::CondHs);
        a.slotAddr(13, allocTableOffset);
        a.word(0x8B0C11ADu);
        a.word(0xF94001AEu); // base
        a.word(0xEB0E001Fu); // CMP x0, x14
        const size_t freeSkip = a.emitBCond(Arm64SimdAsm::CondNe);
        a.movImm64(14, 0);
        a.word(0xF90001AEu); // zero base
        a.patchBCond(freeSkip, a.pos(), Arm64SimdAsm::CondNe);
        a.addImm(12, 12, 1);
        a.patchB(a.emitB(), freeLoop);
        a.patchBCond(freeDone, a.pos(), Arm64SimdAsm::CondHs);
        a.emitHeapFreeCall();
        break;
      }
      case IrOpcode::Trap:
        faultFixups.push_back(a.emitB());
        break;
      case IrOpcode::PrintI32:
      case IrOpcode::PrintI64:
      case IrOpcode::PrintU64: {
        // Print signed decimal i64 (or unsigned u64) to stdout via macOS ARM64 SYS_write.
        a.loadScalar(0, valOffset(inst.operands[0]));
        if (inst.op == IrOpcode::PrintI32) {
          a.word(0x93407C00u); // SXTW x0, w0
        }
        const bool isUnsigned = (inst.op == IrOpcode::PrintU64);
        const bool newline = (decodePrintFlags(inst.imm) & PrintFlagNewline) != 0;
        const int fd = (decodePrintFlags(inst.imm) & PrintFlagStderr) ? 2 : 1;
        // Allocate 32-byte buffer on stack: sub sp, sp, #32
        a.addSubSp(true, 32);
        a.word(0x910083E1u); // ADD x1, sp, #32 (end ptr)
        a.movImm64(4, 0);    // x4 = neg flag
        if (newline) {
          a.subImm(1, 1, 1);
          a.movImm64(2, '\n');
          a.word(0x39000022u); // STRB w2, [x1]
        }
        if (!isUnsigned) {
          a.word(0xF100001Fu); // CMP x0, #0
          const size_t posSkip = a.emitBCond(0xA /* CondGe */);
          a.movImm64(4, 1);
          a.word(0xCB0003E0u); // NEG x0, x0
          a.patchBCond(posSkip, a.pos(), 0xA);
        }
        a.movImm64(3, 10);
        const size_t digLoop = a.pos();
        a.word(0x9AC30802u); // UDIV x2, x0, x3
        a.word(0x9B038045u); // MSUB x5, x2, x3, x0 (rem = x0 - x2*10)
        a.addImm(5, 5, '0');
        a.subImm(1, 1, 1);
        a.word(0x39000025u); // STRB w5, [x1]
        a.movReg(0, 2);
        const size_t digDone = a.emitCbz(0);
        a.patchB(a.emitB(), digLoop);
        a.patchCbz(digDone, a.pos(), 0);
        if (!isUnsigned) {
          const size_t noMinus = a.emitCbz(4);
          a.subImm(1, 1, 1);
          a.movImm64(2, '-');
          a.word(0x39000022u); // STRB w2, [x1]
          a.patchCbz(noMinus, a.pos(), 4);
        }
        // len = (sp + 32) - x1
        a.word(0x910083E2u); // ADD x2, sp, #32
        a.word(0xCB010042u); // SUB x2, x2, x1
        a.movImm64(0, static_cast<uint64_t>(fd));
        a.movImm64(16, 0x2000004ull); // macOS ARM64 SYS_write
        a.word(0xD4001001u);          // SVC #0x80
        a.addSubSp(false, 32);
        break;
      }
      case IrOpcode::SimdSplat: {
        SimdLaneType laneType{};
        if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
          error = "native arm64 simd: invalid SimdSplat imm";
          return false;
        }
        a.loadScalar(0, valOffset(inst.operands[0]));
        a.dupVec(laneType, 0, 0);
        a.storeVec(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::SimdExtractLane: {
        SimdLaneImm decoded{};
        if (!unpackSimdLaneImm(inst.imm, decoded)) {
          error = "native arm64 simd: invalid SimdExtractLane imm";
          return false;
        }
        a.loadVec(0, valOffset(inst.operands[0]));
        const uint32_t idx = decoded.laneIndex;
        switch (decoded.laneType) {
        case SimdLaneType::F32x4: {
          const uint32_t imm5 = (idx << 3) | 4u;
          a.word(0x0E003C00u | (imm5 << 16) | 0u); // UMOV w0, v0.s[idx]
          break;
        }
        case SimdLaneType::I32x4: {
          const uint32_t imm5 = (idx << 3) | 4u;
          a.word(0x4E002C00u | (imm5 << 16) | 0u); // SMOV x0, v0.s[idx]
          break;
        }
        case SimdLaneType::I16x8: {
          const uint32_t imm5 = (idx << 2) | 2u;
          a.word(0x4E002C00u | (imm5 << 16) | 0u); // SMOV x0, v0.h[idx]
          break;
        }
        case SimdLaneType::U8x16: {
          const uint32_t imm5 = (idx << 1) | 1u;
          a.word(0x0E003C00u | (imm5 << 16) | 0u); // UMOV w0, v0.b[idx]
          break;
        }
        }
        a.storeScalar(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::SimdReplaceLane: {
        SimdLaneImm decoded{};
        if (!unpackSimdLaneImm(inst.imm, decoded)) {
          error = "native arm64 simd: invalid SimdReplaceLane imm";
          return false;
        }
        a.loadVec(0, valOffset(inst.operands[0]));
        a.loadScalar(0, valOffset(inst.operands[1]));
        const uint32_t idx = decoded.laneIndex;
        uint32_t imm5 = 0;
        if (decoded.laneType == SimdLaneType::F32x4 || decoded.laneType == SimdLaneType::I32x4) {
          imm5 = (idx << 3) | 4u;
        } else if (decoded.laneType == SimdLaneType::I16x8) {
          imm5 = (idx << 2) | 2u;
        } else {
          imm5 = (idx << 1) | 1u;
        }
        a.word(0x4E001C00u | (imm5 << 16) | 0u); // INS v0.{s|h|b}[idx], w0
        a.storeVec(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::SimdLoad: {
        SimdMemoryImm decoded{};
        if (!unpackSimdMemoryImm(inst.imm, decoded)) {
          error = "native arm64 simd: invalid SimdLoad imm";
          return false;
        }
        a.loadScalar(0, valOffset(inst.operands[0]));
        emitCheckSimdAddr(0, decoded.alignExp);
        a.loadVecReg(0, 0);
        a.storeVec(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::SimdStore: {
        SimdMemoryImm decoded{};
        if (!unpackSimdMemoryImm(inst.imm, decoded)) {
          error = "native arm64 simd: invalid SimdStore imm";
          return false;
        }
        a.loadScalar(0, valOffset(inst.operands[0]));
        emitCheckSimdAddr(0, decoded.alignExp);
        a.loadVec(0, valOffset(inst.operands[1]));
        a.storeVecReg(0, 0);
        break;
      }
      case IrOpcode::SimdUnary: {
        SimdOpImm<SimdUnaryOp> decoded{};
        if (!unpackSimdUnaryImm(inst.imm, decoded)) {
          error = "native arm64 simd: invalid SimdUnary imm";
          return false;
        }
        a.loadVec(0, valOffset(inst.operands[0]));
        if (decoded.op == SimdUnaryOp::Not) {
          a.not16b(0, 0);
        } else if (decoded.laneType == SimdLaneType::F32x4) {
          switch (decoded.op) {
          case SimdUnaryOp::Neg:
            a.word(0x6EA0F800u); // FNEG v0.4s, v0.4s
            break;
          case SimdUnaryOp::Abs:
            a.word(0x4EA0F800u); // FABS v0.4s, v0.4s
            break;
          case SimdUnaryOp::Sqrt:
            a.word(0x6EA1F800u); // FSQRT v0.4s, v0.4s
            a.canonicalizeF32x4(0);
            break;
          case SimdUnaryOp::Floor:
            a.word(0x4E219800u); // FRINTM v0.4s, v0.4s
            a.canonicalizeF32x4(0);
            break;
          case SimdUnaryOp::Ceil:
            a.word(0x4EA18800u); // FRINTP v0.4s, v0.4s
            a.canonicalizeF32x4(0);
            break;
          case SimdUnaryOp::Trunc:
            a.word(0x4EA19800u); // FRINTZ v0.4s, v0.4s
            a.canonicalizeF32x4(0);
            break;
          case SimdUnaryOp::Nearest:
            a.word(0x4E218800u); // FRINTN v0.4s, v0.4s
            a.canonicalizeF32x4(0);
            break;
          default:
            break;
          }
        } else {
          const uint32_t sz = neonSizeCode(decoded.laneType);
          switch (decoded.op) {
          case SimdUnaryOp::Neg:
            a.word(0x6E20B800u | (sz << 22));
            break;
          case SimdUnaryOp::Abs:
            if (decoded.laneType != SimdLaneType::U8x16) {
              a.word(0x4E20B800u | (sz << 22));
            }
            break;
          case SimdUnaryOp::SatNeg:
            a.word(0x6E207800u | (sz << 22)); // SQNEG
            break;
          case SimdUnaryOp::SatAbs:
            a.word(0x4E207800u | (sz << 22)); // SQABS
            break;
          default:
            break;
          }
        }
        a.storeVec(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::SimdBinary: {
        SimdOpImm<SimdBinaryOp> decoded{};
        if (!unpackSimdBinaryImm(inst.imm, decoded)) {
          error = "native arm64 simd: invalid SimdBinary imm";
          return false;
        }
        a.loadVec(0, valOffset(inst.operands[0]));
        a.loadVec(1, valOffset(inst.operands[1]));
        if (decoded.op == SimdBinaryOp::And) {
          a.and16b(0, 0, 1);
        } else if (decoded.op == SimdBinaryOp::Or) {
          a.orr16b(0, 0, 1);
        } else if (decoded.op == SimdBinaryOp::Xor) {
          a.eor16b(0, 0, 1);
        } else if (decoded.op == SimdBinaryOp::AndNot) {
          a.bic16b(0, 0, 1);
        } else if (decoded.laneType == SimdLaneType::F32x4) {
          switch (decoded.op) {
          case SimdBinaryOp::Add:
            a.word(0x4E21D400u);
            a.canonicalizeF32x4(0);
            break;
          case SimdBinaryOp::Sub:
            a.word(0x4EA1D400u);
            a.canonicalizeF32x4(0);
            break;
          case SimdBinaryOp::Mul:
            a.word(0x6E21DC00u);
            a.canonicalizeF32x4(0);
            break;
          case SimdBinaryOp::Div:
            a.word(0x6E21FC00u);
            a.canonicalizeF32x4(0);
            break;
          case SimdBinaryOp::Min:
          case SimdBinaryOp::Max: {
            const bool isMax = decoded.op == SimdBinaryOp::Max;
            a.word((isMax ? 0x4E21F400u : 0x4EA1F400u) | (0u << 5) | 2u); // v2 = fmin/fmax(v0, v1)
            // eqZero = (v0 == 0) & (v1 == 0)
            a.dupImm32(3, 0u);
            a.fcmeq4s(4, 0, 3);
            a.fcmeq4s(5, 1, 3);
            a.and16b(4, 4, 5); // v4 = eqZero
            if (isMax) {
              a.and16b(3, 0, 1);
            } else {
              a.orr16b(3, 0, 1);
            }
            a.bsl16b(4, 3, 2); // v4 = eqZero ? zeroMinMax : hwMinMax
            // Canonical NaN if either a or b is NaN
            a.fcmeq4s(2, 0, 0);
            a.fcmeq4s(3, 1, 1);
            a.and16b(2, 2, 3); // v2 = bothOrdered
            a.dupImm32(3, SimdCanonicalF32NaNBits);
            a.bsl16b(2, 4, 3);
            a.orr16b(0, 2, 2);
            break;
          }
          default:
            break;
          }
        } else {
          const uint32_t sz = neonSizeCode(decoded.laneType);
          const bool isUnsigned = decoded.laneType == SimdLaneType::U8x16;
          switch (decoded.op) {
          case SimdBinaryOp::Add:
            a.word(0x4E218400u | (sz << 22));
            break;
          case SimdBinaryOp::Sub:
            a.word(0x6E218400u | (sz << 22));
            break;
          case SimdBinaryOp::Mul:
            a.word(0x4E219C00u | (sz << 22));
            break;
          case SimdBinaryOp::Min:
            a.word((isUnsigned ? 0x6E216C00u : 0x4E216C00u) | (sz << 22));
            break;
          case SimdBinaryOp::Max:
            a.word((isUnsigned ? 0x6E216400u : 0x4E216400u) | (sz << 22));
            break;
          case SimdBinaryOp::SatAdd:
            a.word((isUnsigned ? 0x6E210C00u : 0x4E210C00u) | (sz << 22));
            break;
          case SimdBinaryOp::SatSub:
            a.word((isUnsigned ? 0x6E212C00u : 0x4E212C00u) | (sz << 22));
            break;
          case SimdBinaryOp::Shl:
          case SimdBinaryOp::ShrS:
          case SimdBinaryOp::ShrU: {
            const uint32_t maskBits = simdLaneBitWidth(decoded.laneType) - 1;
            const uint32_t maskVal = decoded.laneType == SimdLaneType::U8x16
                                         ? (maskBits * 0x01010101u)
                                     : decoded.laneType == SimdLaneType::I16x8
                                         ? (maskBits * 0x00010001u)
                                         : maskBits;
            a.dupImm32(2, maskVal);
            a.and16b(1, 1, 2); // v1 = masked shift count
            if (decoded.op == SimdBinaryOp::Shl) {
              a.word(0x6E214400u | (sz << 22)); // USHL v0, v0, v1
            } else {
              a.word(0x6E20B800u | (sz << 22) | (1u << 5) | 1u); // NEG v1, v1
              const uint32_t shBase = decoded.op == SimdBinaryOp::ShrS ? 0x4E214400u : 0x6E214400u;
              a.word(shBase | (sz << 22)); // SSHL / USHL v0, v0, -v1
            }
            break;
          }
          default:
            break;
          }
        }
        a.storeVec(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::SimdTernary: {
        SimdOpImm<SimdTernaryOp> decoded{};
        if (!unpackSimdTernaryImm(inst.imm, decoded)) {
          error = "native arm64 simd: invalid SimdTernary imm";
          return false;
        }
        a.loadVec(1, valOffset(inst.operands[0])); // a
        a.loadVec(2, valOffset(inst.operands[1])); // b
        a.loadVec(0, valOffset(inst.operands[2])); // c (accumulator)
        if (decoded.op == SimdTernaryOp::Fnma) {
          a.word(0x4EA2CC20u); // FMLS v0.4s, v1.4s, v2.4s
        } else {
          a.word(0x4E22CC20u); // FMLA v0.4s, v1.4s, v2.4s
        }
        a.canonicalizeF32x4(0);
        a.storeVec(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::SimdCmp: {
        SimdOpImm<SimdCmpOp> decoded{};
        if (!unpackSimdCmpImm(inst.imm, decoded)) {
          error = "native arm64 simd: invalid SimdCmp imm";
          return false;
        }
        a.loadVec(0, valOffset(inst.operands[0]));
        a.loadVec(1, valOffset(inst.operands[1]));
        if (decoded.laneType == SimdLaneType::F32x4) {
          switch (decoded.op) {
          case SimdCmpOp::Eq:
            a.fcmeq4s(0, 0, 1);
            break;
          case SimdCmpOp::Ne:
            a.fcmeq4s(0, 0, 1);
            a.not16b(0, 0);
            break;
          case SimdCmpOp::Gt:
            a.fcmgt4s(0, 0, 1);
            break;
          case SimdCmpOp::Ge:
            a.fcmge4s(0, 0, 1);
            break;
          case SimdCmpOp::Lt:
            a.fcmgt4s(0, 1, 0);
            break;
          case SimdCmpOp::Le:
            a.fcmge4s(0, 1, 0);
            break;
          }
        } else {
          const uint32_t sz = neonSizeCode(decoded.laneType);
          const bool isUnsigned = decoded.laneType == SimdLaneType::U8x16;
          const uint32_t gtOp = (isUnsigned ? 0x6E203400u : 0x4E203400u) | (sz << 22);
          const uint32_t geOp = (isUnsigned ? 0x6E203C00u : 0x4E203C00u) | (sz << 22);
          switch (decoded.op) {
          case SimdCmpOp::Eq:
            a.word(0x6E218C00u | (sz << 22));
            break;
          case SimdCmpOp::Ne:
            a.word(0x6E218C00u | (sz << 22));
            a.not16b(0, 0);
            break;
          case SimdCmpOp::Gt:
            a.word(gtOp | (1u << 16) | (0u << 5) | 0u);
            break;
          case SimdCmpOp::Ge:
            a.word(geOp | (1u << 16) | (0u << 5) | 0u);
            break;
          case SimdCmpOp::Lt:
            a.word(gtOp | (0u << 16) | (1u << 5) | 0u);
            break;
          case SimdCmpOp::Le:
            a.word(geOp | (0u << 16) | (1u << 5) | 0u);
            break;
          }
        }
        a.storeVec(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::SimdShuffle: {
        const auto indices = unpackSimdShuffleImm(inst.imm);
        uint64_t lo = 0, hi = 0;
        for (size_t i = 0; i < 8; ++i) {
          lo |= static_cast<uint64_t>(indices[i]) << (i * 8);
          hi |= static_cast<uint64_t>(indices[i + 8]) << (i * 8);
        }
        // Build index vector in v1 via stack scratch (reuse allocCount+16 safely? Use x0, x1 directly into v1!).
        a.movImm64(0, lo);
        a.movImm64(1, hi);
        a.word(0x4E081C01u); // INS v1.d[0], x0
        a.word(0x4E181C21u); // INS v1.d[1], x1
        a.loadVec(0, valOffset(inst.operands[0]));
        a.tbl16b(0, 0, 1);
        a.storeVec(0, valOffset(inst.result));
        break;
      }
      case IrOpcode::SimdSelect: {
        SimdLaneType laneType{};
        if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
          error = "native arm64 simd: invalid SimdSelect imm";
          return false;
        }
        a.loadVec(1, valOffset(inst.operands[0])); // a
        a.loadVec(2, valOffset(inst.operands[1])); // b
        a.loadVec(0, valOffset(inst.operands[2])); // mask
        a.bsl16b(0, 1, 2);                         // v0 = (a & mask) | (b & ~mask)
        a.storeVec(0, valOffset(inst.result));
        break;
      }
      default:
        error = "native arm64 simd: unsupported opcode in " + fn.name;
        return false;
      }
    }

    const auto emitEdgeCopies = [&](const SsaBranchTarget &target) {
      if (target.block == SsaNoBlock || target.block >= fn.blocks.size()) {
        return;
      }
      const auto &params = fn.blocks[target.block].params;
      for (size_t i = 0; i < params.size() && i < target.args.size(); ++i) {
        if (isSimdSsaType(valType(params[i]))) {
          a.loadVec(0, valOffset(target.args[i]));
          a.storeVec(0, valOffset(params[i]));
        } else {
          a.loadScalar(0, valOffset(target.args[i]));
          a.storeScalar(0, valOffset(params[i]));
        }
      }
    };

    const SsaTerminator &term = block.terminator;
    switch (term.kind) {
    case SsaTerminatorKind::Br:
      emitEdgeCopies(term.onTrue);
      branchFixups.emplace_back(a.emitB(), term.onTrue.block);
      break;
    case SsaTerminatorKind::CondBr: {
      a.loadScalar(0, valOffset(term.value));
      const size_t goFalse = a.emitCbz(0);
      emitEdgeCopies(term.onTrue);
      branchFixups.emplace_back(a.emitB(), term.onTrue.block);
      a.patchCbz(goFalse, a.pos(), 0);
      emitEdgeCopies(term.onFalse);
      branchFixups.emplace_back(a.emitB(), term.onFalse.block);
      break;
    }
    case SsaTerminatorKind::Ret:
      if (term.value != SsaNoValue) {
        a.loadScalar(0, valOffset(term.value));
      } else {
        a.movImm64(0, 0);
      }
      epilogueFixups.push_back(a.emitB());
      break;
    case SsaTerminatorKind::Trap:
      faultFixups.push_back(a.emitB());
      break;
    default:
      faultFixups.push_back(a.emitB());
      break;
    }
  }

  const size_t epilogueAt = a.pos();
  a.word(0x910003BFu); // MOV sp, x29
  a.word(0xA8C17BFDu); // LDP x29, x30, [sp], #16
  if (isEntryFunction) {
    // Entry function exits with w0 as process exit code.
    a.movImm64(16, 0x2000001ull); // SYS_exit
    a.word(0xD4001001u);          // SVC #0x80
  } else {
    a.word(0xD65F03C0u); // RET
  }

  const size_t faultAt = a.pos();
  a.emitExitWithCode(3);

  for (const size_t idx : epilogueFixups) {
    a.patchB(idx, epilogueAt);
  }
  for (const size_t idx : faultFixups) {
    a.patchB(idx, faultAt);
  }
  for (const auto &[idx, rt] : cbzFaultFixups) {
    a.patchCbz(idx, faultAt, rt);
  }
  for (const auto &[idx, target] : branchFixups) {
    a.patchB(idx, blockStart[target]);
  }
  for (const auto &[idx, target, rt] : cbzFixups) {
    a.patchCbz(idx, blockStart[target], rt);
  }
  return true;
#endif
}

bool arm64SimdStandaloneSupports(const SsaFunction &fn) {
  for (const SsaBlock &block : fn.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }
      if (isSimdOpcode(inst.op)) {
        continue;
      }
      switch (inst.op) {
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
        break;
      default:
        return false;
      }
    }
  }
  return true;
}

bool tryEmitArm64SimdFunction(Arm64Emitter &emitter,
                              const SsaModule *ssa,
                              size_t functionIndex,
                              size_t psirInstCount,
                              bool isEntryFunction,
                              std::vector<size_t> &instOffsetsOut,
                              bool &handled,
                              std::string &error) {
  handled = false;
  if (ssa == nullptr || functionIndex >= ssa->functions.size() ||
      !arm64FunctionUsesSimd(ssa->functions[functionIndex]) ||
      !arm64SimdStandaloneSupports(ssa->functions[functionIndex])) {
    return true;
  }
  handled = true;
  if (!emitArm64SimdFunction(emitter, ssa->functions[functionIndex], isEntryFunction, error)) {
    return false;
  }
  instOffsetsOut.assign(psirInstCount + 1, emitter.currentWordIndex());
  return true;
}

} // namespace primec::native_emitter
