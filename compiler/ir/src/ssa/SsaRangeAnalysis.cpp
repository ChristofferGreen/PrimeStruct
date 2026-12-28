#include "primec/ir/ssa/SsaRangeAnalysis.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <set>

#include "SsaRangeTransfer.h"
#include "primec/ir/ssa/SsaDominators.h"

namespace primec {
namespace {

using namespace ssa_range;

struct Edge {
  SsaBlockId from = SsaNoBlock;
  size_t slot = 0; // 0: the true (or only) target, 1: the false target
};

class FunctionAnalysis {
public:
  FunctionAnalysis(const SsaModule &module, size_t index, const SsaRangeOptions &options)
      : module_(module), function_(module.functions[index]), index_(index), options_(options),
        info_(makeFunctionInfo(module, function_)), doms_(computeSsaDominators(function_)),
        blockCount_(function_.blocks.size()) {
  }

  SsaFunctionRangeFacts run();

private:
  const SsaBranchTarget &targetOf(SsaBlockId block, size_t slot) const {
    const SsaTerminator &terminator = function_.blocks[block].terminator;
    return slot == 0 ? terminator.onTrue : terminator.onFalse;
  }
  size_t edgeCount(SsaBlockId block) const {
    switch (function_.blocks[block].terminator.kind) {
    case SsaTerminatorKind::Br:
      return 1;
    case SsaTerminatorKind::CondBr:
      return 2;
    default:
      return 0;
    }
  }

  State initialState() const;
  void computePredecessors();
  std::optional<State> computeEntry(SsaBlockId block);
  Atom mergeAtom(SsaBlockId block, uint32_t slot);
  void runBlock(SsaBlockId block);
  void report(SsaFunctionRangeFacts &out);
  void recordRange(SsaFunctionRangeFacts &out, SsaValueId value, const State &state) const;

