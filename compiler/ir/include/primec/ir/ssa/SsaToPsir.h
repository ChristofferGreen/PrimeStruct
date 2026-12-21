#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Converts a verified SsaModule back into a PSIR module that runs the same program.
//
// PSIR evaluates an expression on its operand stack, so the conversion keeps a value there when its one reader finds it
// on top of the stack (the way the PSIR it came from did) and gives a local slot, above the slots the function already
// uses, to every other value: it is stored where it is made and loaded where it is read. Slots of values that live in
// one block are shared. A block's parameters arrive on the operand stack, the first one deepest, and the ones that do
// not stay there are stored as the block begins; a branch pushes its arguments and jumps, and a conditional branch whose
// two edges pass different arguments pushes each edge's arguments after the test. Instructions keep their order. A value
// nobody reads is popped. A Cast copies nothing. The blocks keep their order, blocks no path from the entry reaches are
// left out, a jump to the block that follows is dropped, and `end` becomes a jump to the end of the function (or nothing,
// for the last block). Source maps are carried by the debug ids the instructions keep.
//
// `ssa` must pass verifySsaModule; the conversion reports a module that does not fit PSIR (a function with more
// values than a local slot index holds) in `error`.
bool convertSsaToPsir(const SsaModule &ssa, IrModule &out, std::string &error);

// The same for one function, which is how an optimizer writes back the functions it changed. The function needs nothing
// of the module around it.
bool convertSsaFunctionToPsir(const SsaFunction &ssa, IrFunction &out, std::string &error);

struct SsaToPsirOptions {
  // No value stays on the operand stack across a block boundary: a block parameter lives in a local slot of its own,
  // a branch writes the parameters of its target (it loads every argument first and then stores them, so a parameter
  // that is an argument of the same edge is read before it is overwritten) and only the condition of a conditional
  // branch or the value of a return reaches the end of a block on the stack. The module still runs the same program;
  // what changes is that every block is a straight run of instructions that begins and ends with an empty stack, which
  // is what a structured target needs to emit a block without knowing its neighbours.
  bool emptyStackBetweenBlocks = false;
  // The function's arguments are the locals 0 to n-1, as a target that binds them (wasm) has them: the function begins
  // with the stores `StoreLocal n-1` to `StoreLocal 0` that pop them off the operand stack, a parameter of the entry
  // block is the local of its position, and the stores that copy a parameter to the local of its own position are
  // dropped. This needs the parameters to be read only by those stores (what the lowering emits as the prologue); a
  // function whose parameters are read otherwise is reported in `error`. Only with `emptyStackBetweenBlocks`.
  bool argumentsInLocals = false;
};

// Where the blocks of a function landed in its PSIR, filled by the conversion with options.
struct SsaPsirLayout {
  static constexpr size_t Absent = static_cast<size_t>(-1);
  // Indexed by block id: the index of the block's first PSIR instruction, `Absent` for a block no path reaches.
  std::vector<size_t> blockStart;
  // Indexed by block id: the index where the block's own code ends and its terminator's code begins. With
  // `emptyStackBetweenBlocks` the stack there holds nothing, except the condition of a `CondBr` and the value of a
  // `Ret`, which sit on top for the terminator's `JumpIfZero` or `Return`.
  std::vector<size_t> codeEnd;
  // Indexed by block id: the instructions [begin, end) that pass the arguments of the block's true edge (a `Br`, or the
  // true edge of a `CondBr`) and of its false edge, which is all they do. Empty for an edge without arguments, and
  // `Absent` for a block no path reaches. Only with `emptyStackBetweenBlocks`.
  std::vector<size_t> trueEdgeBegin;
  std::vector<size_t> trueEdgeEnd;
  std::vector<size_t> falseEdgeBegin;
  std::vector<size_t> falseEdgeEnd;
  // Indexed by value id: the PSIR local slot of a value that lives in one, -1 for a value that stays on the operand
  // stack or has no reader.
  std::vector<int64_t> valueSlot;
};

// With `emptyStackBetweenBlocks` an edge copies its arguments to the slots of the target's parameters. A block with a
// single incoming edge needs none of it: its parameter is the argument. This renames each such parameter to its
// argument and drops it from the block and the edge (the value table keeps the dropped entries, which nothing reads).
// `convertSsaFunctionToPsir` with that option does it on a copy; a caller that wants the function the layout describes
// calls it first.
void forwardSinglePredecessorParameters(SsaFunction &function);

// The conversion of one function with options; `layout` may be null.
bool convertSsaFunctionToPsir(const SsaFunction &ssa,
                              IrFunction &out,
                              std::string &error,
                              const SsaToPsirOptions &options,
                              SsaPsirLayout *layout);

} // namespace primec
