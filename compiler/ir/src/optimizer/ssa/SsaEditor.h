#pragma once

#include <string>
#include <vector>

#include "primec/ir/ssa/SsaModule.h"

namespace primec::ir_opt {

// Collects the edits one pass makes to an SsaFunction and applies them together, so a pass can walk the function and
// look at values and definitions as they were while it decides. Applying renumbers the values densely, in definition
// order, which keeps the value table the verifier checks in step with the blocks.
//
// An edit is one of: reading `from` as `to` everywhere (replace), dropping an instruction (erase), putting an instruction
// before another (insertBefore) or changing a terminator (the pass sets it itself and calls markChanged).
class SsaEditor {
public:
  explicit SsaEditor(SsaFunction &function);

  SsaFunction &function() {
    return function_;
  }

  // The value `value` stands for after the replacements recorded so far.
  SsaValueId resolve(SsaValueId value) const;

  // From now on every read of `from` reads `to`, which must have the same type and dominate the reads.
  void replace(SsaValueId from, SsaValueId to);
  // Drops the instruction. Its result must have no reads left after the replacements.
  void erase(SsaBlockId block, size_t index);
  bool erased(SsaBlockId block, size_t index) const {
    return erased_[block][index];
  }
  // A new value of `type` for the result of an instruction the pass inserts.
  SsaValueId newValue(SsaType type);
  // Puts `instruction` before the instruction at `index` of `block` (index == size appends).
  void insertBefore(SsaBlockId block, size_t index, SsaInstruction instruction);
  void markChanged() {
    changed_ = true;
  }
  bool changed() const {
    return changed_;
  }
  // True for a value made by newValue: its instruction is not in a block yet.
  bool pending(SsaValueId value) const {
    return value >= originalValues_;
  }

  // Applies the edits. Returns false and sets `error` if a removed value is still read.
  bool apply(std::string &error);

private:
  struct Insertion {
    SsaBlockId block;
    size_t index;
    SsaInstruction instruction;
  };

  SsaFunction &function_;
  std::vector<SsaValueId> replacement_;
  std::vector<std::vector<bool>> erased_;
  std::vector<Insertion> insertions_;
  bool changed_ = false;
  size_t originalValues_ = 0;
};

// The instruction that makes `value`, looking through Casts when `throughCasts` is set; nullptr for a block parameter.
const SsaInstruction *
ssaDefinition(const SsaFunction &function, SsaValueId value, bool throughCasts);

// Every value a terminator reads: its condition or returned value and the arguments of both edges.
std::vector<SsaValueId> ssaTerminatorReads(const SsaTerminator &terminator);

// True for a push of a plain constant (not a string-table index). Sets `slot` to the 64-bit slot the push leaves.
bool ssaConstantSlot(const SsaInstruction &instruction, uint64_t &slot);

// Drops the blocks no path from the entry reaches and renumbers the rest, returning whether any went. The value table is
// stale afterwards: apply an editor with a change marked to rebuild it.
bool ssaRemoveUnreachableBlocks(SsaFunction &function);

// Removes the instructions nobody reads whose only effect is their result: constants, local reads, pure arithmetic and
// Casts (division stays, it faults on zero). A removed instruction stops reading its operands, which can free those in
// turn. With `seeds`, only chains that start at one of those values are considered; otherwise every unread result is.
void ssaRemoveUnread(SsaEditor &editor, const std::vector<SsaValueId> *seeds);

} // namespace primec::ir_opt
