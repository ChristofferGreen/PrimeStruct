#include "SsaRangeTransfer.h"

#include <algorithm>

#include "primec/ir/IrOpcodeTable.h"

namespace primec::ssa_range {
namespace {

constexpr Wide WideInt32Min = static_cast<Wide>(INT32_MIN);
constexpr Wide WideInt32Max = static_cast<Wide>(INT32_MAX);

bool fits(Wide value) {
  return value >= WideInt64Min && value <= WideInt64Max;
}

Wide absolute(Wide value) {
  return value < 0 ? -value : value;
}

// Records that the value `result` is in [lo, hi].
void setRange(State &state, Atom result, Wide lo, Wide hi) {
  if (lo > hi) {
    return;
  }
  if (hi < WideInt64Max) {
    state.addUpper(result, hi);
  }
  if (lo > WideInt64Min) {
    state.addLower(result, lo);
  }
}

// True for the opcodes that neither write program memory nor let another task run: a memory fact survives them.
bool keepsMemory(IrOpcode op) {
  switch (op) {
  case IrOpcode::LoadIndirect:
  case IrOpcode::LoadU8:
  case IrOpcode::LoadWidth:
  case IrOpcode::LoadStringByte:
  case IrOpcode::LoadStringByteDynamic:
  case IrOpcode::LoadStringLength:
  case IrOpcode::PushArgc:
  case IrOpcode::FunctionAddress:
  case IrOpcode::PrintI32:
  case IrOpcode::PrintI64:
  case IrOpcode::PrintU64:
  case IrOpcode::PrintString:
  case IrOpcode::PrintStringDynamic:
  case IrOpcode::PrintArgv:
  case IrOpcode::PrintArgvUnsafe:
    return true;
  default:
    break;
  }
  switch (irOpcodeCategory(op)) {
  case IrOpCategory::ConstInt:
  case IrOpCategory::ConstFloat:
  case IrOpCategory::Local:
  case IrOpCategory::IntArith:
  case IrOpCategory::IntBitwise:
  case IrOpCategory::FloatArith:
  case IrOpCategory::Compare:
  case IrOpCategory::Convert:
  case IrOpCategory::SignExtend:
  case IrOpCategory::ZeroExtend:
    return true;
  default:
    return false;
  }
}

// The word `address` names: a base value and a constant byte offset, looking through casts and adds of constants.
std::pair<Atom, int64_t> resolveAddress(const FunctionInfo &info, SsaValueId address) {
  Wide offset = 0;
  SsaValueId current = address;
  for (int step = 0; step < 8; ++step) {
    const SsaInstruction *definition = definitionOf(*info.function, current);
    if (definition == nullptr) {
      break;
    }
    if (definition->kind == SsaInstructionKind::Cast) {
      current = definition->operands[0];
      continue;
    }
    const bool isAdd = definition->op == IrOpcode::AddI64 || definition->op == IrOpcode::AddI32;
    const bool isSub = definition->op == IrOpcode::SubI64 || definition->op == IrOpcode::SubI32;
    if ((!isAdd && !isSub) || definition->operands.size() != 2) {
      break;
    }
    const SsaValueId left = definition->operands[0];
    const SsaValueId right = definition->operands[1];
    const std::optional<int64_t> rightConst = info.consts.get(FunctionInfo::atomOf(right));
    const std::optional<int64_t> leftConst = info.consts.get(FunctionInfo::atomOf(left));
    if (rightConst.has_value()) {
      offset += isAdd ? static_cast<Wide>(*rightConst) : -static_cast<Wide>(*rightConst);
      current = left;
    } else if (isAdd && leftConst.has_value()) {
      offset += static_cast<Wide>(*leftConst);
      current = right;
    } else {
      break;
    }
  }
  if (!fits(offset)) {
    return {FunctionInfo::atomOf(address), 0};
  }
  return {FunctionInfo::atomOf(current), static_cast<int64_t>(offset)};
}

void execArithmetic(State &state, const SsaInstruction &instruction, Atom result) {
  const auto operand = [&](size_t index) {
    return FunctionInfo::atomOf(instruction.operands[index]);
  };
  const Atom a = instruction.operands.empty() ? ZeroAtom : operand(0);
  const Atom b = instruction.operands.size() < 2 ? ZeroAtom : operand(1);
  switch (instruction.op) {
  case IrOpcode::AddI32:
  case IrOpcode::AddI64: {
    const Wide lo = state.lower(a) + state.lower(b);
    const Wide hi = state.upper(a) + state.upper(b);
    if (!fits(lo) || !fits(hi)) {
      return; // may wrap: nothing is known
    }
    setRange(state, result, lo, hi);
    if (const std::optional<int64_t> k = state.constant(b)) {
      state.addDiff(result, a, *k);
      state.addDiff(a, result, -static_cast<Wide>(*k));
    } else if (const std::optional<int64_t> k = state.constant(a)) {
      state.addDiff(result, b, *k);
      state.addDiff(b, result, -static_cast<Wide>(*k));
    }
    return;
  }
  case IrOpcode::SubI32:
  case IrOpcode::SubI64: {
    const Wide lo = state.lower(a) - state.upper(b);
    const Wide hi = state.upper(a) - state.lower(b);
    if (!fits(lo) || !fits(hi)) {
      return;
    }
    setRange(state, result, lo, hi);
    if (const std::optional<int64_t> k = state.constant(b)) {
      state.addDiff(result, a, -static_cast<Wide>(*k));
      state.addDiff(a, result, *k);
    }
    return;
  }
  case IrOpcode::MulI32:
  case IrOpcode::MulI64: {
    const Wide corners[] = {state.lower(a) * state.lower(b),
                            state.lower(a) * state.upper(b),
                            state.upper(a) * state.lower(b),
                            state.upper(a) * state.upper(b)};
    const Wide lo = *std::min_element(corners, corners + 4);
    const Wide hi = *std::max_element(corners, corners + 4);
    if (fits(lo) && fits(hi)) {
      setRange(state, result, lo, hi);
    }
    return;
  }
  case IrOpcode::NegI32:
  case IrOpcode::NegI64: {
    const Wide lo = -state.upper(a);
    const Wide hi = -state.lower(a);
    if (fits(lo) && fits(hi)) {
      setRange(state, result, lo, hi);
    }
    return;
  }
  case IrOpcode::DivI32:
  case IrOpcode::DivI64: {
    // A zero divisor ends the program, so the instructions after the division run with a divisor that is not zero.
    const Wide lo = state.lower(a);
    const Wide hi = state.upper(a);
    state.addNotEqual(b, 0);
    if (lo > WideInt64Min) {
      const Wide bound = std::max(absolute(lo), absolute(hi));
      if (lo >= 0 && state.lower(b) >= 1) {
        setRange(state, result, 0, hi);
      } else {
        setRange(state, result, -bound, bound);
      }
    }
    return;
  }
  case IrOpcode::DivU64:
    state.addNotEqual(b, 0);
    if (state.lower(a) >= 0) {
      setRange(state, result, 0, state.upper(a));
      state.addDiff(result, a, 0);
    }
    return;
  case IrOpcode::SextI32:
    if (state.lower(a) >= WideInt32Min && state.upper(a) <= WideInt32Max) {
      state.addEqual(result, a);
    } else {
      setRange(state, result, WideInt32Min, WideInt32Max);
    }
    return;
  case IrOpcode::ZextU8:
    if (state.lower(a) >= 0 && state.upper(a) <= 255) {
      state.addEqual(result, a);
    } else {
      setRange(state, result, 0, 255);
    }
    return;
  case IrOpcode::AndI32:
  case IrOpcode::AndI64:
    for (const Atom bit : {a, b}) {
      if (state.lower(bit) >= 0) {
        state.addDiff(result, bit, 0);
        state.addLower(result, 0);
      }
    }
    return;
  case IrOpcode::OrI32:
  case IrOpcode::OrI64:
  case IrOpcode::XorI32:
  case IrOpcode::XorI64:
    if (state.lower(a) >= 0 && state.lower(b) >= 0) {
      state.addLower(result, 0);
    }
    return;
  case IrOpcode::ShlI32:
    setRange(state, result, WideInt32Min, WideInt32Max);
    return;
  case IrOpcode::ShrI32:
    if (state.lower(a) >= 0 && state.upper(a) <= WideInt32Max) {
      state.addDiff(result, a, 0);
      state.addLower(result, 0);
    } else {
      setRange(state, result, WideInt32Min, WideInt32Max);
    }
    return;
  case IrOpcode::ShrI64:
  case IrOpcode::ShrU64:
    if (state.lower(a) >= 0) {
      state.addDiff(result, a, 0);
      state.addLower(result, 0);
    }
    return;
  default:
    return;
  }
}

void execLocalsAndMemory(const FunctionInfo &info,
                         State &state,
                         const SsaInstruction &instruction,
                         Atom result) {
  switch (instruction.op) {
  case IrOpcode::LoadLocal:
    if (info.tracksLocal(instruction.imm)) {
      const uint32_t slot = static_cast<uint32_t>(instruction.imm);
      const auto held = state.locals.find(slot);
      if (held != state.locals.end()) {
        state.addEqual(result, held->second);
      } else {
        state.locals[slot] = result;
      }
    }
    return;
  case IrOpcode::StoreLocal:
    if (info.tracksLocal(instruction.imm)) {
      state.locals[static_cast<uint32_t>(instruction.imm)] =
          FunctionInfo::atomOf(instruction.operands[0]);
    }
    return;
  case IrOpcode::LoadIndirect: {
    const auto key = resolveAddress(info, instruction.operands[0]);
    const auto held = state.cells.find(key);
    if (held != state.cells.end()) {
      state.addEqual(result, held->second);
    } else {
      state.cells[key] = result;
    }
    return;
  }
  case IrOpcode::StoreIndirect: {
    const auto key = resolveAddress(info, instruction.operands[0]);
    const Atom stored = FunctionInfo::atomOf(instruction.operands[1]);
    state.cells.clear();
    state.cells[key] = stored;
    if (instruction.result != SsaNoValue) {
      state.addEqual(result, stored);
    }
    return;
  }
  case IrOpcode::LoadU8:
  case IrOpcode::LoadStringByte:
  case IrOpcode::LoadStringByteDynamic:
    setRange(state, result, 0, 255);
    return;
  case IrOpcode::LoadStringLength:
    state.addLower(result, 0);
    return;
  case IrOpcode::PushArgc:
    setRange(state, result, 0, WideInt32Max);
    return;
  default:
    return;
  }
}

} // namespace

FunctionInfo makeFunctionInfo(const SsaModule &module, const SsaFunction &function) {
  FunctionInfo info;
  info.module = &module;
  info.function = &function;
  info.consts.byAtom.assign(info.atomCount(), std::nullopt);
  IrFunction locals;
  bool changed = true;
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      if (instruction.kind != SsaInstructionKind::Op) {
        continue;
      }
      if (instruction.op == IrOpcode::LoadLocal || instruction.op == IrOpcode::StoreLocal ||
          instruction.op == IrOpcode::AddressOfLocal ||
          instruction.op == IrOpcode::AddressOfLocalBytes ||
          instruction.op == IrOpcode::FileReadByte) {
        IrInstruction copy;
        copy.op = instruction.op;
        copy.imm = instruction.imm;
        locals.instructions.push_back(copy);
      }
    }
  }
  info.escape = analyzeIrLocalEscape(locals);
  // Constants: a push, and a cast of a constant (a cast keeps the slot). Repeat until a chain of casts is followed.
  while (changed) {
    changed = false;
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.result == SsaNoValue) {
          continue;
        }
        std::optional<int64_t> value;
        if (instruction.kind == SsaInstructionKind::Cast) {
          value = info.consts.get(FunctionInfo::atomOf(instruction.operands[0]));
        } else if (instruction.op == IrOpcode::PushI32 && !instruction.isStringLiteral) {
          value = static_cast<int64_t>(static_cast<int32_t>(instruction.imm));
        } else if (instruction.op == IrOpcode::PushI64 && !instruction.isStringLiteral) {
          value = static_cast<int64_t>(instruction.imm);
        }
        std::optional<int64_t> &slot = info.consts.byAtom[FunctionInfo::atomOf(instruction.result)];
        if (value.has_value() && !slot.has_value()) {
          slot = value;
          changed = true;
        }
      }
    }
  }
  return info;
}

