#include "SsaPasses.h"

#include "SsaEditor.h"
#include "SsaLocals.h"
#include "primec/ir/IrOpcodeTable.h"

#include <unordered_map>
#include <utility>
#include <vector>

namespace primec::ir_opt {
namespace {

// mem-forward: intra-block indirect load forwarding.
//
// Within a single basic block:
// - StoreIndirect(addr, val) -> LoadIndirect(addr): forward `val` when `addr` is the exact same
//   SSA value (ignoring same-type Casts) and `val`'s SsaType matches the load's SsaType.
// - LoadIndirect(addr) -> LoadIndirect(addr): forward the first load's result when `addr` and
//   SsaType match.
//
// The address map is invalidated conservatively on any StoreIndirect, StoreU8, StoreWidth, Call*,
// Heap*, Sync, Io, or unknown opcode, and also on StoreLocal whenever the function has any pinned
// local slot (since an indirect address could alias a local slot).

SsaValueId stripSameTypeCasts(const SsaFunction &function, SsaValueId value) {
  while (value != SsaNoValue) {
    const SsaValue &info = function.values[value];
    if (info.isBlockParam) {
      break;
    }
    const SsaInstruction &def = function.blocks[info.block].instructions[info.index];
    if (def.kind != SsaInstructionKind::Cast || def.operands.size() != 1) {
      break;
    }
    const SsaValueId source = def.operands[0];
    if (source == SsaNoValue || function.values[source].type != info.type) {
      break;
    }
    value = source;
  }
  return value;
}

bool mayClobberMemory(IrOpcode op, bool hasPinnedLocals) {
  switch (irOpcodeCategory(op)) {
  case IrOpCategory::ConstInt:
  case IrOpCategory::ConstFloat:
  case IrOpCategory::Stack:
  case IrOpCategory::IntArith:
  case IrOpCategory::IntBitwise:
  case IrOpCategory::FloatArith:
  case IrOpCategory::Compare:
  case IrOpCategory::Convert:
  case IrOpCategory::SignExtend:
  case IrOpCategory::ZeroExtend:
  case IrOpCategory::Jump:
  case IrOpCategory::Return:
  case IrOpCategory::Trap:
    return false;
  case IrOpCategory::Local:
    return hasPinnedLocals && op == IrOpcode::StoreLocal;
  case IrOpCategory::Memory:
    return op == IrOpcode::StoreIndirect || op == IrOpcode::StoreU8 || op == IrOpcode::StoreWidth;
  case IrOpCategory::Simd:
    return op == IrOpcode::SimdStore;
  case IrOpCategory::Other:
    return op != IrOpcode::PushArgc && op != IrOpcode::FmaF32 && op != IrOpcode::FmaF64 &&
           op != IrOpcode::FunctionAddress;
  case IrOpCategory::Call:
  case IrOpCategory::Io:
  case IrOpCategory::Heap:
  case IrOpCategory::Sync:
  case IrOpCategory::Unclassified:
    return true;
  }
  return true;
}

bool forwardIndirectLoads(SsaFunction &function, bool &changed, std::string &error) {
  const IrLocalEscapeInfo escape = ssaLocalEscape(function);
  const bool hasPinnedLocals = !escape.pinnedSlots.empty();

  SsaEditor editor(function);
  std::vector<SsaValueId> seeds;
  std::unordered_map<SsaValueId, SsaValueId> known;

  for (size_t b = 0; b < function.blocks.size(); ++b) {
    known.clear();
    const SsaBlock &block = function.blocks[b];
    for (size_t i = 0; i < block.instructions.size(); ++i) {
      const SsaInstruction &instruction = block.instructions[i];
      if (instruction.kind != SsaInstructionKind::Op) {
        continue;
      }

      if (instruction.op == IrOpcode::LoadIndirect && instruction.operands.size() == 1 &&
          instruction.result != SsaNoValue) {
        const SsaValueId addr =
            stripSameTypeCasts(function, editor.resolve(instruction.operands[0]));
        const auto it = known.find(addr);
        if (it != known.end()) {
          const SsaValueId cached = editor.resolve(it->second);
          if (function.values[cached].type == function.values[instruction.result].type) {
            editor.replace(instruction.result, cached);
            seeds.push_back(instruction.operands[0]);
            editor.erase(static_cast<SsaBlockId>(b), i);
            continue;
          }
        }
        known[addr] = instruction.result;
        continue;
      }

      if (instruction.op == IrOpcode::StoreIndirect && instruction.operands.size() == 2) {
        known.clear();
        const SsaValueId addr =
            stripSameTypeCasts(function, editor.resolve(instruction.operands[0]));
        const SsaValueId val = editor.resolve(instruction.operands[1]);
        known[addr] = val;
        continue;
      }

      if (mayClobberMemory(instruction.op, hasPinnedLocals)) {
        known.clear();
      }
    }
  }

  if (!editor.changed()) {
    return true;
  }
  ssaRemoveUnread(editor, &seeds);
  changed = editor.changed();
  return editor.apply(error);
}

} // namespace

bool runMemForwardSsa(SsaFunction &function,
                      const SsaModule &,
                      const IrPassContext &,
                      bool &changed,
                      std::string &error) {
  changed = false;
  return forwardIndirectLoads(function, changed, error);
}

} // namespace primec::ir_opt
