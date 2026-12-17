#include "SsaPasses.h"

#include "SsaEditor.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>

namespace primec::ir_opt {
namespace {

// local-sroa: a function whose local addresses never leave it reads and writes those locals directly.
//
// AddressOfLocal makes a frame address (the slot index times IrSlotBytes). When every value derived from one (copied
// through locals with LoadLocal/StoreLocal, moved by a constant with AddI*/SubI*, retyped by a Cast) is only ever the
// address operand of a LoadIndirect or StoreIndirect, and each such address names one known, aligned slot of this frame
// on every path, the indirect accesses become LoadLocal/StoreLocal of that slot and the address computations disappear.
// With no AddressOfLocal left, IrLocalEscape no longer pins the function's slots, so copy-prop, dead-store and the
// native register allocators treat them as ordinary locals.
//
// An indirect access through an address built only from pushed constants (a null reference plus a field offset) is left
// to memory too: the VM resolves it to a slot of the entry frame, so the function keeps all its slots. Other addresses
// are taken not to name this frame, as IrLocalEscape does for every function without AddressOfLocal.
//
// It is all or nothing per function: when one derived value reaches anything else (a call, a store as data, a
// comparison, a return, a branch condition, a block parameter, a merge with a different value, an address outside the
// frame), the function is left as it is. The rewritten accesses touch the very slot the address named, and an in-range,
// aligned frame address cannot fault, so results and fault order are unchanged.

// Functions whose block count times local count exceeds this are left alone: the analysis keeps one state per block.
constexpr size_t MaxStateCells = 8u * 1024u * 1024u;
constexpr int MaxRounds = 64;

enum class Kind : uint8_t {
  Bottom,   // not computed yet
  Unknown,  // anything that is not a frame address of this function
  Address,  // the frame byte offset `offset`
  Mixed,    // an address on some path and something else on another
  Constant, // the integer `offset`, built from pushed constants (not an address)
};

struct Value {
  Kind kind = Kind::Bottom;
  int64_t offset = 0;

  bool operator==(const Value &other) const {
    return kind == other.kind &&
           ((kind != Kind::Address && kind != Kind::Constant) || offset == other.offset);
  }
  bool tracked() const {
    return kind == Kind::Address || kind == Kind::Mixed;
  }
};

Value meet(const Value &a, const Value &b) {
  if (a.kind == Kind::Bottom) {
    return b;
  }
  if (b.kind == Kind::Bottom || a == b) {
    return a;
  }
  if (a.tracked() || b.tracked()) {
    return Value{Kind::Mixed, 0};
  }
  return Value{Kind::Unknown, 0}; // two different integers, or an integer and anything else
}

bool isOffsetArithmetic(IrOpcode op) {
  return op == IrOpcode::AddI64 || op == IrOpcode::AddI32 || op == IrOpcode::SubI64 ||
         op == IrOpcode::SubI32;
}

int64_t wrappingStep(int64_t base, int64_t delta, bool add) {
  const uint64_t lhs = static_cast<uint64_t>(base);
  const uint64_t rhs = static_cast<uint64_t>(delta);
  return static_cast<int64_t>(add ? (lhs + rhs) : (lhs - rhs));
}

enum class Action : uint8_t {
  Keep,
  Erase,        // an instruction that only moves or derives a frame address
  ToLoadLocal,  // LoadIndirect of a known slot
  ToStoreLocal, // StoreIndirect of a known slot
};

struct Decision {
  Action action = Action::Keep;
  uint64_t slot = 0;
};

class Analyzer {
public:
  Analyzer(const SsaFunction &function, size_t frameSlots)
      : function_(function), frameSlots_(frameSlots), kinds_(function.values.size()),
        entry_(function.blocks.size()), seen_(function.blocks.size(), false),
        decisions_(function.blocks.size()) {
    for (size_t b = 0; b < function.blocks.size(); ++b) {
      decisions_[b].assign(function.blocks[b].instructions.size(), Decision{});
    }
  }

