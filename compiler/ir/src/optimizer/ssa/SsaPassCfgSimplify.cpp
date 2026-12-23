#include "SsaPasses.h"

#include "SsaEditor.h"

#include <cstdint>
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

} // namespace

bool runCfgSimplifySsa(SsaFunction &function,
                       const SsaModule &,
                       const IrPassContext &,
                       bool &changed,
                       std::string &error) {
  changed = false;
  for (int round = 0; round < MaxRounds; ++round) {
    std::vector<SsaValueId> seeds;
    bool roundChanged = foldConstantBranches(function, seeds);
    roundChanged |= threadEdges(function, seeds);
    roundChanged |= mergeEqualEdges(function);
    if (!roundChanged) {
      break;
    }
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
  // Blocks nobody branches to are dropped even when no branch changed.
  if (ssaRemoveUnreachableBlocks(function)) {
    changed = true;
    SsaEditor editor(function);
    editor.markChanged();
    if (!editor.apply(error)) {
      return false;
    }
  }
  return true;
}

} // namespace primec::ir_opt
