#include "SsaStackPlan.h"

#include <algorithm>

namespace primec {
namespace {

// Rounds of simulation before every value is given a slot. A round demotes at least one value, so well-formed
// functions settle in two or three.
constexpr int MaxSimulationRounds = 8;

class Planner {
public:
  Planner(const SsaFunction &function, bool emptyBetweenBlocks)
      : function_(function), empty_(emptyBetweenBlocks) {
  }

  SsaStackPlan run();

private:
  bool isCandidate(SsaValueId value) const {
    return !demoteAll_ && !forceSlot_[value] && !demoted_[value] &&
           (uses_[value] == 1 || dupCandidate_[value]) && !crossBlock_[value];
  }
  bool isTrivialConstantValue(SsaValueId value) const {
    const SsaValue &entry = function_.values[value];
    if (entry.isBlockParam) {
      return false;
    }
    return ssaIsTrivialConstant(function_.blocks[entry.block].instructions[entry.index]);
  }
  bool onStack(SsaValueId value) const {
    return position_[value] >= 0;
  }

  void findReachable();
  void countUses();
  void findDuplicates();
  void addUse(SsaValueId value, SsaBlockId block, int64_t reader);
  bool simulate(SsaBlockId block);
  void push(SsaValueId value);
  void erase(SsaValueId value);
  uint32_t takePrefix(const std::vector<SsaValueId> &operands, bool &demotedAny, bool *duplicate);
  void demote(SsaValueId value, bool &demotedAny);
  void assignHomes();
  void assignSlots();

  const SsaFunction &function_;
  SsaStackPlan plan_;
  std::vector<bool> reachable_;
  std::vector<uint32_t> uses_;
  std::vector<bool> crossBlock_;
  std::vector<SsaBlockId> useBlock_;
  std::vector<bool> forceSlot_;
  // A value read exactly twice, by two instructions of its own block: the first read may Dup it.
  std::vector<bool> dupCandidate_;
  std::vector<int64_t> firstReader_;
  std::vector<int64_t> secondReader_;
  std::vector<uint32_t> remaining_;
  std::vector<bool> demoted_;
  bool demoteAll_ = false;
  bool empty_ = false;