  // Runs the analysis to a fixed point and then decides every instruction. Returns false when the function must be left
  // alone.
  bool run() {
    entry_[0].assign(frameSlots_, Value{Kind::Unknown, 0});
    seen_[0] = true;
    for (const SsaValueId param : function_.blocks[0].params) {
      kinds_[param] = Value{Kind::Unknown, 0};
    }
    for (int round = 0;; ++round) {
      if (round == MaxRounds) {
        return false;
      }
      moved_ = false;
      for (size_t b = 0; b < function_.blocks.size(); ++b) {
        if (seen_[b] && !runBlock(b, false)) {
          return false;
        }
      }
      if (!moved_) {
        break;
      }
    }
    for (size_t b = 0; b < function_.blocks.size(); ++b) {
      if (!seen_[b]) {
        continue;
      }
      for (const SsaValueId param : function_.blocks[b].params) {
        if (kinds_[param].tracked()) {
          return false; // an address carried by a block parameter cannot be removed from one path only
        }
      }
      if (!runBlock(b, true)) {
        return false;
      }
    }
    return true;
  }

  const Decision &decision(size_t block, size_t index) const {
    return decisions_[block][index];
  }
  const Value &kind(SsaValueId value) const {
    return kinds_[value];
  }
  bool rewrites() const {
    for (const auto &block : decisions_) {
      for (const Decision &decision : block) {
        if (decision.action != Action::Keep) {
          return true;
        }
      }
    }
    return false;
  }

private:
  // The VM resolves an address it can name as a frame slot even when the program built it from an integer (a null
  // reference plus a field offset reads slot 1 of the entry frame). Such an access may read or write any slot, so a
  // function that makes one keeps its slots in memory.
  static bool isForged(const Value &value) {
    return value.kind == Kind::Constant;
  }

  bool slotOf(const Value &value, uint64_t &slot) const {
    if (value.kind != Kind::Address || value.offset < 0 ||
        value.offset % static_cast<int64_t>(IrSlotBytes) != 0) {
      return false;
    }
    const uint64_t index = static_cast<uint64_t>(value.offset) / IrSlotBytes;
    if (index >= frameSlots_) {
      return false;
    }
    slot = index;
    return true;
  }

  void assign(SsaValueId value, const Value &kind) {
    const Value merged = meet(kinds_[value], kind);
    if (!(merged == kinds_[value])) {
      kinds_[value] = merged;
      moved_ = true;
    }
  }

  Value read(SsaValueId value) const {
    const Value &stored = kinds_[value];
    return stored.kind == Kind::Bottom ? Value{Kind::Unknown, 0} : stored;
  }

