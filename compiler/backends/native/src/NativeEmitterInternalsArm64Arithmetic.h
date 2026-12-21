#pragma once

inline void Arm64Emitter::emitDup() {
  emitPopReg(0);
  emitPushReg(0);
  emitPushReg(0);
}

inline void Arm64Emitter::emitPop() {
  emitPopReg(0);
}

inline void Arm64Emitter::emitAdd() {
  emitBinaryOp(encodeAddReg(0, 1, 0));
}

inline void Arm64Emitter::emitSub() {
  emitBinaryOp(encodeSubReg(0, 1, 0));
}

inline void Arm64Emitter::emitMul() {
  emitBinaryOp(encodeMulReg(0, 1, 0));
}

// A zero divisor in `reg` is the VM's runtime fault; the check falls through to the division otherwise. `sdiv`/`udiv`
// answer 0 for a zero divisor, so without it the program would go on with a wrong value.
inline void Arm64Emitter::emitDivisorCheck(uint8_t reg) {
  emitCompareRegZero(reg);
  const size_t jumpNonZero = emitCondBranchPlaceholder(CondCode::Ne);
  emitFaultMessage("VM error: division by zero in IR\n");
  const size_t afterFault = currentWordIndex();
  patchCondBranch(jumpNonZero, static_cast<int32_t>(afterFault - jumpNonZero), CondCode::Ne);
}

inline void Arm64Emitter::emitDiv() {
  emitPopReg(0);
  emitPopReg(1);
  emitDivisorCheck(0);
  emit(encodeSdivReg(0, 1, 0));
  emitPushReg(0);
}

inline void Arm64Emitter::emitDivU() {
  emitPopReg(0);
  emitPopReg(1);
  emitDivisorCheck(0);
  emit(encodeUdivReg(0, 1, 0));
  emitPushReg(0);
}

inline void Arm64Emitter::emitNeg() {
  emitPopReg(0);
  emit(encodeSubReg(0, 31, 0));
  emitPushReg(0);
}

inline void Arm64Emitter::emitConvertI64ToI32() {
  emitPopReg(0);
  emit(arm64_pure::sextWord(0, 0));
  emitPushReg(0);
}

// x1 is the left operand and x0 the count or right operand. The register-form shifts (LSLV, LSRV, ASRV) take the
// count modulo the register width, as the IR defines it; the I32 shifts use the W form and sign-extend the result.
inline void Arm64Emitter::emitBitwise(IrOpcode op) {
  constexpr uint32_t Operands = (0u << 16) | (1u << 5) | 0u; // rd x0, rn x1, rm x0
  switch (op) {
  case IrOpcode::AndI32:
  case IrOpcode::AndI64:
    emitBinaryOp(0x8A000000u | Operands); // AND x0, x1, x0
    return;
  case IrOpcode::OrI32:
  case IrOpcode::OrI64:
    emitBinaryOp(0xAA000000u | Operands); // ORR x0, x1, x0
    return;
  case IrOpcode::XorI32:
  case IrOpcode::XorI64:
    emitBinaryOp(0xCA000000u | Operands); // EOR x0, x1, x0
    return;
  case IrOpcode::ShlI32:
    emitBinaryOp(0x1AC02000u | Operands); // LSLV w0, w1, w0
    emitConvertI64ToI32();
    return;
  case IrOpcode::ShrI32:
    emitBinaryOp(0x1AC02800u | Operands); // ASRV w0, w1, w0
    emitConvertI64ToI32();
    return;
  case IrOpcode::ShlI64:
    emitBinaryOp(0x9AC02000u | Operands); // LSLV x0, x1, x0
    return;
  case IrOpcode::ShrI64:
    emitBinaryOp(0x9AC02800u | Operands); // ASRV x0, x1, x0
    return;
  default:
    emitBinaryOp(0x9AC02400u | Operands); // LSRV x0, x1, x0 (ShrU64)
    return;
  }
}

inline void Arm64Emitter::emitAddF32() {
  emitFloatBinaryOp(IrOpcode::AddF32);
}

inline void Arm64Emitter::emitSubF32() {
  emitFloatBinaryOp(IrOpcode::SubF32);
}

