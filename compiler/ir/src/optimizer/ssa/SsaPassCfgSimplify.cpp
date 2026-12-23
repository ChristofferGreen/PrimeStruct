#include "SsaPasses.h"

#include "SsaEditor.h"
#include "primec/ir/ssa/SsaOpSignature.h"

#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

namespace primec::ir_opt {
namespace {

// Rounds of the three rewrites; each can expose work for the others, and the bound keeps the pass linear in practice.
constexpr int MaxRounds = 8;

// The integer constant a value is, read through Casts. Only a push of an integer counts: it is what a branch tests.
bool constantCondition(const SsaFunction &function, SsaValueId value, uint64_t &slot) {
  const SsaInstruction *definition = ssaDefinition(function, value, true);
  if (definition == nullptr || definition->kind != SsaInstructionKind::Op) {
    return false;
  }
  if (definition->op != IrOpcode::PushI32 && definition->op != IrOpcode::PushI64) {
    return false;
  }
  return ssaConstantSlot(*definition, slot);
}

// `cond_br` on a constant has a known outcome: it becomes a `br` to the edge that is taken. The constant is left for
// the clean-up when nothing else reads it.
bool foldConstantBranches(SsaFunction &function, std::vector<SsaValueId> &seeds) {
  bool changed = false;
  for (SsaBlock &block : function.blocks) {
    SsaTerminator &terminator = block.terminator;
    uint64_t slot = 0;
    if (terminator.kind != SsaTerminatorKind::CondBr ||
        !constantCondition(function, terminator.value, slot)) {
      continue;
    }
    seeds.push_back(terminator.value);
    SsaBranchTarget taken =
        slot == 0 ? std::move(terminator.onFalse) : std::move(terminator.onTrue);
    terminator.kind = SsaTerminatorKind::Br;
    terminator.value = SsaNoValue;
    terminator.onTrue = std::move(taken);
    terminator.onFalse = {};
    changed = true;
  }
  return changed;
}

// A conditional branch whose two edges are the same edge branches nowhere in particular: it is a `br`, and the test
// reads nothing but the condition, which stays (and is popped) for whoever wants to remove it.
bool mergeEqualEdges(SsaFunction &function) {
  bool changed = false;
  for (SsaBlock &block : function.blocks) {
    SsaTerminator &terminator = block.terminator;
    if (terminator.kind == SsaTerminatorKind::CondBr &&
        terminator.onTrue.block == terminator.onFalse.block &&
        terminator.onTrue.args == terminator.onFalse.args) {
      terminator.kind = SsaTerminatorKind::Br;
      terminator.value = SsaNoValue;
      terminator.onFalse = {};
      changed = true;
    }
  }
  return changed;
}

// The arguments `args` of an edge leaving an empty block, as seen from an edge that enters the block with `entering`:
// a parameter of the block is whatever the entering edge passed for it.
std::vector<SsaValueId> throughParameters(const std::vector<SsaValueId> &args,
                                          const std::vector<SsaValueId> &params,
                                          const std::vector<SsaValueId> &entering) {
  std::vector<SsaValueId> mapped;
  mapped.reserve(args.size());
  for (const SsaValueId arg : args) {
    SsaValueId value = arg;
    for (size_t index = 0; index < params.size() && index < entering.size(); ++index) {
      if (params[index] == arg) {
        value = entering[index];
        break;
      }
    }
    mapped.push_back(value);
  }
  return mapped;
}

// Marks blocks that define a block parameter read outside the defining block. Threading around such
// a block could make it unreachable (or break its dominance over the reader) while leaving the
// parameter live in the reader.
std::vector<uint8_t> blocksWithExternallyUsedParams(const SsaFunction &function) {
  std::vector<uint8_t> used(function.blocks.size(), 0);
  const auto mark = [&](SsaBlockId readerBlock, SsaValueId value) {
    if (value == SsaNoValue || value >= function.values.size()) {
      return;
    }
    const SsaValue &def = function.values[value];
    if (def.isBlockParam && def.block != readerBlock && def.block < used.size()) {
      used[def.block] = 1;
    }
  };
  for (size_t blockId = 0; blockId < function.blocks.size(); ++blockId) {
    const SsaBlockId reader = static_cast<SsaBlockId>(blockId);
    const SsaBlock &block = function.blocks[blockId];
    for (const SsaInstruction &instruction : block.instructions) {
      for (const SsaValueId operand : instruction.operands) {
        mark(reader, operand);
      }
    }
    mark(reader, block.terminator.value);
    for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
      for (const SsaValueId arg : edge->args) {
        mark(reader, arg);
      }
    }
  }
  return used;
}

// An edge into an empty block that only branches goes where that branch goes; when the block tests one of its
// parameters and the edge passes a constant for it, the test is already decided.
bool threadEdge(const SsaFunction &function,
                SsaBranchTarget &edge,
                const std::vector<uint8_t> &paramUsedExternally,
                std::vector<SsaValueId> &seeds) {
  bool changed = false;
  for (size_t step = 0; step <= function.blocks.size(); ++step) {
    const SsaBlock &target = function.blocks[edge.block];
    if (!target.instructions.empty() || paramUsedExternally[edge.block] != 0) {
      break;
    }
    const SsaTerminator &terminator = target.terminator;
    SsaBlockId nextBlock = SsaNoBlock;
    std::vector<SsaValueId> nextArgs;
    if (terminator.kind == SsaTerminatorKind::Br) {
      nextBlock = terminator.onTrue.block;
      nextArgs = throughParameters(terminator.onTrue.args, target.params, edge.args);
    } else if (terminator.kind == SsaTerminatorKind::CondBr) {
      size_t tested = target.params.size();
      for (size_t index = 0; index < target.params.size(); ++index) {
        if (target.params[index] == terminator.value) {
          tested = index;
        }
      }
      uint64_t slot = 0;
      if (tested >= edge.args.size() || !constantCondition(function, edge.args[tested], slot)) {
        break;
      }
      const SsaBranchTarget &chosen = slot == 0 ? terminator.onFalse : terminator.onTrue;
      seeds.push_back(edge.args[tested]);
      nextBlock = chosen.block;
      nextArgs = throughParameters(chosen.args, target.params, edge.args);
    } else {
      break;
    }
    if (nextBlock == edge.block) {
      break; // a block that branches to itself
    }
    edge.block = nextBlock;
    edge.args = std::move(nextArgs);
    changed = true;
  }
  return changed;
}

bool threadEdges(SsaFunction &function, std::vector<SsaValueId> &seeds) {
  const std::vector<uint8_t> paramUsedExternally = blocksWithExternallyUsedParams(function);
  bool changed = false;
  for (SsaBlock &block : function.blocks) {
    SsaTerminator &terminator = block.terminator;
    if (terminator.kind == SsaTerminatorKind::Br) {
      changed |= threadEdge(function, terminator.onTrue, paramUsedExternally, seeds);
    } else if (terminator.kind == SsaTerminatorKind::CondBr) {
      changed |= threadEdge(function, terminator.onTrue, paramUsedExternally, seeds);
      changed |= threadEdge(function, terminator.onFalse, paramUsedExternally, seeds);
    }
  }
  return changed;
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

bool isZeroIntConstant(const SsaFunction &function, SsaValueId value) {
  uint64_t slot = 0;
  return constantCondition(function, value, slot) && slot == 0;
}

std::vector<uint32_t> countValueUses(const SsaFunction &function) {
  std::vector<uint32_t> uses(function.values.size(), 0);
  const auto add = [&](SsaValueId value) {
    if (value != SsaNoValue && value < uses.size()) {
      ++uses[value];
    }
  };
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      for (const SsaValueId operand : instruction.operands) {
        add(operand);
      }
    }
    add(block.terminator.value);
    for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
      for (const SsaValueId arg : edge->args) {
        add(arg);
      }
    }
  }
  return uses;
}