const SsaInstruction *definitionOf(const SsaFunction &function, SsaValueId value) {
  const SsaValue &entry = function.values[value];
  if (entry.isBlockParam) {
    return nullptr;
  }
  return &function.blocks[entry.block].instructions[entry.index];
}

bool isDivision(const SsaInstruction &instruction) {
  return instruction.kind == SsaInstructionKind::Op &&
         (instruction.op == IrOpcode::DivI32 || instruction.op == IrOpcode::DivI64 ||
          instruction.op == IrOpcode::DivU64);
}

void execInstruction(const FunctionInfo &info, State &state, const SsaInstruction &instruction) {
  const Atom result =
      instruction.result == SsaNoValue ? ZeroAtom : FunctionInfo::atomOf(instruction.result);
  if (instruction.result != SsaNoValue) {
    state.forgetAtom(result);
  }
  if (instruction.kind == SsaInstructionKind::Cast) {
    // The cast keeps the slot, and every fact here reads the slot as a signed integer, whatever the types say.
    state.addEqual(result, FunctionInfo::atomOf(instruction.operands[0]));
    return;
  }
  if (!keepsMemory(instruction.op)) {
    state.cells.clear();
  }
  execArithmetic(state, instruction, result);
  execLocalsAndMemory(info, state, instruction, result);
}

