#include "NativeEmitterArm64SimdReg.h"

#include "NativeEmitterArm64SimdTemplate.h"
#include "NativeEmitterInternals.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/IrSimdSemantics.h"

#include <array>
#include <cstdint>
#include <string>

namespace primec::native_emitter {

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))

namespace {

static_assert(SimdAllocTableStateOffset == PRT_STATE_BYTES + 32,
              "SimdAllocTableStateOffset must match PRT_STATE_BYTES + 32");

// Scratch vector registers reserved outside Arm64RegAllocSimdRegisters.
constexpr uint8_t VScratch0 = 0;
constexpr uint8_t VScratch1 = 1;
constexpr uint8_t VScratch2 = 2;
constexpr uint8_t VScratch3 = 3;
constexpr uint8_t VScratch4 = 4;
constexpr uint8_t VScratch5 = 5;

constexpr uint8_t GprScratch0 = 0;
constexpr uint8_t GprScratch1 = 1;
constexpr uint8_t GprScratch2 = 2;
constexpr uint8_t GprScratch10 = 10;
constexpr uint8_t GprScratch11 = 11;
constexpr uint8_t GprScratch12 = 12;
constexpr uint8_t GprScratch13 = 13;
constexpr uint8_t GprScratch16 = 16;
constexpr uint8_t GprScratch17 = 17;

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

class Arm64SimdRegAsm {
public:
  explicit Arm64SimdRegAsm(Arm64Emitter &emitter) : em_(emitter) {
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
    if (rd != rm) {
      word(0xAA0003E0u | (static_cast<uint32_t>(rm) << 16) | rd);
    }
  }
  void vecMove(uint8_t vd, uint8_t vn) {
    if (vd != vn) {
      orr16b(vd, vn, vn);
    }
  }
  void loadVecReg(uint8_t vt, uint8_t rn) {
    word(0x3DC00000u | (static_cast<uint32_t>(rn) << 5) | vt);
  }
  void storeVecReg(uint8_t vt, uint8_t rn) {
    word(0x3D800000u | (static_cast<uint32_t>(rn) << 5) | vt);
  }
  void loadVecSlot(uint8_t vt, uint32_t local) {
    emitArm64VecFrameLoad(em_, vt, local);
  }
  void storeVecSlot(uint8_t vt, uint32_t local) {
    emitArm64VecFrameStore(em_, vt, local);
  }
  void loadGprSlot(uint8_t rt, uint32_t local) {
    em_.emitLoadLocalToReg(rt, local);
  }
  void storeGprSlot(uint8_t rt, uint32_t local) {
    em_.emitStoreLocalFromReg(local, rt, GprScratch17);
  }
  void loadTablePtr(uint8_t rd) {
    em_.emitHeapStateAddressPublic(rd);
    word(0xF9400000u | ((SimdAllocTableStateOffset / 8u) << 10) | (static_cast<uint32_t>(rd) << 5) |
         rd);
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

  void ldrImm(uint8_t rt, uint8_t rn, uint32_t byteOffset) {
    word(0xF9400000u | ((byteOffset / 8u) << 10) | (static_cast<uint32_t>(rn) << 5) | rt);
  }
  void ldpImm(uint8_t rt, uint8_t rt2, uint8_t rn, uint32_t byteOffset) {
    word(0xA9400000u | (((byteOffset / 8u) & 0x7Fu) << 15) | (static_cast<uint32_t>(rt2) << 10) |
         (static_cast<uint32_t>(rn) << 5) | rt);
  }
  void stpImm(uint8_t rt, uint8_t rt2, uint8_t rn, uint32_t byteOffset) {
    word(0xA9000000u | (((byteOffset / 8u) & 0x7Fu) << 15) | (static_cast<uint32_t>(rt2) << 10) |
         (static_cast<uint32_t>(rn) << 5) | rt);
  }
  void addImm12(uint8_t rd, uint8_t rn, uint32_t imm12) {
    word(0x91000000u | ((imm12 & 0xFFFu) << 10) | (static_cast<uint32_t>(rn) << 5) | rd);
  }
  void subsImm12(uint8_t rd, uint8_t rn, uint32_t imm12) {
    word(0xF1000000u | ((imm12 & 0xFFFu) << 10) | (static_cast<uint32_t>(rn) << 5) | rd);
  }
  void cmpImm12(uint8_t rn, uint32_t imm12) {
    subsImm12(31, rn, imm12);
  }
  void cmpReg(uint8_t rn, uint8_t rm) {
    word(0xEB00001Fu | (static_cast<uint32_t>(rm) << 16) | (static_cast<uint32_t>(rn) << 5));
  }
  void subReg(uint8_t rd, uint8_t rn, uint8_t rm) {
    word(0xCB000000u | (static_cast<uint32_t>(rm) << 16) | (static_cast<uint32_t>(rn) << 5) | rd);
  }
  void tstLowBits(uint8_t rn, uint8_t alignExp) {
    // ANDS xzr, rn, #((1 << alignExp) - 1) -> N=1, immr=0, imms=alignExp-1
    const uint32_t imms = static_cast<uint32_t>(alignExp - 1);
    word(0xF240001Fu | (imms << 10) | (static_cast<uint32_t>(rn) << 5));
  }

  void emitFaultExit() {
    movImm64(0, 3);
    movImm64(16, 1); // SYS_exit on macOS arm64
    word(0xD4001001u); // svc #0x80
  }

  void dupVec(SimdLaneType laneType, uint8_t vd, uint8_t wn) {
    const uint32_t imm5 = laneType == SimdLaneType::U8x16   ? 0x01u
                          : laneType == SimdLaneType::I16x8 ? 0x02u
                                                            : 0x04u;
    word(0x4E000C00u | (imm5 << 16) | (static_cast<uint32_t>(wn) << 5) | vd);
  }
  void dupImm32(uint8_t vd, uint32_t value, uint8_t scratchGpr = GprScratch0) {
    movImm64(scratchGpr, value);
    dupVec(SimdLaneType::I32x4, vd, scratchGpr);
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
  void not16b(uint8_t vd, uint8_t vn) {
    word(0x6E205800u | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  void bsl16b(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x6E601C00u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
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
  void tbl16b(uint8_t vd, uint8_t vn, uint8_t vm) {
    word(0x4E000000u | (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd);
  }
  void canonicalizeF32x4(uint8_t vd, uint8_t tmpA = VScratch4, uint8_t tmpB = VScratch5) {
    fcmeq4s(tmpB, vd, vd);
    dupImm32(tmpA, SimdCanonicalF32NaNBits);
    bsl16b(tmpB, vd, tmpA);
    orr16b(vd, tmpB, tmpB);
  }

  // Rotate (baseReg, sizeReg) into MRU slot 0, shifting slots 0..2 -> 1..3.
  // Clobbers x12, x13.
  void emitInsertMru(uint8_t tableReg, uint8_t baseReg, uint8_t sizeReg) {
    for (uint64_t slot = SimdAllocTableMruSlots - 1; slot > 0; --slot) {
      const uint32_t srcOff = static_cast<uint32_t>(SimdAllocTableMruOffset + (slot - 1) * 16);
      const uint32_t dstOff = static_cast<uint32_t>(SimdAllocTableMruOffset + slot * 16);
      ldpImm(GprScratch12, GprScratch13, tableReg, srcOff);
      stpImm(GprScratch12, GprScratch13, tableReg, dstOff);
    }
    stpImm(baseReg, sizeReg, tableReg, static_cast<uint32_t>(SimdAllocTableMruOffset));
  }

  // Inline SimdAllocTable bounds & alignment check on `addrReg` (must NOT be x0, x1, x2, or x17).
  // Fast path (MRU hit) clobbers ONLY x0, x1, x2, x17 (all reserved scratch GPRs outside
  // Arm64RegAllocPool). Cold MRU miss path saves/restores x10..x13 on x28.
  void emitCheckSimdAddr(uint8_t addrReg, uint8_t alignExp) {
    // 1. NullPointer
    const size_t nullBr = emitCbz(addrReg);
    // 2. Misaligned (single-instruction ANDS immediate test)
    size_t misalignBr = SIZE_MAX;
    if (alignExp > 0) {
      tstLowBits(addrReg, alignExp);
      const size_t okAlign = emitBCond(CondEq);
      misalignBr = emitB();
      patchBCond(okAlign, pos(), CondEq);
    }
    // 3. Load table pointer into x0
    loadTablePtr(GprScratch0);
    const size_t noTableBr = emitCbz(GprScratch0);

    // 4. O(1) inline check against the 4-slot MRU cache (uses only x0, x1, x2, x17)
    std::array<size_t, SimdAllocTableMruSlots> mruHits{};
    for (uint64_t slot = 0; slot < SimdAllocTableMruSlots; ++slot) {
      const uint32_t off = static_cast<uint32_t>(SimdAllocTableMruOffset + slot * 16);
      ldpImm(GprScratch1, GprScratch2, GprScratch0, off);
      subReg(GprScratch17, addrReg, GprScratch1);
      cmpReg(GprScratch17, GprScratch2);
      const size_t nextMru = emitBCond(CondHs);
      subReg(GprScratch17, GprScratch2, GprScratch17);
      cmpImm12(GprScratch17, static_cast<uint32_t>(Simd128ByteSize));
      mruHits[slot] = emitBCond(CondHs);
      patchBCond(nextMru, pos(), CondHs);
    }

    // 5. Cold MRU miss: save x10..x13 on x28 and scan main table entries (slots 5..5+count-1)
    word(0xF81F0F80u | GprScratch10); // STR x10, [x28, #-16]!
    word(0xF81F0F80u | GprScratch11); // STR x11, [x28, #-16]!
    word(0xF81F0F80u | GprScratch12); // STR x12, [x28, #-16]!
    word(0xF81F0F80u | GprScratch13); // STR x13, [x28, #-16]!
    ldrImm(GprScratch11, GprScratch0, 0);
    const size_t emptyTableBr = emitCbz(GprScratch11);
    addImm12(GprScratch10, GprScratch0, static_cast<uint32_t>(SimdAllocTableEntriesOffset));
    const size_t loopHead = pos();
    ldpImm(GprScratch1, GprScratch2, GprScratch10, 0);
    subReg(GprScratch17, addrReg, GprScratch1);
    cmpReg(GprScratch17, GprScratch2);
    const size_t nextOut = emitBCond(CondHs);
    subReg(GprScratch17, GprScratch2, GprScratch17);
    cmpImm12(GprScratch17, static_cast<uint32_t>(Simd128ByteSize));
    const size_t nextShort = emitBCond(CondLo);

    // Hit in main table: promote (x1, x2) into MRU slot 0
    emitInsertMru(GprScratch0, GprScratch1, GprScratch2);
    word(0xF8410780u | GprScratch13); // LDR x13, [x28], #16
    word(0xF8410780u | GprScratch12); // LDR x12, [x28], #16
    word(0xF8410780u | GprScratch11); // LDR x11, [x28], #16
    word(0xF8410780u | GprScratch10); // LDR x10, [x28], #16
    const size_t mainHitOk = emitB();

    const size_t nextIter = pos();
    patchBCond(nextOut, nextIter, CondHs);
    patchBCond(nextShort, nextIter, CondLo);
    addImm12(GprScratch10, GprScratch10, static_cast<uint32_t>(SimdAllocTableSlotBytes));
    subsImm12(GprScratch11, GprScratch11, 1);
    const size_t backBr = emitBCond(CondNe);
    patchBCond(backBr, loopHead, CondNe);

    const size_t faultAt = pos();
    patchCbz(nullBr, faultAt, addrReg);
    patchCbz(noTableBr, faultAt, GprScratch0);
    patchCbz(emptyTableBr, faultAt, GprScratch11);
    if (misalignBr != SIZE_MAX) {
      patchB(misalignBr, faultAt);
    }
    emitFaultExit();

    const size_t okAt = pos();
    for (size_t hitBr : mruHits) {
      patchBCond(hitBr, okAt, CondHs);
    }
    patchB(mainHitOk, okAt);
  }

  static constexpr uint8_t CondEq = 0x0;
  static constexpr uint8_t CondNe = 0x1;
  static constexpr uint8_t CondHs = 0x2;
  static constexpr uint8_t CondLo = 0x3;

private:
  Arm64Emitter &em_;
};

} // namespace

void emitArm64VecFrameLoad(Arm64Emitter &emitter, uint8_t vt, uint32_t local) {
  const uint64_t offset = static_cast<uint64_t>(local) * 16u;
  if (offset <= 0xFFFu * 16u) {
    emitter.emitWordPublic(0x3DC00000u | (static_cast<uint32_t>(offset / 16u) << 10) | (27u << 5) |
                           vt);
    return;
  }
  emitter.emitMovImm64Public(GprScratch17, offset);
  emitter.emitWordPublic(0x8B110371u); // ADD x17, x27, x17
  emitter.emitWordPublic(0x3DC00220u | vt); // LDR qt, [x17]
}

void emitArm64VecFrameStore(Arm64Emitter &emitter, uint8_t vt, uint32_t local) {
  const uint64_t offset = static_cast<uint64_t>(local) * 16u;
  if (offset <= 0xFFFu * 16u) {
    emitter.emitWordPublic(0x3D800000u | (static_cast<uint32_t>(offset / 16u) << 10) | (27u << 5) |
                           vt);
    return;
  }
  emitter.emitMovImm64Public(GprScratch17, offset);
  emitter.emitWordPublic(0x8B110371u); // ADD x17, x27, x17
  emitter.emitWordPublic(0x3D800220u | vt); // STR qt, [x17]
}

void emitArm64VecCopy(Arm64Emitter &emitter, uint8_t vd, uint8_t vn) {
  if (vd != vn) {
    emitter.emitWordPublic(0x4EA01C00u | (static_cast<uint32_t>(vn) << 16) |
                           (static_cast<uint32_t>(vn) << 5) | vd); // ORR vd.16b, vn.16b, vn.16b
  }
}

bool emitArm64SimdRegOp(Arm64Emitter &emitter,
                        const IrInstruction &inst,
                        const RegAllocInstruction &planInst,
                        const RegAllocFunctionPlan &plan,
                        uint32_t spillBaseLocal,
                        std::string &error) {
  Arm64SimdRegAsm a(emitter);
  const auto loc = [&](uint32_t value) -> const RegAllocLocation & {
    return plan.locations[value];
  };
  const auto readVec = [&](uint32_t value, uint8_t scratch) -> uint8_t {
    const RegAllocLocation &where = loc(value);
    if (where.kind == RegAllocLocationKind::Vec) {
      return where.reg;
    }
    if (where.kind == RegAllocLocationKind::VecSlot) {
      a.loadVecSlot(scratch, spillBaseLocal + where.slot);
      return scratch;
    }
    if (where.kind == RegAllocLocationKind::Slot) {
      a.loadVecSlot(scratch, spillBaseLocal + where.slot);
      return scratch;
    }
    error = "native arm64 simd reg: vector operand is not in Vec or VecSlot";
    return scratch;
  };
  const auto targetVec = [&](uint32_t value) -> uint8_t {
    const RegAllocLocation &where = loc(value);
    return where.kind == RegAllocLocationKind::Vec ? where.reg : VScratch0;
  };
  const auto writeVec = [&](uint32_t value, uint8_t reg) {
    const RegAllocLocation &where = loc(value);
    if (where.kind == RegAllocLocationKind::Vec) {
      a.vecMove(where.reg, reg);
    } else if (where.kind == RegAllocLocationKind::VecSlot ||
               where.kind == RegAllocLocationKind::Slot) {
      a.storeVecSlot(reg, spillBaseLocal + where.slot);
    }
  };
  const auto readScalarGpr = [&](uint32_t value, uint8_t scratch) -> uint8_t {
    const RegAllocLocation &where = loc(value);
    if (where.kind == RegAllocLocationKind::Reg && where.reg < 10) {
      return where.reg;
    }
    if (where.kind == RegAllocLocationKind::Reg) {
      return where.reg;
    }
    if (where.kind == RegAllocLocationKind::Imm) {
      a.movImm64(scratch, where.imm);
      return scratch;
    }
    if (where.kind == RegAllocLocationKind::Slot) {
      a.loadGprSlot(scratch, spillBaseLocal + where.slot);
      return scratch;
    }
    if (where.kind == RegAllocLocationKind::Xmm) {
      a.word(0x9E660000u | (static_cast<uint32_t>(where.reg) << 5) | scratch); // FMOV xd, dn
      return scratch;
    }
    a.movImm64(scratch, 0);
    return scratch;
  };
  // Reads a pointer operand into a register guaranteed NOT to be x0, x1, x2, or x17 (clobbered by
  // emitCheckSimdAddr).
  const auto readAddrGpr = [&](uint32_t value) -> uint8_t {
    const RegAllocLocation &where = loc(value);
    if (where.kind == RegAllocLocationKind::Reg && where.reg != GprScratch0 &&
        where.reg != GprScratch1 && where.reg != GprScratch2 && where.reg != GprScratch17) {
      return where.reg;
    }
    if (where.kind == RegAllocLocationKind::Reg) {
      a.movReg(GprScratch16, where.reg);
      return GprScratch16;
    }
    if (where.kind == RegAllocLocationKind::Imm) {
      a.movImm64(GprScratch16, where.imm);
      return GprScratch16;
    }
    if (where.kind == RegAllocLocationKind::Slot) {
      a.loadGprSlot(GprScratch16, spillBaseLocal + where.slot);
      return GprScratch16;
    }
    if (where.kind == RegAllocLocationKind::Xmm) {
      a.word(0x9E660000u | (static_cast<uint32_t>(where.reg) << 5) | GprScratch16);
      return GprScratch16;
    }
    a.movImm64(GprScratch16, 0);
    return GprScratch16;
  };
  const auto writeScalar = [&](uint32_t value, uint8_t srcGpr) {
    const RegAllocLocation &where = loc(value);
    if (where.kind == RegAllocLocationKind::Reg) {
      a.movReg(where.reg, srcGpr);
    } else if (where.kind == RegAllocLocationKind::Slot) {
      a.storeGprSlot(srcGpr, spillBaseLocal + where.slot);
    } else if (where.kind == RegAllocLocationKind::Xmm) {
      a.word(0x9E670000u | (static_cast<uint32_t>(srcGpr) << 5) | where.reg); // FMOV dn, xsrc
    }
  };

  switch (inst.op) {
  case IrOpcode::SimdSplat: {
    SimdLaneType laneType{};
    if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
      error = "native arm64 simd reg: invalid SimdSplat imm";
      return false;
    }
    const uint8_t s = readScalarGpr(planInst.uses[0], GprScratch0);
    const uint8_t vd = targetVec(planInst.defs[0]);
    a.dupVec(laneType, vd, s);
    writeVec(planInst.defs[0], vd);
    return true;
  }
  case IrOpcode::SimdExtractLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(inst.imm, decoded)) {
      error = "native arm64 simd reg: invalid SimdExtractLane imm";
      return false;
    }
    const uint8_t vn = readVec(planInst.uses[0], VScratch0);
    const uint8_t dstGpr =
        loc(planInst.defs[0]).kind == RegAllocLocationKind::Reg ? loc(planInst.defs[0]).reg
                                                                : GprScratch0;
    switch (decoded.laneType) {
    case SimdLaneType::F32x4:
    case SimdLaneType::I32x4:
      a.word(0x0E043C00u | (static_cast<uint32_t>(decoded.laneIndex) << 19) |
             (static_cast<uint32_t>(vn) << 5) | dstGpr); // UMOV wDst, vn.s[lane]
      break;
    case SimdLaneType::I16x8:
      a.word(0x4E022C00u | (static_cast<uint32_t>(decoded.laneIndex) << 18) |
             (static_cast<uint32_t>(vn) << 5) | dstGpr); // SMOV xDst, vn.h[lane]
      break;
    case SimdLaneType::U8x16:
      a.word(0x0E013C00u | (static_cast<uint32_t>(decoded.laneIndex) << 17) |
             (static_cast<uint32_t>(vn) << 5) | dstGpr); // UMOV wDst, vn.b[lane]
      break;
    }
    if (loc(planInst.defs[0]).kind != RegAllocLocationKind::Reg) {
      writeScalar(planInst.defs[0], dstGpr);
    }
    return true;
  }
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(inst.imm, decoded)) {
      error = "native arm64 simd reg: invalid SimdReplaceLane imm";
      return false;
    }
    const uint8_t vn = readVec(planInst.uses[0], VScratch0);
    const uint8_t s = readScalarGpr(planInst.uses[1], GprScratch0);
    const uint8_t vd = targetVec(planInst.defs[0]);
    a.vecMove(vd, vn);
    switch (decoded.laneType) {
    case SimdLaneType::F32x4:
    case SimdLaneType::I32x4:
      a.word(0x4E041C00u | (static_cast<uint32_t>(decoded.laneIndex) << 19) |
             (static_cast<uint32_t>(s) << 5) | vd); // INS vd.s[lane], ws
      break;
    case SimdLaneType::I16x8:
      a.word(0x4E021C00u | (static_cast<uint32_t>(decoded.laneIndex) << 18) |
             (static_cast<uint32_t>(s) << 5) | vd); // INS vd.h[lane], ws
      break;
    case SimdLaneType::U8x16:
      a.word(0x4E011C00u | (static_cast<uint32_t>(decoded.laneIndex) << 17) |
             (static_cast<uint32_t>(s) << 5) | vd); // INS vd.b[lane], ws
      break;
    }
    writeVec(planInst.defs[0], vd);
    return true;
  }
  case IrOpcode::SimdLoad: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(inst.imm, decoded)) {
      error = "native arm64 simd reg: invalid SimdLoad imm";
      return false;
    }
    const uint8_t addr = readAddrGpr(planInst.uses[0]);
    a.emitCheckSimdAddr(addr, decoded.alignExp);
    const uint8_t vd = targetVec(planInst.defs[0]);
    a.loadVecReg(vd, addr);
    writeVec(planInst.defs[0], vd);
    return true;
  }
  case IrOpcode::SimdStore: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(inst.imm, decoded)) {
      error = "native arm64 simd reg: invalid SimdStore imm";
      return false;
    }
    const uint8_t addr = readAddrGpr(planInst.uses[0]);
    const uint8_t vt = readVec(planInst.uses[1], VScratch0);
    a.emitCheckSimdAddr(addr, decoded.alignExp);
    a.storeVecReg(vt, addr);
    return true;
  }
  case IrOpcode::SimdUnary: {
    SimdOpImm<SimdUnaryOp> decoded{};
    if (!unpackSimdUnaryImm(inst.imm, decoded)) {
      error = "native arm64 simd reg: invalid SimdUnary imm";
      return false;
    }
    const uint8_t vn = readVec(planInst.uses[0], VScratch0);
    const uint8_t vd = targetVec(planInst.defs[0]);
    const uint32_t r = (static_cast<uint32_t>(vn) << 5) | vd;
    if (decoded.op == SimdUnaryOp::Not) {
      a.not16b(vd, vn);
    } else if (decoded.laneType == SimdLaneType::F32x4) {
      switch (decoded.op) {
      case SimdUnaryOp::Neg: a.word(0x6EA0F800u | r); break;
      case SimdUnaryOp::Abs: a.word(0x4EA0F800u | r); break;
      case SimdUnaryOp::Sqrt: a.word(0x6EA1F800u | r); a.canonicalizeF32x4(vd); break;
      case SimdUnaryOp::Floor: a.word(0x4E219800u | r); a.canonicalizeF32x4(vd); break;
      case SimdUnaryOp::Ceil: a.word(0x4EA18800u | r); a.canonicalizeF32x4(vd); break;
      case SimdUnaryOp::Trunc: a.word(0x4EA19800u | r); a.canonicalizeF32x4(vd); break;
      case SimdUnaryOp::Nearest: a.word(0x4E218800u | r); a.canonicalizeF32x4(vd); break;
      default: break;
      }
    } else {
      const uint32_t sz = neonSizeCode(decoded.laneType);
      switch (decoded.op) {
      case SimdUnaryOp::Neg: a.word(0x6E20B800u | (sz << 22) | r); break;
      case SimdUnaryOp::Abs:
        if (decoded.laneType != SimdLaneType::U8x16) {
          a.word(0x4E20B800u | (sz << 22) | r);
        } else {
          a.vecMove(vd, vn);
        }
        break;
      case SimdUnaryOp::SatNeg: a.word(0x6E207800u | (sz << 22) | r); break;
      case SimdUnaryOp::SatAbs: a.word(0x4E207800u | (sz << 22) | r); break;
      default: break;
      }
    }
    writeVec(planInst.defs[0], vd);
    return true;
  }
  case IrOpcode::SimdBinary: {
    SimdOpImm<SimdBinaryOp> decoded{};
    if (!unpackSimdBinaryImm(inst.imm, decoded)) {
      error = "native arm64 simd reg: invalid SimdBinary imm";
      return false;
    }
    const uint8_t vn = readVec(planInst.uses[0], VScratch0);
    const uint8_t vm = readVec(planInst.uses[1], VScratch1);
    const uint8_t vd = targetVec(planInst.defs[0]);
    const uint32_t r = (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd;
    if (decoded.op == SimdBinaryOp::And) {
      a.and16b(vd, vn, vm);
    } else if (decoded.op == SimdBinaryOp::Or) {
      a.orr16b(vd, vn, vm);
    } else if (decoded.op == SimdBinaryOp::Xor) {
      a.eor16b(vd, vn, vm);
    } else if (decoded.op == SimdBinaryOp::AndNot) {
      a.bic16b(vd, vn, vm);
    } else if (decoded.laneType == SimdLaneType::F32x4) {
      switch (decoded.op) {
      case SimdBinaryOp::Add: a.word(0x4E20D400u | r); a.canonicalizeF32x4(vd); break;
      case SimdBinaryOp::Sub: a.word(0x4EA0D400u | r); a.canonicalizeF32x4(vd); break;
      case SimdBinaryOp::Mul: a.word(0x6E20DC00u | r); a.canonicalizeF32x4(vd); break;
      case SimdBinaryOp::Div: a.word(0x6E20FC00u | r); a.canonicalizeF32x4(vd); break;
      case SimdBinaryOp::Min:
      case SimdBinaryOp::Max: {
        const bool isMax = decoded.op == SimdBinaryOp::Max;
        a.word((isMax ? 0x4E20F400u : 0x4EA0F400u) | (static_cast<uint32_t>(vm) << 16) |
               (static_cast<uint32_t>(vn) << 5) | VScratch2);
        a.dupImm32(VScratch3, 0u);
        a.fcmeq4s(VScratch4, vn, VScratch3);
        a.fcmeq4s(VScratch5, vm, VScratch3);
        a.and16b(VScratch4, VScratch4, VScratch5);
        if (isMax) {
          a.and16b(VScratch3, vn, vm);
        } else {
          a.orr16b(VScratch3, vn, vm);
        }
        a.bsl16b(VScratch4, VScratch3, VScratch2);
        a.fcmeq4s(VScratch2, vn, vn);
        a.fcmeq4s(VScratch3, vm, vm);
        a.and16b(VScratch2, VScratch2, VScratch3);
        a.dupImm32(VScratch3, SimdCanonicalF32NaNBits);
        a.bsl16b(VScratch2, VScratch4, VScratch3);
        a.orr16b(vd, VScratch2, VScratch2);
        break;
      }
      default: break;
      }
    } else {
      const uint32_t sz = neonSizeCode(decoded.laneType);
      const bool isUnsigned = decoded.laneType == SimdLaneType::U8x16;
      switch (decoded.op) {
      case SimdBinaryOp::Add: a.word(0x4E208400u | (sz << 22) | r); break;
      case SimdBinaryOp::Sub: a.word(0x6E208400u | (sz << 22) | r); break;
      case SimdBinaryOp::Mul: a.word(0x4E209C00u | (sz << 22) | r); break;
      case SimdBinaryOp::Min:
        a.word((isUnsigned ? 0x6E206C00u : 0x4E206C00u) | (sz << 22) | r);
        break;
      case SimdBinaryOp::Max:
        a.word((isUnsigned ? 0x6E206400u : 0x4E206400u) | (sz << 22) | r);
        break;
      case SimdBinaryOp::SatAdd:
        a.word((isUnsigned ? 0x6E200C00u : 0x4E200C00u) | (sz << 22) | r);
        break;
      case SimdBinaryOp::SatSub:
        a.word((isUnsigned ? 0x6E202C00u : 0x4E202C00u) | (sz << 22) | r);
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
        a.dupImm32(VScratch2, maskVal);
        a.and16b(VScratch1, vm, VScratch2);
        const uint32_t sr = (static_cast<uint32_t>(VScratch1) << 16) |
                            (static_cast<uint32_t>(vn) << 5) | vd;
        if (decoded.op == SimdBinaryOp::Shl) {
          a.word(0x6E204400u | (sz << 22) | sr);
        } else {
          a.word(0x6E20B800u | (sz << 22) | (static_cast<uint32_t>(VScratch1) << 5) | VScratch1);
          const uint32_t shBase = decoded.op == SimdBinaryOp::ShrS ? 0x4E204400u : 0x6E204400u;
          a.word(shBase | (sz << 22) | sr);
        }
        break;
      }
      default: break;
      }
    }
    writeVec(planInst.defs[0], vd);
    return true;
  }
  case IrOpcode::SimdTernary: {
    SimdOpImm<SimdTernaryOp> decoded{};
    if (!unpackSimdTernaryImm(inst.imm, decoded)) {
      error = "native arm64 simd reg: invalid SimdTernary imm";
      return false;
    }
    const uint8_t va = readVec(planInst.uses[0], VScratch1);
    const uint8_t vb = readVec(planInst.uses[1], VScratch2);
    const uint8_t vc = readVec(planInst.uses[2], VScratch3);
    const uint8_t dst = targetVec(planInst.defs[0]);
    const uint8_t acc = (dst != va && dst != vb) ? dst : VScratch0;
    a.vecMove(acc, vc);
    const uint32_t base = decoded.op == SimdTernaryOp::Fnma ? 0x4EA0CC00u : 0x4E20CC00u;
    a.word(base | (static_cast<uint32_t>(vb) << 16) | (static_cast<uint32_t>(va) << 5) | acc);
    a.canonicalizeF32x4(acc);
    writeVec(planInst.defs[0], acc);
    return true;
  }
  case IrOpcode::SimdCmp: {
    SimdOpImm<SimdCmpOp> decoded{};
    if (!unpackSimdCmpImm(inst.imm, decoded)) {
      error = "native arm64 simd reg: invalid SimdCmp imm";
      return false;
    }
    const uint8_t vn = readVec(planInst.uses[0], VScratch0);
    const uint8_t vm = readVec(planInst.uses[1], VScratch1);
    const uint8_t vd = targetVec(planInst.defs[0]);
    if (decoded.laneType == SimdLaneType::F32x4) {
      switch (decoded.op) {
      case SimdCmpOp::Eq: a.fcmeq4s(vd, vn, vm); break;
      case SimdCmpOp::Ne: a.fcmeq4s(vd, vn, vm); a.not16b(vd, vd); break;
      case SimdCmpOp::Gt: a.fcmgt4s(vd, vn, vm); break;
      case SimdCmpOp::Ge: a.fcmge4s(vd, vn, vm); break;
      case SimdCmpOp::Lt: a.fcmgt4s(vd, vm, vn); break;
      case SimdCmpOp::Le: a.fcmge4s(vd, vm, vn); break;
      }
    } else {
      const uint32_t sz = neonSizeCode(decoded.laneType);
      const bool isUnsigned = decoded.laneType == SimdLaneType::U8x16;
      const uint32_t gtOp = (isUnsigned ? 0x6E203400u : 0x4E203400u) | (sz << 22);
      const uint32_t geOp = (isUnsigned ? 0x6E203C00u : 0x4E203C00u) | (sz << 22);
      const uint32_t eqOp = 0x6E208C00u | (sz << 22);
      const uint32_t lr = (static_cast<uint32_t>(vm) << 16) | (static_cast<uint32_t>(vn) << 5) | vd;
      const uint32_t rl = (static_cast<uint32_t>(vn) << 16) | (static_cast<uint32_t>(vm) << 5) | vd;
      switch (decoded.op) {
      case SimdCmpOp::Eq: a.word(eqOp | lr); break;
      case SimdCmpOp::Ne: a.word(eqOp | lr); a.not16b(vd, vd); break;
      case SimdCmpOp::Gt: a.word(gtOp | lr); break;
      case SimdCmpOp::Ge: a.word(geOp | lr); break;
      case SimdCmpOp::Lt: a.word(gtOp | rl); break;
      case SimdCmpOp::Le: a.word(geOp | rl); break;
      }
    }
    writeVec(planInst.defs[0], vd);
    return true;
  }
  case IrOpcode::SimdShuffle: {
    const auto indices = unpackSimdShuffleImm(inst.imm);
    uint64_t lo = 0, hi = 0;
    for (size_t i = 0; i < 8; ++i) {
      lo |= static_cast<uint64_t>(indices[i]) << (i * 8);
      hi |= static_cast<uint64_t>(indices[i + 8]) << (i * 8);
    }
    const uint8_t vn = readVec(planInst.uses[0], VScratch0);
    const uint8_t vd = targetVec(planInst.defs[0]);
    a.movImm64(GprScratch0, lo);
    a.movImm64(GprScratch1, hi);
    a.word(0x4E081C00u | (static_cast<uint32_t>(GprScratch0) << 5) | VScratch1); // INS v1.d[0], x0
    a.word(0x4E181C00u | (static_cast<uint32_t>(GprScratch1) << 5) | VScratch1); // INS v1.d[1], x1
    a.tbl16b(vd, vn, VScratch1);
    writeVec(planInst.defs[0], vd);
    return true;
  }
  case IrOpcode::SimdSelect: {
    SimdLaneType laneType{};
    if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
      error = "native arm64 simd reg: invalid SimdSelect imm";
      return false;
    }
    const uint8_t va = readVec(planInst.uses[0], VScratch1);
    const uint8_t vb = readVec(planInst.uses[1], VScratch2);
    const uint8_t mask = readVec(planInst.uses[2], VScratch3);
    const uint8_t dst = targetVec(planInst.defs[0]);
    const uint8_t out = (dst != va && dst != vb) ? dst : VScratch0;
    a.vecMove(out, mask);
    a.bsl16b(out, va, vb);
    writeVec(planInst.defs[0], out);
    return true;
  }
  default:
    error = "native arm64 simd reg: unsupported opcode";
    return false;
  }
}

#else

void emitArm64VecFrameLoad(Arm64Emitter &, uint8_t, uint32_t) {
}
void emitArm64VecFrameStore(Arm64Emitter &, uint8_t, uint32_t) {
}
void emitArm64VecCopy(Arm64Emitter &, uint8_t, uint8_t) {
}
bool emitArm64SimdRegOp(Arm64Emitter &,
                        const IrInstruction &,
                        const RegAllocInstruction &,
                        const RegAllocFunctionPlan &,
                        uint32_t,
                        std::string &error) {
  error = "native arm64 simd reg ops require macOS arm64";
  return false;
}

#endif

} // namespace primec::native_emitter
