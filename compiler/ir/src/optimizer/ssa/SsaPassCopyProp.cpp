#include "SsaPasses.h"

#include "SsaLocals.h"

#include <cstdint>
#include <vector>

namespace primec::ir_opt {
namespace {

// Functions whose block count times local count exceeds this are left alone: the analysis keeps one state per block.
constexpr size_t MaxStateCells = 8u * 1024u * 1024u;

// How far back a store looks for the load it copies.
constexpr size_t MaxCopyDistance = 256;

constexpr int32_t NotACopy = -1;

// For every local `t`, `copyOf[t]` is the local whose value `t` is known to hold (and `NotACopy` when unknown). A mapping
// is dropped as soon as either side is written.
using CopyState = std::vector<int32_t>;

void kill(CopyState &state, size_t local) {
  state[local] = NotACopy;
  for (int32_t &source : state) {
    if (source == static_cast<int32_t>(local)) {
      source = NotACopy;
    }
  }
}

// `load a; store t` copies a into t. Chains collapse to the root so a later write to an intermediate local does not
// invalidate the mapping.
void recordCopy(CopyState &state, size_t target, size_t source) {
  kill(state, target);
  if (source == target) {
    return;
  }
  const int32_t root = state[source] != NotACopy ? state[source] : static_cast<int32_t>(source);
  if (root != static_cast<int32_t>(target)) {
    state[target] = root;
  }
}

// The local a StoreLocal copies from: its operand is a load of that local, made in the same block, and nothing has
// written the local since the load.
int32_t
copySource(const SsaFunction &function, const SsaBlock &block, size_t storeIndex, size_t locals) {
  SsaValueId value = block.instructions[storeIndex].operands[0];
  while (true) {
    const SsaValue &entry = function.values[value];
    if (entry.isBlockParam) {
      return NotACopy;
    }
    const SsaInstruction &definition = function.blocks[entry.block].instructions[entry.index];
    if (definition.kind == SsaInstructionKind::Cast) {
      value = definition.operands[0];
      continue;
    }
    if (&function.blocks[entry.block] != &block || entry.index >= storeIndex ||
        !ssaIsLocalLoad(definition) || definition.imm >= locals ||
        storeIndex - entry.index > MaxCopyDistance) {
      return NotACopy;
    }
    for (size_t index = entry.index + 1; index < storeIndex; ++index) {
      const SsaInstruction &between = block.instructions[index];
      if (ssaWritesLocal(between) && between.imm == definition.imm) {
        return NotACopy;
      }
    }
    return static_cast<int32_t>(definition.imm);
  }
}

// Applies the effect of the instruction at `index`.
void transfer(const SsaFunction &function, const SsaBlock &block, size_t index, CopyState &state) {
  const SsaInstruction &instruction = block.instructions[index];
  if (instruction.kind != SsaInstructionKind::Op) {
    return;
  }
  const size_t locals = state.size();
  const size_t slot = static_cast<size_t>(instruction.imm);
  if (instruction.op == IrOpcode::StoreLocal && slot < locals) {
    const int32_t source = copySource(function, block, index, locals);
    if (source != NotACopy) {
      recordCopy(state, slot, static_cast<size_t>(source));
    } else {
      kill(state, slot);
    }
  } else if (instruction.op == IrOpcode::FileReadByte && slot < locals) {
    kill(state, slot);
  }
}

// Intersection of two states: a mapping survives only when both agree.
bool meetInto(CopyState &into, const CopyState &other) {
  bool changed = false;
  for (size_t i = 0; i < into.size(); ++i) {
    if (into[i] != NotACopy && into[i] != other[i]) {
      into[i] = NotACopy;
      changed = true;
    }
  }
  return changed;
}

bool propagateCopies(SsaFunction &function) {
  const IrLocalEscapeInfo escape = ssaLocalEscape(function);
  if (escape.localCount < 2 || !escape.pinnedSlots.empty()) {
    return false; // nothing to relate, or locals reachable through memory
  }
  const size_t locals = escape.localCount;
  const size_t blockCount = function.blocks.size();
  if (blockCount == 0 || blockCount * locals > MaxStateCells) {
    return false;
  }

  // Forward must-analysis to a fixed point. A block that has not been reached yet has no state; the entry starts with no
  // known copies.
  std::vector<CopyState> entry(blockCount);
  std::vector<bool> seen(blockCount, false);
  entry[0] = CopyState(locals, NotACopy);
  seen[0] = true;
  std::vector<size_t> worklist = {0};
  std::vector<bool> queued(blockCount, false);
  queued[0] = true;
  while (!worklist.empty()) {
    const size_t b = worklist.back();
    worklist.pop_back();
    queued[b] = false;
    CopyState state = entry[b];
    const SsaBlock &block = function.blocks[b];
    for (size_t i = 0; i < block.instructions.size(); ++i) {
      transfer(function, block, i, state);
    }
    for (const SsaBlockId successor : ssaSuccessors(block)) {
      bool moved = false;
      if (!seen[successor]) {
        entry[successor] = state;
        seen[successor] = true;
        moved = true;
      } else {
        moved = meetInto(entry[successor], state);
      }
      if (moved && !queued[successor]) {
        queued[successor] = true;
        worklist.push_back(successor);
      }
    }
  }

  // Rewrite loads of copies into loads of the original. The rewrites are collected first: they must not change what the
  // analysis sees while it is still walking.
  struct Rewrite {
    size_t block;
    size_t index;
    uint64_t source;
  };
  std::vector<Rewrite> rewrites;
  for (size_t b = 0; b < blockCount; ++b) {
    if (!seen[b]) {
      continue;
    }
    CopyState state = entry[b];
    const SsaBlock &block = function.blocks[b];
    for (size_t i = 0; i < block.instructions.size(); ++i) {
      const SsaInstruction &instruction = block.instructions[i];
      if (ssaIsLocalLoad(instruction) && static_cast<size_t>(instruction.imm) < locals) {
        const int32_t source = state[static_cast<size_t>(instruction.imm)];
        if (source != NotACopy) {
          rewrites.push_back({b, i, static_cast<uint64_t>(source)});
        }
      }
      transfer(function, block, i, state);
    }
  }
  for (const Rewrite &rewrite : rewrites) {
    function.blocks[rewrite.block].instructions[rewrite.index].imm = rewrite.source;
  }
  return !rewrites.empty();
}

} // namespace

bool runCopyPropSsa(
    SsaFunction &function, const SsaModule &, const IrPassContext &, bool &changed, std::string &) {
  changed = propagateCopies(function);
  return true;
}

} // namespace primec::ir_opt