inline void Arm64Emitter::emitMulF32() {
  emitFloatBinaryOp(IrOpcode::MulF32);
}

inline void Arm64Emitter::emitDivF32() {
  emitFloatBinaryOp(IrOpcode::DivF32);
}

inline void Arm64Emitter::emitNegF32() {
  emitFloatUnaryOp(false);
}

inline void Arm64Emitter::emitAddF64() {
  emitFloatBinaryOp(IrOpcode::AddF64);
}

inline void Arm64Emitter::emitSubF64() {
  emitFloatBinaryOp(IrOpcode::SubF64);
}

inline void Arm64Emitter::emitMulF64() {
  emitFloatBinaryOp(IrOpcode::MulF64);
}

inline void Arm64Emitter::emitDivF64() {
  emitFloatBinaryOp(IrOpcode::DivF64);
}

inline void Arm64Emitter::emitNegF64() {
  emitFloatUnaryOp(true);
}

// The hardware fused multiply-add, so the result has the bits of std::fma (the VM's evaluation). Operands: a is
// pushed first and c is on top.
inline void Arm64Emitter::emitFma(bool isF64) {
  emitPopReg(0); // c
  emitPopReg(1); // b
  emitPopReg(2); // a
  if (isF64) {
    emit(encodeFmovDX(0, 2));
    emit(encodeFmovDX(1, 1));
    emit(encodeFmovDX(2, 0));
    emit(kFmaddD0D0D1D2);
    emit(encodeFmovXD(0, 0));
  } else {
    emit(encodeFmovSW(0, 2));
    emit(encodeFmovSW(1, 1));
    emit(encodeFmovSW(2, 0));
    emit(kFmaddS0S0S1S2);
    emit(encodeFmovWS(0, 0));
  }
  emitPushReg(0);
}

inline void Arm64Emitter::emitCmpEq() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpEqI64));
}

inline void Arm64Emitter::emitCmpNe() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpNeI64));
}

inline void Arm64Emitter::emitCmpLt() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpLtI64));
}

inline void Arm64Emitter::emitCmpLe() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpLeI64));
}

inline void Arm64Emitter::emitCmpGt() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpGtI64));
}

inline void Arm64Emitter::emitCmpGe() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpGeI64));
}

inline void Arm64Emitter::emitCmpLtU() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpLtU64));
}

inline void Arm64Emitter::emitCmpLeU() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpLeU64));
}

inline void Arm64Emitter::emitCmpGtU() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpGtU64));
}

inline void Arm64Emitter::emitCmpGeU() {
  emitCompareAndPush(conditionOf(IrOpcode::CmpGeU64));
}

inline void Arm64Emitter::emitCmpEqF32() {
  emitCompareAndPushFloat(IrOpcode::CmpEqF32);
}

inline void Arm64Emitter::emitCmpNeF32() {
  emitCompareAndPushFloat(IrOpcode::CmpNeF32);
}

inline void Arm64Emitter::emitCmpLtF32() {
  emitCompareAndPushFloat(IrOpcode::CmpLtF32);
}

inline void Arm64Emitter::emitCmpLeF32() {
  emitCompareAndPushFloat(IrOpcode::CmpLeF32);
}

inline void Arm64Emitter::emitCmpGtF32() {
  emitCompareAndPushFloat(IrOpcode::CmpGtF32);
}

inline void Arm64Emitter::emitCmpGeF32() {
  emitCompareAndPushFloat(IrOpcode::CmpGeF32);
}

inline void Arm64Emitter::emitCmpEqF64() {
  emitCompareAndPushFloat(IrOpcode::CmpEqF64);
}

inline void Arm64Emitter::emitCmpNeF64() {
  emitCompareAndPushFloat(IrOpcode::CmpNeF64);
}

inline void Arm64Emitter::emitCmpLtF64() {
  emitCompareAndPushFloat(IrOpcode::CmpLtF64);
}

inline void Arm64Emitter::emitCmpLeF64() {
  emitCompareAndPushFloat(IrOpcode::CmpLeF64);
}

inline void Arm64Emitter::emitCmpGtF64() {
  emitCompareAndPushFloat(IrOpcode::CmpGtF64);
}