  // Interprets one block. With `decide` set, records the action of every instruction (the states are final then).
  // Returns false when a tracked value is used in a way the rewrite cannot express.
  bool runBlock(size_t b, bool decide) {
    const SsaBlock &block = function_.blocks[b];
    std::vector<Value> locals = entry_[b];
    for (size_t i = 0; i < block.instructions.size(); ++i) {
      const SsaInstruction &instruction = block.instructions[i];
      Decision &decision = decisions_[b][i];
      const auto mark = [&](Action action, uint64_t slot = 0) {
        if (decide) {
          decision = Decision{action, slot};
        }
      };
      if (instruction.kind == SsaInstructionKind::Cast) {
        const Value operand = read(instruction.operands[0]);
        assign(instruction.result, operand);
        if (operand.kind == Kind::Mixed) {
          return false;
        }
        if (operand.kind == Kind::Address) {
          mark(Action::Erase);
        }
        continue;
      }
      switch (instruction.op) {
      case IrOpcode::AddressOfLocal:
        if (instruction.imm >= frameSlots_) {
          return false;
        }
        assign(instruction.result,
               Value{Kind::Address, static_cast<int64_t>(instruction.imm * IrSlotBytes)});
        mark(Action::Erase);
        continue;
      case IrOpcode::LoadLocal: {
        const Value value = instruction.imm < frameSlots_
                                ? locals[static_cast<size_t>(instruction.imm)]
                                : Value{Kind::Unknown, 0};
        if (value.kind == Kind::Mixed) {
          return false;
        }
        assign(instruction.result, value);
        if (value.kind == Kind::Address) {
          mark(Action::Erase);
        }
        continue;
      }
      case IrOpcode::StoreLocal: {
        const Value value = read(instruction.operands[0]);
        if (value.kind == Kind::Mixed) {
          return false;
        }
        if (instruction.imm < frameSlots_) {
          locals[static_cast<size_t>(instruction.imm)] = value;
        } else if (value.kind == Kind::Address) {
          return false;
        }
        if (value.kind == Kind::Address) {
          mark(Action::Erase);
        }
        continue;
      }
      case IrOpcode::LoadIndirect: {
        const Value address = read(instruction.operands[0]);
        if (isForged(address) && decide) {
          return false; // judged on the final states, where loops may widen it
        }
        if (address.tracked()) {
          uint64_t slot = 0;
          if (!slotOf(address, slot)) {
            return false;
          }
          mark(Action::ToLoadLocal, slot);
          const Value loaded = locals[static_cast<size_t>(slot)];
          if (loaded.tracked()) {
            return false; // an address stored in memory and read back: keep it simple
          }
          assign(instruction.result, Value{Kind::Unknown, 0});
        } else {
          assign(instruction.result, Value{Kind::Unknown, 0});
        }
        continue;
      }
      case IrOpcode::StoreIndirect: {
        const Value address = read(instruction.operands[0]);
        const Value value = read(instruction.operands[1]);
        if (value.tracked()) {
          return false; // an address stored as data leaves through memory
        }
        if (isForged(address) && decide) {
          return false;
        }
        if (address.tracked()) {
          uint64_t slot = 0;
          if (!slotOf(address, slot)) {
            return false;
          }
          locals[static_cast<size_t>(slot)] = value;
          mark(Action::ToStoreLocal, slot);
        }
        // A store through any other address is taken not to reach this frame, the rule IrLocalEscape applies to every
        // function without AddressOfLocal; addresses built from constants are rejected above.
        if (instruction.result != SsaNoValue) {
          assign(instruction.result, value); // the store leaves the stored value
        }
        continue;
      }
      case IrOpcode::FileReadByte:
        if (instruction.imm < frameSlots_) {
          locals[static_cast<size_t>(instruction.imm)] = Value{Kind::Unknown, 0};
        }
        break;
      case IrOpcode::PushI32:
      case IrOpcode::PushI64:
        if (!instruction.isStringLiteral && instruction.result != SsaNoValue) {
          assign(instruction.result,
                 Value{Kind::Constant,
                       instruction.op == IrOpcode::PushI32
                           ? static_cast<int64_t>(
                                 static_cast<int32_t>(static_cast<uint32_t>(instruction.imm)))
                           : static_cast<int64_t>(instruction.imm)});
          continue;
        }
        break;
      default:
        break;
      }

      if (isOffsetArithmetic(instruction.op) && instruction.operands.size() == 2) {
        const Value base = read(instruction.operands[0]);
        const Value step = read(instruction.operands[1]);
        const bool add = instruction.op == IrOpcode::AddI64 || instruction.op == IrOpcode::AddI32;
        if (base.tracked()) {
          if (base.kind == Kind::Mixed || step.kind != Kind::Constant) {
            return false;
          }
          assign(instruction.result,
                 Value{Kind::Address, wrappingStep(base.offset, step.offset, add)});
          mark(Action::Erase);
          continue;
        }
        if (isForged(base) && isForged(step)) {
          assign(instruction.result,
                 Value{Kind::Constant, wrappingStep(base.offset, step.offset, add)});
          continue;
        }
      }
      if ((instruction.op == IrOpcode::LoadU8 && isForged(read(instruction.operands[0]))) ||
          (instruction.op == IrOpcode::StoreU8 && isForged(read(instruction.operands[0])))) {
        if (decide) {
          return false;
        }
      }
      // Any other use of an address (a call, a comparison, a print, arithmetic with a non-constant) leaves the function
      // alone.
      for (const SsaValueId operand : instruction.operands) {
        if (read(operand).tracked()) {
          return false;
        }
      }
      if (instruction.result != SsaNoValue) {
        assign(instruction.result, Value{Kind::Unknown, 0});
      }
    }

    const SsaTerminator &terminator = block.terminator;
    if (terminator.value != SsaNoValue && read(terminator.value).tracked()) {
      return false;
    }
    for (const SsaBranchTarget *edge : {&terminator.onTrue, &terminator.onFalse}) {
      if (terminator.kind != SsaTerminatorKind::Br &&
          terminator.kind != SsaTerminatorKind::CondBr) {
        break;
      }
      if (edge == &terminator.onFalse && terminator.kind != SsaTerminatorKind::CondBr) {
        break;
      }
      const SsaBlockId target = edge->block;
      if (!seen_[target]) {
        entry_[target] = locals;
        seen_[target] = true;
        moved_ = true;
      } else {
        for (size_t s = 0; s < locals.size(); ++s) {
          const Value merged = meet(entry_[target][s], locals[s]);
          if (!(merged == entry_[target][s])) {
            entry_[target][s] = merged;
            moved_ = true;
          }
        }
      }
      const std::vector<SsaValueId> &params = function_.blocks[target].params;
      for (size_t k = 0; k < edge->args.size() && k < params.size(); ++k) {
        assign(params[k], read(edge->args[k]));
      }
    }
    return true;
  }

