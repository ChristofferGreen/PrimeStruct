#include "SsaPasses.h"

#include "SsaEditor.h"
#include "SsaLocals.h"

#include <cstdint>
#include <vector>

namespace primec::ir_opt {
namespace {

// Four bit matrices of blocks x locals are kept; leave very large functions alone rather than allocate them.
constexpr size_t MaxMatrixCells = 256u * 1024u * 1024u;

// A StoreLocal into a local that is never read again before it is overwritten or the function returns does nothing but
// take its operand. The store is dropped; the operand stays and is popped, and the peephole pass removes it when it is a
// pure push. Only locals that cannot be reached through memory are considered (see IrLocalEscape.h), and only reachable
// blocks are analyzed.
bool eliminateDeadStores(SsaFunction &function, bool &changed, std::string &error) {
  const IrLocalEscapeInfo escape = ssaLocalEscape(function);
  if (escape.localCount == 0 || escape.pinnedSlots.size() == escape.localCount) {
    return true; // nothing trackable
  }
  const size_t locals = escape.localCount;
  const size_t blockCount = function.blocks.size();
  if (blockCount * locals > MaxMatrixCells) {
    return true;
  }
  std::vector<bool> trackable(locals, true);
  for (const uint32_t slot : escape.pinnedSlots) {
    trackable[slot] = false;
  }

  // use[b]: read before written in b; def[b]: written in b.
  std::vector<std::vector<bool>> use(blockCount, std::vector<bool>(locals, false));
  std::vector<std::vector<bool>> def(blockCount, std::vector<bool>(locals, false));
  for (size_t b = 0; b < blockCount; ++b) {
    for (const SsaInstruction &instruction : function.blocks[b].instructions) {
      if (instruction.kind != SsaInstructionKind::Op) {
        continue;
      }
      const size_t slot = static_cast<size_t>(instruction.imm);
      if (instruction.op == IrOpcode::LoadLocal && slot < locals && !def[b][slot]) {
        use[b][slot] = true;
      } else if (instruction.op == IrOpcode::StoreLocal && slot < locals) {
        def[b][slot] = true;
      }
    }
  }

  // Backward liveness to a fixed point.
  std::vector<std::vector<bool>> liveIn(blockCount, std::vector<bool>(locals, false));
  std::vector<std::vector<bool>> liveOut(blockCount, std::vector<bool>(locals, false));
  bool moved = true;
  while (moved) {
    moved = false;
    for (size_t b = blockCount; b-- > 0;) {
      std::vector<bool> out(locals, false);
      for (const SsaBlockId successor : ssaSuccessors(function.blocks[b])) {
        for (size_t s = 0; s < locals; ++s) {
          if (liveIn[successor][s]) {
            out[s] = true;
          }
        }
      }
      std::vector<bool> in(locals, false);
      for (size_t s = 0; s < locals; ++s) {
        in[s] = use[b][s] || (out[s] && !def[b][s]);
      }
      if (out != liveOut[b] || in != liveIn[b]) {
        liveOut[b] = std::move(out);
        liveIn[b] = std::move(in);
        moved = true;
      }
    }
  }

  SsaEditor editor(function);
  for (size_t b = 0; b < blockCount; ++b) {
    std::vector<bool> live = liveOut[b];
    const std::vector<SsaInstruction> &instructions = function.blocks[b].instructions;
    for (size_t i = instructions.size(); i-- > 0;) {
      const SsaInstruction &instruction = instructions[i];
      if (instruction.kind != SsaInstructionKind::Op) {
        continue;
      }
      const size_t slot = static_cast<size_t>(instruction.imm);
      if (instruction.op == IrOpcode::StoreLocal && slot < locals) {
        if (trackable[slot] && !live[slot]) {
          editor.erase(static_cast<SsaBlockId>(b), i);
        } else {
          live[slot] = false;
        }
      } else if (instruction.op == IrOpcode::LoadLocal && slot < locals) {
        live[slot] = true;
      }
    }
  }
  changed = editor.changed();
  return editor.apply(error);
}

} // namespace

bool runDeadStoreSsa(SsaFunction &function,
                     const SsaModule &,
                     const IrPassContext &,
                     bool &changed,
                     std::string &error) {
  changed = false;
  return eliminateDeadStores(function, changed, error);
}

} // namespace primec::ir_opt
