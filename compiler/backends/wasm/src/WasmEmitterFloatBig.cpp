#include "WasmEmitterFloatText.h"

namespace primec {
namespace wasm_float {

// Bignum operations for the float text helpers: each is a function of the module over numbers in memory (see
// WasmEmitterFloatText.h for the layout). Operands are addresses; a result is written in place of the first operand.

namespace {

// n = the limb count at `p`, with the leading zero limbs dropped.
void trimLimbs(Fn &f, const Var &p) {
  const Var n = f.local();
  f.set(n, load32(p));
  f.whileLoop(band(gtu(n, 0), isZero(load32(limbAddress(p, sub(n, 1))))),
              [&] { f.set(n, sub(n, 1)); });
  f.store32(p, n);
}

// bigSetU64(p, value)
WasmCodeBody bigSetU64() {
  Fn f(2);
  const Var p = f.param(0);
  const Var v = f.param(1);
  f.store32(limbAddress(p, lit(0)), band(v, 0xffffffff));
  f.store32(limbAddress(p, lit(1)), shru(v, 32));
  f.store32(p, pick(shru(v, 32), lit(2), pick(v, lit(1), lit(0))));
  return f.finish(false);
}

// bigCopy(destination, source)
WasmCodeBody bigCopy() {
  Fn f(2);
  f.copyBytes(f.param(0), f.param(1), add(shl(load32(f.param(1)), 2), 4));
  return f.finish(false);
}

// bigMulSmall(p, m): p *= m for 0 < m < 2^32.
WasmCodeBody bigMulSmall() {
  Fn f(2);
  const Var p = f.param(0);
  const Var m = f.param(1);
  const Var n = f.local();
  const Var i = f.local();
  const Var carry = f.local();
  const Var t = f.local();
  f.set(n, load32(p));
  f.whileLoop(ltu(i, n), [&] {
    f.set(t, add(mul(load32(limbAddress(p, i)), m), carry));
    f.store32(limbAddress(p, i), band(t, 0xffffffff));
    f.set(carry, shru(t, 32));
    f.set(i, add(i, 1));
  });
  f.iff(carry, [&] {
    f.store32(limbAddress(p, n), carry);
    f.store32(p, add(n, 1));
  });
  return f.finish(false);
}

// bigAddSmall(p, a): p += a for 0 <= a < 2^32.
WasmCodeBody bigAddSmall() {
  Fn f(2);
  const Var p = f.param(0);
  const Var carry = f.local();
  const Var n = f.local();
  const Var i = f.local();
  const Var t = f.local();
  f.set(carry, f.param(1));
  f.set(n, load32(p));
  f.whileLoop(band(ne(carry, 0), ltu(i, n)), [&] {
    f.set(t, add(load32(limbAddress(p, i)), carry));
    f.store32(limbAddress(p, i), band(t, 0xffffffff));
    f.set(carry, shru(t, 32));
    f.set(i, add(i, 1));
  });
  f.iff(carry, [&] {
    f.store32(limbAddress(p, n), carry);
    f.store32(p, add(n, 1));
  });
  return f.finish(false);
}

// bigAdd(p, q): p += q.
WasmCodeBody bigAdd() {
  Fn f(2);
  const Var p = f.param(0);
  const Var q = f.param(1);
  const Var n = f.local();
  const Var m = f.local();
  const Var len = f.local();
  const Var i = f.local();
  const Var carry = f.local();
  const Var t = f.local();
  f.set(n, load32(p));
  f.set(m, load32(q));
  f.set(len, pick(gtu(n, m), n, m));
  f.whileLoop(ltu(i, len), [&] {
    f.set(t,
          add(add(pick(ltu(i, n), load32(limbAddress(p, i)), lit(0)),
                  pick(ltu(i, m), load32(limbAddress(q, i)), lit(0))),
              carry));
    f.store32(limbAddress(p, i), band(t, 0xffffffff));
    f.set(carry, shru(t, 32));
    f.set(i, add(i, 1));
  });
  f.iff(carry, [&] {
    f.store32(limbAddress(p, len), carry);
    f.set(len, add(len, 1));
  });
  f.store32(p, len);
  return f.finish(false);
}

// bigSub(p, q): p -= q, for p >= q.
WasmCodeBody bigSub() {
  Fn f(2);
  const Var p = f.param(0);
  const Var q = f.param(1);
  const Var n = f.local();
  const Var m = f.local();
  const Var i = f.local();
  const Var borrow = f.local();
  const Var t = f.local();
  f.set(n, load32(p));
  f.set(m, load32(q));
  f.whileLoop(ltu(i, n), [&] {
    f.set(t,
          sub(sub(load32(limbAddress(p, i)), pick(ltu(i, m), load32(limbAddress(q, i)), lit(0))),
              borrow));
    f.store32(limbAddress(p, i), band(t, 0xffffffff));
    f.set(borrow, shru(t, 63));
    f.set(i, add(i, 1));
  });
  trimLimbs(f, p);
  return f.finish(false);
}

// bigCmp(p, q) -> -1, 0 or 1
WasmCodeBody bigCmp() {
  Fn f(2);
  const Var p = f.param(0);
  const Var q = f.param(1);
  const Var n = f.local();
  const Var m = f.local();
  const Var x = f.local();
  const Var y = f.local();
  f.set(n, load32(p));
  f.set(m, load32(q));
  f.iff(ne(n, m), [&] { f.ret(pick(ltu(n, m), lit(-1), lit(1))); });
  f.whileLoop(gtu(n, 0), [&] {
    f.set(n, sub(n, 1));
    f.set(x, load32(limbAddress(p, n)));
    f.set(y, load32(limbAddress(q, n)));
    f.iff(ne(x, y), [&] { f.ret(pick(ltu(x, y), lit(-1), lit(1))); });
  });
  f.ret(lit(0));
  return f.finish(true);
}

// bigShl(p, bits): p <<= bits.
WasmCodeBody bigShl() {
  Fn f(2);
  const Var p = f.param(0);
  const Var bits = f.param(1);
  const Var n = f.local();
  const Var words = f.local();
  const Var sh = f.local();
  const Var i = f.local();
  const Var carry = f.local();
  const Var t = f.local();
  f.set(n, load32(p));
  f.iff(isZero(n), [&] { f.retVoid(); });
  f.set(words, shru(bits, 5));
  f.set(sh, band(bits, 31));
  f.iff(ne(words, 0), [&] {
    f.copyBytes(limbAddress(p, words), limbAddress(p, lit(0)), shl(n, 2));
    f.fillBytes(limbAddress(p, lit(0)), lit(0), shl(words, 2));
    f.set(n, add(n, words));
  });
  f.iff(ne(sh, 0), [&] {
    f.set(i, words);
    f.whileLoop(ltu(i, n), [&] {
      f.set(t, bor(shl(load32(limbAddress(p, i)), sh), carry));
      f.store32(limbAddress(p, i), band(t, 0xffffffff));
      f.set(carry, shru(t, 32));
      f.set(i, add(i, 1));
    });
    f.iff(carry, [&] {
      f.store32(limbAddress(p, n), carry);
      f.set(n, add(n, 1));
    });
  });
  f.store32(p, n);
  return f.finish(false);
}

// bigShr(p, bits) -> 1 when a dropped bit was set, else 0: p >>= bits.
WasmCodeBody bigShr() {
  Fn f(2);
  const Var p = f.param(0);
  const Var bits = f.param(1);
  const Var n = f.local();
  const Var words = f.local();
  const Var sh = f.local();
  const Var i = f.local();
  const Var sticky = f.local();
  const Var lo = f.local();
  const Var hi = f.local();
  f.set(n, load32(p));
  f.set(words, shru(bits, 5));
  f.set(sh, band(bits, 31));
  f.iff(geu(words, n), [&] {
    f.store32(p, lit(0));
    f.ret(ne(n, 0));
  });
  f.whileLoop(ltu(i, words), [&] {
    f.set(sticky, bor(sticky, ne(load32(limbAddress(p, i)), 0)));
    f.set(i, add(i, 1));
  });
  f.set(sticky, bor(sticky, ne(band(load32(limbAddress(p, words)), sub(shl(lit(1), sh), 1)), 0)));
  f.set(i, lit(0));
  f.whileLoop(ltu(add(i, words), n), [&] {
    f.set(lo, shru(load32(limbAddress(p, add(i, words))), sh));
    f.set(hi, lit(0));
    f.iff(ltu(add(add(i, words), 1), n), [&] {
      f.set(hi, band(shl(load32(limbAddress(p, add(add(i, words), 1))), sub(32, sh)), 0xffffffff));
    });
    f.store32(limbAddress(p, i), bor(lo, hi));
    f.set(i, add(i, 1));
  });
  f.store32(p, sub(n, words));
  trimLimbs(f, p);
  f.ret(sticky);
  return f.finish(true);
}

// bigBitLen(p): the number of bits of the value (0 for zero).
WasmCodeBody bigBitLen() {
  Fn f(1);
  const Var p = f.param(0);
  const Var n = f.local();
  f.set(n, load32(p));
  f.iff(isZero(n), [&] { f.ret(lit(0)); });
  f.ret(sub(add(shl(sub(n, 1), 5), 64), clz(load32(limbAddress(p, sub(n, 1))))));
  return f.finish(true);
}

} // namespace

WasmCodeBody buildBigHelper(WasmFloatHelper helper, const WasmRuntimeContext &runtime) {
  switch (helper) {
  case WasmFloatHelper::BigSetU64:
    return bigSetU64();
  case WasmFloatHelper::BigCopy:
    return bigCopy();
  case WasmFloatHelper::BigMulSmall:
    return bigMulSmall();
  case WasmFloatHelper::BigAddSmall:
    return bigAddSmall();
  case WasmFloatHelper::BigAdd:
    return bigAdd();
  case WasmFloatHelper::BigSub:
    return bigSub();
  case WasmFloatHelper::BigCmp:
    return bigCmp();
  case WasmFloatHelper::BigShl:
    return bigShl();
  case WasmFloatHelper::BigShr:
    return bigShr();
  case WasmFloatHelper::BigBitLen:
    return bigBitLen();
  case WasmFloatHelper::BigMulPow10: {
    // bigMulPow10(p, k): p *= 10^k
    Fn f(2);
    const Var p = f.param(0);
    const Var k = f.param(1);
    const Var m = f.local();
    const Var j = f.local();
    const uint32_t mulSmall = floatFn(runtime, WasmFloatHelper::BigMulSmall);
    f.whileLoop(geu(k, 9), [&] {
      f.callVoid(mulSmall, {p, lit(1000000000)});
      f.set(k, sub(k, 9));
    });
    f.iff(ne(k, 0), [&] {
      f.set(m, lit(1));
      f.whileLoop(ltu(j, k), [&] {
        f.set(m, mul(m, 10));
        f.set(j, add(j, 1));
      });
      f.callVoid(mulSmall, {p, m});
    });
    return f.finish(false);
  }
  default:
    return WasmCodeBody{};
  }
}

} // namespace wasm_float
} // namespace primec