  // The simulated operand stack of the block being planned, and where each value sits on it (-1: not on it).
  std::vector<SsaValueId> stack_;
  std::vector<int32_t> position_;
};

// The instruction indices of `block` with each Cast moved to just after the instruction that makes the value it reads
// (or to the block's start when that value is a parameter or comes from another block).
std::vector<uint32_t> castHoistedOrder(const SsaFunction &function, const SsaBlock &block) {
  const size_t count = block.instructions.size();
  std::vector<uint32_t> order;
  order.reserve(count);
  bool anyCast = false;
  for (const SsaInstruction &instruction : block.instructions) {
    anyCast |= instruction.kind == SsaInstructionKind::Cast;
  }
  if (!anyCast) {
    for (size_t index = 0; index < count; ++index) {
      order.push_back(static_cast<uint32_t>(index));
    }
    return order;
  }
  // The index of the non-Cast instruction a Cast chain starts at, or `count` for the block's start.
  std::vector<uint32_t> anchor(count, static_cast<uint32_t>(count));
  std::vector<std::vector<uint32_t>> castsAfter(count + 1);
  for (size_t index = 0; index < count; ++index) {
    const SsaInstruction &instruction = block.instructions[index];
    if (instruction.kind != SsaInstructionKind::Cast) {
      continue;
    }
    const SsaValue &operand = function.values[instruction.operands[0]];
    uint32_t root = static_cast<uint32_t>(count);
    if (!operand.isBlockParam && operand.block == function.values[instruction.result].block) {
      const uint32_t defIndex = operand.index;
      root = block.instructions[defIndex].kind == SsaInstructionKind::Cast ? anchor[defIndex]
                                                                           : defIndex;
    }
    anchor[index] = root;
    castsAfter[root].push_back(static_cast<uint32_t>(index));
  }
  for (const uint32_t cast : castsAfter[count]) {
    order.push_back(cast);
  }
  for (size_t index = 0; index < count; ++index) {
    if (block.instructions[index].kind == SsaInstructionKind::Cast) {
      continue;
    }
    order.push_back(static_cast<uint32_t>(index));
    for (const uint32_t cast : castsAfter[index]) {
      order.push_back(cast);
    }
  }
  return order;
}

void Planner::findReachable() {
  reachable_.assign(function_.blocks.size(), false);
  if (function_.blocks.empty()) {
    return;
  }
  std::vector<SsaBlockId> work = {0};
  reachable_[0] = true;
  while (!work.empty()) {
    const SsaBlockId block = work.back();
    work.pop_back();
    for (const SsaBlockId next : ssaSuccessors(function_.blocks[block])) {
      if (next < reachable_.size() && !reachable_[next]) {
        reachable_[next] = true;
        work.push_back(next);
      }
    }
  }
  for (SsaBlockId block = 0; block < reachable_.size(); ++block) {
    if (reachable_[block]) {
      plan_.order.push_back(block);
    }
  }
}

void Planner::addUse(SsaValueId value, SsaBlockId block, int64_t reader) {
  if (uses_[value] == 0) {
    firstReader_[value] = reader;
  } else if (uses_[value] == 1) {
    secondReader_[value] = reader;
  }
  ++uses_[value];
  if (function_.values[value].block != block) {
    crossBlock_[value] = true;
  }
  useBlock_[value] = block;
}

void Planner::countUses() {
  const size_t valueCount = function_.values.size();
  uses_.assign(valueCount, 0);
  crossBlock_.assign(valueCount, false);
  useBlock_.assign(valueCount, SsaNoBlock);
  forceSlot_.assign(valueCount, false);
  dupCandidate_.assign(valueCount, false);
  firstReader_.assign(valueCount, -1);
  secondReader_.assign(valueCount, -1);
  remaining_.assign(valueCount, 0);
  demoted_.assign(valueCount, false);
  position_.assign(valueCount, -1);
  for (const SsaBlockId blockId : plan_.order) {
    const SsaBlock &block = function_.blocks[blockId];
    for (size_t index = 0; index < block.instructions.size(); ++index) {
      for (const SsaValueId operand : block.instructions[index].operands) {
        addUse(operand, blockId, static_cast<int64_t>(index));
      }
    }
    for (const SsaValueId operand : ssaPlannedTerminatorOperands(block.terminator, empty_)) {
      addUse(operand, blockId, -2);
    }
    if (empty_) {
      // The parameters outlive the block that reads them: the edge into the block writes them.
      for (const SsaValueId param : block.params) {
        crossBlock_[param] = true;
      }
      for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
        if (edge->block == SsaNoBlock) {
          continue;
        }
        for (const SsaValueId argument : edge->args) {
          addUse(argument, blockId, -2);
          forceSlot_[argument] = true;
        }
      }
    } else if (block.terminator.kind == SsaTerminatorKind::CondBr &&
               !ssaSharesEdgeArguments(block.terminator)) {
      // Each edge loads its own arguments from their slots.
      for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
        for (const SsaValueId argument : edge->args) {
          addUse(argument, blockId, -2);
          forceSlot_[argument] = true;
        }
      }
    }
  }
}

void Planner::findDuplicates() {
  for (size_t value = 0; value < uses_.size(); ++value) {
    dupCandidate_[value] = uses_[value] == 2 && !crossBlock_[value] && firstReader_[value] >= 0 &&
                           secondReader_[value] >= 0 && firstReader_[value] != secondReader_[value];
  }
}

void Planner::push(SsaValueId value) {
  remaining_[value] = uses_[value];
  position_[value] = static_cast<int32_t>(stack_.size());
  stack_.push_back(value);
}

