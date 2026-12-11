#include "operators/IrLowererPreciseMath.h"

#include <limits>
#include <vector>

namespace primec::ir_lowerer {

namespace {

// ln 2 split so that k * Ln2Hi is exact for |k| < 2^11 (fdlibm's split), and the parts of 1/ln 2.
constexpr double Ln2Hi = 6.93147180369123816490e-01;
constexpr double Ln2Lo = 1.90821492927058770002e-10;
constexpr double InvLn2 = 1.44269504088896338700e+00;
constexpr double Sqrt2 = 1.41421356237309514547e+00;
constexpr double Sqrt1Over2 = 7.07106781186547572737e-01;
// Adding and subtracting 1.5 * 2^52 rounds an f64 of magnitude below 2^51 to an integer.
constexpr double RoundShift = 6755399441055744.0;
constexpr double TwoPow32 = 4294967296.0;
constexpr double TwoPowMinus32 = 2.3283064365386962890625e-10;
// Dekker's split constant 2^27 + 1.
constexpr double SplitFactor = 134217729.0;
constexpr double ExpOverflow = 7.09782712893383973096e+02;
constexpr double ExpUnderflow = -7.45133219101941108420e+02;

// Jumps to the end when `cond` leaves 0 on the stack: the caller emits the comparison first.
struct BranchList {
  std::vector<size_t> jumps;
  void patchAll(MathEmitter &fe) {
    for (size_t jump : jumps) {
      fe.patch(jump);
    }
  }
};

// Multiplies `value` by 2^`exponent` for an integral f64 `exponent`, in steps of 2^32 and then of 2, so each
// step is exact for a normal result. Leaves `exponent` at 0.
void emitScaleByPowerOfTwo(MathEmitter &fe, int32_t valueLocal, int32_t exponentLocal) {
  struct Step {
    double limit;
    double factor;
    double count;
    bool up;
  };
  const Step steps[] = {{32.0, TwoPow32, 32.0, true},
                        {1.0, 2.0, 1.0, true},
                        {-32.0, TwoPowMinus32, 32.0, false},
                        {-1.0, 0.5, 1.0, false}};
  for (const Step &step : steps) {
    const size_t loopStart = fe.here();
    if (step.up) {
      // exponent >= limit, as !(exponent < limit)
      fe.load(exponentLocal).push(step.limit).cmpLt().pushI32(0).op(IrOpcode::CmpEqI32);
    } else {
      // exponent <= limit, as !(limit < exponent)
      fe.push(step.limit).load(exponentLocal).cmpLt().pushI32(0).op(IrOpcode::CmpEqI32);
    }
    const size_t exitJump = fe.jumpIfZero();
    fe.load(valueLocal).push(step.factor).mul().store(valueLocal);
    fe.load(exponentLocal).push(step.count);
    if (step.up) {
      fe.sub();
    } else {
      fe.add();
    }
    fe.store(exponentLocal).jumpTo(loopStart);
    fe.patch(exitJump);
  }
}

// Leaves the high part of `value` for Dekker's split in `hiLocal` and the rest in `loLocal`.
void emitSplit(MathEmitter &fe,
               const Int32ProviderFn &allocTempLocal,
               int32_t valueLocal,
               int32_t hiLocal,
               int32_t loLocal) {
  const int32_t scaled = allocTempLocal();
  fe.load(valueLocal).push(SplitFactor).mul().store(scaled);
  fe.load(scaled).load(scaled).load(valueLocal).sub().sub().store(hiLocal);
  fe.load(valueLocal).load(hiLocal).sub().store(loLocal);
}

// Horner's rule over `coefficients` (highest degree first) at the local `x`, left on the stack.
void emitHorner(MathEmitter &fe, int32_t xLocal, const std::vector<double> &coefficients) {
  fe.push(coefficients.front());
  for (size_t index = 1; index < coefficients.size(); ++index) {
    fe.load(xLocal).mul().push(coefficients[index]).add();
  }
}

} // namespace

void emitTwoProduct(MathEmitter &fe,
                    const Int32ProviderFn &allocTempLocal,
                    int32_t aLocal,
                    int32_t bLocal,
                    int32_t hiLocal,
                    int32_t loLocal) {
  const int32_t aHi = allocTempLocal();
  const int32_t aLo = allocTempLocal();
  const int32_t bHi = allocTempLocal();
  const int32_t bLo = allocTempLocal();
  emitSplit(fe, allocTempLocal, aLocal, aHi, aLo);
  emitSplit(fe, allocTempLocal, bLocal, bHi, bLo);
  fe.load(aLocal).load(bLocal).mul().store(hiLocal);
  // ((aHi * bHi - hi) + aHi * bLo + aLo * bHi) + aLo * bLo
  fe.load(aHi).load(bHi).mul().load(hiLocal).sub();
  fe.load(aHi).load(bLo).mul().add();
  fe.load(aLo).load(bHi).mul().add();
  fe.load(aLo).load(bLo).mul().add().store(loLocal);
}

void emitPreciseLog(MathEmitter &fe,
                    const Int32ProviderFn &allocTempLocal,
                    int32_t xLocal,
                    int32_t hiLocal,
                    int32_t loLocal) {
  BranchList done;
  fe.push(0.0).store(loLocal);

  // NaN and +inf are their own logs.
  fe.load(xLocal).store(hiLocal);
  fe.load(xLocal).load(xLocal).cmpNe().pushI32(0).op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());
  fe.load(xLocal)
      .push(std::numeric_limits<double>::max())
      .cmpGt()
      .pushI32(0)
      .op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());
  // A negative x has no log; zero's is -inf.
  fe.push(0.0).push(0.0).div().store(hiLocal);
  fe.load(xLocal).push(0.0).cmpLt().pushI32(0).op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());
  fe.push(-1.0).push(0.0).div().store(hiLocal);
  fe.load(xLocal).push(0.0).cmpEq().pushI32(0).op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());

  // x = m * 2^k with m in [sqrt(1/2), sqrt(2)]; every scaling is by a power of two, so exact.
  const int32_t m = allocTempLocal();
  const int32_t k = allocTempLocal();
  fe.load(xLocal).store(m).push(0.0).store(k);
  struct Reduce {
    double bound;
    bool whileAbove;
    double factor;
    double step;
  };
  const Reduce reductions[] = {{TwoPow32, true, TwoPowMinus32, 32.0},
                               {TwoPowMinus32, false, TwoPow32, -32.0},
                               {Sqrt2, true, 0.5, 1.0},
                               {Sqrt1Over2, false, 2.0, -1.0}};
  for (const Reduce &reduce : reductions) {
    const size_t loopStart = fe.here();
    if (reduce.whileAbove) {
      fe.push(reduce.bound).load(m).cmpLt();
    } else {
      fe.load(m).push(reduce.bound).cmpLt();
    }
    const size_t exitJump = fe.jumpIfZero();
    fe.load(m).push(reduce.factor).mul().store(m);
    fe.load(k).push(reduce.step).add().store(k).jumpTo(loopStart);
    fe.patch(exitJump);
  }

  // log(m) = 2 atanh(s) with s = f / (2 + f) and f = m - 1 (exact). s is kept as s + sLo.
  const int32_t f = allocTempLocal();
  const int32_t d = allocTempLocal();
  const int32_t dLo = allocTempLocal();
  const int32_t s = allocTempLocal();
  const int32_t sLo = allocTempLocal();
  const int32_t product = allocTempLocal();
  const int32_t productLo = allocTempLocal();
  const int32_t z = allocTempLocal();
  fe.load(m).push(1.0).sub().store(f);
  fe.push(2.0).load(f).add().store(d);
  fe.load(f).load(d).push(2.0).sub().sub().store(dLo);
  fe.load(f).load(d).div().store(s);
  emitTwoProduct(fe, allocTempLocal, s, d, product, productLo);
  // sLo = ((f - s * d) - s * dLo) / d, with f - s * d = (f - product) - productLo exactly.
  fe.load(f)
      .load(product)
      .sub()
      .load(productLo)
      .sub()
      .load(s)
      .load(dLo)
      .mul()
      .sub()
      .load(d)
      .div()
      .store(sLo);
  fe.load(s).load(s).mul().store(z);

  // The odd terms past 2s: 2 s^3 (1/3 + s^2/5 + ... + s^24/27).
  std::vector<double> tail;
  for (int n = 13; n >= 1; --n) {
    tail.push_back(2.0 / static_cast<double>(2 * n + 1));
  }
  const int32_t t = allocTempLocal();
  emitHorner(fe, z, tail);
  fe.load(z).mul().load(s).mul().store(t);

  // hi + lo = k Ln2Hi + 2s + (k Ln2Lo + 2 sLo + t); the first sum is done exactly.
  const int32_t a = allocTempLocal();
  const int32_t b = allocTempLocal();
  const int32_t sum = allocTempLocal();
  const int32_t bb = allocTempLocal();
  const int32_t err = allocTempLocal();
  fe.load(k).push(Ln2Hi).mul().store(a);
  fe.load(s).push(2.0).mul().store(b);
  fe.load(a).load(b).add().store(sum);
  fe.load(sum).load(a).sub().store(bb);
  fe.load(a).load(sum).load(bb).sub().sub().load(b).load(bb).sub().add().store(err);
  fe.load(err).load(k).push(Ln2Lo).mul().add().load(sLo).push(2.0).mul().add().load(t).add().store(
      err);
  fe.load(sum).load(err).add().store(hiLocal);
  fe.load(err).load(hiLocal).load(sum).sub().sub().store(loLocal);

  done.patchAll(fe);
}