namespace {

enum class Relation { Less, LessEqual, Equal, NotEqual };

// `lhs relation rhs` with the operands in order, after the comparison opcode is read as signed or unsigned.
struct Comparison {
  Relation relation = Relation::Equal;
  SsaValueId lhs = SsaNoValue;
  SsaValueId rhs = SsaNoValue;
  bool isUnsigned = false;
};

bool readComparison(const SsaInstruction &instruction, Comparison &out) {
  if (instruction.kind != SsaInstructionKind::Op || instruction.operands.size() != 2) {
    return false;
  }
  out.lhs = instruction.operands[0];
  out.rhs = instruction.operands[1];
  out.isUnsigned = false;
  switch (instruction.op) {
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpEqI64:
    out.relation = Relation::Equal;
    return true;
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpNeI64:
    out.relation = Relation::NotEqual;
    return true;
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLtI64:
    out.relation = Relation::Less;
    return true;
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpLeI64:
    out.relation = Relation::LessEqual;
    return true;
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGtI64:
    out.relation = Relation::Less;
    std::swap(out.lhs, out.rhs);
    return true;
  case IrOpcode::CmpGeI32:
  case IrOpcode::CmpGeI64:
    out.relation = Relation::LessEqual;
    std::swap(out.lhs, out.rhs);
    return true;
  case IrOpcode::CmpLtU64:
    out.relation = Relation::Less;
    out.isUnsigned = true;
    return true;
  case IrOpcode::CmpLeU64:
    out.relation = Relation::LessEqual;
    out.isUnsigned = true;
    return true;
  case IrOpcode::CmpGtU64:
    out.relation = Relation::Less;
    out.isUnsigned = true;
    std::swap(out.lhs, out.rhs);
    return true;
  case IrOpcode::CmpGeU64:
    out.relation = Relation::LessEqual;
    out.isUnsigned = true;
    std::swap(out.lhs, out.rhs);
    return true;
  default:
    return false;
  }
}

void refineComparison(const FunctionInfo &info, State &state, Comparison cmp, bool truth) {
  if (!truth) {
    // Not (a < b) is b <= a, and the other way round; equality flips to inequality.
    switch (cmp.relation) {
    case Relation::Less:
      cmp.relation = Relation::LessEqual;
      std::swap(cmp.lhs, cmp.rhs);
      break;
    case Relation::LessEqual:
      cmp.relation = Relation::Less;
      std::swap(cmp.lhs, cmp.rhs);
      break;
    case Relation::Equal:
      cmp.relation = Relation::NotEqual;
      break;
    case Relation::NotEqual:
      cmp.relation = Relation::Equal;
      break;
    }
  }
  const Atom a = FunctionInfo::atomOf(cmp.lhs);
  const Atom b = FunctionInfo::atomOf(cmp.rhs);
  (void)info;
  switch (cmp.relation) {
  case Relation::Equal:
    state.addEqual(a, b);
    return;
  case Relation::NotEqual:
    if (const std::optional<int64_t> k = state.constant(b)) {
      state.addNotEqual(a, *k);
    } else if (const std::optional<int64_t> k = state.constant(a)) {
      state.addNotEqual(b, *k);
    }
    return;
  case Relation::Less:
  case Relation::LessEqual: {
    const Wide gap = cmp.relation == Relation::Less ? -1 : 0;
    if (cmp.isUnsigned) {
      // Unsigned a <= b with a signed non-negative b bounds a below by zero too, and then both read the same signed.
      if (state.lower(b) >= 0) {
        state.addLower(a, 0);
      }
      if (state.lower(a) < 0 || state.lower(b) < 0) {
        return;
      }
    }
    state.addDiff(a, b, gap);
    return;
  }
  }
}

} // namespace

