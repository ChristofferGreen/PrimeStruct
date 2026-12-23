#pragma once

#include <cstdint>
#include <vector>

#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Where the PSIR form of an SSA value lives while it is alive.
enum class SsaValueHome : uint8_t {
  // Nobody reads it: the instruction that makes it leaves it for a Pop.
  Unused,
  // On the operand stack, from the instruction that makes it to the one that reads it.
  Stack,
  // In a local slot: stored where it is made, loaded where it is read.
  Slot,
  // A trivial non-string constant emitted inline at each operand use site instead of spilling to a slot.
  Rematerialize,
};

// How one SSA function is laid out on the PSIR operand stack. PSIR evaluates an expression by leaving operands on the
// stack in the order the consumer reads them, so a value read once, by an instruction of its own block, that finds it
// on top of the stack needs no local slot. The plan decides which values stay on the stack and which go to slots, and
// for every consumer how many of its leading operands are already on the stack.
//
// The decision is made by simulating each block's operand stack: a value with one reader in its own block starts on the
// stack, and when its reader finds it somewhere other than the top, it moves to a slot and the block is simulated
// again. A consumer takes a prefix of its operands from the stack; the rest are loaded from their slots right before
// the opcode runs.
struct SsaStackPlan {
  // Indexed by value id.
  std::vector<SsaValueHome> home;
  // Indexed by value id: the pool slot of a Slot value. Values that live inside one block share pool slots.
  std::vector<uint32_t> slot;
  uint32_t slotCount = 0;
  // The blocks that are written, in order: the blocks the entry reaches, by block id.
  std::vector<SsaBlockId> order;
  // Per block: how many leading parameters stay on the stack (the others are stored, top first, as the block begins).
  std::vector<uint32_t> keptParams;
  // Per block: the instruction indices in the order they are written. A Cast copies nothing, so it is written right
  // after the instruction that makes its operand, which keeps the values a Cast reads from piling up on the stack
  // before it runs.
  std::vector<std::vector<uint32_t>> instructionOrder;
  // Per block and instruction (by index in the block): how many leading operands are already on the stack.
  std::vector<std::vector<uint32_t>> keptOperands;
  // Per block and instruction: true when the instruction reads, as its only operand taken from the stack, the first of
  // the two reads of a value, so a Dup keeps the value on the stack for the second read.
  std::vector<std::vector<uint8_t>> duplicateOperand;
  // Per block: the same for the terminator's operands, see ssaTerminatorOperands.
  std::vector<uint32_t> keptTerminator;
  // True for a plan made with `emptyBetweenBlocks`.
  bool emptyBetweenBlocks = false;
};

// The values the terminator reads from the operand stack under a plan: all of ssaTerminatorOperands, or with
// `emptyBetweenBlocks` only the condition of a conditional branch and the value of a return.
std::vector<SsaValueId> ssaPlannedTerminatorOperands(const SsaTerminator &terminator,
                                                     bool emptyBetweenBlocks);

// The values a terminator reads from the operand stack, in stack order. A branch passes its arguments on the stack, so
// they come first; a conditional branch whose two edges pass the same arguments pushes them once and the condition
// last. A conditional branch whose edges differ reads only the condition, and each edge loads its own arguments.
std::vector<SsaValueId> ssaTerminatorOperands(const SsaTerminator &terminator);

// True for a conditional branch whose edges pass the same arguments.
bool ssaSharesEdgeArguments(const SsaTerminator &terminator);

// With `emptyBetweenBlocks` no value is on the operand stack where a block starts or where its terminator's branch is
// taken: every block parameter lives in a slot of its own (no slot is shared with another value), a branch passes its
// arguments through those slots, which the edge's code writes, and only a conditional branch's condition (or a return
// value) may stay on the stack up to the terminator.
SsaStackPlan planSsaStack(const SsaFunction &function, bool emptyBetweenBlocks = false);

} // namespace primec
