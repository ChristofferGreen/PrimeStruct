#include "WasmEmitterFloatText.h"
#include "WasmEmitterTextHeapParts.h"

namespace primec {
namespace wasm_float {

// `__pstext_format_f64(value, style, precision, destination, capacity)` as a function of the module: the text of the
// f64 that `std::to_chars` makes on the VM, written to the destination when the capacity holds it, and its length (-1 for
// a precision or a style it does not answer). Styles: 0 shortest round trip as an f64, 1 fixed and 2 scientific with
// `precision` digits, 3 shortest round trip as an f32.
//
// The digits come from exact bignum arithmetic (Steele and White, Burger and Dybvig): the value is R / S with the
// half-gaps M+ and M- to its neighbours, and each round makes one digit by repeated subtraction. The shortest style
// stops at the first digit that leaves the value within the gaps (the closest one, a tie to the even digit); the fixed
// and scientific styles make the requested number of digits and round half to even on the exact remainder. The plain
// style then chooses scientific only when it is shorter than fixed, as the C++ library does.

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

constexpr int64_t DigitsBytes = 1280;
constexpr int64_t ScratchBytes = 8192;

} // namespace

WasmCodeBody buildFormatCore(const WasmRuntimeContext &runtime) {
  Fn f(5);
  const Var bits = f.param(0);
  const Var style = f.param(1);
  const Var prec = f.param(2);
  const Var dest = f.param(3);
  const Var cap = f.param(4);
  const Var scratch = f.local();
  const Var sign = f.local();
  const Var expF = f.local();
  const Var mant = f.local();
  const Var expMax = f.local();
  const Var mbits = f.local();
  const Var ebias = f.local();
  const Var m = f.local();
  const Var e = f.local();
  const Var closer = f.local();
  const Var pos = f.local();
  const Var n = f.local();
  const Var k = f.local();
  const Var i = f.local();
  const Var d = f.local();
  const Var c = f.local();
  const Var tc1 = f.local();
  const Var tc2 = f.local();
  const Var dd = f.local();
  const Var evenOk = f.local();
  const Var lowOk = f.local();
  const Var target = f.local();
  const Var zeroResult = f.local();
  const Var x = f.local();
  const Var absx = f.local();
  const Var lenFixed = f.local();
  const Var lenSci = f.local();
  const Var useSci = f.local();
  const Var length = f.local();
  const Var pointer = f.local();
  const Var fb = f.local();
  const Var exact = f.local();

  const auto fl = [&](WasmFloatHelper helper) { return floatFn(runtime, helper); };
  const uint32_t setU64 = fl(WasmFloatHelper::BigSetU64);
  const uint32_t copyBig = fl(WasmFloatHelper::BigCopy);
  const uint32_t mulSmall = fl(WasmFloatHelper::BigMulSmall);
  const uint32_t addBig = fl(WasmFloatHelper::BigAdd);
  const uint32_t subBig = fl(WasmFloatHelper::BigSub);
  const uint32_t cmpBig = fl(WasmFloatHelper::BigCmp);
  const uint32_t shlBig = fl(WasmFloatHelper::BigShl);
  const uint32_t mulPow10 = fl(WasmFloatHelper::BigMulPow10);

  // The arguments are 32 bit values in 64 bit slots; the style and precision are read as signed.
  f.set(style, shrs(shl(style, 32), 32));
  f.set(prec, shrs(shl(prec, 32), 32));
  f.iff(bor(gtu(style, 3), band(bor(eq(style, 1), eq(style, 2)), gtu(prec, 700))),
        [&] { f.ret(lit(-1)); });

  f.iff(
      eq(style, 3),
      [&] {
        f.set(fb, f32BitsOfF64Bits(bits));
        f.set(sign, shru(fb, 31));
        f.set(expF, band(shru(fb, 23), 255));
        f.set(mant, band(fb, 0x7fffff));
        f.set(expMax, lit(255));
        f.set(mbits, lit(23));
        f.set(ebias, lit(150));
      },
      [&] {
        f.set(sign, shru(bits, 63));
        f.set(expF, band(shru(bits, 52), 2047));
        f.set(mant, band(bits, 0xfffffffffffffLL));
        f.set(expMax, lit(2047));
        f.set(mbits, lit(52));
        f.set(ebias, lit(1075));
      });

  f.set(scratch,
        widen32(Fn::call(wasm_text::textFn(runtime, WasmTextHelper::MetaAlloc),
                         {wrapAddress(lit(ScratchBytes))})));
  const Ex R = Ex(scratch);
  const Ex S = add(scratch, BigStride);
  const Ex MP = add(scratch, 2 * BigStride);
  const Ex MM = add(scratch, 3 * BigStride);
  const Ex T = add(scratch, 4 * BigStride);
  const Ex digits = add(scratch, 5 * BigStride);
  const Ex out = add(scratch, 5 * BigStride + DigitsBytes);

  const auto putc = [&](const Ex &ch) {
    f.store8(add(out, pos), ch);
    f.set(pos, add(pos, 1));
  };
  const auto digitChar = [&](const Ex &index) { return add(load8(add(digits, index)), 48); };

  f.set(pos, lit(0));
  f.iff(sign, [&] { putc(lit('-')); });
  f.iff(
      eq(expF, expMax),
      [&] {
        f.iff(
            ne(mant, 0),
            [&] {
              putc(lit('n'));
              putc(lit('a'));
              putc(lit('n'));
            },
            [&] {
              putc(lit('i'));
              putc(lit('n'));
              putc(lit('f'));
            });
      },
      [&] {
        f.set(e, sub(pick(expF, Ex(expF), lit(1)), ebias));
        f.set(m, bor(mant, pick(expF, shl(lit(1), mbits), lit(0))));
        f.set(closer, band(isZero(mant), gtu(expF, 1)));
        f.set(exact, bor(eq(style, 1), eq(style, 2)));
        f.set(n, lit(0));
        f.set(zeroResult, isZero(m));
        f.iff(ne(m, 0), [&] {
          f.set(lowOk, isZero(band(m, 1)));
          f.set(evenOk, pick(exact, lit(1), Ex(lowOk)));
          // the value as R / S with the half gaps MP and MM to the neighbours
          f.iff(
              ges(e, 0),
              [&] {
                f.callVoid(setU64, {R, Ex(m)});
                f.callVoid(setU64, {S, lit(1)});
                f.callVoid(setU64, {MP, lit(1)});
                f.callVoid(setU64, {MM, lit(1)});
                f.iff(
                    closer,
                    [&] {
                      f.callVoid(shlBig, {R, add(e, 2)});
                      f.callVoid(shlBig, {S, lit(2)});
                      f.callVoid(shlBig, {MP, add(e, 1)});
                      f.callVoid(shlBig, {MM, Ex(e)});
                    },
                    [&] {
                      f.callVoid(shlBig, {R, add(e, 1)});
                      f.callVoid(shlBig, {S, lit(1)});
                      f.callVoid(shlBig, {MP, Ex(e)});
                      f.callVoid(shlBig, {MM, Ex(e)});
                    });
              },
              [&] {
                f.callVoid(setU64, {S, lit(1)});
                f.iff(
                    closer,
                    [&] {
                      f.callVoid(setU64, {R, shl(m, 2)});
                      f.callVoid(shlBig, {S, sub(2, e)});
                      f.callVoid(setU64, {MP, lit(2)});
                    },
                    [&] {
                      f.callVoid(setU64, {R, shl(m, 1)});
                      f.callVoid(shlBig, {S, sub(1, e)});
                      f.callVoid(setU64, {MP, lit(1)});
                    });
                f.callVoid(setU64, {MM, lit(1)});
              });
          f.iff(exact, [&] {
            f.callVoid(setU64, {MP, lit(0)});
            f.callVoid(setU64, {MM, lit(0)});
          });
          // k: 10^(k-1) <= value < 10^k. Start below (an underestimate of log10) and raise it.
          f.set(k, sub(shrs(mul(add(e, sub(sub(64, clz(Ex(m))), 1)), 78913), 18), 1));
          f.iff(
              ges(k, 0),
              [&] { f.callVoid(mulPow10, {S, Ex(k)}); },
              [&] {
                f.callVoid(mulPow10, {R, sub(0, k)});
                f.callVoid(mulPow10, {MP, sub(0, k)});
                f.callVoid(mulPow10, {MM, sub(0, k)});
              });
          f.whileLoop(lit(1), [&] {
            f.callVoid(copyBig, {T, R});
            f.callVoid(addBig, {T, MP});
            f.set(c, Fn::call(cmpBig, {T, S}));
            f.iff(isZero(pick(evenOk, ges(c, 0), gts(c, 0))), [&] { f.brk(); });
            f.callVoid(mulSmall, {S, lit(10)});
            f.set(k, add(k, 1));
          });

          f.iff(
              exact,
              [&] {
                f.set(target, pick(eq(style, 2), add(prec, 1), add(k, prec)));
                f.set(zeroResult, lit(0));
                f.iff(
                    lts(target, 0),
                    [&] { f.set(zeroResult, lit(1)); },
                    [&] {
                      f.iff(
                          eq(target, 0),
                          [&] {
                            f.callVoid(copyBig, {T, R});
                            f.callVoid(shlBig, {T, lit(1)});
                            f.iff(
                                gts(Fn::call(cmpBig, {T, S}), 0),
                                [&] {
                                  f.store8(digits, lit(1));
                                  f.set(n, lit(1));
                                  f.set(k, add(k, 1));
                                },
                                [&] { f.set(zeroResult, lit(1)); });
                          },
                          [&] {
                            f.set(n, Ex(target));
                            f.set(i, lit(0));
                            f.whileLoop(lts(i, n), [&] {
                              f.callVoid(mulSmall, {R, lit(10)});
                              f.set(d, lit(0));
                              f.whileLoop(ges(Fn::call(cmpBig, {R, S}), 0), [&] {
                                f.callVoid(subBig, {R, S});
                                f.set(d, add(d, 1));
                              });
                              f.store8(add(digits, i), Ex(d));
                              f.set(i, add(i, 1));
                            });
                            f.callVoid(copyBig, {T, R});
                            f.callVoid(shlBig, {T, lit(1)});
                            f.set(c, Fn::call(cmpBig, {T, S}));
                            f.iff(bor(gts(c, 0),
                                      band(eq(c, 0), band(load8(add(digits, sub(n, 1))), 1))),
                                  [&] {
                                    f.set(i, sub(n, 1));
                                    f.whileLoop(band(ges(i, 0), eq(load8(add(digits, i)), 9)), [&] {
                                      f.store8(add(digits, i), lit(0));
                                      f.set(i, sub(i, 1));
                                    });
                                    f.iff(
                                        lts(i, 0),
                                        [&] {
                                          f.store8(digits, lit(1));
                                          f.set(k, add(k, 1));
                                          f.iff(eq(style, 1), [&] {
                                            f.store8(add(digits, n), lit(0));
                                            f.set(n, add(n, 1));
                                          });
                                        },
                                        [&] {
                                          f.store8(add(digits, i), add(load8(add(digits, i)), 1));
                                        });
                                  });
                          });
                    });
              },
              [&] {
                f.whileLoop(lit(1), [&] {
                  f.callVoid(mulSmall, {R, lit(10)});
                  f.callVoid(mulSmall, {MP, lit(10)});
                  f.callVoid(mulSmall, {MM, lit(10)});
                  f.set(d, lit(0));
                  f.whileLoop(ges(Fn::call(cmpBig, {R, S}), 0), [&] {
                    f.callVoid(subBig, {R, S});
                    f.set(d, add(d, 1));
                  });
                  f.set(c, Fn::call(cmpBig, {R, MM}));
                  f.set(tc1, pick(lowOk, les(c, 0), lts(c, 0)));
                  f.callVoid(copyBig, {T, R});
                  f.callVoid(addBig, {T, MP});
                  f.set(c, Fn::call(cmpBig, {T, S}));
                  f.set(tc2, pick(lowOk, ges(c, 0), gts(c, 0)));
                  f.iff(band(isZero(tc1), isZero(tc2)), [&] {
                    f.store8(add(digits, n), Ex(d));
                    f.set(n, add(n, 1));
                    f.cont();
                  });
                  f.set(dd, Ex(d));
                  f.iff(
                      isZero(tc1),
                      [&] { f.set(dd, add(d, 1)); },
                      [&] {
                        f.iff(tc2, [&] {
                          f.callVoid(copyBig, {T, R});
                          f.callVoid(shlBig, {T, lit(1)});
                          f.set(c, Fn::call(cmpBig, {T, S}));
                          f.iff(gts(c, 0), [&] { f.set(dd, add(d, 1)); });
                          f.iff(eq(c, 0), [&] { f.set(dd, add(d, band(d, 1))); });
                        });
                      });
                  f.store8(add(digits, n), Ex(dd));
                  f.set(n, add(n, 1));
                  f.brk();
                });
              });
        });
        // zero, and a value that rounds to zero in the fixed style: zeros with one before the point
        f.iff(zeroResult, [&] {
          f.set(n, pick(exact, add(prec, 1), lit(1)));
          f.set(k, lit(1));
          f.fillBytes(digits, lit(0), Ex(n));
        });

        f.set(x, sub(k, 1));
        f.set(absx, pick(lts(x, 0), sub(0, x), Ex(x)));
        f.set(lenFixed,
              pick(gts(k, 0), pick(gts(n, k), add(n, 1), Ex(k)), add(add(2, sub(0, k)), n)));
        f.set(lenSci, add(add(add(n, gts(n, 1)), 2), pick(ges(absx, 100), lit(3), lit(2))));
        f.set(useSci,
              pick(eq(style, 2), lit(1), pick(eq(style, 1), lit(0), lts(lenSci, lenFixed))));
        // The C++ library prints a plain value in fixed form whose digits end before the point (a large integer) with the
        // exact digits of the value and not with zeros after the shortest ones; that is the fixed style with no fraction.
        f.iff(band(isZero(exact), band(isZero(useSci), gts(k, n))), [&] {
          f.callVoid(wasm_text::textFn(runtime, WasmTextHelper::MetaFree),
                     {wrapAddress(Ex(scratch)), wrapAddress(lit(ScratchBytes))});
          f.ret(Fn::call(floatFn(runtime, WasmFloatHelper::FormatCore),
                         {pick(eq(style, 3), f64BitsOfF32Bits(Ex(fb)), Ex(bits)),
                          lit(1),
                          lit(0),
                          Ex(dest),
                          Ex(cap)}));
        });
        f.iff(
            useSci,
            [&] {
              putc(digitChar(lit(0)));
              f.iff(gts(n, 1), [&] {
                putc(lit('.'));
                f.set(i, lit(1));
                f.whileLoop(lts(i, n), [&] {
                  putc(digitChar(Ex(i)));
                  f.set(i, add(i, 1));
                });
              });
              putc(lit('e'));
              putc(pick(lts(x, 0), lit('-'), lit('+')));
              f.iff(ges(absx, 100), [&] { putc(add(divu(absx, 100), 48)); });
              putc(add(remu(divu(absx, 10), 10), 48));
              putc(add(remu(absx, 10), 48));
            },
            [&] {
              f.iff(
                  gts(k, 0),
                  [&] {
                    f.set(i, lit(0));
                    f.whileLoop(lts(i, k), [&] {
                      putc(pick(lts(i, n), digitChar(Ex(i)), lit('0')));
                      f.set(i, add(i, 1));
                    });
                    f.iff(gts(n, k), [&] {
                      putc(lit('.'));
                      f.set(i, Ex(k));
                      f.whileLoop(lts(i, n), [&] {
                        putc(digitChar(Ex(i)));
                        f.set(i, add(i, 1));
                      });
                    });
                  },
                  [&] {
                    putc(lit('0'));
                    putc(lit('.'));
                    f.set(i, lit(0));
                    f.whileLoop(lts(i, sub(0, k)), [&] {
                      putc(lit('0'));
                      f.set(i, add(i, 1));
                    });
                    f.set(i, lit(0));
                    f.whileLoop(lts(i, n), [&] {
                      putc(digitChar(Ex(i)));
                      f.set(i, add(i, 1));
                    });
                  });
            });
      });

  f.set(length, Ex(pos));
  f.iff(band(leu(length, cap), ne(length, 0)), [&] {
    f.set(pointer,
          widen32(
              Fn::call(wasm_text::byteFn(runtime, WasmByteHelper::Span), {Ex(dest), Ex(length)})));
    f.iff(isZero(pointer), [&] {
      f.setGlobal32(WasmGlobalTextRangeLow, Ex(length));
      f.setGlobal32(WasmGlobalTextRangeHigh, shru(length, 32));
      f.callVoid(wasm_heap::fn(runtime, WasmHeapHelper::Fault),
                 {i32Lit(wasm_text::FaultTextRange), Ex(dest)});
    });
    f.copyBytes(pointer, out, length);
  });
  f.callVoid(wasm_text::textFn(runtime, WasmTextHelper::MetaFree),
             {wrapAddress(Ex(scratch)), wrapAddress(lit(ScratchBytes))});
  f.ret(length);
  return f.finish(true);
}

// formatF64(value f64, style, precision, destination, capacity) -> length: the core over the bits of the value.
WasmCodeBody buildFormatEntry(const WasmRuntimeContext &runtime) {
  WasmCodeBody body;
  wasm_heap::declareLocals(body, 0, 0);
  body.instructions.push_back(0x20);
  appendU32Leb(0, body.instructions);
  body.instructions.push_back(0xbd); // i64.reinterpret_f64
  for (uint32_t parameter = 1; parameter <= 4; ++parameter) {
    body.instructions.push_back(0x20);
    appendU32Leb(parameter, body.instructions);
  }
  body.instructions.push_back(0x10);
  appendU32Leb(floatFn(runtime, WasmFloatHelper::FormatCore), body.instructions);
  body.instructions.push_back(0x0b);
  return body;
}

} // namespace wasm_float
} // namespace primec