void refineCondition(const FunctionInfo &info, State &state, SsaValueId condition, bool truth) {
  if (state.bottom) {
    return;
  }
  const SsaInstruction *definition = definitionOf(*info.function, condition);
  if (definition != nullptr) {
    if (definition->kind == SsaInstructionKind::Cast) {
      refineCondition(info, state, definition->operands[0], truth);
      return;
    }
    Comparison cmp;
    if (readComparison(*definition, cmp)) {
      refineComparison(info, state, cmp, truth);
      return;
    }
    const bool isAnd = definition->op == IrOpcode::AndI32 || definition->op == IrOpcode::AndI64;
    const bool isOr = definition->op == IrOpcode::OrI32 || definition->op == IrOpcode::OrI64;
    if (isAnd && truth) {
      refineCondition(info, state, definition->operands[0], true);
      refineCondition(info, state, definition->operands[1], true);
      return;
    }
    if (isOr && !truth) {
      refineCondition(info, state, definition->operands[0], false);
      refineCondition(info, state, definition->operands[1], false);
      return;
    }
  }
  const Atom value = FunctionInfo::atomOf(condition);
  if (truth) {
    state.addNotEqual(value, 0);
  } else {
    state.addEqual(value, ZeroAtom);
  }
}

void passBranchArguments(const FunctionInfo &info,
                         State &state,
                         const SsaBlock &target,
                         const SsaBranchTarget &branch) {
  (void)info;
  if (target.params.empty() || state.bottom) {
    return;
  }
  const size_t count = std::min(target.params.size(), branch.args.size());
  std::vector<Atom> params;
  std::vector<Atom> args;
  for (size_t index = 0; index < count; ++index) {
    params.push_back(FunctionInfo::atomOf(target.params[index]));
    args.push_back(FunctionInfo::atomOf(branch.args[index]));
  }
  const auto isParam = [&](Atom atom) {
    return std::find(params.begin(), params.end(), atom) != params.end();
  };
  const auto isArg = [&](Atom atom) {
    return std::find(args.begin(), args.end(), atom) != args.end();
  };
  // What holds of the arguments now, before the parameters (which may be among them, in a loop) take new values.
  struct Fact {
    Atom x;
    Atom y;
    Wide bound;
  };
  std::vector<Fact> facts;
  for (const auto &[key, bound] : state.diff) {
    if (isArg(key.first) || isArg(key.second)) {
      facts.push_back({key.first, key.second, bound});
    }
  }
  const auto copiesOf = [&](Atom atom) {
    std::vector<Atom> copies;
    if (!isParam(atom)) {
      copies.push_back(atom);
    }
    for (size_t index = 0; index < count; ++index) {
      if (args[index] == atom) {
        copies.push_back(params[index]);
      }
    }
    return copies;
  };
  std::vector<std::pair<Atom, int64_t>> inequalities;
  for (const auto &entry : state.notEqual) {
    if (isArg(entry.first)) {
      inequalities.push_back(entry);
    }
  }
  for (const Atom param : params) {
    state.forgetAtom(param);
  }
  for (size_t index = 0; index < count; ++index) {
    if (!isParam(args[index])) {
      state.addEqual(params[index], args[index]);
    }
  }
  for (const auto &[atom, value] : inequalities) {
    for (const Atom copy : copiesOf(atom)) {
      if (copy != atom) {
        state.addNotEqual(copy, value);
      }
    }
  }
  for (const Fact &fact : facts) {
    for (const Atom x : copiesOf(fact.x)) {
      for (const Atom y : copiesOf(fact.y)) {
        if (x != fact.x || y != fact.y) {
          state.addDiff(x, y, fact.bound);
        }
      }
    }
  }
}

FaultBlock classifyFaultBlock(const SsaModule &module, const SsaBlock &block) {
  FaultBlock result;
  if (!ssaSuccessors(block).empty()) {
    return result;
  }
  const bool traps = block.terminator.kind == SsaTerminatorKind::Trap;
  bool printsError = false;
  bool outOfBounds = false;
  for (const SsaInstruction &instruction : block.instructions) {
    if (instruction.kind != SsaInstructionKind::Op || instruction.op != IrOpcode::PrintString ||
        (decodePrintFlags(instruction.imm) & PrintFlagStderr) == 0) {
      continue;
    }
    printsError = true;
    const uint64_t index = decodePrintStringIndex(instruction.imm);
    if (index < module.stringTable.size() &&
        module.stringTable[index].find("out of bounds") != std::string::npos) {
      outOfBounds = true;
    }
  }
  if (!traps && !printsError) {
    return result;
  }
  result.isFault = true;
  result.kind = outOfBounds ? SsaObligationKind::Bounds : SsaObligationKind::Contract;
  return result;
}

} // namespace primec::ssa_range