// `cond_br (cmp_eq x, 0), T, F` is equivalent to `cond_br x, F, T` when `x` is integer-like and
// not produced by a float comparison. Requires the comparison to have a single use so it becomes
// dead and is removed by `ssaRemoveUnread`.
bool canonicalizeNegatedBranches(SsaFunction &function, std::vector<SsaValueId> &seeds) {
  std::vector<uint32_t> uses;
  bool changed = false;
  for (SsaBlock &block : function.blocks) {
    SsaTerminator &terminator = block.terminator;
    if (terminator.kind != SsaTerminatorKind::CondBr || terminator.value == SsaNoValue ||
        terminator.value >= function.values.size()) {
      continue;
    }
    const SsaValueId cond = terminator.value;
    const SsaInstruction *def = ssaDefinition(function, cond, false);
    if (def == nullptr || def->kind != SsaInstructionKind::Op ||
        (def->op != IrOpcode::CmpEqI32 && def->op != IrOpcode::CmpEqI64) ||
        def->operands.size() != 2) {
      continue;
    }
    SsaValueId inner = SsaNoValue;
    if (isZeroIntConstant(function, def->operands[1])) {
      inner = def->operands[0];
    } else if (isZeroIntConstant(function, def->operands[0])) {
      inner = def->operands[1];
    } else {
      continue;
    }
    if (inner == SsaNoValue || inner >= function.values.size() ||
        !ssaMaskHas(SsaMaskIntLike, function.values[inner].type)) {
      continue;
    }
    const SsaInstruction *innerDef = ssaDefinition(function, inner, true);
    if (innerDef != nullptr && innerDef->kind == SsaInstructionKind::Op &&
        isFloatComparison(innerDef->op)) {
      continue;
    }
    if (uses.empty()) {
      uses = countValueUses(function);
    }
    if (uses[cond] != 1) {
      continue;
    }
    seeds.push_back(cond);
    terminator.value = inner;
    std::swap(terminator.onTrue, terminator.onFalse);
    changed = true;
  }
  return changed;
}