void emitPreciseExp(MathEmitter &fe,
                    const Int32ProviderFn &allocTempLocal,
                    int32_t hiLocal,
                    int32_t loLocal,
                    int32_t outLocal) {
  BranchList done;
  // NaN stays NaN; past the range the result is +inf or 0.
  fe.load(hiLocal).store(outLocal);
  fe.load(hiLocal).load(hiLocal).cmpNe().pushI32(0).op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());
  fe.push(1.0).push(0.0).div().store(outLocal);
  fe.load(hiLocal).push(ExpOverflow).cmpGt().pushI32(0).op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());
  fe.push(0.0).store(outLocal);
  fe.load(hiLocal).push(ExpUnderflow).cmpLt().pushI32(0).op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());

  // k = round(hi / ln 2); r = hi - k ln 2 + lo, |r| <= ln(2) / 2 plus the correction.
  const int32_t k = allocTempLocal();
  const int32_t r = allocTempLocal();
  fe.load(hiLocal).push(InvLn2).mul().push(RoundShift).add().push(RoundShift).sub().store(k);
  fe.load(hiLocal)
      .load(k)
      .push(Ln2Hi)
      .mul()
      .sub()
      .load(k)
      .push(Ln2Lo)
      .mul()
      .sub()
      .load(loLocal)
      .add()
      .store(r);

  // exp(r) = 1 + r + r^2/2! + ... + r^13/13!; the last term is below 2^-60 for |r| <= 0.35.
  std::vector<double> taylor;
  double factorial = 1.0;
  for (int n = 1; n <= 13; ++n) {
    factorial *= static_cast<double>(n);
  }
  for (int n = 13; n >= 0; --n) {
    taylor.push_back(1.0 / factorial);
    factorial /= static_cast<double>(n == 0 ? 1 : n);
  }
  emitHorner(fe, r, taylor);
  fe.store(outLocal);
  emitScaleByPowerOfTwo(fe, outLocal, k);

  done.patchAll(fe);
}