  const SsaModule &module_;
  const SsaFunction &function_;
  size_t index_;
  const SsaRangeOptions &options_;
  FunctionInfo info_;
  SsaDominators doms_;
  size_t blockCount_;
  std::vector<std::vector<Edge>> predecessors_;
  std::vector<bool> isHeader_;
  std::vector<std::optional<State>> entry_;
  std::vector<std::array<std::optional<State>, 2>> edges_;
  std::vector<uint32_t> visits_;
  std::vector<bool> frozen_;
  std::set<std::pair<SsaBlockId, uint32_t>> merged_;
  std::map<std::pair<SsaBlockId, uint32_t>, Atom> mergeAtoms_;
  Atom nextMergeAtom_ = 0;
  bool converged_ = true;
};

State FunctionAnalysis::initialState() const {
  State state(&info_.consts);
  for (const SsaParameterAssumption &assumption : options_.parameterAssumptions) {
    if (assumption.function != index_ ||
        assumption.parameter >= function_.blocks[0].params.size()) {
      continue;
    }
    const Atom atom = FunctionInfo::atomOf(function_.blocks[0].params[assumption.parameter]);
    state.addLower(atom, assumption.min);
    state.addUpper(atom, assumption.max);
  }
  return state;
}

void FunctionAnalysis::computePredecessors() {
  predecessors_.assign(blockCount_, {});
  isHeader_.assign(blockCount_, false);
  for (SsaBlockId block = 0; block < blockCount_; ++block) {
    if (!doms_.isReachable(block)) {
      continue;
    }
    for (size_t slot = 0; slot < edgeCount(block); ++slot) {
      const SsaBlockId target = targetOf(block, slot).block;
      if (target >= blockCount_) {
        continue;
      }
      predecessors_[target].push_back({block, slot});
      // A retreating edge in reverse post-order closes a loop: its target widens.
      if (doms_.order[block] >= doms_.order[target]) {
        isHeader_[target] = true;
      }
    }
  }
}

Atom FunctionAnalysis::mergeAtom(SsaBlockId block, uint32_t slot) {
  const auto key = std::make_pair(block, slot);
  const auto found = mergeAtoms_.find(key);
  if (found != mergeAtoms_.end()) {
    return found->second;
  }
  const Atom atom = nextMergeAtom_++;
  mergeAtoms_[key] = atom;
  return atom;
}

// The state a block starts with: what holds on every edge into it, with the locals the edges disagree on replaced by a
// merge value that is equal to what each edge stores.
std::optional<State> FunctionAnalysis::computeEntry(SsaBlockId block) {
  std::vector<State> incoming;
  if (block == 0) {
    incoming.push_back(initialState());
  }
  for (const Edge &edge : predecessors_[block]) {
    const std::optional<State> &state = edges_[edge.from][edge.slot];
    if (state.has_value()) {
      incoming.push_back(*state);
    }
  }
  if (incoming.empty()) {
    return std::nullopt;
  }
  std::set<uint32_t> slots;
  for (const State &state : incoming) {
    for (const auto &entry : state.locals) {
      slots.insert(entry.first);
    }
  }
  std::map<uint32_t, Atom> locals;
  // A merge value that is new here has no facts in the state it replaces, so this round does not widen.
  bool introducedMerge = false;
  for (const uint32_t slot : slots) {
    bool agree = !merged_.count({block, slot});
    std::optional<Atom> first;
    for (const State &state : incoming) {
      const auto held = state.locals.find(slot);
      if (held == state.locals.end() || (first.has_value() && *first != held->second)) {
        agree = false;
        break;
      }
      first = held->second;
    }
    if (agree) {
      locals[slot] = *first;
      continue;
    }
    introducedMerge = merged_.insert({block, slot}).second || introducedMerge;
    const Atom merge = mergeAtom(block, slot);
    locals[slot] = merge;
    for (State &state : incoming) {
      const auto held = state.locals.find(slot);
      if (held != state.locals.end() && held->second == merge) {
        continue; // the slot already holds this block's merge value: the facts about it carry over
      }
      state.forgetAtom(merge);
      if (held != state.locals.end()) {
        state.addEqual(merge, held->second);
      }
    }
  }
  State joined = incoming.front();
  for (size_t index = 1; index < incoming.size(); ++index) {
    joined = joinStates(joined, incoming[index]);
  }
  joined.locals = locals;
  if (joined.bottom) {
    return std::nullopt;
  }
  if (isHeader_[block] && entry_[block].has_value() && !introducedMerge) {
    State widened = widenStates(*entry_[block], joined);
    widened.locals = locals;
    return widened;
  }
  return joined;
}

void FunctionAnalysis::runBlock(SsaBlockId block) {
  State state = *entry_[block];
  for (const SsaInstruction &instruction : function_.blocks[block].instructions) {
    execInstruction(info_, state, instruction);
  }
  const SsaTerminator &terminator = function_.blocks[block].terminator;
  for (size_t slot = 0; slot < edgeCount(block); ++slot) {
    State edge = state;
    if (terminator.kind == SsaTerminatorKind::CondBr) {
      refineCondition(info_, edge, terminator.value, slot == 0);
    }
    const SsaBranchTarget &target = targetOf(block, slot);
    if (target.block >= blockCount_) {
      edges_[block][slot].reset();
      continue;
    }
    passBranchArguments(info_, edge, function_.blocks[target.block], target);
    if (edge.bottom) {
      edges_[block][slot].reset();
    } else {
      edges_[block][slot] = std::move(edge);
    }
  }
}

void FunctionAnalysis::recordRange(SsaFunctionRangeFacts &out,
                                   SsaValueId value,
                                   const State &state) const {
  SsaValueRange &range = out.values[value];
  if (function_.values[value].type == SsaType::Bool) {
    range.min = 0;
    range.max = 1;
  }
  const Atom atom = FunctionInfo::atomOf(value);
  range.min = static_cast<int64_t>(std::max(static_cast<Wide>(range.min), state.lower(atom)));
  range.max = static_cast<int64_t>(std::min(static_cast<Wide>(range.max), state.upper(atom)));
}

// With the converged entry states, replays each block once to publish the ranges and the obligations.
void FunctionAnalysis::report(SsaFunctionRangeFacts &out) {
  for (SsaBlockId block = 0; block < blockCount_; ++block) {
    const SsaBlock &body = function_.blocks[block];
    const bool reachable = entry_[block].has_value();
    State state = reachable ? *entry_[block] : State(&info_.consts);
    if (reachable) {
      for (const SsaValueId param : body.params) {
        recordRange(out, param, state);
      }
    }
    for (size_t index = 0; index < body.instructions.size(); ++index) {
      const SsaInstruction &instruction = body.instructions[index];
      if (isDivision(instruction)) {
        SsaDischargeFact fact;
        fact.block = block;
        fact.instruction = static_cast<uint32_t>(index);
        fact.kind = SsaObligationKind::Divisor;
        fact.reachable = reachable;
        const bool proved =
            !reachable || state.isNonZero(FunctionInfo::atomOf(instruction.operands[1]));
        fact.status = proved ? SsaDischarge::Proved : SsaDischarge::Unproved;
        out.obligations.push_back(fact);
      }
      if (reachable) {
        execInstruction(info_, state, instruction);
        if (instruction.result != SsaNoValue) {
          recordRange(out, instruction.result, state);
        }
      }
    }
    const SsaTerminator &terminator = body.terminator;
    if (terminator.kind != SsaTerminatorKind::CondBr || terminator.onTrue.block >= blockCount_ ||
        terminator.onFalse.block >= blockCount_) {
      continue;
    }
    const FaultBlock onTrue =
        classifyFaultBlock(module_, function_.blocks[terminator.onTrue.block]);
    const FaultBlock onFalse =
        classifyFaultBlock(module_, function_.blocks[terminator.onFalse.block]);
    if (onTrue.isFault == onFalse.isFault) {
      continue;
    }
    SsaDischargeFact fact;
    fact.block = block;
    fact.kind = onTrue.isFault ? onTrue.kind : onFalse.kind;
    fact.reachable = reachable;
    bool proved = !reachable;
    if (reachable) {
      State edge = state;
      refineCondition(info_, edge, terminator.value, onTrue.isFault);
      proved = edge.bottom;
    }
    fact.status = proved ? SsaDischarge::Proved : SsaDischarge::Unproved;
    out.obligations.push_back(fact);
  }
}

SsaFunctionRangeFacts FunctionAnalysis::run() {
  SsaFunctionRangeFacts out;
  out.function = index_;
  out.values.assign(function_.values.size(), SsaValueRange{});
  nextMergeAtom_ = static_cast<Atom>(info_.atomCount());
  computePredecessors();
  entry_.assign(blockCount_, std::nullopt);
  edges_.assign(blockCount_, {});
  visits_.assign(blockCount_, 0);
  frozen_.assign(blockCount_, false);

  // Blocks in reverse post-order: a block runs after the blocks that reach it, until nothing changes.
  std::set<std::pair<uint32_t, SsaBlockId>> pending;
  entry_[0] = computeEntry(0);
  pending.insert({doms_.order[0], 0});
  while (!pending.empty()) {
    const SsaBlockId block = pending.begin()->second;
    pending.erase(pending.begin());
    runBlock(block);
    for (size_t slot = 0; slot < edgeCount(block); ++slot) {
      const SsaBlockId target = targetOf(block, slot).block;
      if (target >= blockCount_ || frozen_[target]) {
        continue;
      }
      std::optional<State> next = computeEntry(target);
      // An edge that has become infeasible leaves the earlier entry state, which only over-approximates.
      if (!next.has_value() || next == entry_[target]) {
        continue;
      }
      if (++visits_[target] > options_.maxBlockVisits) {
        // Give up on this block: it starts with nothing known, which no later edge can weaken.
        converged_ = false;
        frozen_[target] = true;
        State top(&info_.consts);
        entry_[target] = top;
      } else {
        entry_[target] = std::move(next);
      }
      pending.insert({doms_.order[target], target});
    }
  }
  report(out);
  out.converged = converged_;
  return out;
}

} // namespace

SsaFunctionRangeFacts analyzeSsaFunctionRanges(const SsaModule &module,
                                               size_t functionIndex,
                                               const SsaRangeOptions &options) {
  FunctionAnalysis analysis(module, functionIndex, options);
  return analysis.run();
}

SsaRangeFacts analyzeSsaRanges(const SsaModule &module, const SsaRangeOptions &options) {
  SsaRangeFacts facts;
  for (size_t index = 0; index < module.functions.size(); ++index) {
    const SsaFunction &function = module.functions[index];
    if (function.isImport || function.blocks.empty()) {
      continue;
    }
    facts.functions.push_back(analyzeSsaFunctionRanges(module, index, options));
  }
  return facts;
}

const char *ssaObligationKindName(SsaObligationKind kind) {
  switch (kind) {
  case SsaObligationKind::Bounds:
    return "bounds";
  case SsaObligationKind::Divisor:
    return "divisor";
  case SsaObligationKind::Contract:
    return "contract";
  }
  return "contract";
}

std::string formatSsaDischargeFacts(const SsaModule &module, const SsaRangeFacts &facts) {
  std::string text;
  for (const SsaFunctionRangeFacts &function : facts.functions) {
    for (const SsaDischargeFact &fact : function.obligations) {
      text += "function " + module.functions[function.function].name + " block b" +
              std::to_string(fact.block);
      if (fact.instruction == SsaFactAtTerminator) {
        text += " terminator ";
      } else {
        text += " instruction " + std::to_string(fact.instruction) + " ";
      }
      text += ssaObligationKindName(fact.kind);
      text += fact.status == SsaDischarge::Proved ? " proved" : " unproved";
      if (!fact.reachable) {
        text += " (unreachable)";
      }
      text += "\n";
    }
  }
  return text;
}

} // namespace primec
