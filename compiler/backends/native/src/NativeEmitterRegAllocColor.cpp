#include "NativeEmitterRegAlloc.h"

#include "NativeEmitterPromotion.h"

#include <algorithm>
#include <limits>

namespace primec::native_emitter {
namespace {

bool isIntegerComparison(IrOpcode op) {
  switch (op) {
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGeI32:
  case IrOpcode::CmpEqI64:
  case IrOpcode::CmpNeI64:
  case IrOpcode::CmpLtI64:
  case IrOpcode::CmpLeI64:
  case IrOpcode::CmpGtI64:
  case IrOpcode::CmpGeI64:
  case IrOpcode::CmpLtU64:
  case IrOpcode::CmpLeU64:
  case IrOpcode::CmpGtU64:
  case IrOpcode::CmpGeU64:
    return true;
  default:
    return false;
  }
}

bool isFloatComparison(IrOpcode op) {
  switch (op) {
  case IrOpcode::CmpEqF32:
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGeF32:
  case IrOpcode::CmpEqF64:
  case IrOpcode::CmpNeF64:
  case IrOpcode::CmpLtF64:
  case IrOpcode::CmpLeF64:
  case IrOpcode::CmpGtF64:
  case IrOpcode::CmpGeF64:
    return true;
  default:
    return false;
  }
}

constexpr uint32_t NoPosition = std::numeric_limits<uint32_t>::max();

bool isFloatOperation(IrOpcode op) {
  switch (op) {
  case IrOpcode::AddF32:
  case IrOpcode::SubF32:
  case IrOpcode::MulF32:
  case IrOpcode::DivF32:
  case IrOpcode::NegF32:
  case IrOpcode::AddF64:
  case IrOpcode::SubF64:
  case IrOpcode::MulF64:
  case IrOpcode::DivF64:
  case IrOpcode::NegF64:
  case IrOpcode::ConvertF32ToF64:
  case IrOpcode::ConvertF64ToF32:
    return true;
  default:
    return false;
  }
}

// Records whether `op` reads and writes its values as floats (in xmm registers), 128-bit SIMD
// vectors (in v/q registers), or integers (in general registers). Templates, calls, returns and
// frame accesses take any class.
void markRegisterClassAccess(IrOpcode op,
                             const RegAllocInstruction &instruction,
                             std::vector<bool> &floatAccess,
                             std::vector<bool> &integerAccess,
                             std::vector<bool> &vecAccess) {
  const auto mark = [](const std::vector<uint32_t> &values, std::vector<bool> &access) {
    for (const uint32_t value : values) {
      access[value] = true;
    }
  };
  if (isFloatOperation(op)) {
    mark(instruction.uses, floatAccess);
    mark(instruction.defs, floatAccess);
    return;
  }
  switch (op) {
  case IrOpcode::SimdSplat:
    // uses[0] is a scalar lane value (i32, i16, u8, or f32); defs[0] is the 128-bit vector.
    mark(instruction.defs, vecAccess);
    return;
  case IrOpcode::SimdExtractLane:
    // uses[0] is the 128-bit vector; defs[0] is a scalar lane value.
    mark(instruction.uses, vecAccess);
    return;
  case IrOpcode::SimdReplaceLane:
    // uses[0] is the 128-bit vector, uses[1] is the scalar lane value; defs[0] is the 128-bit vector.
    if (!instruction.uses.empty()) {
      vecAccess[instruction.uses[0]] = true;
    }
    mark(instruction.defs, vecAccess);
    return;
  case IrOpcode::SimdLoad:
    // uses[0] is the byte pointer; defs[0] is the 128-bit vector.
    mark(instruction.uses, integerAccess);
    mark(instruction.defs, vecAccess);
    return;
  case IrOpcode::SimdStore:
    // uses[0] is the byte pointer, uses[1] is the 128-bit vector.
    if (instruction.uses.size() >= 1) {
      integerAccess[instruction.uses[0]] = true;
    }
    if (instruction.uses.size() >= 2) {
      vecAccess[instruction.uses[1]] = true;
    }
    return;
  case IrOpcode::SimdUnary:
  case IrOpcode::SimdBinary:
  case IrOpcode::SimdTernary:
  case IrOpcode::SimdCmp:
  case IrOpcode::SimdShuffle:
  case IrOpcode::SimdSelect:
    mark(instruction.uses, vecAccess);
    mark(instruction.defs, vecAccess);
    return;
  case IrOpcode::CmpEqF32:
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGeF32:
  case IrOpcode::CmpEqF64:
  case IrOpcode::CmpNeF64:
  case IrOpcode::CmpLtF64:
  case IrOpcode::CmpLeF64:
  case IrOpcode::CmpGtF64:
  case IrOpcode::CmpGeF64:
  case IrOpcode::ConvertF32ToI32:
  case IrOpcode::ConvertF32ToI64:
  case IrOpcode::ConvertF64ToI32:
  case IrOpcode::ConvertF64ToI64:
    mark(instruction.uses, floatAccess);
    mark(instruction.defs, integerAccess);
    return;
  case IrOpcode::ConvertI32ToF32:
  case IrOpcode::ConvertI64ToF32:
  case IrOpcode::ConvertI32ToF64:
  case IrOpcode::ConvertI64ToF64:
    mark(instruction.uses, integerAccess);
    mark(instruction.defs, floatAccess);
    return;
  case IrOpcode::AddI32:
  case IrOpcode::AddI64:
  case IrOpcode::SubI32:
  case IrOpcode::SubI64:
  case IrOpcode::MulI32:
  case IrOpcode::MulI64:
  case IrOpcode::NegI32:
  case IrOpcode::NegI64:
  case IrOpcode::SextI32:
  case IrOpcode::LoadStringByte:
  case IrOpcode::JumpIfZero:
    mark(instruction.uses, integerAccess);
    mark(instruction.defs, integerAccess);
    return;
  default:
    break;
  }
  if (isIntegerComparison(op)) {
    mark(instruction.uses, integerAccess);
    mark(instruction.defs, integerAccess);
  }
}

} // namespace

void allocateRegisters(const IrFunction &opStream,
                       RegAllocFolded &folded,
                       const std::vector<uint8_t> &pool,
                       const RegAllocFloatRegisters &floatRegisters,
                       const RegAllocSimdRegisters &simdRegisters) {
  RegAllocFunctionPlan &out = folded.plan;
  const size_t valueCount = folded.valueCount;
  const std::vector<uint32_t> &canonical = folded.canonical;
  const std::vector<bool> &isConstant = folded.isConstant;
  const std::vector<uint64_t> &constant = folded.constant;
  // Readers per value, to find compares whose only reader is the branch after them.
  std::vector<uint32_t> readers(valueCount, 0);
  for (const RegAllocBlock &block : out.blocks) {
    for (const RegAllocInstruction &instruction : block.instructions) {
      for (const uint32_t use : instruction.uses) {
        ++readers[use];
      }
    }
    for (const RegAllocEdge &edge : block.edges) {
      for (const RegAllocMove &move : edge.moves) {
        ++readers[move.source];
      }
    }
  }
  std::vector<bool> fused(valueCount, false);
  for (RegAllocBlock &block : out.blocks) {
    for (size_t i = 0; i + 1 < block.instructions.size(); ++i) {
      RegAllocInstruction &compare = block.instructions[i];
      const RegAllocInstruction &branch = block.instructions[i + 1];
      const IrOpcode compareOp = opStream.instructions[compare.irIndex].op;
      const IrOpcode branchOp = opStream.instructions[branch.irIndex].op;
      const bool fusable = isIntegerComparison(compareOp) ||
                           (floatRegisters.fuseCompares && isFloatComparison(compareOp));
      if (compare.folded || !fusable || branchOp != IrOpcode::JumpIfZero ||
          compare.defs.size() != 1 || branch.uses.size() != 1 ||
          branch.uses.front() != compare.defs.front() || readers[compare.defs.front()] != 1) {
        continue;
      }
      compare.fusedIntoBranch = true;
      fused[compare.defs.front()] = true;
    }
  }

  // Live ranges. Every value is written and read inside one block.
  out.rangeStart.assign(valueCount, NoPosition);
  out.rangeEnd.assign(valueCount, 0);
  const auto define = [&](uint32_t value, uint32_t position) {
    out.rangeStart[value] = std::min(out.rangeStart[value], position);
    out.rangeEnd[value] = std::max(out.rangeEnd[value], position);
  };
  const auto read = [&](uint32_t value, uint32_t position) {
    out.rangeEnd[value] = std::max(out.rangeEnd[value], position);
  };
  for (const RegAllocBlock &block : out.blocks) {
    if (!block.reachable) {
      continue;
    }
    const uint32_t entryPosition = static_cast<uint32_t>(block.start * 4);
    const uint32_t exitPosition = static_cast<uint32_t>(block.end * 4 - 1);
    for (const uint32_t value : block.entryValues) {
      define(value, entryPosition);
    }
    for (const uint32_t value : block.zeroValues) {
      define(value, entryPosition);
    }
    for (const RegAllocInstruction &instruction : block.instructions) {
      for (const uint32_t use : instruction.uses) {
        read(use, regAllocUsePosition(instruction.irIndex));
      }
      for (const uint32_t def : instruction.defs) {
        define(def, regAllocDefPosition(instruction.irIndex));
      }
    }
    for (const RegAllocEdge &edge : block.edges) {
      for (const RegAllocMove &move : edge.moves) {
        read(move.source, exitPosition);
      }
      // A successor's entry values are written where it starts.
      const RegAllocBlock &successor = out.blocks[edge.successorBlock];
      for (const RegAllocMove &move : edge.moves) {
        define(move.destination, static_cast<uint32_t>(successor.start * 4));
      }
    }
  }

  for (RegAllocBlock &block : out.blocks) {
    block.values.insert(block.values.end(), block.entryValues.begin(), block.entryValues.end());
    block.values.insert(block.values.end(), block.zeroValues.begin(), block.zeroValues.end());
    for (const RegAllocInstruction &instruction : block.instructions) {
      block.values.insert(block.values.end(), instruction.defs.begin(), instruction.defs.end());
    }
  }
  for (const RegAllocBlock &block : out.blocks) {
    for (const RegAllocEdge &edge : block.edges) {
      for (const RegAllocMove &move : edge.moves) {
        out.blocks[edge.successorBlock].values.push_back(move.destination);
      }
    }
  }
  for (RegAllocBlock &block : out.blocks) {
    std::sort(block.values.begin(), block.values.end());
    block.values.erase(std::unique(block.values.begin(), block.values.end()), block.values.end());
  }

  out.locations.assign(valueCount, RegAllocLocation{});
  std::vector<uint32_t> homed;
  for (uint32_t value = 0; value < valueCount; ++value) {
    if (isConstant[value]) {
      out.locations[value].kind = RegAllocLocationKind::Imm;
      out.locations[value].imm = constant[value];
      continue;
    }
    if (fused[value] || out.rangeStart[value] == NoPosition || canonical[value] != value) {
      continue;
    }
    homed.push_back(value);
  }

  // How often each value is touched, from the estimated execution count of the instructions
  // that read or write it (NativeEmitterPromotion.h), so the hot values win the registers.
  const std::vector<uint64_t> frequency = estimateInstructionFrequency(opStream);
  std::vector<double> weight(valueCount, 0.0);
  // Two-address preferences: the result of `a OP b` (and of Neg/SextI32) is best computed in a's
  // register when a dies there.
  std::vector<std::vector<uint32_t>> preferred(valueCount);
  // Which values float, integer, and 128-bit SIMD operations touch: a class touched by any SIMD
  // operation lives in v/q registers (or VecSlot); a class only float operations touch lives in
  // xmm/d registers.
  std::vector<bool> floatAccess(valueCount, false);
  std::vector<bool> integerAccess(valueCount, false);
  std::vector<bool> vecAccess(valueCount, false);
  for (const RegAllocBlock &block : out.blocks) {
    for (const RegAllocInstruction &instruction : block.instructions) {
      if (!instruction.folded) {
        markRegisterClassAccess(opStream.instructions[instruction.irIndex].op,
                                instruction,
                                floatAccess,
                                integerAccess,
                                vecAccess);
      }
      const double executions = static_cast<double>(frequency[instruction.irIndex]);
      for (const uint32_t use : instruction.uses) {
        weight[use] += executions;
      }
      for (const uint32_t def : instruction.defs) {
        weight[def] += executions;
      }
      const IrOpcode op = opStream.instructions[instruction.irIndex].op;
      const bool twoAddress = op == IrOpcode::AddI32 || op == IrOpcode::AddI64 ||
                              op == IrOpcode::SubI32 || op == IrOpcode::SubI64 ||
                              op == IrOpcode::MulI32 || op == IrOpcode::MulI64 ||
                              op == IrOpcode::NegI32 || op == IrOpcode::NegI64 ||
                              op == IrOpcode::SextI32 || isFloatOperation(op);
      if (twoAddress && instruction.defs.size() == 1) {
        // Add and multiply commute, so either operand's register will do.
        const bool commutes = op == IrOpcode::AddI32 || op == IrOpcode::AddI64 ||
                              op == IrOpcode::MulI32 || op == IrOpcode::MulI64 ||
                              op == IrOpcode::AddF32 || op == IrOpcode::AddF64 ||
                              op == IrOpcode::MulF32 || op == IrOpcode::MulF64;
        for (size_t operand = 0; operand < instruction.uses.size() && (operand == 0 || commutes);
             ++operand) {
          const uint32_t use = instruction.uses[operand];
          if (!isConstant[use]) {
            preferred[instruction.defs.front()].push_back(use);
            preferred[use].push_back(instruction.defs.front());
          }
        }
      }
    }
  }

  // Classes: values joined by an edge copy share a home when their ranges do not meet, which
  // removes the copy. A local becomes one class across the blocks where it is live.
  std::vector<uint32_t> parent(valueCount);
  for (uint32_t value = 0; value < valueCount; ++value) {
    parent[value] = value;
  }
  const auto find = [&](uint32_t value) {
    while (parent[value] != value) {
      parent[value] = parent[parent[value]];
      value = parent[value];
    }
    return value;
  };
  std::vector<std::vector<uint32_t>> members(valueCount);
  for (const uint32_t value : homed) {
    members[value].push_back(value);
  }
  const auto overlaps = [&](uint32_t a, uint32_t b) {
    return out.rangeStart[a] <= out.rangeEnd[b] && out.rangeStart[b] <= out.rangeEnd[a];
  };
  for (const RegAllocBlock &block : out.blocks) {
    for (const RegAllocEdge &edge : block.edges) {
      for (const RegAllocMove &move : edge.moves) {
        const RegAllocLocation &sourceKind = out.locations[move.source];
        if (sourceKind.kind == RegAllocLocationKind::Imm || fused[move.source] ||
            out.rangeStart[move.destination] == NoPosition) {
          continue;
        }
        uint32_t left = find(move.source);
        uint32_t right = find(move.destination);
        if (left == right) {
          continue;
        }
        bool conflict = false;
        for (const uint32_t a : members[left]) {
          for (const uint32_t b : members[right]) {
            if (overlaps(a, b)) {
              conflict = true;
              break;
            }
          }
          if (conflict) {
            break;
          }
        }
        if (conflict) {
          continue;
        }
        if (members[left].size() < members[right].size()) {
          std::swap(left, right);
        }
        parent[right] = left;
        members[left].insert(members[left].end(), members[right].begin(), members[right].end());
        members[right].clear();
      }
    }
  }
  // Two-address results join the class of an operand that dies at the operation, so a local
  // updated in place (`x = x + 1`) keeps one register through the operation.
  const auto tryUnion = [&](uint32_t a, uint32_t b) {
    uint32_t left = find(a);
    uint32_t right = find(b);
    if (left == right) {
      return true;
    }
    for (const uint32_t x : members[left]) {
      for (const uint32_t y : members[right]) {
        if (overlaps(x, y)) {
          return false;
        }
      }
    }
    if (members[left].size() < members[right].size()) {
      std::swap(left, right);
    }
    parent[right] = left;
    members[left].insert(members[left].end(), members[right].begin(), members[right].end());
    members[right].clear();
    return true;
  };
  for (uint32_t value = 0; value < valueCount; ++value) {
    if (out.rangeStart[value] == NoPosition || canonical[value] != value || isConstant[value] ||
        fused[value]) {
      continue;
    }
    // Prefer the operand from the larger class: a local carried through the function rather
    // than a temporary such as a comparison result.
    std::vector<uint32_t> partners;
    for (const uint32_t partner : preferred[value]) {
      if (partner < value && out.rangeStart[partner] != NoPosition && !isConstant[partner] &&
          !fused[partner]) {
        partners.push_back(partner);
      }
    }
    std::stable_sort(partners.begin(), partners.end(), [&](uint32_t a, uint32_t b) {
      return members[find(a)].size() > members[find(b)].size();
    });
    for (const uint32_t partner : partners) {
      if (tryUnion(value, partner)) {
        break;
      }
    }
  }

  std::vector<uint32_t> classes;
  std::vector<double> classWeight(valueCount, 0.0);
  for (const uint32_t value : homed) {
    const uint32_t root = find(value);
    if (root == value) {
      classes.push_back(value);
    }
    classWeight[root] += weight[value];
  }

  // Interference between values: their ranges meet.
  std::vector<std::vector<uint32_t>> neighbours(valueCount);
  {
    std::vector<uint32_t> byStart = homed;
    std::sort(byStart.begin(), byStart.end(), [&](uint32_t a, uint32_t b) {
      return out.rangeStart[a] < out.rangeStart[b];
    });
    std::vector<uint32_t> open;
    for (const uint32_t value : byStart) {
      for (size_t i = 0; i < open.size();) {
        if (out.rangeEnd[open[i]] < out.rangeStart[value]) {
          open[i] = open.back();
          open.pop_back();
        } else {
          ++i;
        }
      }
      for (const uint32_t other : open) {
        neighbours[value].push_back(other);
        neighbours[other].push_back(value);
      }
      open.push_back(value);
    }
  }

  // Greedy colouring by spill cost per position held, so short busy values (operands,
  // comparison results) come before long-lived locals that sit idle for most of a loop. A class
  // takes one register everywhere when one is free across all its members; otherwise it is
  // split at block boundaries and each member gets a register of its own or a slot.
  std::vector<double> classLength(valueCount, 0.0);
  for (const uint32_t value : homed) {
    classLength[find(value)] +=
        static_cast<double>(out.rangeEnd[value] - out.rangeStart[value] + 1);
  }
  std::sort(classes.begin(), classes.end(), [&](uint32_t a, uint32_t b) {
    const double left = classWeight[a] / classLength[a];
    const double right = classWeight[b] / classLength[b];
    if (left != right) {
      return left > right;
    }
    return a < b;
  });
  std::vector<RegAllocLocation> home(valueCount);
  uint32_t slotCount = 0;
  // Two separate bitmasks: `usedGpr` tracks general registers (bits 0..31), `usedFp` tracks float
  // and 128-bit SIMD registers (bits 0..31) so scalar `dN` and vector `vN` never collide.
  const auto registersAround =
      [&](uint32_t value, uint32_t root, uint64_t &usedGpr, uint64_t &usedFp) {
        for (const uint32_t other : neighbours[value]) {
          if (find(other) == root) {
            continue;
          }
          const RegAllocLocation &where = home[other];
          if (where.kind == RegAllocLocationKind::Reg) {
            usedGpr |= uint64_t{1} << where.reg;
          } else if (where.kind == RegAllocLocationKind::Xmm ||
                     where.kind == RegAllocLocationKind::Vec) {
            usedFp |= uint64_t{1} << where.reg;
          }
        }
      };
  const auto preferredRegister =
      [&](uint32_t value, uint64_t usedGpr, uint64_t usedFp, RegAllocLocationKind kind) -> int {
    const uint64_t used = kind == RegAllocLocationKind::Reg ? usedGpr : usedFp;
    for (const uint32_t partner : preferred[value]) {
      if (home[partner].kind == kind && (used & (uint64_t{1} << home[partner].reg)) == 0) {
        return static_cast<int>(home[partner].reg);
      }
    }
    return -1;
  };
  const auto firstFree = [&](uint64_t usedGpr, uint64_t usedFp, RegAllocLocationKind kind) -> int {
    if (kind == RegAllocLocationKind::Vec) {
      for (const uint8_t reg : simdRegisters.pool) {
        if ((usedFp & (uint64_t{1} << reg)) == 0) {
          return reg;
        }
      }
      return -1;
    }
    if (kind == RegAllocLocationKind::Xmm) {
      for (const uint8_t reg : floatRegisters.pool) {
        if ((usedFp & (uint64_t{1} << reg)) == 0) {
          return reg;
        }
      }
      return -1;
    }
    for (const uint8_t reg : pool) {
      if ((usedGpr & (uint64_t{1} << reg)) == 0) {
        return reg;
      }
    }
    return -1;
  };
  for (const uint32_t root : classes) {
    uint64_t usedGpr = 0;
    uint64_t usedFp = 0;
    bool floats = false;
    bool integers = false;
    bool vectors = false;
    for (const uint32_t member : members[root]) {
      registersAround(member, root, usedGpr, usedFp);
      floats = floats || floatAccess[member];
      integers = integers || integerAccess[member];
      vectors = vectors || vecAccess[member];
    }
    const RegAllocLocationKind kind =
        (!simdRegisters.pool.empty() && vectors)                ? RegAllocLocationKind::Vec
        : (!floatRegisters.pool.empty() && floats && !integers) ? RegAllocLocationKind::Xmm
                                                                : RegAllocLocationKind::Reg;
    int chosen = -1;
    for (const uint32_t member : members[root]) {
      chosen = preferredRegister(member, usedGpr, usedFp, kind);
      if (chosen >= 0) {
        break;
      }
    }
    if (chosen < 0) {
      chosen = firstFree(usedGpr, usedFp, kind);
    }
    if (chosen >= 0) {
      for (const uint32_t member : members[root]) {
        home[member] = {kind, static_cast<uint8_t>(chosen), 0, 0};
      }
      continue;
    }
    // No register is free across the whole class: it lives in one slot (its members never
    // overlap). Splitting it at block boundaries instead measured slower: a member's one or two
    // uses gain less from a register than the copies to and from the slot on its edges cost.
    std::vector<bool> usedSlots(slotCount, false);
    for (const uint32_t member : members[root]) {
      for (const uint32_t neighbour : neighbours[member]) {
        if (find(neighbour) != root && (home[neighbour].kind == RegAllocLocationKind::Slot ||
                                        home[neighbour].kind == RegAllocLocationKind::VecSlot)) {
          usedSlots[home[neighbour].slot] = true;
        }
      }
    }
    uint32_t slot = 0;
    while (slot < slotCount && usedSlots[slot]) {
      ++slot;
    }
    if (slot == slotCount) {
      ++slotCount;
    }
    const RegAllocLocationKind spillKind = kind == RegAllocLocationKind::Vec
                                               ? RegAllocLocationKind::VecSlot
                                               : RegAllocLocationKind::Slot;
    for (const uint32_t member : members[root]) {
      home[member] = {spillKind, 0, slot, 0};
    }
  }
  for (const uint32_t value : homed) {
    out.locations[value] = home[value];
  }
  out.spillSlotCount = slotCount;
}

} // namespace primec::native_emitter
