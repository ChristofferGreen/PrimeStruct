#pragma once

#include <set>
#include <string>

#include "SsaRangeState.h"
#include "primec/ir/IrLocalEscape.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/ir/ssa/SsaRangeAnalysis.h"

// The transfer functions of the Tier 1 range analysis: what an instruction, a branch condition and a branch's arguments
// do to a State. Internal to the analysis (SsaRangeAnalysis.h describes what it proves).
namespace primec::ssa_range {

// What the analysis knows about one function before it starts: which values are constants and which locals it tracks.
struct FunctionInfo {
  const SsaModule *module = nullptr;
  const SsaFunction *function = nullptr;
  ConstTable consts;
  IrLocalEscapeInfo escape;

  static Atom atomOf(SsaValueId value) {
    return value + 1;
  }
  size_t atomCount() const {
    return function->values.size() + 1;
  }
  // True for a local slot whose content only this function's loads and stores reach.
  bool tracksLocal(uint64_t slot) const {
    return slot <= 0xFFFFFFFFull && !escape.isPinned(static_cast<uint32_t>(slot));
  }
};

FunctionInfo makeFunctionInfo(const SsaModule &module, const SsaFunction &function);

// The instruction that defines `value`, or null for a block parameter.
const SsaInstruction *definitionOf(const SsaFunction &function, SsaValueId value);

// A division by an operand the instruction faults on when it is zero.
bool isDivision(const SsaInstruction &instruction);

// Applies one instruction to `state`.
void execInstruction(const FunctionInfo &info, State &state, const SsaInstruction &instruction);

// Adds what a `cond_br` on `condition` taking the edge `truth` says (the condition is nonzero, or zero).
void refineCondition(const FunctionInfo &info, State &state, SsaValueId condition, bool truth);

// Moves `state` across a branch: the target's parameters become new values equal to the arguments.
void passBranchArguments(const FunctionInfo &info,
                         State &state,
                         const SsaBlock &target,
                         const SsaBranchTarget &branch);

// What a block that ends the program tells about the check that leads to it; `isFault` is false for any other block.
struct FaultBlock {
  bool isFault = false;
  SsaObligationKind kind = SsaObligationKind::Contract;
};
FaultBlock classifyFaultBlock(const SsaModule &module, const SsaBlock &block);

} // namespace primec::ssa_range