inline void Arm64Emitter::emitCmpGeF64() {
  emitCompareAndPushFloat(IrOpcode::CmpGeF64);
}

inline void Arm64Emitter::emitConvertI32ToF32() {
  emitConvertIntToFloat(IrOpcode::ConvertI32ToF32);
}

inline void Arm64Emitter::emitConvertI32ToF64() {
  emitConvertIntToFloat(IrOpcode::ConvertI32ToF64);
}

inline void Arm64Emitter::emitConvertI64ToF32() {
  emitConvertIntToFloat(IrOpcode::ConvertI64ToF32);
}

inline void Arm64Emitter::emitConvertI64ToF64() {
  emitConvertIntToFloat(IrOpcode::ConvertI64ToF64);
}

inline void Arm64Emitter::emitConvertU64ToF32() {
  emitConvertIntToFloat(IrOpcode::ConvertU64ToF32);
}

inline void Arm64Emitter::emitConvertU64ToF64() {
  emitConvertIntToFloat(IrOpcode::ConvertU64ToF64);
}

inline void Arm64Emitter::emitConvertF32ToI32() {
  emitConvertFloatToInt(IrOpcode::ConvertF32ToI32);
}

inline void Arm64Emitter::emitConvertF32ToI64() {
  emitConvertFloatToInt(IrOpcode::ConvertF32ToI64);
}

inline void Arm64Emitter::emitConvertF32ToU64() {
  emitConvertFloatToInt(IrOpcode::ConvertF32ToU64);
}

inline void Arm64Emitter::emitConvertF64ToI32() {
  emitConvertFloatToInt(IrOpcode::ConvertF64ToI32);
}

inline void Arm64Emitter::emitConvertF64ToI64() {
  emitConvertFloatToInt(IrOpcode::ConvertF64ToI64);
}

inline void Arm64Emitter::emitConvertF64ToU64() {
  emitConvertFloatToInt(IrOpcode::ConvertF64ToU64);
}

inline void Arm64Emitter::emitConvertF32ToF64() {
  emitConvertFloatToFloat(IrOpcode::ConvertF32ToF64);
}

inline void Arm64Emitter::emitConvertF64ToF32() {
  emitConvertFloatToFloat(IrOpcode::ConvertF64ToF32);
}

inline size_t Arm64Emitter::emitJumpPlaceholder() {
  flushValueStackCache();
  size_t index = currentWordIndex();
  emit(encodeB(0));
  return index;
}

inline size_t Arm64Emitter::emitCallPlaceholder() {
  flushValueStackCache();
  size_t index = currentWordIndex();
  emit(encodeBl(0));
  return index;
}

inline size_t Arm64Emitter::emitJumpIfZeroPlaceholder() {
  emitPopReg(0);
  emitCompareRegZero(0);
  return emitFarCondBranchPlaceholder(CondCode::Eq);
}

inline void Arm64Emitter::patchJump(size_t index, int32_t offsetWords) {
  patchWord(index, encodeB(offsetWords));
}

inline void Arm64Emitter::patchCall(size_t index, int32_t offsetWords) {
  patchWord(index, encodeBl(offsetWords));
}

inline void Arm64Emitter::patchJumpIfZero(size_t index, int32_t offsetWords) {
  patchFarCondBranch(index, offsetWords, CondCode::Eq);
}

inline void Arm64Emitter::emitPushReg0() {
  emitPushReg(0);
}

inline void Arm64Emitter::emitBinaryOp(uint32_t opWord) {
  emitPopReg(0);
  emitPopReg(1);
  emit(opWord);
  emitPushReg(0);
}

inline void Arm64Emitter::emitFloatBinaryOp(IrOpcode op) {
  const bool isF64 = arm64_pure::isF64Opcode(op);
  emitPopReg(0);
  emitPopReg(1);
  if (isF64) {
    emit(encodeFmovDX(0, 1));
    emit(encodeFmovDX(1, 0));
    emit(arm64_pure::floatBinaryWord(op, 0, 0, 1));
    emit(encodeFmovXD(0, 0));
  } else {
    emit(encodeFmovSW(0, 1));
    emit(encodeFmovSW(1, 0));
    emit(arm64_pure::floatBinaryWord(op, 0, 0, 1));
    emit(encodeFmovWS(0, 0));
  }
  emitPushReg(0);
}

