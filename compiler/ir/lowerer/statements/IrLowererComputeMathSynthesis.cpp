#include "statements/IrLowererComputeMathSynthesis.h"

#include "operators/IrLowererMathEmitter.h"
#include "operators/IrLowererPreciseMath.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace primec::ir_lowerer {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTau = 6.28318530717958647692;
constexpr double kHalfPi = 1.57079632679489661923;
constexpr double kLn2 = 0.693147180559945309417;
constexpr double kLog2EHi = 1.44269504088896340736;
constexpr double kLog2ELo = 2.0355273740931033e-17;

struct GpuMathFnBuilder {
  IrFunction fn;
  std::vector<IrValueType> localTypes;

  int32_t allocTemp(IrValueType type) {
    const int32_t idx = static_cast<int32_t>(localTypes.size());
    localTypes.push_back(type);
    return idx;
  }

  Int32ProviderFn f64Allocator() {
    return [this]() { return allocTemp(IrValueType::F64); };
  }

  void finalize() {
    fn.localTypes = localTypes;
    fn.hasTypedSignature = true;
    fn.returnType = IrValueType::F32;
    fn.metadata.effectMask = 0;
    fn.metadata.capabilityMask = 0;
    fn.metadata.schedulingScope = IrSchedulingScope::Default;
  }
};

void emitF64FloorToLocal(MathEmitter &fe, int32_t valueLocal, int32_t outLocal) {
  // Handle large finite values / NaN / inf directly: |x| >= 2^52 is already integral.
  fe.load(valueLocal).push(4503599627370496.0).cmpLt();
  const size_t checkNegLarge = fe.jumpIfZero();
  fe.load(valueLocal).push(-4503599627370496.0).cmpGt();
  const size_t checkPosLarge = fe.jumpIfZero();
  fe.load(valueLocal).op(IrOpcode::ConvertF64ToI64).op(IrOpcode::ConvertI64ToF64).store(outLocal);
  fe.load(outLocal).load(valueLocal).cmpGt();
  const size_t skipDec = fe.jumpIfZero();
  fe.load(outLocal).push(1.0).sub().store(outLocal);
  fe.patch(skipDec);
  const size_t done = fe.jump();
  fe.patch(checkNegLarge);
  fe.patch(checkPosLarge);
  fe.load(valueLocal).store(outLocal);
  fe.patch(done);
}

void emitSinCosF64(MathEmitter &fe,
                   const Int32ProviderFn &allocF64,
                   int32_t xLocal,
                   bool isCos,
                   int32_t outLocal) {
  const int32_t reduced = allocF64();
  const int32_t scale = allocF64();
  const int32_t fl = allocF64();
  const int32_t x2 = allocF64();
  const int32_t term = allocF64();
  const int32_t sum = allocF64();

  // Range reduce x into [-pi, pi] (for cos(x) = sin(x + pi/2)).
  fe.load(xLocal);
  if (isCos) {
    fe.push(kHalfPi).add();
  }
  fe.store(reduced);
  fe.load(reduced).push(kPi).add().push(kTau).div().store(scale);
  emitF64FloorToLocal(fe, scale, fl);
  fe.load(reduced).load(fl).push(kTau).mul().sub().store(reduced);

  // Use symmetry to fold into [-pi/2, pi/2].
  fe.load(reduced).push(kHalfPi).cmpGt();
  const size_t notGt = fe.jumpIfZero();
  fe.push(kPi).load(reduced).sub().store(reduced);
  const size_t folded1 = fe.jump();
  fe.patch(notGt);
  fe.load(reduced).push(-kHalfPi).cmpLt();
  const size_t folded2 = fe.jumpIfZero();
  fe.push(-kPi).load(reduced).sub().store(reduced);
  fe.patch(folded1);
  fe.patch(folded2);

  // sin(r) Taylor series through r^19 / 19! in f64 (full f32 accuracy over [-pi/2, pi/2]).
  fe.load(reduced).load(reduced).mul().store(x2);
  fe.load(reduced).store(term);
  fe.load(reduced).store(sum);
  for (int n = 1; n <= 9; ++n) {
    const double denom = static_cast<double>((2 * n) * (2 * n + 1));
    fe.load(term).load(x2).mul().neg().push(denom).div().store(term);
    fe.load(sum).load(term).add().store(sum);
  }
  fe.load(sum).store(outLocal);
}