void Planner::erase(SsaValueId value) {
  const size_t at = static_cast<size_t>(position_[value]);
  stack_.erase(stack_.begin() + static_cast<std::ptrdiff_t>(at));
  position_[value] = -1;
  for (size_t index = at; index < stack_.size(); ++index) {
    position_[stack_[index]] = static_cast<int32_t>(index);
  }
}

void Planner::demote(SsaValueId value, bool &demotedAny) {
  demoted_[value] = true;
  demotedAny = true;
  if (onStack(value)) {
    erase(value);
  }
}

// Takes the leading operands that are on top of the stack, in order, and leaves the rest to be loaded. An operand that
// is on the stack but cannot be taken is moved to a slot, which asks for another round.
uint32_t
Planner::takePrefix(const std::vector<SsaValueId> &operands, bool &demotedAny, bool *duplicate) {
  const size_t count = operands.size();
  size_t prefix = 0;
  while (prefix < count && onStack(operands[prefix])) {
    ++prefix;
  }
  for (size_t index = prefix; index < count; ++index) {
    if (onStack(operands[index])) {
      demote(operands[index], demotedAny);
    }
  }
  if (prefix > 0) {
    bool exact = stack_.size() >= prefix;
    for (size_t index = 0; exact && index < prefix; ++index) {
      exact = stack_[stack_.size() - prefix + index] == operands[index];
    }
    if (!exact) {
      for (size_t index = 0; index < prefix; ++index) {
        demote(operands[index], demotedAny);
      }
      prefix = 0;
    }
  }
  // The first read of a value read twice leaves it on the stack, with a Dup, when it is the only operand taken.
  if (prefix > 0) {
    bool firstOfTwo = false;
    for (size_t index = 0; index < prefix; ++index) {
      firstOfTwo |= remaining_[operands[index]] == 2;
    }
    if (firstOfTwo && (prefix != 1 || duplicate == nullptr)) {
      for (size_t index = 0; index < prefix; ++index) {
        if (remaining_[operands[index]] == 2) {
          demote(operands[index], demotedAny);
        }
      }
      // The rest of the prefix is unchanged below the demoted value only when it was the last one; start over.
      for (size_t index = 0; index < prefix; ++index) {
        if (onStack(operands[index])) {
          demote(operands[index], demotedAny);
        }
      }
      prefix = 0;
    } else if (firstOfTwo) {
      remaining_[operands[0]] = 1;
      *duplicate = true;
      return 1;
    }
  }
  for (size_t index = 0; index < prefix; ++index) {
    --remaining_[stack_.back()];
    position_[stack_.back()] = -1;
    stack_.pop_back();
  }
  return static_cast<uint32_t>(prefix);
}

bool Planner::simulate(SsaBlockId blockId) {
  const SsaBlock &block = function_.blocks[blockId];
  bool demotedAny = false;
  stack_.clear();

  // The parameters arrive on the stack, the first one deepest. The ones that cannot stay there are stored as the block
  // begins, top first, so the stack-resident ones are a prefix.
  uint32_t kept = 0;
  while (!empty_ && kept < block.params.size() && isCandidate(block.params[kept])) {
    ++kept;
  }
  plan_.keptParams[blockId] = kept;
  for (uint32_t index = 0; index < kept; ++index) {
    push(block.params[index]);
  }

  std::vector<uint32_t> &keptOperands = plan_.keptOperands[blockId];
  keptOperands.assign(block.instructions.size(), 0);
  plan_.duplicateOperand[blockId].assign(block.instructions.size(), 0);
  for (const uint32_t index : plan_.instructionOrder[blockId]) {
    const SsaInstruction &instruction = block.instructions[index];
    bool duplicate = false;
    keptOperands[index] = takePrefix(instruction.operands, demotedAny, &duplicate);
    plan_.duplicateOperand[blockId][index] = duplicate ? 1 : 0;
    if (instruction.result != SsaNoValue && isCandidate(instruction.result)) {
      push(instruction.result);
    }
  }
  plan_.keptTerminator[blockId] =
      takePrefix(ssaPlannedTerminatorOperands(block.terminator, empty_), demotedAny, nullptr);
  // Nothing may stay behind: whatever did has no reader that took it.
  while (!stack_.empty()) {
    demote(stack_.back(), demotedAny);
  }
  return demotedAny;
}

