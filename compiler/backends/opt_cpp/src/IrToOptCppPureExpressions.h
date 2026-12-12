#pragma once

#include "primec/ir/Ir.h"

#include <cstdint>
#include <string>

namespace primec::optcpp {

// A constant slot value as a 64-bit literal: decimal while short, hex beyond.
std::string wideLiteral(uint64_t value);

// A constant slot value as an operand: `8u` while short (every operation it meets is a 64-bit one, except a shift,
// which takes its left operand wide), a 64-bit literal beyond.
std::string literalText(uint64_t value);

// The C++ expression of a pure opcode over operand expressions `a` (and `b`). Mirrors evalPureOpcode in
// IrPureSemantics.h; the emitter's tests compare the two.
bool pureExpression(IrOpcode op, const std::string &a, const std::string &b, std::string &expr);

// Whether a pure opcode can fault: an integer division by zero.
bool pureOpcodeMayFault(IrOpcode op);

} // namespace primec::optcpp
