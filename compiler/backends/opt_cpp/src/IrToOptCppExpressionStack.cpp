#include "IrToOptCppExpressionStack.h"

#include <algorithm>
#include <sstream>
#include <utility>

namespace primec::optcpp {

namespace {

// Constants below this are written in decimal; `8u` stays an unsigned int, so two of them never meet in an operation
// that could overflow 32 bits (the emitter evaluates an integer operation of two constants itself).
constexpr uint64_t ShortLiteralLimit = uint64_t(1) << 20;

} // namespace

bool pureExpression(IrOpcode op, const std::string &a, const std::string &b, std::string &expr) {
  const auto cmp = [&](const char *oper, bool isSigned) {
    expr = isSigned ? "static_cast<uint64_t>(ps_s64(" + a + ") " + oper + " ps_s64(" + b + "))"
                    : "static_cast<uint64_t>(" + a + " " + oper + " " + b + ")";
  };
  const auto f32cmp = [&](const char *oper) {
    expr = "static_cast<uint64_t>(ps_f32(" + a + ") " + oper + " ps_f32(" + b + "))";
  };
  const auto f64cmp = [&](const char *oper) {
    expr = "static_cast<uint64_t>(ps_f64(" + a + ") " + oper + " ps_f64(" + b + "))";
  };
  const auto f32bin = [&](const char *oper) {
    expr = "ps_slot_f32(ps_f32(" + a + ") " + oper + " ps_f32(" + b + "))";
  };
  const auto f64bin = [&](const char *oper) {
    expr = "ps_slot_f64(ps_f64(" + a + ") " + oper + " ps_f64(" + b + "))";
  };
  switch (op) {
  case IrOpcode::AddI32:
  case IrOpcode::AddI64:
    expr = "(" + a + " + " + b + ")";
    return true;
  case IrOpcode::SubI32:
  case IrOpcode::SubI64:
    expr = "(" + a + " - " + b + ")";
    return true;
  case IrOpcode::MulI32:
  case IrOpcode::MulI64:
    expr = "(" + a + " * " + b + ")";
    return true;
  case IrOpcode::DivI32:
  case IrOpcode::DivI64:
    expr = "ps_div_s64(" + a + ", " + b + ")";
    return true;
  case IrOpcode::DivU64:
    expr = "ps_div_u64(" + a + ", " + b + ")";
    return true;
  case IrOpcode::NegI32:
  case IrOpcode::NegI64:
    expr = "(uint64_t{0} - " + a + ")";
    return true;
  case IrOpcode::SextI32:
    expr = "static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(" + a + ")))";
    return true;
  case IrOpcode::ZextU8:
    expr = "(" + a + " & UINT64_C(0xff))";
    return true;
  case IrOpcode::AndI32:
  case IrOpcode::AndI64:
    expr = "(" + a + " & " + b + ")";
    return true;
  case IrOpcode::OrI32:
  case IrOpcode::OrI64:
    expr = "(" + a + " | " + b + ")";
    return true;
  case IrOpcode::XorI32:
  case IrOpcode::XorI64:
    expr = "(" + a + " ^ " + b + ")";
    return true;
  case IrOpcode::ShlI32:
    expr =
        "static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint32_t>(" +
        a + ") << (" + b + " & 31u))))";
    return true;
  case IrOpcode::ShrI32:
    expr = "static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(" + a + ") >> (" + b +
           " & 31u)))";
    return true;
  case IrOpcode::ShlI64:
    expr = "(" + a + " << (" + b + " & 63u))";
    return true;
  case IrOpcode::ShrI64:
    expr = "static_cast<uint64_t>(static_cast<int64_t>(" + a + ") >> (" + b + " & 63u))";
    return true;
  case IrOpcode::ShrU64:
    expr = "(" + a + " >> (" + b + " & 63u))";
    return true;
  case IrOpcode::AddF32:
    f32bin("+");
    return true;
  case IrOpcode::SubF32:
    f32bin("-");
    return true;
  case IrOpcode::MulF32:
    f32bin("*");
    return true;
  case IrOpcode::DivF32:
    f32bin("/");
    return true;
  case IrOpcode::NegF32:
    expr = "ps_slot_f32(-ps_f32(" + a + "))";
    return true;
  case IrOpcode::AddF64:
    f64bin("+");
    return true;
  case IrOpcode::SubF64:
    f64bin("-");
    return true;
  case IrOpcode::MulF64:
    f64bin("*");
    return true;
  case IrOpcode::DivF64:
    f64bin("/");
    return true;
  case IrOpcode::NegF64:
    expr = "ps_slot_f64(-ps_f64(" + a + "))";
    return true;
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpEqI64:
    cmp("==", false);
    return true;
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpNeI64:
    cmp("!=", false);
    return true;
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLtI64:
    cmp("<", true);
    return true;
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpLeI64:
    cmp("<=", true);
    return true;
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGtI64:
    cmp(">", true);
    return true;
  case IrOpcode::CmpGeI32:
  case IrOpcode::CmpGeI64:
    cmp(">=", true);
    return true;
  case IrOpcode::CmpLtU64:
    cmp("<", false);
    return true;
  case IrOpcode::CmpLeU64:
    cmp("<=", false);
    return true;
  case IrOpcode::CmpGtU64:
    cmp(">", false);
    return true;
  case IrOpcode::CmpGeU64:
    cmp(">=", false);
    return true;
  case IrOpcode::CmpEqF32:
    f32cmp("==");
    return true;
  case IrOpcode::CmpNeF32:
    f32cmp("!=");
    return true;
  case IrOpcode::CmpLtF32:
    f32cmp("<");
    return true;
  case IrOpcode::CmpLeF32:
    f32cmp("<=");
    return true;
  case IrOpcode::CmpGtF32:
    f32cmp(">");
    return true;
  case IrOpcode::CmpGeF32:
    f32cmp(">=");
    return true;
  case IrOpcode::CmpEqF64:
    f64cmp("==");
    return true;
  case IrOpcode::CmpNeF64:
    f64cmp("!=");
    return true;
  case IrOpcode::CmpLtF64:
    f64cmp("<");
    return true;
  case IrOpcode::CmpLeF64:
    f64cmp("<=");
    return true;
  case IrOpcode::CmpGtF64:
    f64cmp(">");
    return true;
  case IrOpcode::CmpGeF64:
    f64cmp(">=");
    return true;
  case IrOpcode::ConvertI32ToF32:
    expr = "ps_slot_f32(static_cast<float>(static_cast<int32_t>(" + a + ")))";
    return true;
  case IrOpcode::ConvertI64ToF32:
    expr = "ps_slot_f32(static_cast<float>(ps_s64(" + a + ")))";
    return true;
  case IrOpcode::ConvertU64ToF32:
    expr = "ps_slot_f32(static_cast<float>(" + a + "))";
    return true;
  case IrOpcode::ConvertI32ToF64:
    expr = "ps_slot_f64(static_cast<double>(static_cast<int32_t>(" + a + ")))";
    return true;
  case IrOpcode::ConvertI64ToF64:
    expr = "ps_slot_f64(static_cast<double>(ps_s64(" + a + ")))";
    return true;
  case IrOpcode::ConvertU64ToF64:
    expr = "ps_slot_f64(static_cast<double>(" + a + "))";
    return true;
  case IrOpcode::ConvertF32ToI32:
    expr =
        "static_cast<uint64_t>(static_cast<int64_t>(ps_float_to_int<int32_t>(ps_f32(" + a + "))))";
    return true;
  case IrOpcode::ConvertF32ToI64:
    expr = "static_cast<uint64_t>(ps_float_to_int<int64_t>(ps_f32(" + a + ")))";
    return true;
  case IrOpcode::ConvertF32ToU64:
    expr = "ps_float_to_int<uint64_t>(ps_f32(" + a + "))";
    return true;
  case IrOpcode::ConvertF64ToI32:
    expr =
        "static_cast<uint64_t>(static_cast<int64_t>(ps_float_to_int<int32_t>(ps_f64(" + a + "))))";
    return true;
  case IrOpcode::ConvertF64ToI64:
    expr = "static_cast<uint64_t>(ps_float_to_int<int64_t>(ps_f64(" + a + ")))";
    return true;
  case IrOpcode::ConvertF64ToU64:
    expr = "ps_float_to_int<uint64_t>(ps_f64(" + a + "))";
    return true;
  case IrOpcode::ConvertF32ToF64:
    expr = "ps_slot_f64(static_cast<double>(ps_f32(" + a + ")))";
    return true;
  case IrOpcode::ConvertF64ToF32:
    expr = "ps_slot_f32(static_cast<float>(ps_f64(" + a + ")))";
    return true;
  default:
    return false;
  }
}

std::string wideLiteral(uint64_t value) {
  if (value < ShortLiteralLimit) {
    return "UINT64_C(" + std::to_string(value) + ")";
  }
  std::ostringstream out;
  out << "UINT64_C(0x" << std::hex << value << ")";
  return out.str();
}

bool pureOpcodeMayFault(IrOpcode op) {
  return op == IrOpcode::DivI32 || op == IrOpcode::DivI64 || op == IrOpcode::DivU64;
}

namespace {

// A longer expression is written to its slot: the C++ compiler's time grows with the depth of an expression.
constexpr size_t MaxFoldedExpressionBytes = 2048;

} // namespace

ExpressionStack::ExpressionStack(std::ostream &out, size_t slotCount)
    : out_(out), pending_(slotCount + 1) {
}

void ExpressionStack::push(
    int64_t depth, std::string expr, bool readsMemory, bool mayFault, int64_t maxSlotRef) {
  Pending &entry = pending_[static_cast<size_t>(depth)];
  entry.expr = std::move(expr);
  entry.active = true;
  entry.readsMemory = readsMemory;
  entry.mayFault = mayFault;
  entry.maxSlotRef = maxSlotRef;
  entry.isLiteral = false;
}

void ExpressionStack::pushLiteral(int64_t depth, uint64_t value) {
  push(depth,
       value < ShortLiteralLimit ? std::to_string(value) + "u" : wideLiteral(value),
       false,
       false);
  Pending &entry = pending_[static_cast<size_t>(depth)];
  entry.isLiteral = true;
  entry.literalValue = value;
}

std::string ExpressionStack::wideOperand(int64_t depth) const {
  const Pending &entry = pending_[static_cast<size_t>(depth)];
  return entry.active && entry.isLiteral ? wideLiteral(entry.literalValue) : operand(depth);
}

bool ExpressionStack::literal(int64_t depth, uint64_t &valueOut) const {
  const Pending &entry = pending_[static_cast<size_t>(depth)];
  if (!entry.active || !entry.isLiteral) {
    return false;
  }
  valueOut = entry.literalValue;
  return true;
}

std::string ExpressionStack::operand(int64_t depth) const {
  const Pending &entry = pending_[static_cast<size_t>(depth)];
  return entry.active ? entry.expr : "s" + std::to_string(depth);
}

bool ExpressionStack::isConstant(int64_t depth) const {
  const Pending &entry = pending_[static_cast<size_t>(depth)];
  return entry.active && !entry.readsMemory && !entry.mayFault && entry.maxSlotRef < 0;
}

void ExpressionStack::prepareOperands(int64_t depth, int64_t count) {
  int64_t lastFaulting = -1;
  for (int64_t at = depth; at < depth + count; ++at) {
    const Pending &entry = pending_[static_cast<size_t>(at)];
    if (entry.active && entry.mayFault) {
      if (lastFaulting >= 0) {
        materialize(lastFaulting);
      }
      lastFaulting = at;
    }
  }
}

void ExpressionStack::combine(
    int64_t depth, int64_t count, std::string expr, bool readsMemory, bool mayFault) {
  int64_t maxSlotRef = -1;
  for (int64_t at = depth; at < depth + count; ++at) {
    Pending &entry = pending_[static_cast<size_t>(at)];
    if (entry.active) {
      readsMemory = readsMemory || entry.readsMemory;
      mayFault = mayFault || entry.mayFault;
      maxSlotRef = std::max(maxSlotRef, entry.maxSlotRef);
      entry.active = false;
    } else {
      maxSlotRef = std::max(maxSlotRef, at);
    }
  }
  const bool tooLong = expr.size() > MaxFoldedExpressionBytes;
  push(depth, std::move(expr), readsMemory, mayFault, maxSlotRef);
  if (tooLong) {
    materialize(depth);
  }
}

void ExpressionStack::consume(int64_t depth) {
  pending_[static_cast<size_t>(depth)].active = false;
}

void ExpressionStack::drop(int64_t depth) {
  if (pending_[static_cast<size_t>(depth)].active &&
      pending_[static_cast<size_t>(depth)].mayFault) {
    materialize(depth);
  }
  consume(depth);
}

void ExpressionStack::materialize(int64_t depth) {
  Pending &entry = pending_[static_cast<size_t>(depth)];
  if (!entry.active) {
    return;
  }
  // A value below that names this slot reads it before it changes.
  for (int64_t below = 0; below < depth; ++below) {
    const Pending &lower = pending_[static_cast<size_t>(below)];
    if (lower.active && lower.maxSlotRef >= depth) {
      materialize(below);
    }
  }
  out_ << "  s" << depth << " = " << entry.expr << ";\n";
  entry.active = false;
}

void ExpressionStack::materializeBelow(int64_t depth) {
  for (int64_t at = 0; at < depth && at < static_cast<int64_t>(pending_.size()); ++at) {
    materialize(at);
  }
}

void ExpressionStack::materializeMemoryReadersBelow(int64_t depth) {
  for (int64_t at = 0; at < depth; ++at) {
    const Pending &entry = pending_[static_cast<size_t>(at)];
    if (entry.active && entry.readsMemory) {
      materialize(at);
    }
  }
}

} // namespace primec::optcpp