inline void Arm64Emitter::emitFloatUnaryOp(bool isF64) {
  emitPopReg(0);
  if (isF64) {
    emit(encodeFmovDX(0, 0));
    emit(arm64_pure::floatNegWord(true, 0, 0));
    emit(encodeFmovXD(0, 0));
  } else {
    emit(encodeFmovSW(0, 0));
    emit(arm64_pure::floatNegWord(false, 0, 0));
    emit(encodeFmovWS(0, 0));
  }
  emitPushReg(0);
}

inline Arm64Emitter::CondCode Arm64Emitter::conditionOf(IrOpcode op) {
  arm64_pure::CompareKind kind;
  arm64_pure::compareKind(op, kind);
  return static_cast<CondCode>(kind.cond);
}

// The condition codes of a float comparison (MI for less-than, LS for less-or-equal) make every comparison but != false
// on a NaN, as on the VM (arm64_pure::CompareKind).
inline void Arm64Emitter::emitCompareAndPushFloat(IrOpcode op) {
  arm64_pure::CompareKind kind;
  arm64_pure::compareKind(op, kind);
  emitPopReg(0);
  emitPopReg(1);
  if (kind.isF64) {
    emit(encodeFmovDX(0, 1));
    emit(encodeFmovDX(1, 0));
  } else {
    emit(encodeFmovSW(0, 1));
    emit(encodeFmovSW(1, 0));
  }
  emit(arm64_pure::floatCompareWord(kind.isF64, 0, 1, false));
  emitCompareFlagsAndPush(static_cast<CondCode>(kind.cond));
}

inline void Arm64Emitter::emitConvertIntToFloat(IrOpcode op) {
  const bool toF64 = op == IrOpcode::ConvertI32ToF64 || op == IrOpcode::ConvertI64ToF64 ||
                     op == IrOpcode::ConvertU64ToF64;
  emitPopReg(0);
  emit(arm64_pure::intToFloatWord(op, 0, 0));
  if (toF64) {
    emit(encodeFmovXD(0, 0));
  } else {
    emit(encodeFmovWS(0, 0));
  }
  emitPushReg(0);
}

// The conversion rule is arm64_pure::floatToIntWord's. An f32 widens to f64 first (exact), so one word serves both.
inline void Arm64Emitter::emitConvertFloatToInt(IrOpcode op) {
  emitPopReg(0);
  if (arm64_pure::floatToIntIsF64(op)) {
    emit(encodeFmovDX(0, 0));
  } else {
    emit(encodeFmovSW(0, 0));
    emit(arm64_pure::floatToFloatWord(IrOpcode::ConvertF32ToF64, 0, 0));
  }
  emit(arm64_pure::floatToIntWord(op, true, 0, 0));
  if (arm64_pure::floatToIntIsI32(op)) {
    emit(arm64_pure::sextWord(0, 0));
  }
  emitPushReg(0);
}

inline void Arm64Emitter::emitConvertFloatToFloat(IrOpcode op) {
  emitPopReg(0);
  if (op == IrOpcode::ConvertF64ToF32) {
    emit(encodeFmovDX(0, 0));
    emit(arm64_pure::floatToFloatWord(op, 0, 0));
    emit(encodeFmovWS(0, 0));
  } else {
    emit(encodeFmovSW(0, 0));
    emit(arm64_pure::floatToFloatWord(op, 0, 0));
    emit(encodeFmovXD(0, 0));
  }
  emitPushReg(0);
}

inline void Arm64Emitter::emitCompareRegZero(uint8_t reg) {
  emit(encodeSubsReg(31, reg, 31));
}

inline void Arm64Emitter::emitCompareReg(uint8_t left, uint8_t right) {
  emit(encodeSubsReg(31, left, right));
}

inline size_t Arm64Emitter::emitCondBranchPlaceholder(CondCode cond) {
  flushValueStackCache();
  size_t index = currentWordIndex();
  emit(encodeBCond(0, static_cast<uint8_t>(cond)));
  return index;
}

