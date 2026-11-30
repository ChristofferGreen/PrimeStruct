#pragma once

#include "WasmEmitterHeapRegions.h"
#include "WasmEmitterInternal.h"

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace primec {
namespace wasm_float {

// A small expression and statement builder for the float text helpers (WasmEmitterFloatText.cpp,
// WasmEmitterFloatBig.cpp). Every value is an i64: a comparison gives 0 or 1, a condition is any non-zero value, and
// an address is an i64 that the memory operations wrap to the 32 bit address of the module. An `Ex` holds the postfix
// code that leaves one value on the stack, so an expression reads like the C it stands for; statements are methods of
// `Fn`, which keeps the structured control (and the depth of a `brk`) straight.
struct Ex {
  std::vector<uint8_t> code;
};

inline Ex lit(int64_t value) {
  Ex e;
  e.code.push_back(0x42);
  appendS64Leb(value, e.code);
  return e;
}

inline Ex binary(Ex a, const Ex &b, uint8_t opcode, bool widenBool = false) {
  a.code.insert(a.code.end(), b.code.begin(), b.code.end());
  a.code.push_back(opcode);
  if (widenBool) {
    a.code.push_back(0xad); // i64.extend_i32_u
  }
  return a;
}

struct Var {
  uint32_t index = 0;
  operator Ex() const {
    Ex e;
    e.code.push_back(0x20);
    appendU32Leb(index, e.code);
    return e;
  }
};

// Arithmetic and bit operations (a `Var` or an integer converts to an `Ex` where an operand is wanted).
#define PS_FLOAT_OP(name, opcode)                                                                  \
  inline Ex name(Ex a, const Ex &b) {                                                              \
    return binary(std::move(a), b, opcode);                                                        \
  }                                                                                                \
  inline Ex name(Ex a, int64_t b) {                                                                \
    return binary(std::move(a), lit(b), opcode);                                                   \
  }                                                                                                \
  inline Ex name(const Var &a, const Ex &b) {                                                      \
    return binary(Ex(a), b, opcode);                                                               \
  }                                                                                                \
  inline Ex name(const Var &a, int64_t b) {                                                        \
    return binary(Ex(a), lit(b), opcode);                                                          \
  }                                                                                                \
  inline Ex name(int64_t a, const Ex &b) {                                                         \
    return binary(lit(a), b, opcode);                                                              \
  }                                                                                                \
  inline Ex name(int64_t a, const Var &b) {                                                        \
    return binary(lit(a), Ex(b), opcode);                                                          \
  }                                                                                                \
  inline Ex name(const Var &a, const Var &b) {                                                     \
    return binary(Ex(a), Ex(b), opcode);                                                           \
  }                                                                                                \
  inline Ex name(Ex a, const Var &b) {                                                             \
    return binary(std::move(a), Ex(b), opcode);                                                    \
  }
#define PS_FLOAT_CMP(name, opcode)                                                                 \
  inline Ex name(Ex a, const Ex &b) {                                                              \
    return binary(std::move(a), b, opcode, true);                                                  \
  }                                                                                                \
  inline Ex name(Ex a, int64_t b) {                                                                \
    return binary(std::move(a), lit(b), opcode, true);                                             \
  }                                                                                                \
  inline Ex name(const Var &a, const Ex &b) {                                                      \
    return binary(Ex(a), b, opcode, true);                                                         \
  }                                                                                                \
  inline Ex name(const Var &a, int64_t b) {                                                        \
    return binary(Ex(a), lit(b), opcode, true);                                                    \
  }                                                                                                \
  inline Ex name(const Var &a, const Var &b) {                                                     \
    return binary(Ex(a), Ex(b), opcode, true);                                                     \
  }                                                                                                \
  inline Ex name(Ex a, const Var &b) {                                                             \
    return binary(std::move(a), Ex(b), opcode, true);                                              \
  }

PS_FLOAT_OP(add, 0x7c)
PS_FLOAT_OP(sub, 0x7d)
PS_FLOAT_OP(mul, 0x7e)
PS_FLOAT_OP(divs, 0x7f)
PS_FLOAT_OP(divu, 0x80)
PS_FLOAT_OP(remu, 0x82)
PS_FLOAT_OP(band, 0x83)
PS_FLOAT_OP(bor, 0x84)
PS_FLOAT_OP(bxor, 0x85)
PS_FLOAT_OP(shl, 0x86)
PS_FLOAT_OP(shrs, 0x87)
PS_FLOAT_OP(shru, 0x88)
PS_FLOAT_CMP(eq, 0x51)
PS_FLOAT_CMP(ne, 0x52)
PS_FLOAT_CMP(lts, 0x53)
PS_FLOAT_CMP(ltu, 0x54)
PS_FLOAT_CMP(gts, 0x55)
PS_FLOAT_CMP(gtu, 0x56)
PS_FLOAT_CMP(les, 0x57)
PS_FLOAT_CMP(leu, 0x58)
PS_FLOAT_CMP(ges, 0x59)
PS_FLOAT_CMP(geu, 0x5a)
#undef PS_FLOAT_OP
#undef PS_FLOAT_CMP

inline Ex clz(Ex a) {
  a.code.push_back(0x79);
  return a;
}
inline Ex isZero(Ex a) {
  a.code.push_back(0x50);
  a.code.push_back(0xad);
  return a;
}
inline Ex toI32(Ex a) {
  a.code.push_back(0x42);
  a.code.push_back(0x00);
  a.code.push_back(0x52); // i64.ne
  return a;
}
// cond ? a : b (both operands are evaluated)
inline Ex pick(Ex cond, Ex a, const Ex &b) {
  a.code.insert(a.code.end(), b.code.begin(), b.code.end());
  Ex c = toI32(std::move(cond));
  a.code.insert(a.code.end(), c.code.begin(), c.code.end());
  a.code.push_back(0x1b);
  return a;
}
// The bits of the f32 nearest to the f64 whose bits are `a`.
inline Ex f32BitsOfF64Bits(Ex a) {
  a.code.push_back(0xbf); // f64.reinterpret_i64
  a.code.push_back(0xb6); // f32.demote_f64
  a.code.push_back(0xbc); // i32.reinterpret_f32
  a.code.push_back(0xad); // i64.extend_i32_u
  return a;
}
// The bits of the f64 equal to the f32 whose bits are the low 32 of `a`.
inline Ex f64BitsOfF32Bits(Ex a) {
  a.code.push_back(0xa7); // i32.wrap_i64
  a.code.push_back(0xbe); // f32.reinterpret_i32
  a.code.push_back(0xbb); // f64.promote_f32
  a.code.push_back(0xbd); // i64.reinterpret_f64
  return a;
}
inline Ex wrapAddress(Ex a) {
  a.code.push_back(0xa7); // i32.wrap_i64
  return a;
}

inline Ex memoryRead(Ex address, uint8_t opcode, uint32_t align, bool widen, uint32_t offset) {
  address = wrapAddress(std::move(address));
  address.code.push_back(opcode);
  appendU32Leb(align, address.code);
  appendU32Leb(offset, address.code);
  if (widen) {
    address.code.push_back(0xad);
  }
  return address;
}
inline Ex load8(Ex address, uint32_t offset = 0) {
  return memoryRead(std::move(address), 0x2d, 0, true, offset);
}
inline Ex load32(Ex address, uint32_t offset = 0) {
  return memoryRead(std::move(address), 0x28, 2, true, offset);
}
inline Ex load64(Ex address, uint32_t offset = 0) {
  return memoryRead(std::move(address), 0x29, 3, false, offset);
}

class Fn {
public:
  explicit Fn(uint32_t paramCount) : params_(paramCount), next_(paramCount) {
  }

  Var param(uint32_t index) const {
    return Var{index};
  }
  Var local() {
    return Var{next_++};
  }

  void set(const Var &v, Ex e) {
    emit(e);
    code_.push_back(0x21);
    appendU32Leb(v.index, code_);
  }
  void exec(const Ex &e) {
    emit(e);
    code_.push_back(0x1a);
  }
  void ret(const Ex &e) {
    emit(e);
    code_.push_back(0x0f);
  }
  void retVoid() {
    code_.push_back(0x0f);
  }
  void store8(Ex address, Ex value, uint32_t offset = 0) {
    memoryWrite(std::move(address), std::move(value), 0x3a, 0, true, offset);
  }
  void store32(Ex address, Ex value, uint32_t offset = 0) {
    memoryWrite(std::move(address), std::move(value), 0x36, 2, true, offset);
  }
  void store64(Ex address, Ex value, uint32_t offset = 0) {
    memoryWrite(std::move(address), std::move(value), 0x37, 3, false, offset);
  }
  // memory.copy(destination, source, count) and memory.fill(destination, value, count) on i64 addresses and counts.
  void copyBytes(Ex destination, Ex source, Ex count) {
    emit(wrapAddress(std::move(destination)));
    emit(wrapAddress(std::move(source)));
    emit(wrapAddress(std::move(count)));
    code_.push_back(0xfc);
    appendU32Leb(10, code_);
    code_.push_back(0x00);
    code_.push_back(0x00);
  }
  void fillBytes(Ex destination, Ex value, Ex count) {
    emit(wrapAddress(std::move(destination)));
    emit(wrapAddress(std::move(value)));
    emit(wrapAddress(std::move(count)));
    code_.push_back(0xfc);
    appendU32Leb(11, code_);
    code_.push_back(0x00);
  }

  // global.set of a 32 bit global from an i64 value.
  void setGlobal32(uint32_t global, Ex value) {
    emit(wrapAddress(std::move(value)));
    code_.push_back(0x24);
    appendU32Leb(global, code_);
  }

  // A call of function `function` with i64 arguments; the result (when it has one) is an i64.
  static Ex call(uint32_t function, std::vector<Ex> arguments) {
    Ex e;
    for (const Ex &argument : arguments) {
      e.code.insert(e.code.end(), argument.code.begin(), argument.code.end());
    }
    e.code.push_back(0x10);
    appendU32Leb(function, e.code);
    return e;
  }
  void callVoid(uint32_t function, std::vector<Ex> arguments) {
    emit(call(function, std::move(arguments)));
  }

  void iff(Ex condition,
           const std::function<void()> &thenBody,
           const std::function<void()> &elseBody = nullptr) {
    emit(toI32(std::move(condition)));
    code_.push_back(0x04);
    code_.push_back(0x40);
    nest(1);
    thenBody();
    if (elseBody) {
      code_.push_back(0x05);
      elseBody();
    }
    nest(-1);
    code_.push_back(0x0b);
  }
  void whileLoop(Ex condition, const std::function<void()> &body) {
    code_.push_back(0x02);
    code_.push_back(0x40);
    code_.push_back(0x03);
    code_.push_back(0x40);
    loopDepths_.push_back(0);
    emit(toI32(std::move(condition)));
    code_.push_back(0x45); // i32.eqz
    code_.push_back(0x0d);
    appendU32Leb(1, code_);
    body();
    code_.push_back(0x0c);
    appendU32Leb(0, code_);
    loopDepths_.pop_back();
    code_.push_back(0x0b);
    code_.push_back(0x0b);
  }
  // Leaves the innermost `whileLoop`, or starts its next round.
  void brk() {
    code_.push_back(0x0c);
    appendU32Leb(loopDepths_.back() + 1, code_);
  }
  void cont() {
    code_.push_back(0x0c);
    appendU32Leb(loopDepths_.back(), code_);
  }

  // The body: the declared i64 locals, the code and the closing `end`; a function with a result ends in 0.
  WasmCodeBody finish(bool hasResult) {
    WasmCodeBody body;
    wasm_heap::declareLocals(body, 0, next_ - params_);
    body.instructions = code_;
    if (hasResult) {
      body.instructions.push_back(0x42);
      body.instructions.push_back(0x00);
    }
    body.instructions.push_back(0x0b);
    return body;
  }

private:
  void memoryWrite(
      Ex address, Ex value, uint8_t opcode, uint32_t align, bool wrapValue, uint32_t offset) {
    emit(wrapAddress(std::move(address)));
    emit(wrapValue ? wrapAddress(std::move(value)) : value);
    code_.push_back(opcode);
    appendU32Leb(align, code_);
    appendU32Leb(offset, code_);
  }
  void emit(const Ex &e) {
    code_.insert(code_.end(), e.code.begin(), e.code.end());
  }
  void nest(int delta) {
    if (!loopDepths_.empty()) {
      loopDepths_.back() = static_cast<uint32_t>(static_cast<int64_t>(loopDepths_.back()) + delta);
    }
  }

  uint32_t params_;
  uint32_t next_;
  std::vector<uint8_t> code_;
  std::vector<uint32_t> loopDepths_;
};

} // namespace wasm_float
} // namespace primec