void emitScaledSum(MathEmitter &fe,
                   const Int32ProviderFn &allocTempLocal,
                   int32_t hiLocal,
                   int32_t loLocal,
                   double scaleHi,
                   double scaleLo,
                   int32_t outLocal) {
  BranchList done;
  // A NaN or infinite log scales without the correction terms, which would turn inf into NaN.
  fe.load(hiLocal).push(scaleHi).mul().store(outLocal);
  fe.load(hiLocal).load(hiLocal).sub().push(0.0).cmpEq();
  done.jumps.push_back(fe.jumpIfZero());
  const int32_t scale = allocTempLocal();
  const int32_t product = allocTempLocal();
  const int32_t productLo = allocTempLocal();
  fe.push(scaleHi).store(scale);
  emitTwoProduct(fe, allocTempLocal, hiLocal, scale, product, productLo);
  fe.load(productLo)
      .load(hiLocal)
      .push(scaleLo)
      .mul()
      .add()
      .load(loLocal)
      .push(scaleHi)
      .mul()
      .add();
  fe.load(product).add().store(outLocal);
  done.patchAll(fe);
}

void emitPrecisePow(MathEmitter &fe,
                    const Int32ProviderFn &allocTempLocal,
                    int32_t baseLocal,
                    int32_t exponentLocal,
                    int32_t outLocal) {
  BranchList done;
  // pow(x, 0) and pow(1, y) are 1, NaN included, as in C.
  fe.push(1.0).store(outLocal);
  fe.load(exponentLocal).push(0.0).cmpEq().pushI32(0).op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());
  fe.load(baseLocal).push(1.0).cmpEq().pushI32(0).op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());
  // A NaN operand gives NaN.
  fe.load(baseLocal).load(exponentLocal).add().store(outLocal);
  fe.load(baseLocal)
      .load(baseLocal)
      .cmpNe()
      .load(exponentLocal)
      .load(exponentLocal)
      .cmpNe()
      .op(IrOpcode::AddI32);
  fe.pushI32(0).op(IrOpcode::CmpEqI32);
  done.jumps.push_back(fe.jumpIfZero());
  // A negative base takes a whole exponent, pow(-x, y) = pow(x, y) negated for an odd y, and gives NaN otherwise.
  // Past |y| = 2^53 every f64 is whole and even.
  const int32_t absBase = allocTempLocal();
  const int32_t negate = allocTempLocal();
  fe.load(baseLocal).store(absBase);
  fe.pushI32(0).store(negate);
  fe.load(baseLocal).push(0.0).cmpLt();
  const size_t notNegative = fe.jumpIfZero();
  fe.push(0.0).push(0.0).div().store(outLocal);
  fe.load(exponentLocal).push(9007199254740992.0).cmpLt();
  fe.load(exponentLocal)
      .push(-9007199254740992.0)
      .cmpGt()
      .op(IrOpcode::AddI32)
      .pushI32(2)
      .op(IrOpcode::CmpEqI32);
  const size_t hugeExponent = fe.jumpIfZero();
  fe.load(exponentLocal)
      .op(IrOpcode::ConvertF64ToI64)
      .op(IrOpcode::ConvertI64ToF64)
      .load(exponentLocal)
      .cmpEq();
  done.jumps.push_back(fe.jumpIfZero());
  fe.load(exponentLocal)
      .op(IrOpcode::ConvertF64ToI64)
      .op(IrOpcode::PushI64, 1)
      .op(IrOpcode::AndI64);
  fe.op(IrOpcode::PushI64, 1).op(IrOpcode::CmpEqI64).store(negate);
  fe.patch(hugeExponent);
  fe.load(baseLocal).neg().store(absBase);
  // pow(-1, y) is 1 for every whole y, infinite ones included.
  fe.push(1.0).store(outLocal);
  fe.load(absBase).push(1.0).cmpEq().pushI32(0).op(IrOpcode::CmpEqI32);
  const size_t minusOne = fe.jumpIfZero();
  fe.patch(notNegative);
  // A zero base gives +inf for a negative exponent and 0 otherwise.
  fe.load(baseLocal).push(0.0).cmpEq();
  const size_t notZeroBase = fe.jumpIfZero();
  fe.push(0.0).store(outLocal);
  fe.load(exponentLocal).push(0.0).cmpLt();
  done.jumps.push_back(fe.jumpIfZero());
  fe.push(1.0).push(0.0).div().store(outLocal);
  done.jumps.push_back(fe.jump());
  fe.patch(notZeroBase);

  // exp(y * log(x)) with y * log(x) kept as t + tLo; past |t| = 1000 the result overflows or underflows anyway.
  const int32_t logHi = allocTempLocal();
  const int32_t logLo = allocTempLocal();
  const int32_t t = allocTempLocal();
  const int32_t tLo = allocTempLocal();
  emitPreciseLog(fe, allocTempLocal, absBase, logHi, logLo);
  fe.load(exponentLocal).load(logHi).mul().store(t);
  fe.push(0.0).store(tLo);
  fe.load(t)
      .push(1000.0)
      .cmpLt()
      .load(t)
      .push(-1000.0)
      .cmpGt()
      .op(IrOpcode::AddI32)
      .pushI32(2)
      .op(IrOpcode::CmpEqI32);
  const size_t skipCorrection = fe.jumpIfZero();
  emitTwoProduct(fe, allocTempLocal, exponentLocal, logHi, t, tLo);
  fe.load(tLo).load(exponentLocal).load(logLo).mul().add().store(tLo);
  fe.patch(skipCorrection);
  emitPreciseExp(fe, allocTempLocal, t, tLo, outLocal);

  fe.patch(minusOne);
  fe.load(negate);
  done.jumps.push_back(fe.jumpIfZero());
  fe.load(outLocal).neg().store(outLocal);
  done.patchAll(fe);
}

} // namespace primec::ir_lowerer
