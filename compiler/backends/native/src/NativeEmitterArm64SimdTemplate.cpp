#include "NativeEmitterArm64SimdTemplate.h"

#include "NativeEmitterArm64Simd.h"
#include "NativeEmitterInternals.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/IrSimdSemantics.h"

#include <array>
#include <cstdint>
#include <string>

namespace primec::native_emitter {

bool arm64ModuleUsesSimdMemory(const IrModule &module) {
  for (const IrFunction &fn : module.functions) {
    for (const IrInstruction &inst : fn.instructions) {
      if (inst.op == IrOpcode::SimdLoad || inst.op == IrOpcode::SimdStore) {
        return true;
      }
    }
  }
  return false;
}

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))

namespace {

// Offset of `RtState::reserved` in the writable data segment (zero-initialized, unused by PrimeRt.c).
// Holds a pointer to the lazily-allocated SIMD byte-allocation bounds table (64 KiB payload):
//   slot 0 (offset  0): u64 high-water entry count, u64 reserved (0)
//   slots 1..4 (offsets 16..79): 4-slot MRU cache of (u64 base, u64 requestedSize) pairs
//   slots 5..4095 (offsets 80..65535): main table of (u64 base, u64 requestedSize) pairs
constexpr uint32_t SimdAllocTableStateOffset = PRT_STATE_BYTES + 32;
constexpr uint64_t SimdAllocTableSlots = 4096;
constexpr uint64_t SimdAllocTableSlotBytes = 16;
constexpr uint64_t SimdAllocTableMruSlots = 4;
constexpr uint64_t SimdAllocTableMruOffset = SimdAllocTableSlotBytes;
constexpr uint64_t SimdAllocTableFirstEntrySlot = 1 + SimdAllocTableMruSlots;
constexpr uint64_t SimdAllocTableEntriesOffset =
    SimdAllocTableFirstEntrySlot * SimdAllocTableSlotBytes;
constexpr uint64_t SimdAllocTableMaxEntries = SimdAllocTableSlots - SimdAllocTableFirstEntrySlot;

static_assert(SimdAllocTableStateOffset < 4096, "offset fits in LDR/STR unsigned imm12");
static_assert(SimdAllocTableSlots * SimdAllocTableSlotBytes == 65536,
              "SIMD bounds table payload is exactly 64 KiB");
static_assert(SimdAllocTableFirstEntrySlot == 5, "slots 0..4 hold count + 4 MRU cache entries");
static_assert(SimdAllocTableMaxEntries == 4091, "main table holds 4091 entries");
static_assert(SimdAllocTableEntriesOffset == 80, "main table entries start at byte offset 80");
static_assert(SimdAllocTableMruOffset + (SimdAllocTableMruSlots * SimdAllocTableSlotBytes) <= 504,
              "MRU slots fit in LDP/STP signed imm7 offset");
static_assert(SimdAllocTableMaxEntries <= 4095, "max entries fits in CMP imm12");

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

class Arm64SimdTemplateAsm {
public:
  explicit Arm64SimdTemplateAsm(Arm64Emitter &emitter) : em_(emitter) {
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
  void popVec(uint8_t vt) {
    em_.flushValueStackCachePublic();
    word(0x3CC10780u | vt); // LDR qVt, [x28], #16
  }
  void pushVec(uint8_t vt) {
    em_.flushValueStackCachePublic();
    word(0x3C9F0F80u | vt); // STR qVt, [x28, #-16]!
  }
  void popGpr(uint8_t rt) {
    em_.flushValueStackCachePublic();
    word(0xF8410780u | rt); // LDR xRt, [x28], #16
  }
  void pushGpr(uint8_t rt) {
    em_.flushValueStackCachePublic();
    word(0xF81F0F80u | rt); // STR xRt, [x28, #-16]!
  }
  void loadVecReg(uint8_t vt, uint8_t rn) {
    word(0x3DC00000u | (static_cast<uint32_t>(rn) << 5) | vt);
  }
  void storeVecReg(uint8_t vt, uint8_t rn) {
    word(0x3D800000u | (static_cast<uint32_t>(rn) << 5) | vt);
  }
  void loadTablePtr(uint8_t rd) {
    em_.emitHeapStateAddressPublic(10);
    word(0xF9400000u | ((SimdAllocTableStateOffset / 8u) << 10) | (10u << 5) | rd);
  }
  void storeTablePtr(uint8_t rs) {
    em_.emitHeapStateAddressPublic(10);
    word(0xF9000000u | ((SimdAllocTableStateOffset / 8u) << 10) | (10u << 5) | rs);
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
  void strImm(uint8_t rt, uint8_t rn, uint32_t byteOffset) {
    word(0xF9000000u | ((byteOffset / 8u) << 10) | (static_cast<uint32_t>(rn) << 5) | rt);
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
  void addRegShift4(uint8_t rd, uint8_t rn, uint8_t rm) {
    word(0x8B001000u | (static_cast<uint32_t>(rm) << 16) | (static_cast<uint32_t>(rn) << 5) | rd);
  }
  size_t emitCbnz(uint8_t rt) {
    const size_t at = pos();
    word(0xB5000000u | rt);
    return at;
  }
  void patchCbnz(size_t at, size_t target, uint8_t rt) {
    const int32_t delta = static_cast<int32_t>(target) - static_cast<int32_t>(at);
    patch(at, 0xB5000000u | ((static_cast<uint32_t>(delta) & 0x7FFFFu) << 5) | rt);
  }

  void emitFaultExit() {
    movImm64(0, 3);
    movImm64(16, 1); // SYS_exit on macOS arm64
    word(0xD4001001u); // svc #0x80
  }

  // Ensure table exists in x11 (preserves x0, x1 on value stack if lazily allocating).
  void ensureTablePtr(uint8_t tableReg) {
    loadTablePtr(tableReg);
    const size_t haveTable = pos();
    word(0xB5000000u | tableReg); // CBNZ tableReg, haveTable
    pushGpr(0);
    pushGpr(1);
    movImm64(1, SimdAllocTableSlots);
    movImm64(2, HeapHeaderMagicBytes);
    em_.recordHeapAllocCallPublic(pos());
    word(0x94000000u); // BL (patched by emitHeapRuntime)
    // Store returned pointer into RtState::reserved and move to tableReg
    storeTablePtr(0);
    movReg(tableReg, 0);
    popGpr(1);
    popGpr(0);
    const size_t target = pos();
    const int32_t delta = static_cast<int32_t>(target) - static_cast<int32_t>(haveTable);
    patch(haveTable, 0xB5000000u | ((static_cast<uint32_t>(delta) & 0x7FFFFu) << 5) | tableReg);
  }

  void dupVec(SimdLaneType laneType, uint8_t vd, uint8_t wn) {
    const uint32_t imm5 = laneType == SimdLaneType::U8x16   ? 0x01u
                          : laneType == SimdLaneType::I16x8 ? 0x02u
                                                            : 0x04u;
    word(0x4E000C00u | (imm5 << 16) | (static_cast<uint32_t>(wn) << 5) | vd);
  }
  void dupImm32(uint8_t vd, uint32_t value, uint8_t scratchGpr = 9) {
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
  void canonicalizeF32x4(uint8_t vd) {
    fcmeq4s(6, vd, vd);
    dupImm32(5, SimdCanonicalF32NaNBits);
    bsl16b(6, vd, 5);
    orr16b(vd, 6, 6);
  }

  // Rotate (baseReg, sizeReg) into MRU slot 0, shifting slots 0..2 -> 1..3.
  // Clobbers x12, x13. Caller ensures tableReg, baseReg, sizeReg are not x12/x13.
  void emitInsertMru(uint8_t tableReg, uint8_t baseReg, uint8_t sizeReg) {
    for (uint64_t slot = SimdAllocTableMruSlots - 1; slot > 0; --slot) {
      const uint32_t srcOff = static_cast<uint32_t>(SimdAllocTableMruOffset + (slot - 1) * 16);
      const uint32_t dstOff = static_cast<uint32_t>(SimdAllocTableMruOffset + slot * 16);
      ldpImm(12, 13, tableReg, srcOff);
      stpImm(12, 13, tableReg, dstOff);
    }
    stpImm(baseReg, sizeReg, tableReg, static_cast<uint32_t>(SimdAllocTableMruOffset));
  }

  // Zero any MRU cache entry whose base matches ptrReg.
  // Clobbers x14.
  void emitInvalidateMru(uint8_t tableReg, uint8_t ptrReg) {
    for (uint64_t slot = 0; slot < SimdAllocTableMruSlots; ++slot) {
      const uint32_t off = static_cast<uint32_t>(SimdAllocTableMruOffset + slot * 16);
      ldrImm(14, tableReg, off);
      cmpReg(14, ptrReg);
      const size_t skip = emitBCond(CondNe);
      stpImm(31, 31, tableReg, off);
      patchBCond(skip, pos(), CondNe);
    }
  }

  // Clear matching entry in both the 4-slot MRU cache and the main table.
  // Preserves x0, x1, x2. Clobbers x10, x11, x12, x13, x14.
  void emitClearTableEntry(uint8_t ptrReg) {
    loadTablePtr(10);
    const size_t skipNoTable = emitCbz(10);
    emitInvalidateMru(10, ptrReg);
    ldrImm(11, 10, 0); // high-water count
    const size_t skipEmpty = emitCbz(11);
    addImm12(13, 10, static_cast<uint32_t>(SimdAllocTableEntriesOffset));
    const size_t loopHead = pos();
    ldrImm(14, 13, 0); // base
    cmpReg(14, ptrReg);
    const size_t notMatch = emitBCond(CondNe);
    stpImm(31, 31, 13, 0); // zero (base, size)
    const size_t cleared = emitB();
    patchBCond(notMatch, pos(), CondNe);
    addImm12(13, 13, static_cast<uint32_t>(SimdAllocTableSlotBytes));
    subsImm12(11, 11, 1);
    const size_t back = emitBCond(CondNe);
    patchBCond(back, loopHead, CondNe);
    const size_t done = pos();
    patchCbz(skipNoTable, done, 10);
    patchCbz(skipEmpty, done, 11);
    patchB(cleared, done);
  }

  // Insert (baseReg, sizeReg) into the first zeroed slot in 0..count-1 before growing count,
  // and warm MRU slot 0. Preserves tableReg (x11), baseReg (x0), sizeReg (x1).
  // Clobbers x12, x13, x14, x16.
  void emitInsertTableEntry(uint8_t tableReg, uint8_t baseReg, uint8_t sizeReg) {
    ldrImm(12, tableReg, 0); // high-water count
    addImm12(13, tableReg, static_cast<uint32_t>(SimdAllocTableEntriesOffset));
    movReg(14, 12); // remaining slots to inspect
    const size_t growEmpty = emitCbz(14);
    const size_t scanHead = pos();
    ldrImm(16, 13, 0); // base
    const size_t foundFree = emitCbz(16);
    addImm12(13, 13, static_cast<uint32_t>(SimdAllocTableSlotBytes));
    subsImm12(14, 14, 1);
    const size_t scanBack = emitBCond(CondNe);
    patchBCond(scanBack, scanHead, CondNe);

    const size_t growAt = pos();
    patchCbz(growEmpty, growAt, 14);
    cmpImm12(12, static_cast<uint32_t>(SimdAllocTableMaxEntries));
    const size_t skipFull = emitBCond(CondHs);
    addImm12(13, tableReg, static_cast<uint32_t>(SimdAllocTableEntriesOffset));
    addRegShift4(13, 13, 12);
    addImm12(12, 12, 1);
    strImm(12, tableReg, 0);

    const size_t writeAt = pos();
    patchCbz(foundFree, writeAt, 16);
    stpImm(baseReg, sizeReg, 13, 0);
    emitInsertMru(tableReg, baseReg, sizeReg);
    patchBCond(skipFull, pos(), CondHs);
  }

  void emitCheckSimdAddr(uint8_t addrReg, uint8_t alignExp) {
    // 1. NullPointer
    const size_t nullBr = emitCbz(addrReg);
    // 2. Misaligned
    size_t misalignBr = SIZE_MAX;
    const uint64_t alignMask = (uint64_t{1} << alignExp) - 1;
    if (alignMask != 0) {
      movImm64(11, alignMask);
      word(0xEA00001Fu | (11u << 16) | (static_cast<uint32_t>(addrReg) << 5)); // TST addr, mask
      const size_t okAlign = emitBCond(CondEq);
      misalignBr = emitB();
      patchBCond(okAlign, pos(), CondEq);
    }
    // 3. Load table pointer
    loadTablePtr(10); // x10 = tablePtr
    const size_t noTableBr = emitCbz(10);

    // 4. O(1) inline check against the 4-slot MRU cache
    std::array<size_t, SimdAllocTableMruSlots> mruHits{};
    for (uint64_t slot = 0; slot < SimdAllocTableMruSlots; ++slot) {
      const uint32_t off = static_cast<uint32_t>(SimdAllocTableMruOffset + slot * 16);
      ldpImm(14, 16, 10, off); // x14 = base, x16 = requestedSize
      subReg(17, addrReg, 14); // x17 = offset
      cmpReg(17, 16);          // offset vs size (invalid/zeroed slot has size=0 -> HS skips)
      const size_t nextMru = emitBCond(CondHs);
      subReg(17, 16, 17); // x17 = remaining
      cmpImm12(17, static_cast<uint32_t>(Simd128ByteSize));
      mruHits[slot] = emitBCond(CondHs);
      patchBCond(nextMru, pos(), CondHs);
    }

    // 5. MRU miss: scan main table entries (slots 5..5+count-1)
    ldrImm(11, 10, 0); // x11 = high-water count
    const size_t emptyTableBr = emitCbz(11);
    addImm12(13, 10, static_cast<uint32_t>(SimdAllocTableEntriesOffset));
    const size_t loopHead = pos();
    ldpImm(14, 16, 13, 0); // x14 = base, x16 = requestedSize
    subReg(17, addrReg, 14);
    cmpReg(17, 16);
    const size_t nextOut = emitBCond(CondHs);
    subReg(17, 16, 17);
    cmpImm12(17, static_cast<uint32_t>(Simd128ByteSize));
    const size_t nextShort = emitBCond(CondLo);

    // Hit in main table: promote (x14, x16) into MRU slot 0
    emitInsertMru(10, 14, 16);
    const size_t mainHitOk = emitB();

    const size_t nextIter = pos();
    patchBCond(nextOut, nextIter, CondHs);
    patchBCond(nextShort, nextIter, CondLo);
    addImm12(13, 13, static_cast<uint32_t>(SimdAllocTableSlotBytes));
    subsImm12(11, 11, 1);
    const size_t backBr = emitBCond(CondNe);
    patchBCond(backBr, loopHead, CondNe);

    const size_t faultAt = pos();
    patchCbz(nullBr, faultAt, addrReg);
    patchCbz(noTableBr, faultAt, 10);
    patchCbz(emptyTableBr, faultAt, 11);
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

bool emitArm64SimdAllocBytesTracked(Arm64Emitter &emitter) {
  Arm64SimdTemplateAsm a(emitter);
  emitter.emitPopRegPublic(1); // x1 = exact requested byte count
  a.pushGpr(1);                // save requested size
  a.pushGpr(1);                // arg for emitHeapAllocBytes
  emitter.emitHeapAllocBytes();
  emitter.emitPopRegPublic(0); // x0 = ptr
  a.popGpr(1);                 // x1 = requested size
  const size_t skipNull = a.emitCbz(0);
  a.ensureTablePtr(11);
  const size_t skipNoMem = a.emitCbz(11);
  a.emitInsertTableEntry(11, 0, 1);
  const size_t done = a.pos();
  a.patchCbz(skipNull, done, 0);
  a.patchCbz(skipNoMem, done, 11);
  emitter.emitPushRegPublic(0);
  return true;
}

bool emitArm64SimdFreeTracked(Arm64Emitter &emitter) {
  Arm64SimdTemplateAsm a(emitter);
  emitter.emitPopRegPublic(0); // x0 = ptr
  a.pushGpr(0);                // save ptr for emitHeapFree
  const size_t skipNull = a.emitCbz(0);
  a.emitClearTableEntry(0);
  a.patchCbz(skipNull, a.pos(), 0);
  emitter.emitHeapFree();
  return true;
}

bool emitArm64SimdReallocTracked(Arm64Emitter &emitter) {
  Arm64SimdTemplateAsm a(emitter);
  emitter.emitPopRegPublic(1); // x1 = newSize
  emitter.emitPopRegPublic(0); // x0 = oldPtr
  a.pushGpr(0);                // save oldPtr
  a.pushGpr(1);                // save newSize
  a.pushGpr(0);                // arg0 for emitHeapRealloc
  a.pushGpr(1);                // arg1 for emitHeapRealloc
  emitter.emitHeapRealloc();
  emitter.emitPopRegPublic(2); // x2 = newPtr
  a.popGpr(1);                 // x1 = newSize
  a.popGpr(0);                 // x0 = oldPtr
  // Invalidate old entry in both MRU cache and main table before inserting (newPtr, newSize).
  a.emitClearTableEntry(0);
  a.movReg(0, 2); // x0 = newPtr (preserved across lazy ensureTablePtr)
  const size_t skipInsert = a.emitCbz(0);
  a.ensureTablePtr(11);
  const size_t skipNoMem = a.emitCbz(11);
  a.emitInsertTableEntry(11, 0, 1);
  const size_t done = a.pos();
  a.patchCbz(skipInsert, done, 0);
  a.patchCbz(skipNoMem, done, 11);
  emitter.emitPushRegPublic(0);
  return true;
}

bool emitArm64SimdTemplateOp(Arm64Emitter &emitter,
                             const IrInstruction &inst,
                             bool /*simdMemoryTracked*/,
                             std::string &error) {
  Arm64SimdTemplateAsm a(emitter);
  switch (inst.op) {
  case IrOpcode::SimdSplat: {
    SimdLaneType laneType{};
    if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
      error = "native arm64 simd: invalid SimdSplat imm";
      return false;
    }
    a.popGpr(0);
    a.dupVec(laneType, 0, 0);
    a.pushVec(0);
    return true;
  }
  case IrOpcode::SimdExtractLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(inst.imm, decoded)) {
      error = "native arm64 simd: invalid SimdExtractLane imm";
      return false;
    }
    a.popVec(0);
    switch (decoded.laneType) {
    case SimdLaneType::F32x4:
    case SimdLaneType::I32x4:
      a.word(0x0E043C00u | (static_cast<uint32_t>(decoded.laneIndex) << 19)); // UMOV w0, v0.s[lane]
      break;
    case SimdLaneType::I16x8:
      a.word(0x4E022C00u | (static_cast<uint32_t>(decoded.laneIndex) << 18)); // SMOV x0, v0.h[lane]
      break;
    case SimdLaneType::U8x16:
      a.word(0x0E013C00u | (static_cast<uint32_t>(decoded.laneIndex) << 17)); // UMOV w0, v0.b[lane]
      break;
    }
    a.pushGpr(0);
    return true;
  }
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(inst.imm, decoded)) {
      error = "native arm64 simd: invalid SimdReplaceLane imm";
      return false;
    }
    a.popGpr(0);
    a.popVec(0);
    switch (decoded.laneType) {
    case SimdLaneType::F32x4:
    case SimdLaneType::I32x4:
      a.word(0x4E041C00u | (static_cast<uint32_t>(decoded.laneIndex) << 19)); // INS v0.s[lane], w0
      break;
    case SimdLaneType::I16x8:
      a.word(0x4E021C00u | (static_cast<uint32_t>(decoded.laneIndex) << 18)); // INS v0.h[lane], w0
      break;
    case SimdLaneType::U8x16:
      a.word(0x4E011C00u | (static_cast<uint32_t>(decoded.laneIndex) << 17)); // INS v0.b[lane], w0
      break;
    }
    a.pushVec(0);
    return true;
  }
  case IrOpcode::SimdLoad: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(inst.imm, decoded)) {
      error = "native arm64 simd: invalid SimdLoad imm";
      return false;
    }
    a.popGpr(0);
    a.emitCheckSimdAddr(0, decoded.alignExp);
    a.loadVecReg(0, 0);
    a.pushVec(0);
    return true;
  }
  case IrOpcode::SimdStore: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(inst.imm, decoded)) {
      error = "native arm64 simd: invalid SimdStore imm";
      return false;
    }
    a.popVec(0);
    a.popGpr(0);
    a.emitCheckSimdAddr(0, decoded.alignExp);
    a.storeVecReg(0, 0);
    return true;
  }
  case IrOpcode::SimdUnary: {
    SimdOpImm<SimdUnaryOp> decoded{};
    if (!unpackSimdUnaryImm(inst.imm, decoded)) {
      error = "native arm64 simd: invalid SimdUnary imm";
      return false;
    }
    a.popVec(0);
    if (decoded.op == SimdUnaryOp::Not) {
      a.not16b(0, 0);
    } else if (decoded.laneType == SimdLaneType::F32x4) {
      switch (decoded.op) {
      case SimdUnaryOp::Neg: a.word(0x6EA0F800u); break;
      case SimdUnaryOp::Abs: a.word(0x4EA0F800u); break;
      case SimdUnaryOp::Sqrt: a.word(0x6EA1F800u); a.canonicalizeF32x4(0); break;
      case SimdUnaryOp::Floor: a.word(0x4E219800u); a.canonicalizeF32x4(0); break;
      case SimdUnaryOp::Ceil: a.word(0x4EA18800u); a.canonicalizeF32x4(0); break;
      case SimdUnaryOp::Trunc: a.word(0x4EA19800u); a.canonicalizeF32x4(0); break;
      case SimdUnaryOp::Nearest: a.word(0x4E218800u); a.canonicalizeF32x4(0); break;
      default: break;
      }
    } else {
      const uint32_t sz = neonSizeCode(decoded.laneType);
      switch (decoded.op) {
      case SimdUnaryOp::Neg: a.word(0x6E20B800u | (sz << 22)); break;
      case SimdUnaryOp::Abs:
        if (decoded.laneType != SimdLaneType::U8x16) {
          a.word(0x4E20B800u | (sz << 22));
        }
        break;
      case SimdUnaryOp::SatNeg: a.word(0x6E207800u | (sz << 22)); break;
      case SimdUnaryOp::SatAbs: a.word(0x4E207800u | (sz << 22)); break;
      default: break;
      }
    }
    a.pushVec(0);
    return true;
  }
  case IrOpcode::SimdBinary: {
    SimdOpImm<SimdBinaryOp> decoded{};
    if (!unpackSimdBinaryImm(inst.imm, decoded)) {
      error = "native arm64 simd: invalid SimdBinary imm";
      return false;
    }
    a.popVec(1);
    a.popVec(0);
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
      case SimdBinaryOp::Add: a.word(0x4E21D400u); a.canonicalizeF32x4(0); break;
      case SimdBinaryOp::Sub: a.word(0x4EA1D400u); a.canonicalizeF32x4(0); break;
      case SimdBinaryOp::Mul: a.word(0x6E21DC00u); a.canonicalizeF32x4(0); break;
      case SimdBinaryOp::Div: a.word(0x6E21FC00u); a.canonicalizeF32x4(0); break;
      case SimdBinaryOp::Min:
      case SimdBinaryOp::Max: {
        const bool isMax = decoded.op == SimdBinaryOp::Max;
        a.word((isMax ? 0x4E21F400u : 0x4EA1F400u) | (0u << 5) | 2u);
        a.dupImm32(3, 0u);
        a.fcmeq4s(4, 0, 3);
        a.fcmeq4s(5, 1, 3);
        a.and16b(4, 4, 5);
        if (isMax) {
          a.and16b(3, 0, 1);
        } else {
          a.orr16b(3, 0, 1);
        }
        a.bsl16b(4, 3, 2);
        a.fcmeq4s(2, 0, 0);
        a.fcmeq4s(3, 1, 1);
        a.and16b(2, 2, 3);
        a.dupImm32(3, SimdCanonicalF32NaNBits);
        a.bsl16b(2, 4, 3);
        a.orr16b(0, 2, 2);
        break;
      }
      default: break;
      }
    } else {
      const uint32_t sz = neonSizeCode(decoded.laneType);
      const bool isUnsigned = decoded.laneType == SimdLaneType::U8x16;
      switch (decoded.op) {
      case SimdBinaryOp::Add: a.word(0x4E218400u | (sz << 22)); break;
      case SimdBinaryOp::Sub: a.word(0x6E218400u | (sz << 22)); break;
      case SimdBinaryOp::Mul: a.word(0x4E219C00u | (sz << 22)); break;
      case SimdBinaryOp::Min: a.word((isUnsigned ? 0x6E216C00u : 0x4E216C00u) | (sz << 22)); break;
      case SimdBinaryOp::Max: a.word((isUnsigned ? 0x6E216400u : 0x4E216400u) | (sz << 22)); break;
      case SimdBinaryOp::SatAdd: a.word((isUnsigned ? 0x6E210C00u : 0x4E210C00u) | (sz << 22)); break;
      case SimdBinaryOp::SatSub: a.word((isUnsigned ? 0x6E212C00u : 0x4E212C00u) | (sz << 22)); break;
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
        a.and16b(1, 1, 2);
        if (decoded.op == SimdBinaryOp::Shl) {
          a.word(0x6E214400u | (sz << 22));
        } else {
          a.word(0x6E20B800u | (sz << 22) | (1u << 5) | 1u); // NEG v1, v1
          const uint32_t shBase = decoded.op == SimdBinaryOp::ShrS ? 0x4E214400u : 0x6E214400u;
          a.word(shBase | (sz << 22));
        }
        break;
      }
      default: break;
      }
    }
    a.pushVec(0);
    return true;
  }
  case IrOpcode::SimdTernary: {
    SimdOpImm<SimdTernaryOp> decoded{};
    if (!unpackSimdTernaryImm(inst.imm, decoded)) {
      error = "native arm64 simd: invalid SimdTernary imm";
      return false;
    }
    a.popVec(0); // c (accumulator)
    a.popVec(2); // b
    a.popVec(1); // a
    a.word(decoded.op == SimdTernaryOp::Fnma ? 0x4EA2CC20u : 0x4E22CC20u);
    a.canonicalizeF32x4(0);
    a.pushVec(0);
    return true;
  }
  case IrOpcode::SimdCmp: {
    SimdOpImm<SimdCmpOp> decoded{};
    if (!unpackSimdCmpImm(inst.imm, decoded)) {
      error = "native arm64 simd: invalid SimdCmp imm";
      return false;
    }
    a.popVec(1);
    a.popVec(0);
    if (decoded.laneType == SimdLaneType::F32x4) {
      switch (decoded.op) {
      case SimdCmpOp::Eq: a.fcmeq4s(0, 0, 1); break;
      case SimdCmpOp::Ne: a.fcmeq4s(0, 0, 1); a.not16b(0, 0); break;
      case SimdCmpOp::Gt: a.fcmgt4s(0, 0, 1); break;
      case SimdCmpOp::Ge: a.fcmge4s(0, 0, 1); break;
      case SimdCmpOp::Lt: a.fcmgt4s(0, 1, 0); break;
      case SimdCmpOp::Le: a.fcmge4s(0, 1, 0); break;
      }
    } else {
      const uint32_t sz = neonSizeCode(decoded.laneType);
      const bool isUnsigned = decoded.laneType == SimdLaneType::U8x16;
      const uint32_t gtOp = (isUnsigned ? 0x6E203400u : 0x4E203400u) | (sz << 22);
      const uint32_t geOp = (isUnsigned ? 0x6E203C00u : 0x4E203C00u) | (sz << 22);
      switch (decoded.op) {
      case SimdCmpOp::Eq: a.word(0x6E218C00u | (sz << 22)); break;
      case SimdCmpOp::Ne: a.word(0x6E218C00u | (sz << 22)); a.not16b(0, 0); break;
      case SimdCmpOp::Gt: a.word(gtOp | (1u << 16)); break;
      case SimdCmpOp::Ge: a.word(geOp | (1u << 16)); break;
      case SimdCmpOp::Lt: a.word(gtOp | (1u << 5)); break;
      case SimdCmpOp::Le: a.word(geOp | (1u << 5)); break;
      }
    }
    a.pushVec(0);
    return true;
  }
  case IrOpcode::SimdShuffle: {
    const auto indices = unpackSimdShuffleImm(inst.imm);
    uint64_t lo = 0, hi = 0;
    for (size_t i = 0; i < 8; ++i) {
      lo |= static_cast<uint64_t>(indices[i]) << (i * 8);
      hi |= static_cast<uint64_t>(indices[i + 8]) << (i * 8);
    }
    a.popVec(0);
    a.movImm64(0, lo);
    a.movImm64(1, hi);
    a.word(0x4E081C01u); // INS v1.d[0], x0
    a.word(0x4E181C21u); // INS v1.d[1], x1
    a.tbl16b(0, 0, 1);
    a.pushVec(0);
    return true;
  }
  case IrOpcode::SimdSelect: {
    SimdLaneType laneType{};
    if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
      error = "native arm64 simd: invalid SimdSelect imm";
      return false;
    }
    a.popVec(0); // mask
    a.popVec(2); // b
    a.popVec(1); // a
    a.bsl16b(0, 1, 2);
    a.pushVec(0);
    return true;
  }
  default:
    error = "native arm64 simd: unsupported opcode";
    return false;
  }
}

