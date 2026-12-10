#include "WasmEmitterFloatText.h"
#include "WasmEmitterTextHeapParts.h"

namespace primec {
namespace wasm_float {

// `__pstext_f64_ok(address, count)` and `__pstext_parse_f64(address, count)` as functions of the module: the decimal
// text `[+-] digits [. digits] [e [+-] digits]` (or a fraction alone) converted as `strtod` converts it, correctly
// rounded to the nearest even double, whatever the number of digits. Text that is not exactly that, or a value too
// large for a double, is not ok.
//
// The digits (the first 768 significant ones, then one sticky digit for any non-zero rest) make the integer D with the
// decimal exponent X. The value D * 10^X is brought to a 64 bit quotient Q with a sticky bit and a binary exponent by
// exact bignum arithmetic (a product for X >= 0, a shifted division for X < 0), and Q is rounded to 53 bits, or fewer
// for a subnormal result.

namespace {

Ex i32Lit(int32_t value) {
  Ex e;
  e.code.push_back(0x41);
  appendS32Leb(value, e.code);
  return e;
}

Ex widen32(Ex a) {
  a.code.push_back(0xad);
  return a;
}

constexpr int64_t ScratchBytes = 4096;
constexpr int64_t SignificantDigits = 768;
constexpr int64_t ExponentLimit = 100000;

} // namespace

// parseCore(address, count, mode) -> mode 0: 1 when the text converts to a finite value, else 0; mode 1: the bits of
// the value (0 when the text does not convert).
WasmCodeBody buildParseCore(const WasmRuntimeContext &runtime) {
  Fn f(3);
  const Var address = f.param(0);
  const Var count = f.param(1);
  const Var mode = f.param(2);
  const Var scratch = f.local();
  const Var pointer = f.local();
  const Var i = f.local();
  const Var ch = f.local();
  const Var sign = f.local();
  const Var seenDigit = f.local();
  const Var started = f.local();
  const Var sig = f.local();
  const Var dropped = f.local();
  const Var frac = f.local();
  const Var sticky = f.local();
  const Var seenPoint = f.local();
  const Var expText = f.local();
  const Var expNegative = f.local();
  const Var expDigits = f.local();
  const Var good = f.local();
  const Var exp10 = f.local();
  const Var mag = f.local();
  const Var result = f.local();
  const Var lengthD = f.local();
  const Var lengthT = f.local();
  const Var shift = f.local();
  const Var q = f.local();
  const Var e2 = f.local();
  const Var sticky2 = f.local();
  const Var j = f.local();
  const Var big = f.local();
  const Var kept = f.local();
  const Var drop = f.local();
  const Var mant = f.local();
  const Var guard = f.local();
  const Var rest = f.local();
  const Var lead = f.local();
  const Var bitsOut = f.local();
  const Var done = f.local();

  const auto fl = [&](WasmFloatHelper helper) { return floatFn(runtime, helper); };
  const uint32_t setU64 = fl(WasmFloatHelper::BigSetU64);
  const uint32_t copyBig = fl(WasmFloatHelper::BigCopy);
  const uint32_t mulSmall = fl(WasmFloatHelper::BigMulSmall);
  const uint32_t addSmall = fl(WasmFloatHelper::BigAddSmall);
  const uint32_t subBig = fl(WasmFloatHelper::BigSub);
  const uint32_t cmpBig = fl(WasmFloatHelper::BigCmp);
  const uint32_t shlBig = fl(WasmFloatHelper::BigShl);
  const uint32_t shrBig = fl(WasmFloatHelper::BigShr);
  const uint32_t bitLen = fl(WasmFloatHelper::BigBitLen);
  const uint32_t mulPow10 = fl(WasmFloatHelper::BigMulPow10);

  f.iff(isZero(count), [&] { f.ret(lit(0)); });
  f.set(pointer,
        widen32(
            Fn::call(wasm_text::byteFn(runtime, WasmByteHelper::Span), {Ex(address), Ex(count)})));
  f.iff(isZero(pointer), [&] {
    f.setGlobal32(WasmGlobalTextRangeLow, Ex(count));
    f.setGlobal32(WasmGlobalTextRangeHigh, shru(count, 32));
    f.callVoid(wasm_heap::fn(runtime, WasmHeapHelper::Fault),
               {i32Lit(wasm_text::FaultTextRange), Ex(address)});
  });
  f.set(scratch,
        widen32(Fn::call(wasm_text::textFn(runtime, WasmTextHelper::MetaAlloc),
                         {wrapAddress(lit(ScratchBytes))})));
  const Ex D = Ex(scratch);
  const Ex T = add(scratch, BigStride);
  const Ex W = add(scratch, 2 * BigStride);

  // sign, digits, point
  f.set(i, lit(0));
  f.set(ch, load8(pointer));
  f.iff(eq(ch, '-'), [&] {
    f.set(sign, lit(1));
    f.set(i, lit(1));
  });
  f.iff(eq(ch, '+'), [&] { f.set(i, lit(1)); });
  f.whileLoop(ltu(i, count), [&] {
    f.set(ch, load8(add(pointer, i)));
    f.iff(
        leu(sub(ch, 48), 9),
        [&] {
          f.set(seenDigit, lit(1));
          f.iff(
              band(isZero(started), eq(ch, 48)),
              [&] { f.iff(seenPoint, [&] { f.set(frac, add(frac, 1)); }); },
              [&] {
                f.set(started, lit(1));
                f.iff(
                    lts(sig, SignificantDigits),
                    [&] {
                      f.callVoid(mulSmall, {D, lit(10)});
                      f.callVoid(addSmall, {D, sub(ch, 48)});
                      f.set(sig, add(sig, 1));
                      f.iff(seenPoint, [&] { f.set(frac, add(frac, 1)); });
                    },
                    [&] {
                      f.iff(ne(ch, 48), [&] { f.set(sticky, lit(1)); });
                      f.iff(isZero(seenPoint), [&] { f.set(dropped, add(dropped, 1)); });
                    });
              });
          f.set(i, add(i, 1));
        },
        [&] {
          f.iff(
              band(eq(ch, '.'), isZero(seenPoint)),
              [&] {
                f.set(seenPoint, lit(1));
                f.set(i, add(i, 1));
              },
              [&] { f.brk(); });
        });
  });
  f.set(good, Ex(seenDigit));
  // exponent
  f.iff(band(good, ltu(i, count)), [&] {
    f.set(ch, load8(add(pointer, i)));
    f.iff(bor(eq(ch, 'e'), eq(ch, 'E')), [&] {
      f.set(i, add(i, 1));
      f.iff(ltu(i, count), [&] {
        f.set(ch, load8(add(pointer, i)));
        f.iff(eq(ch, '-'), [&] {
          f.set(expNegative, lit(1));
          f.set(i, add(i, 1));
        });
        f.iff(eq(ch, '+'), [&] { f.set(i, add(i, 1)); });
      });
      f.whileLoop(ltu(i, count), [&] {
        f.set(ch, load8(add(pointer, i)));
        f.iff(gtu(sub(ch, 48), 9), [&] { f.brk(); });
        f.set(expText,
              pick(ltu(expText, ExponentLimit), add(mul(expText, 10), sub(ch, 48)), Ex(expText)));
        f.set(expDigits, add(expDigits, 1));
        f.set(i, add(i, 1));
      });
      f.iff(isZero(expDigits), [&] { f.set(good, lit(0)); });
    });
  });
  f.iff(ne(i, count), [&] { f.set(good, lit(0)); });

  // the value
  f.set(done, isZero(good));
  f.iff(band(good, isZero(started)), [&] {
    f.set(result, shl(sign, 63));
    f.set(done, lit(1));
  });
  f.iff(isZero(done), [&] {
    f.iff(sticky, [&] {
      f.callVoid(mulSmall, {D, lit(10)});
      f.callVoid(addSmall, {D, lit(1)});
      f.set(sig, add(sig, 1));
      f.set(frac, add(frac, 1));
    });
    f.set(exp10, add(sub(pick(expNegative, sub(0, expText), Ex(expText)), frac), dropped));
    f.set(mag, add(sig, exp10));
    f.iff(
        gts(mag, 310),
        [&] { f.set(good, lit(0)); },
        [&] {
          f.iff(
              lts(mag, -326),
              [&] { f.set(result, shl(sign, 63)); },
              [&] {
                f.set(lengthD, Fn::call(bitLen, {D}));
                f.iff(
                    ges(exp10, 0),
                    [&] {
                      f.callVoid(mulPow10, {D, Ex(exp10)});
                      f.set(lengthD, Fn::call(bitLen, {D}));
                      f.set(e2, sub(lengthD, 64));
                      f.iff(gts(lengthD, 64),
                            [&] { f.set(sticky2, Fn::call(shrBig, {D, sub(lengthD, 64)})); });
                      f.set(q,
                            bor(load32(add(D, 4)),
                                pick(gtu(load32(D), 1), shl(load32(add(D, 8)), 32), lit(0))));
                      f.iff(lts(lengthD, 64), [&] { f.set(q, shl(q, sub(64, lengthD))); });
                    },
                    [&] {
                      f.callVoid(setU64, {T, lit(1)});
                      f.callVoid(mulPow10, {T, sub(0, exp10)});
                      f.set(lengthT, Fn::call(bitLen, {T}));
                      f.set(shift, sub(add(63, lengthT), lengthD));
                      f.iff(
                          ges(shift, 0),
                          [&] { f.callVoid(shlBig, {D, Ex(shift)}); },
                          [&] { f.callVoid(shlBig, {T, sub(0, shift)}); });
                      f.callVoid(copyBig, {W, T});
                      f.callVoid(shlBig, {W, lit(63)});
                      f.set(j, lit(63));
                      f.whileLoop(ges(j, 0), [&] {
                        f.iff(ges(Fn::call(cmpBig, {D, W}), 0), [&] {
                          f.callVoid(subBig, {D, W});
                          f.set(q, bor(q, shl(lit(1), j)));
                        });
                        f.exec(Fn::call(shrBig, {W, lit(1)}));
                        f.set(j, sub(j, 1));
                      });
                      f.set(sticky2, ne(load32(D), 0));
                      f.set(e2, sub(0, shift));
                      f.set(lead, clz(q));
                      f.set(q, shl(q, lead));
                      f.set(e2, sub(e2, lead));
                    });
                // q has its top bit set: the value is q * 2^e2 (a sticky bit below it)
                f.set(big, add(e2, 63));
                f.iff(
                    gts(big, 1023),
                    [&] { f.set(good, lit(0)); },
                    [&] {
                      f.set(kept, pick(ges(big, -1022), lit(53), add(big, 1075)));
                      f.iff(
                          lts(kept, 0),
                          [&] { f.set(bitsOut, lit(0)); },
                          [&] {
                            f.set(drop, sub(64, kept));
                            f.set(mant, shru(shru(q, sub(drop, 1)), 1));
                            f.set(guard, band(shru(q, sub(drop, 1)), 1));
                            f.set(rest,
                                  bor(ne(band(q, sub(shl(lit(1), sub(drop, 1)), 1)), 0), sticky2));
                            f.iff(band(guard, bor(rest, band(mant, 1))),
                                  [&] { f.set(mant, add(mant, 1)); });
                            f.set(bitsOut,
                                  pick(ges(big, -1022),
                                       add(shl(add(big, 1022), 52), mant),
                                       Ex(mant)));
                          });
                      f.iff(geu(bitsOut, 0x7ff0000000000000LL), [&] { f.set(good, lit(0)); });
                      f.set(result, bor(bitsOut, shl(sign, 63)));
                    });
              });
        });
  });
  f.callVoid(wasm_text::textFn(runtime, WasmTextHelper::MetaFree),
             {wrapAddress(Ex(scratch)), wrapAddress(lit(ScratchBytes))});
  f.iff(isZero(good), [&] { f.ret(lit(0)); });
  f.ret(pick(mode, Ex(result), lit(1)));
  return f.finish(true);
}

// f64Ok(address, count) -> i64 and parseF64(address, count) -> f64: the core with mode 0 and mode 1.
WasmCodeBody buildParseEntry(const WasmRuntimeContext &runtime, bool wantValue) {
  WasmCodeBody body;
  wasm_heap::declareLocals(body, 0, 0);
  body.instructions.push_back(0x20);
  appendU32Leb(0, body.instructions);
  body.instructions.push_back(0x20);
  appendU32Leb(1, body.instructions);
  body.instructions.push_back(0x42);
  body.instructions.push_back(wantValue ? 0x01 : 0x00);
  body.instructions.push_back(0x10);
  appendU32Leb(floatFn(runtime, WasmFloatHelper::ParseCore), body.instructions);
  if (wantValue) {
    body.instructions.push_back(0xbf); // f64.reinterpret_i64
  }
  body.instructions.push_back(0x0b);
  return body;
}

} // namespace wasm_float
} // namespace primec
