#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <functional>

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/support/CallNames.h"

namespace primec::ir_lowerer {

// `i8`, `i16` and `u16` live in an `i32` slot and `u32` in an `i64` slot. After an operation that can leave the type's
// range the result is cut back with the shifts and masks the IR already has. `None` marks every other type.
enum class NarrowInteger { None, I8, I16, U16, U32 };

NarrowInteger narrowIntegerForTypeName(const std::string &typeName);

// The narrow integer type the HIR gives `expr`, or `None` when the expression has no HIR type or another type.
NarrowInteger narrowIntegerOfExpr(const HirExprView &expr);

// The width of the narrow type in bits (8, 16 or 32), or 0 for `None`.
int narrowIntegerBits(NarrowInteger type);

// The smallest and largest value of the narrow type; `{0, 0}` for `None`.
struct NarrowIntegerRange {
  int64_t minimum = 0;
  int64_t maximum = 0;
};
NarrowIntegerRange narrowIntegerRange(NarrowInteger type);

// Emits the instructions that cut the value on top of the stack into the width of `type`; nothing for `None`.
void emitNarrowIntegerCut(NarrowInteger type, const std::function<void(IrOpcode, uint64_t)> &emit);

} // namespace primec::ir_lowerer