void Planner::assignHomes() {
  const size_t valueCount = function_.values.size();
  plan_.home.assign(valueCount, SsaValueHome::Unused);
  for (const SsaBlockId blockId : plan_.order) {
    const SsaBlock &block = function_.blocks[blockId];
    for (size_t index = 0; index < block.params.size(); ++index) {
      const SsaValueId value = block.params[index];
      if (index < plan_.keptParams[blockId]) {
        plan_.home[value] = SsaValueHome::Stack;
      } else {
        plan_.home[value] = uses_[value] == 0 ? SsaValueHome::Unused : SsaValueHome::Slot;
      }
    }
    for (const SsaInstruction &instruction : block.instructions) {
      const SsaValueId value = instruction.result;
      if (value == SsaNoValue) {
        continue;
      }
      if (uses_[value] == 0) {
        plan_.home[value] = SsaValueHome::Unused;
      } else if (isCandidate(value)) {
        plan_.home[value] = SsaValueHome::Stack;
      } else if (isTrivialConstantValue(value)) {
        plan_.home[value] = SsaValueHome::Rematerialize;
      } else {
        plan_.home[value] = SsaValueHome::Slot;
      }
    }
  }
}

// Slot-resident values that live inside one block share slots once their last reader has run; the others each get a
// slot of their own.
void Planner::assignSlots() {
  plan_.slot.assign(function_.values.size(), 0);
  std::vector<uint32_t> lastUse(function_.values.size(), 0);
  for (const SsaBlockId blockId : plan_.order) {
    const SsaBlock &block = function_.blocks[blockId];
    for (size_t step = 0; step < plan_.instructionOrder[blockId].size(); ++step) {
      for (const SsaValueId operand :
           block.instructions[plan_.instructionOrder[blockId][step]].operands) {
        lastUse[operand] = static_cast<uint32_t>(step + 1);
      }
    }
    for (const SsaValueId operand : ssaPlannedTerminatorOperands(block.terminator, empty_)) {
      lastUse[operand] = static_cast<uint32_t>(block.instructions.size() + 1);
    }
    if (empty_ || (block.terminator.kind == SsaTerminatorKind::CondBr &&
                   !ssaSharesEdgeArguments(block.terminator))) {
      for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
        if (edge->block == SsaNoBlock) {
          continue;
        }
        for (const SsaValueId argument : edge->args) {
          lastUse[argument] = static_cast<uint32_t>(block.instructions.size() + 1);
        }
      }
    }
  }
  const auto blockLocal = [&](SsaValueId value) { return !crossBlock_[value]; };

  // Keep slots typed so targets that infer local types from stores (wasm) never see mixed kinds
  // after SSA passes convert back to PSIR.
  std::vector<std::vector<uint32_t>> freeByType(SsaTypeCount);
  const auto freeFor = [&](SsaValueId value) -> std::vector<uint32_t> & {
    return freeByType[static_cast<size_t>(function_.values[value].type)];
  };
  const auto allocate = [&](SsaValueId value) {
    std::vector<uint32_t> &free = freeFor(value);
    if (blockLocal(value) && !free.empty()) {
      plan_.slot[value] = free.back();
      free.pop_back();
    } else {
      plan_.slot[value] = plan_.slotCount++;
    }
  };
  for (const SsaBlockId blockId : plan_.order) {
    const SsaBlock &block = function_.blocks[blockId];
    for (size_t index = plan_.keptParams[blockId]; index < block.params.size(); ++index) {
      if (plan_.home[block.params[index]] == SsaValueHome::Slot) {
        allocate(block.params[index]);
      }
    }
    for (size_t step = 0; step < plan_.instructionOrder[blockId].size(); ++step) {
      const SsaInstruction &instruction = block.instructions[plan_.instructionOrder[blockId][step]];
      for (size_t position = 0; position < instruction.operands.size(); ++position) {
        const SsaValueId operand = instruction.operands[position];
        const bool repeated =
            std::find(instruction.operands.begin(),
                      instruction.operands.begin() + static_cast<std::ptrdiff_t>(position),
                      operand) !=
            instruction.operands.begin() + static_cast<std::ptrdiff_t>(position);
        if (!repeated && plan_.home[operand] == SsaValueHome::Slot && blockLocal(operand) &&
            lastUse[operand] == step + 1) {
          freeFor(operand).push_back(plan_.slot[operand]);
        }
      }
      if (instruction.result != SsaNoValue &&
          plan_.home[instruction.result] == SsaValueHome::Slot) {
        allocate(instruction.result);
      }
    }
    // A value read only by this block's terminator, or never freed above, is released with the block.
  }
}