#else

bool emitArm64SimdAllocBytesTracked(Arm64Emitter &) {
  return false;
}
bool emitArm64SimdFreeTracked(Arm64Emitter &) {
  return false;
}
bool emitArm64SimdReallocTracked(Arm64Emitter &) {
  return false;
}
bool emitArm64SimdTemplateOp(Arm64Emitter &, const IrInstruction &, bool, std::string &error) {
  error = "native arm64 simd template ops require macOS arm64";
  return false;
}

#endif

bool tryEmitArm64SimdTemplateHook(Arm64Emitter &emitter,
                                  const IrInstruction &inst,
                                  bool simdMemoryTracked,
                                  bool &handled,
                                  std::string &error) {
  handled = false;
  if (simdMemoryTracked) {
    if (inst.op == IrOpcode::HeapAllocBytes) {
      handled = true;
      return emitArm64SimdAllocBytesTracked(emitter);
    }
    if (inst.op == IrOpcode::HeapFree) {
      handled = true;
      return emitArm64SimdFreeTracked(emitter);
    }
    if (inst.op == IrOpcode::HeapRealloc) {
      handled = true;
      return emitArm64SimdReallocTracked(emitter);
    }
  }
  if (isSimdOpcode(inst.op)) {
    handled = true;
    return emitArm64SimdTemplateOp(emitter, inst, simdMemoryTracked, error);
  }
  return true;
}

bool arm64SimdPrologue(Arm64Emitter &emitter,
                       const IrModule &module,
                       const SsaModule *ssa,
                       size_t functionIndex,
                       bool isEntryFunction,
                       std::vector<size_t> &instOffsetsOut,
                       bool &handled,
                       std::string &error) {
  const bool moduleUsesSimdMem = arm64ModuleUsesSimdMemory(module);
  emitter.setSimdWideSlots(moduleUsesSimdMem);
  handled = false;
  if (module.functions.size() == 1 || !moduleUsesSimdMem) {
    if (!tryEmitArm64SimdFunction(emitter,
                                  ssa,
                                  functionIndex,
                                  module.functions[functionIndex].instructions.size(),
                                  isEntryFunction,
                                  instOffsetsOut,
                                  handled,
                                  error)) {
      return false;
    }
    if (handled) {
      return true;
    }
  }
  emitter.emitMovRegPublic(21, 27);
  return true;
}

} // namespace primec::native_emitter