// Merges linear single-predecessor blocks: when block `A` ends in `Br B` (`B != 0`, `B != A`) and
// `B` has exactly one predecessor across all reachable blocks, replaces `B.params[i]` with
// `A.terminator.onTrue.args[i]`, splices `B.instructions` into `A`, moves `B.terminator` into `A`,
// and removes the now-unreachable `B` blocks. Assumes unreachable blocks were already removed.
bool mergeSinglePredecessorBlocks(SsaFunction &function, bool &changed, std::string &error) {
  changed = false;
  const size_t blockCount = function.blocks.size();
  if (blockCount <= 1) {
    return true;
  }
  std::vector<size_t> predCount(blockCount, 0);
  for (const SsaBlock &block : function.blocks) {
    for (const SsaBlockId next : ssaSuccessors(block)) {
      if (next < blockCount) {
        ++predCount[next];
      }
    }
  }
  std::vector<std::pair<SsaValueId, SsaValueId>> replacements;
  std::vector<uint8_t> dead(blockCount, 0);
  bool progress = true;
  while (progress) {
    progress = false;
    for (size_t blockId = 0; blockId < blockCount; ++blockId) {
      if (dead[blockId] != 0) {
        continue;
      }
      SsaBlock &a = function.blocks[blockId];
      if (a.terminator.kind != SsaTerminatorKind::Br) {
        continue;
      }
      const SsaBlockId targetId = a.terminator.onTrue.block;
      if (targetId == 0 || targetId == blockId || targetId >= blockCount || dead[targetId] != 0 ||
          predCount[targetId] != 1) {
        continue;
      }
      SsaBlock &b = function.blocks[targetId];
      if (b.params.size() != a.terminator.onTrue.args.size()) {
        continue;
      }
      for (size_t i = 0; i < b.params.size(); ++i) {
        replacements.emplace_back(b.params[i], a.terminator.onTrue.args[i]);
      }
      a.instructions.insert(a.instructions.end(),
                            std::make_move_iterator(b.instructions.begin()),
                            std::make_move_iterator(b.instructions.end()));
      b.instructions.clear();
      b.params.clear();
      a.terminator = std::move(b.terminator);
      b.terminator = {};
      b.terminator.kind = SsaTerminatorKind::End;
      predCount[targetId] = 0;
      dead[targetId] = 1;
      changed = true;
      progress = true;
    }
  }
  if (!changed) {
    return true;
  }
  {
    SsaEditor editor(function);
    for (const auto &[from, to] : replacements) {
      editor.replace(from, to);
    }
    editor.markChanged();
    if (!editor.apply(error)) {
      return false;
    }
  }
  if (ssaRemoveUnreachableBlocks(function)) {
    SsaEditor editor(function);
    editor.markChanged();
    if (!editor.apply(error)) {
      return false;
    }
  }
  return true;
}

} // namespace

bool runCfgSimplifySsa(SsaFunction &function,
                       const SsaModule &,
                       const IrPassContext &,
                       bool &changed,
                       std::string &error) {
  changed = false;
  // Drop unreachable blocks up front so predecessor counts are exact and no unreachable cycles exist.
  if (ssaRemoveUnreachableBlocks(function)) {
    changed = true;
    SsaEditor editor(function);
    editor.markChanged();
    if (!editor.apply(error)) {
      return false;
    }
  }
  for (int round = 0; round < MaxRounds; ++round) {
    std::vector<SsaValueId> seeds;
    bool roundChanged = foldConstantBranches(function, seeds);
    roundChanged |= canonicalizeNegatedBranches(function, seeds);
    roundChanged |= threadEdges(function, seeds);
    roundChanged |= mergeEqualEdges(function);
    if (roundChanged) {
      changed = true;
      {
        SsaEditor editor(function);
        editor.markChanged();
        ssaRemoveUnread(editor, &seeds);
        if (!editor.apply(error)) {
          return false;
        }
      }
      if (ssaRemoveUnreachableBlocks(function)) {
        SsaEditor editor(function);
        editor.markChanged();
        if (!editor.apply(error)) {
          return false;
        }
      }
    }
    bool merged = false;
    if (!mergeSinglePredecessorBlocks(function, merged, error)) {
      return false;
    }
    if (merged) {
      changed = true;
      roundChanged = true;
    }
    if (!roundChanged) {
      break;
    }
  }
  return true;
}

} // namespace primec::ir_opt