SsaStackPlan Planner::run() {
  plan_.emptyBetweenBlocks = empty_;
  plan_.keptParams.assign(function_.blocks.size(), 0);
  plan_.keptOperands.assign(function_.blocks.size(), {});
  plan_.duplicateOperand.assign(function_.blocks.size(), {});
  plan_.instructionOrder.assign(function_.blocks.size(), {});
  plan_.keptTerminator.assign(function_.blocks.size(), 0);
  findReachable();
  for (const SsaBlockId block : plan_.order) {
    plan_.instructionOrder[block] = castHoistedOrder(function_, function_.blocks[block]);
  }
  countUses();
  findDuplicates();
  for (int round = 0;; ++round) {
    bool demotedAny = false;
    for (const SsaBlockId block : plan_.order) {
      demotedAny |= simulate(block);
    }
    if (!demotedAny) {
      break;
    }
    if (round + 1 >= MaxSimulationRounds) {
      demoteAll_ = true;
    }
  }
  assignHomes();
  assignSlots();
  return std::move(plan_);
}

} // namespace

bool ssaSharesEdgeArguments(const SsaTerminator &terminator) {
  return terminator.kind == SsaTerminatorKind::CondBr &&
         terminator.onTrue.args == terminator.onFalse.args;
}

std::vector<SsaValueId> ssaTerminatorOperands(const SsaTerminator &terminator) {
  switch (terminator.kind) {
  case SsaTerminatorKind::Br:
    return terminator.onTrue.args;
  case SsaTerminatorKind::CondBr: {
    std::vector<SsaValueId> operands;
    if (ssaSharesEdgeArguments(terminator)) {
      operands = terminator.onTrue.args;
    }
    operands.push_back(terminator.value);
    return operands;
  }
  case SsaTerminatorKind::Ret:
    return {terminator.value};
  case SsaTerminatorKind::None:
  case SsaTerminatorKind::RetVoid:
  case SsaTerminatorKind::Trap:
  case SsaTerminatorKind::End:
    return {};
  }
  return {};
}

std::vector<SsaValueId> ssaPlannedTerminatorOperands(const SsaTerminator &terminator,
                                                     bool emptyBetweenBlocks) {
  if (!emptyBetweenBlocks) {
    return ssaTerminatorOperands(terminator);
  }
  if (terminator.kind == SsaTerminatorKind::CondBr || terminator.kind == SsaTerminatorKind::Ret) {
    return {terminator.value};
  }
  return {};
}

SsaStackPlan planSsaStack(const SsaFunction &function, bool emptyBetweenBlocks) {
  Planner planner(function, emptyBetweenBlocks);
  return planner.run();
}

} // namespace primec