void emitGpuMathBody(GpuMathOp op, IrFunction &outFn) {
  const GpuMathOpInfo &info = gpuMathOpInfo(op);
  GpuMathFnBuilder b;
  b.fn.name = std::string(info.irName);
  b.fn.parameterCount = info.arity;
  b.fn.parameterTypes.assign(info.arity, IrValueType::F32);
  b.localTypes.assign(info.arity, IrValueType::F32);

  MathEmitter fe(LocalInfo::ValueKind::Float64, b.fn.instructions);
  // Arguments arrive on the stack left-to-right; pop in reverse order into locals 0..arity-1.
  for (int32_t i = static_cast<int32_t>(info.arity) - 1; i >= 0; --i) {
    fe.store(i);
  }

  auto loadArgAsF64 = [&](int32_t idx, int32_t dstLocal) {
    fe.load(idx).op(IrOpcode::ConvertF32ToF64).store(dstLocal);
  };
  auto returnF64AsF32 = [&](int32_t srcLocal) {
    fe.load(srcLocal).op(IrOpcode::ConvertF64ToF32).op(IrOpcode::ReturnF32);
  };

  auto allocF64 = b.f64Allocator();

  switch (op) {
  case GpuMathOp::Sqrt: {
    const int32_t x = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    emitSqrtSeries(fe, allocF64, x, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Rsqrt: {
    const int32_t x = allocF64();
    const int32_t s = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    emitSqrtSeries(fe, allocF64, x, s);
    fe.push(1.0).load(s).div().store(out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Sin: {
    const int32_t x = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    emitSinCosF64(fe, allocF64, x, false, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Cos: {
    const int32_t x = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    emitSinCosF64(fe, allocF64, x, true, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Tan: {
    const int32_t x = allocF64();
    const int32_t s = allocF64();
    const int32_t c = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    emitSinCosF64(fe, allocF64, x, false, s);
    emitSinCosF64(fe, allocF64, x, true, c);
    fe.load(s).load(c).div().store(out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Asin: {
    const int32_t x = allocF64();
    const int32_t rad = allocF64();
    const int32_t root = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    fe.push(1.0).load(x).load(x).mul().sub().store(rad);
    emitSqrtSeries(fe, allocF64, rad, root);
    emitAtan2(fe, allocF64, x, root, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Acos: {
    const int32_t x = allocF64();
    const int32_t rad = allocF64();
    const int32_t root = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    fe.push(1.0).load(x).load(x).mul().sub().store(rad);
    emitSqrtSeries(fe, allocF64, rad, root);
    emitAtan2(fe, allocF64, root, x, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Atan: {
    const int32_t x = allocF64();
    const int32_t one = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    fe.push(1.0).store(one);
    emitAtan2(fe, allocF64, x, one, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Atan2: {
    const int32_t y = allocF64();
    const int32_t x = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, y);
    loadArgAsF64(1, x);
    emitAtan2(fe, allocF64, y, x, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Exp: {
    const int32_t x = allocF64();
    const int32_t zero = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    fe.push(0.0).store(zero);
    emitPreciseExp(fe, allocF64, x, zero, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Exp2: {
    const int32_t x = allocF64();
    const int32_t scaled = allocF64();
    const int32_t zero = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    fe.load(x).push(kLn2).mul().store(scaled);
    fe.push(0.0).store(zero);
    emitPreciseExp(fe, allocF64, scaled, zero, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Log: {
    const int32_t x = allocF64();
    const int32_t hi = allocF64();
    const int32_t lo = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    emitPreciseLog(fe, allocF64, x, hi, lo);
    fe.load(hi).load(lo).add().store(out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Log2: {
    const int32_t x = allocF64();
    const int32_t hi = allocF64();
    const int32_t lo = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    emitPreciseLog(fe, allocF64, x, hi, lo);
    emitScaledSum(fe, allocF64, hi, lo, kLog2EHi, kLog2ELo, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Pow: {
    const int32_t base = allocF64();
    const int32_t exp = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, base);
    loadArgAsF64(1, exp);
    emitPrecisePow(fe, allocF64, base, exp, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Floor: {
    const int32_t x = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    emitF64FloorToLocal(fe, x, out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Ceil: {
    const int32_t x = allocF64();
    const int32_t negX = allocF64();
    const int32_t fl = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    fe.load(x).neg().store(negX);
    emitF64FloorToLocal(fe, negX, fl);
    fe.load(fl).neg().store(out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Trunc: {
    const int32_t x = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    fe.load(x).push(4503599627370496.0).cmpLt();
    const size_t largePos = fe.jumpIfZero();
    fe.load(x).push(-4503599627370496.0).cmpGt();
    const size_t largeNeg = fe.jumpIfZero();
    fe.load(x).op(IrOpcode::ConvertF64ToI64).op(IrOpcode::ConvertI64ToF64).store(out);
    const size_t done = fe.jump();
    fe.patch(largePos);
    fe.patch(largeNeg);
    fe.load(x).store(out);
    fe.patch(done);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Round: {
    // Half away from zero (matches PrimeStruct /std/math/round and MSL metal::round).
    const int32_t x = allocF64();
    const int32_t absX = allocF64();
    const int32_t shifted = allocF64();
    const int32_t fl = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    fe.load(x).push(0.0).cmpLt();
    const size_t notNeg = fe.jumpIfZero();
    fe.load(x).neg().store(absX);
    const size_t gotAbs = fe.jump();
    fe.patch(notNeg);
    fe.load(x).store(absX);
    fe.patch(gotAbs);
    fe.load(absX).push(0.5).add().store(shifted);
    emitF64FloorToLocal(fe, shifted, fl);
    fe.load(x).push(0.0).cmpLt();
    const size_t posRet = fe.jumpIfZero();
    fe.load(fl).neg().store(out);
    const size_t done = fe.jump();
    fe.patch(posRet);
    fe.load(fl).store(out);
    fe.patch(done);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Fract: {
    const int32_t x = allocF64();
    const int32_t fl = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, x);
    emitF64FloorToLocal(fe, x, fl);
    fe.load(x).load(fl).sub().store(out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Abs: {
    fe.useFloatKind(LocalInfo::ValueKind::Float32);
    fe.load(0).push(0.0).cmpLt();
    const size_t isNonNeg = fe.jumpIfZero();
    fe.load(0).neg().op(IrOpcode::ReturnF32);
    fe.patch(isNonNeg);
    fe.load(0).op(IrOpcode::ReturnF32);
    break;
  }
  case GpuMathOp::Min: {
    fe.useFloatKind(LocalInfo::ValueKind::Float32);
    fe.load(0).load(1).cmpLt();
    const size_t takeB = fe.jumpIfZero();
    fe.load(0).op(IrOpcode::ReturnF32);
    fe.patch(takeB);
    fe.load(1).op(IrOpcode::ReturnF32);
    break;
  }
  case GpuMathOp::Max: {
    fe.useFloatKind(LocalInfo::ValueKind::Float32);
    fe.load(0).load(1).cmpGt();
    const size_t takeB = fe.jumpIfZero();
    fe.load(0).op(IrOpcode::ReturnF32);
    fe.patch(takeB);
    fe.load(1).op(IrOpcode::ReturnF32);
    break;
  }
  case GpuMathOp::Clamp: {
    fe.useFloatKind(LocalInfo::ValueKind::Float32);
    // max(min(x, hi), lo)
    const int32_t tmp = b.allocTemp(IrValueType::F32);
    fe.load(0).load(2).cmpLt();
    const size_t useHi = fe.jumpIfZero();
    fe.load(0).store(tmp);
    const size_t gotMin = fe.jump();
    fe.patch(useHi);
    fe.load(2).store(tmp);
    fe.patch(gotMin);
    fe.load(tmp).load(1).cmpGt();
    const size_t useLo = fe.jumpIfZero();
    fe.load(tmp).op(IrOpcode::ReturnF32);
    fe.patch(useLo);
    fe.load(1).op(IrOpcode::ReturnF32);
    break;
  }
  case GpuMathOp::Fma: {
    const int32_t a = allocF64();
    const int32_t bb = allocF64();
    const int32_t c = allocF64();
    const int32_t out = allocF64();
    loadArgAsF64(0, a);
    loadArgAsF64(1, bb);
    loadArgAsF64(2, c);
    fe.load(a).load(bb).mul().load(c).add().store(out);
    returnF64AsF32(out);
    break;
  }
  case GpuMathOp::Count:
    break;
  }

  b.finalize();
  outFn = std::move(b.fn);
}

} // namespace

void synthesizeGpuMathHelpers(
    IrModule &outModule,
    uint32_t usedMask,
    std::array<uint64_t, static_cast<size_t>(GpuMathOp::Count)> &fnIndicesOut) {
  fnIndicesOut.fill(0);
  if (usedMask == 0u) {
    return;
  }
  for (size_t i = 0; i < static_cast<size_t>(GpuMathOp::Count); ++i) {
    if ((usedMask & (1u << i)) == 0u) {
      continue;
    }
    IrFunction fn;
    emitGpuMathBody(static_cast<GpuMathOp>(i), fn);
    fnIndicesOut[i] = static_cast<uint64_t>(outModule.functions.size());
    outModule.functions.push_back(std::move(fn));
  }
}

} // namespace primec::ir_lowerer