inline void Arm64Emitter::patchCondBranch(size_t index, int32_t offsetWords, CondCode cond) {
  patchWord(index, encodeBCond(offsetWords, static_cast<uint8_t>(cond)));
}

inline size_t Arm64Emitter::emitFarCondBranchPlaceholder(CondCode cond) {
  flushValueStackCache();
  size_t index = currentWordIndex();
  emit(encodeBCond(0, static_cast<uint8_t>(cond)));
  emit(encodeB(0));
  return index;
}

inline void Arm64Emitter::patchFarCondBranch(size_t index, int32_t offsetWords, CondCode cond) {
  constexpr int32_t kMinCond = -(1 << 18);
  constexpr int32_t kMaxCond = (1 << 18) - 1;
  if (offsetWords >= kMinCond && offsetWords <= kMaxCond) {
    patchWord(index, encodeBCond(offsetWords, static_cast<uint8_t>(cond)));
    patchWord(index + 1, encodeB(1));
    return;
  }
  CondCode inverted = invertCond(cond);
  patchWord(index, encodeBCond(2, static_cast<uint8_t>(inverted)));
  patchWord(index + 1, encodeB(offsetWords - 1));
}

inline size_t Arm64Emitter::emitCbzPlaceholder(uint8_t reg) {
  size_t index = currentWordIndex();
  emit(encodeCbz(reg, 0));
  return index;
}

inline void Arm64Emitter::patchCbz(size_t index, uint8_t reg, int32_t offsetWords) {
  patchWord(index, encodeCbz(reg, offsetWords));
}

inline void Arm64Emitter::emitCompareAndPush(CondCode cond) {
  emitPopReg(0);
  emitPopReg(1);
  emit(encodeSubsReg(31, 1, 0));
  emitCompareFlagsAndPush(cond);
}

// Pushes 1 when the flags satisfy `cond`, else 0: `cset x0, cond` (csinc x0, xzr, xzr, !cond).
inline void Arm64Emitter::emitCompareFlagsAndPush(CondCode cond) {
  emit(0x9A9F07E0u | (static_cast<uint32_t>(invertCond(cond)) << 12));
  emitPushReg(0);
}

inline bool Arm64Emitter::tryEmitImmediateOperand(IrOpcode op, uint64_t constant) {
  const bool isAdd = op == IrOpcode::AddI32 || op == IrOpcode::AddI64;
  const bool isSub = op == IrOpcode::SubI32 || op == IrOpcode::SubI64;
  CondCode cond = CondCode::Eq;
  if (!isAdd && !isSub) {
    arm64_pure::CompareKind kind;
    if (!arm64_pure::compareKind(op, kind) || kind.isFloat) {
      return false;
    }
    cond = static_cast<CondCode>(kind.cond);
  }
  uint16_t imm = 0;
  bool shifted = false;
  const uint64_t negated = 0 - constant;
  if (isAdd || isSub) {
    if (constant == 0) {
      return true; // the operand stays as it is
    }
    uint32_t base = 0;
    if (addSubImmediate(constant, imm, shifted)) {
      base = isAdd ? AddImmBase : SubImmBase;
    } else if (addSubImmediate(negated, imm, shifted)) {
      base = isAdd ? SubImmBase : AddImmBase;
    } else {
      return false;
    }
    emitPopReg(0);
    emit(encodeAddSubImm(base, 0, 0, imm, shifted));
    emitPushReg(0);
    return true;
  }
  // x - c and x + (-c) set the same flags for every c but 0 and the most negative value, so CMN of
  // the negated constant stands in for CMP when only the negation fits.
  uint32_t base = 0;
  if (addSubImmediate(constant, imm, shifted)) {
    base = SubsImmBase;
  } else if (constant != (uint64_t{1} << 63) && addSubImmediate(negated, imm, shifted)) {
    base = AddsImmBase;
  } else {
    return false;
  }
  emitPopReg(0);
  emit(encodeAddSubImm(base, 31, 0, imm, shifted));
  emitCompareFlagsAndPush(cond);
  return true;
}
