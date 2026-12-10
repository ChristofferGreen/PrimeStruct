#pragma once

#include "primec/ir/Ir.h"

#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

namespace primec::optcpp {

// A constant slot value as a 64-bit literal: decimal while short, hex beyond.
std::string wideLiteral(uint64_t value);

// The C++ expression of a pure opcode over operand expressions `a` (and `b`). Mirrors evalPureOpcode in
// IrPureSemantics.h; the emitter's tests compare the two.
bool pureExpression(IrOpcode op, const std::string &a, const std::string &b, std::string &expr);

// Whether a pure opcode can fault: an integer division by zero.
bool pureOpcodeMayFault(IrOpcode op);

// The operand stack of one function of the optcpp emitter, inside a straight-line run of a basic block. A value the
// IR pushes stays a C++ expression until an operation consumes it, so `frame[b] = (frame[a] + UINT64_C(8))` is one
// statement where the stack machine has four; a value is written to its slot variable `sN` only where something
// needs it there (a call through the generic path, a branch to another block, a write that the expression's reads
// must come before).
//
// The rules that keep the folded code equal to the stack machine's:
// - a value that reads memory (a local, an indirect load) is written to its slot before a store, so it reads what
//   the IR read;
// - of the operands of one operation at most one may fault (an indirect load, a division), and it is the last
//   one, so a fault comes from the operation the IR faults on first: C++ leaves the order of operands unspecified;
// - a value whose expression names a slot variable `sM` is written out before `sM` gets another value.
class ExpressionStack {
public:
  ExpressionStack(std::ostream &out, size_t slotCount);

  // A new value at `depth` (nothing pending there): its expression and what it reads.
  void
  push(int64_t depth, std::string expr, bool readsMemory, bool mayFault, int64_t maxSlotRef = -1);
  // A constant at `depth`. A small one is written `8u`: every operation it meets is a 64-bit one (the other operand
  // is a 64-bit slot value, or the parameter takes one), except a shift, which takes its operand wide.
  void pushLiteral(int64_t depth, uint64_t value);
  // The value at `depth` as an operand: its pending expression or its slot variable.
  std::string operand(int64_t depth) const;
  // The same, with a constant written as a 64-bit literal (`UINT64_C(8)`).
  std::string wideOperand(int64_t depth) const;
  // The constant at `depth`, when the value there is one.
  bool literal(int64_t depth, uint64_t &valueOut) const;
  // Whether the value at `depth` is a constant expression: it reads nothing, cannot fault and names no slot.
  bool isConstant(int64_t depth) const;
  // Before an operation over `count` values from `depth` up: writes out every operand that may fault except the
  // last one, so the faults keep the IR's order.
  void prepareOperands(int64_t depth, int64_t count);
  // The operation over `count` values from `depth` up leaves `expr` at `depth`, built from their operand() texts.
  void combine(int64_t depth, int64_t count, std::string expr, bool readsMemory, bool mayFault);
  // The value at `depth` is consumed by a statement already written.
  void consume(int64_t depth);
  // The IR pops the value at `depth`: a value that may fault is still evaluated.
  void drop(int64_t depth);
  // Writes the value at `depth` to its slot variable.
  void materialize(int64_t depth);
  void materializeBelow(int64_t depth);
  // Writes out every value below `depth` that reads memory, before a store.
  void materializeMemoryReadersBelow(int64_t depth);

private:
  struct Pending {
    std::string expr;
    bool active = false;
    bool readsMemory = false;
    bool mayFault = false;
    int64_t maxSlotRef = -1;
    bool isLiteral = false;
    uint64_t literalValue = 0;
  };

  std::ostream &out_;
  std::vector<Pending> pending_;
};

} // namespace primec::optcpp