  const SsaFunction &function_;
  const size_t frameSlots_;
  std::vector<Value> kinds_;
  std::vector<std::vector<Value>> entry_;
  std::vector<bool> seen_;
  std::vector<std::vector<Decision>> decisions_;
  bool moved_ = false;
};

bool replaceLocalAddresses(SsaFunction &function, std::string &error) {
  size_t frameSlots = 0;
  bool addressTaken = false;
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      if (instruction.kind != SsaInstructionKind::Op) {
        continue;
      }
      if (instruction.op == IrOpcode::AddressOfLocalBytes) {
        return false; // a machine address of the frame is not a slot address this pass can follow
      }
      if (instruction.op == IrOpcode::LoadLocal || instruction.op == IrOpcode::StoreLocal ||
          instruction.op == IrOpcode::AddressOfLocal) {
        // The frame every backend gives the function (VM, optcpp and native count it this way).
        frameSlots = std::max<size_t>(
            frameSlots, static_cast<size_t>(std::min<uint64_t>(instruction.imm, UINT32_MAX)) + 1);
        addressTaken |= instruction.op == IrOpcode::AddressOfLocal;
      }
    }
  }
  if (!addressTaken || function.blocks.size() * frameSlots > MaxStateCells) {
    return false;
  }
  Analyzer analyzer(function, frameSlots);
  if (!analyzer.run() || !analyzer.rewrites()) {
    return false;
  }

  SsaEditor editor(function);
  std::vector<SsaValueId> seeds;
  for (size_t b = 0; b < function.blocks.size(); ++b) {
    SsaBlock &block = function.blocks[b];
    for (size_t i = 0; i < block.instructions.size(); ++i) {
      SsaInstruction &instruction = block.instructions[i];
      const Decision &decision = analyzer.decision(b, i);
      switch (decision.action) {
      case Action::Keep:
        break;
      case Action::Erase:
        for (const SsaValueId operand : instruction.operands) {
          seeds.push_back(operand);
        }
        editor.erase(static_cast<SsaBlockId>(b), i);
        break;
      case Action::ToLoadLocal:
        instruction.op = IrOpcode::LoadLocal;
        instruction.imm = decision.slot;
        instruction.operands.clear();
        editor.markChanged();
        break;
      case Action::ToStoreLocal: {
        const SsaValueId stored = instruction.operands[1];
        if (instruction.result != SsaNoValue) {
          editor.replace(instruction.result, stored);
          instruction.result = SsaNoValue;
        }
        instruction.op = IrOpcode::StoreLocal;
        instruction.imm = decision.slot;
        instruction.operands = {stored};
        editor.markChanged();
        break;
      }
      }
    }
  }
  ssaRemoveUnread(editor, &seeds);
  return editor.apply(error);
}

} // namespace

bool runLocalSroaSsa(SsaFunction &function,
                     const SsaModule &,
                     const IrPassContext &,
                     bool &changed,
                     std::string &error) {
  changed = false;
  // The editor changes the function only after the analysis has accepted it, so a declined function is untouched.
  if (!replaceLocalAddresses(function, error)) {
    return error.empty();
  }
  changed = true;
  return true;
}

} // namespace primec::ir_opt
