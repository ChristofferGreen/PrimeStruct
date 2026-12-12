#include "WasmEmitterInternal.h"

#include <algorithm>
#include <functional>
#include <utility>

namespace primec {

namespace {

constexpr uint8_t WasmBlockTypeVoid = 0x40;
constexpr uint8_t WasmOpIf = 0x04;
constexpr uint8_t WasmOpElse = 0x05;
constexpr uint8_t WasmOpEnd = 0x0b;
constexpr uint8_t WasmOpBlock = 0x02;
constexpr uint8_t WasmOpLoop = 0x03;
constexpr uint8_t WasmOpBr = 0x0c;
constexpr uint8_t WasmOpBrIf = 0x0d;
constexpr uint8_t WasmOpI32Eqz = 0x45;
constexpr uint8_t WasmOpUnreachable = 0x00;

struct LoopRegion {
  size_t guardIndex = 0;
  size_t tailJumpIndex = 0;
  size_t endIndex = 0;
  // Set when the guard leaves toward a join past the loop that an enclosing `block` ends at (the loop is the whole
  // arm of an `if` whose else arm is skipped by the exits): the guard is a `br_if` of that label and the loop needs
  // no `block` of its own.
  bool exitsToLabel = false;
  size_t exitTarget = 0;
  // Set when the loop has no guard: it ends by jumps to `endIndex` from inside (a `break`; `leaves`) or by a return,
  // and `continue`s are jumps to its head. `guardIndex` is not used then.
  bool unguarded = false;
  bool leaves = false;
};

constexpr size_t NoExitTarget = static_cast<size_t>(-1);

// The innermost label a jump to IR index `target` leaves by, or null.
const WasmJumpLabel *findJumpLabel(const WasmLocalLayout &layout, size_t target) {
  for (size_t i = layout.jumpLabels.size(); i > 0; --i) {
    if (layout.jumpLabels[i - 1].irTarget == target) {
      return &layout.jumpLabels[i - 1];
    }
  }
  return nullptr;
}

bool decodeJumpTarget(const IrFunction &function, const IrInstruction &inst, size_t &target) {
  const uint64_t instructionCount = static_cast<uint64_t>(function.instructions.size());
  if (inst.imm > instructionCount) {
    return false;
  }
  target = static_cast<size_t>(inst.imm);
  return true;
}

bool detectCanonicalLoopRegion(const IrFunction &function,
                               const WasmLocalLayout &localLayout,
                               size_t loopHead,
                               size_t end,
                               LoopRegion &outRegion,
                               std::string &error) {
  bool found = false;
  LoopRegion candidate;

  for (size_t i = loopHead + 1; i < end; ++i) {
    const IrInstruction &inst = function.instructions[i];
    if (inst.op != IrOpcode::Jump) {
      continue;
    }

    size_t jumpTarget = 0;
    if (!decodeJumpTarget(function, inst, jumpTarget)) {
      error = "wasm emitter malformed jump target in function: " + function.name;
      return false;
    }
    if (jumpTarget != loopHead) {
      continue;
    }
    if (i + 1 > end) {
      continue;
    }

    size_t guardIndex = static_cast<size_t>(-1);
    const size_t loopEnd = i + 1;
    for (size_t j = loopHead; j < i; ++j) {
      const IrInstruction &guard = function.instructions[j];
      if (guard.op != IrOpcode::JumpIfZero) {
        continue;
      }
      size_t guardTarget = 0;
      if (!decodeJumpTarget(function, guard, guardTarget)) {
        error = "wasm emitter malformed jump target in function: " + function.name;
        return false;
      }
      if (guardTarget == loopEnd) {
        guardIndex = j;
        break;
      }
    }
    candidate.exitsToLabel = false;
    if (guardIndex == static_cast<size_t>(-1)) {
      // A guard that leaves toward a join the enclosing code already has a label for (past the loop's end).
      for (size_t j = loopHead; j < i; ++j) {
        const IrInstruction &guard = function.instructions[j];
        if (guard.op == IrOpcode::JumpIfZero && guard.imm > loopEnd &&
            findJumpLabel(localLayout, static_cast<size_t>(guard.imm)) != nullptr) {
          guardIndex = j;
          candidate.exitsToLabel = true;
          candidate.exitTarget = static_cast<size_t>(guard.imm);
          break;
        }
      }
    }
    if (guardIndex == static_cast<size_t>(-1)) {
      continue;
    }

    candidate.guardIndex = guardIndex;
    candidate.tailJumpIndex = i;
    candidate.endIndex = loopEnd;
    found = true;
  }

  if (!found) {
    // A loop without a guard (its test folded away, `while (true)`): the last back edge ends it.
    size_t tail = static_cast<size_t>(-1);
    for (size_t i = loopHead + 1; i < end; ++i) {
      const IrInstruction &inst = function.instructions[i];
      if (inst.op == IrOpcode::Jump && inst.imm == loopHead) {
        tail = i;
      }
    }
    if (tail == static_cast<size_t>(-1)) {
      return false;
    }
    // It ends by a jump to just after it or by a return; a loop that does neither is not one the emitter takes.
    bool leaves = false;
    bool returns = false;
    for (size_t j = loopHead; j < tail; ++j) {
      const IrInstruction &exit = function.instructions[j];
      leaves = leaves || ((exit.op == IrOpcode::Jump || exit.op == IrOpcode::JumpIfZero) &&
                          exit.imm == tail + 1);
      returns = returns || exit.op == IrOpcode::ReturnVoid || exit.op == IrOpcode::ReturnI32 ||
                exit.op == IrOpcode::ReturnI64 || exit.op == IrOpcode::ReturnF32 ||
                exit.op == IrOpcode::ReturnF64;
    }
    if (!leaves && !returns) {
      return false;
    }
    candidate = {};
    candidate.leaves = leaves;
    candidate.tailJumpIndex = tail;
    candidate.endIndex = tail + 1;
    candidate.unguarded = true;
    outRegion = candidate;
    return true;
  }
  outRegion = candidate;
  return true;
}

// The refusal of a jump shape the emitter does not recover; `index` is the IR instruction the shape starts at.
std::string unsupportedControlFlow(const IrFunction &function, size_t index) {
  return "wasm emitter unsupported control-flow pattern in function: " + function.name +
         " (IR instruction " + std::to_string(index) + ")";
}

void appendBranchToLabel(const WasmLocalLayout &layout,
                         const WasmJumpLabel &label,
                         std::vector<uint8_t> &out) {
  out.push_back(WasmOpBr);
  appendU32Leb(layout.controlDepth - label.depth, out);
}

// Whether [start, end) holds a jump to `target` that leaves the construct it is written in: the early exit of an arm
// of the `if`/`else` that ends at `target`. A jump that closes an `if`/`else` nested in an else arm (the end of the
// arm is `target` itself) is not one; the instruction before the jump's index is the target of that `if`'s
// `JumpIfZero`.
bool hasEscapingJump(const IrFunction &function, size_t start, size_t end, size_t target) {
  for (size_t p = start; p < end; ++p) {
    const IrInstruction &inst = function.instructions[p];
    if (inst.op != IrOpcode::Jump || inst.imm != target) {
      continue;
    }
    if (end < target) {
      return true;
    }
    bool closesNestedIf = false;
    for (size_t q = start; q < p && !closesNestedIf; ++q) {
      const IrInstruction &guard = function.instructions[q];
      closesNestedIf = guard.op == IrOpcode::JumpIfZero && guard.imm == p + 1;
      // A back edge that follows the jump and returns to or before the guard ends a loop the guard is in, so the `if`
      // would reach out of the loop: the jump leaves the loop instead.
      for (size_t t = p + 1; t < target && closesNestedIf; ++t) {
        const IrInstruction &edge = function.instructions[t];
        closesNestedIf = !(edge.op == IrOpcode::Jump && edge.imm <= q);
      }
    }
    if (!closesNestedIf) {
      return true;
    }
  }
  return false;
}

// An `if` that is the last thing of an arm ending at `end` (the arm's own closing `Jump` is the instruction at `end`)
// skips that `Jump` too: its `JumpIfZero` targets the instruction after it. The `if` ends where the arm does.
size_t clampSharedJoin(const IrFunction &function, size_t target, size_t end) {
  if (target == end + 1 && end < function.instructions.size() &&
      function.instructions[end].op == IrOpcode::Jump && function.instructions[end].imm == target) {
    return end;
  }
  return target;
}

// The end of the construct that starts at `index`: an `if`/`else` ends where its arms join, a loop after its tail jump,
// any other instruction after itself. Returns `index + 1` for a shape the main loop refuses.
size_t constructEnd(const IrFunction &function, size_t index, size_t end, const LoopRegion *loop) {
  if (loop != nullptr) {
    return loop->endIndex;
  }
  const IrInstruction &inst = function.instructions[index];
  if (inst.op != IrOpcode::JumpIfZero) {
    return index + 1;
  }
  size_t target = clampSharedJoin(function, static_cast<size_t>(inst.imm), end);
  size_t thenStart = index + 1;
  WasmShortCircuitCondition shortCircuit;
  if (target == index + 2 && findWasmShortCircuitCondition(function, index, end, shortCircuit)) {
    thenStart = shortCircuit.thenStart;
    target = clampSharedJoin(function, shortCircuit.elseStart, end);
  }
  if (target <= index || target > end) {
    return index + 1;
  }
  if (target > 0 && target - 1 >= thenStart) {
    const IrInstruction &tail = function.instructions[target - 1];
    if (tail.op == IrOpcode::Jump && tail.imm > target - 1 && tail.imm <= end) {
      return static_cast<size_t>(tail.imm);
    }
  }
  return target;
}

// The join points after the construct [index, constructEnd) that a jump inside the construct goes to, farthest first:
// the targets of `Jump`s that neither end an `if`/`else` arm (a `JumpIfZero` of the construct targets the instruction
// after it) nor go to the next instruction, and that land after the construct and before `end`. An early return out
// of an inlined body leaves this way: the jump goes to the cleanup that follows the whole body, so the construct and
// the code up to that point are written in a `block` the jump leaves.
std::vector<size_t> findEscapeJoins(const IrFunction &function,
                                    const WasmLocalLayout &localLayout,
                                    size_t index,
                                    size_t constructEnd,
                                    size_t end) {
  // Whether the `Jump` at `p` leaves toward a join past `after` that a block has to end at.
  const auto escapesPast = [&](size_t p, size_t after) {
    const IrInstruction &inst = function.instructions[p];
    if (inst.op != IrOpcode::Jump || inst.imm <= after || inst.imm >= end ||
        findJumpLabel(localLayout, static_cast<size_t>(inst.imm)) != nullptr) {
      return false;
    }
    // The jump that closes the then arm of the construct's own `if` is not an escape. A nested `if` whose then arm
    // ends in a jump past the construct is: that jump leaves the construct (a `break` out of a loop, past the code the
    // loop's exit runs), whatever the `if` before it is.
    const IrInstruction &own = function.instructions[index];
    return !(own.op == IrOpcode::JumpIfZero && own.imm == p + 1);
  };
  std::vector<size_t> joins;
  // The code between the construct and its farthest join sits in the blocks too, so its own jumps past that join need
  // blocks that enclose the construct as well.
  size_t covered = constructEnd;
  size_t scanFrom = index;
  size_t threshold = constructEnd;
  while (scanFrom < covered) {
    const size_t scanTo = covered;
    for (size_t p = scanFrom; p < scanTo; ++p) {
      if (escapesPast(p, threshold)) {
        joins.push_back(static_cast<size_t>(function.instructions[p].imm));
        covered = std::max(covered, joins.back());
      }
    }
    scanFrom = scanTo;
    threshold = covered;
  }
  std::sort(joins.begin(), joins.end(), std::greater<size_t>());
  joins.erase(std::unique(joins.begin(), joins.end()), joins.end());
  return joins;
}

// Where the main loop of `emitInstructionRange` stood before it took the instruction at `irIndex`: the output size
// and the number of values on the wasm stack there.
struct RangeBoundary {
  size_t irIndex = 0;
  size_t outSize = 0;
  size_t stackSize = 0;
};

// The latest boundary of `boundaries` at which `keep` values were on the stack and that no jump between it and `index`
// lands past `index`: the instructions from there to `index` (the operands of a condition, which may hold a
// short-circuit chain with jumps of its own) can move into a `block` that opens at the boundary, since their jumps do
// not leave them.
const RangeBoundary *findBlockStart(const IrFunction &function,
                                    const std::vector<RangeBoundary> &boundaries,
                                    size_t index,
                                    size_t keep) {
  for (size_t i = boundaries.size(); i > 0; --i) {
    const RangeBoundary &boundary = boundaries[i - 1];
    if (boundary.stackSize != keep) {
      continue;
    }
    for (size_t p = boundary.irIndex; p < index; ++p) {
      const IrInstruction &inst = function.instructions[p];
      if ((inst.op == IrOpcode::Jump || inst.op == IrOpcode::JumpIfZero) && inst.imm > index) {
        return nullptr;
      }
    }
    return &boundary;
  }
  return nullptr;
}

// The code from `boundary` (already in `out`: the operands of the construct at `index`) to the farthest join point of
// `joins` in nested `block`s, one per join, each ending at its join: a jump inside to a join is a `br`. The values the
// boundary had on the stack stay below the blocks, where the code inside cannot reach them.
bool emitJoinBlocks(const IrFunction &function,
                    size_t index,
                    const std::vector<size_t> &joins,
                    const RangeBoundary &boundary,
                    WasmLocalLayout &localLayout,
                    const std::vector<WasmFunctionType> &functionTypes,
                    const WasmRuntimeContext &runtime,
                    std::vector<uint8_t> &out,
                    std::string &error) {
  std::vector<uint8_t> &stack = localLayout.typeState.stack;
  const std::vector<uint8_t> below(stack.begin(),
                                   stack.begin() + static_cast<std::ptrdiff_t>(boundary.stackSize));
  stack.erase(stack.begin(), stack.begin() + static_cast<std::ptrdiff_t>(boundary.stackSize));
  const size_t labelBase = localLayout.jumpLabels.size();
  for (const size_t join : joins) {
    ++localLayout.controlDepth;
    localLayout.jumpLabels.push_back({join, localLayout.controlDepth});
  }
  // The innermost block ends at the nearest join; each outer block then continues to its own join.
  std::vector<uint8_t> body;
  size_t from = index;
  for (size_t i = joins.size(); i > 0; --i) {
    if (!emitInstructionRange(
            function, from, joins[i - 1], localLayout, functionTypes, runtime, body, error)) {
      return false;
    }
    if (!stack.empty()) {
      error = unsupportedControlFlow(function, index);
      return false;
    }
    body.push_back(WasmOpEnd);
    localLayout.jumpLabels.pop_back();
    --localLayout.controlDepth;
    from = joins[i - 1];
  }
  localLayout.jumpLabels.resize(labelBase);
  std::vector<uint8_t> opening;
  for (size_t i = 0; i < joins.size(); ++i) {
    opening.push_back(WasmOpBlock);
    opening.push_back(WasmBlockTypeVoid);
  }
  out.insert(
      out.begin() + static_cast<std::ptrdiff_t>(boundary.outSize), opening.begin(), opening.end());
  out.insert(out.end(), body.begin(), body.end());
  stack = below;
  return true;
}

// `JumpIfZero` at `conditionIndex` whose body [conditionIndex + 1, bodyEnd) ends in a jump out of the enclosing
// construct (a label of the layout): wasm `if` of the body, whose last jump is the `br`; the code from the jump-over
// target on follows it. The jump is part of the body, so an `if` that ends the body and jumps over it to the same
// target as this one has the range end as its join.
bool emitIfThenBranch(const IrFunction &function,
                      size_t bodyStart,
                      size_t bodyEnd,
                      WasmLocalLayout &localLayout,
                      const std::vector<WasmFunctionType> &functionTypes,
                      const WasmRuntimeContext &runtime,
                      std::vector<uint8_t> &out,
                      std::string &error) {
  if (!consumeWasmCondition(localLayout, out, error, function.name)) {
    return false;
  }
  std::vector<uint8_t> outerStack = enterWasmBlock(localLayout);
  ++localLayout.controlDepth;
  std::vector<uint8_t> body;
  if (!emitInstructionRange(
          function, bodyStart, bodyEnd, localLayout, functionTypes, runtime, body, error)) {
    return false;
  }
  if (!localLayout.typeState.stack.empty()) {
    error = unsupportedControlFlow(function, bodyStart);
    return false;
  }
  --localLayout.controlDepth;
  out.push_back(WasmOpIf);
  out.push_back(WasmBlockTypeVoid);
  out.insert(out.end(), body.begin(), body.end());
  out.push_back(WasmOpEnd);
  leaveWasmBlock(localLayout, std::move(outerStack));
  return true;
}

// One arm of an `if`/`else` that ends at IR index `exitTarget`. An arm with a jump to `exitTarget` inside it (an
// early exit) is wrapped in a `block` the jump leaves by `br`: the end of the block is the end of the arm, and the end
// of the arm is the end of the construct. Such an arm yields no value.
bool emitIfArm(const IrFunction &function,
               size_t start,
               size_t end,
               size_t exitTarget,
               WasmLocalLayout &localLayout,
               const std::vector<WasmFunctionType> &functionTypes,
               const WasmRuntimeContext &runtime,
               std::vector<uint8_t> &out,
               std::string &error,
               bool *outDiverges,
               bool forceWrap = false) {
  const bool wrap = exitTarget != NoExitTarget &&
                    (forceWrap || hasEscapingJump(function, start, end, exitTarget));
  if (!wrap) {
    const uint32_t outerPops = localLayout.outerPops;
    localLayout.outerPops = 0;
    bool diverges = false;
    if (!emitInstructionRange(
            function, start, end, localLayout, functionTypes, runtime, out, error, &diverges)) {
      return false;
    }
    // An arm that pops what lies below it and then falls out has no wasm form.
    if (localLayout.outerPops > 0 && !diverges) {
      error = unsupportedControlFlow(function, start);
      return false;
    }
    localLayout.outerPops = outerPops;
    if (outDiverges != nullptr) {
      *outDiverges = diverges;
    }
    return true;
  }
  ++localLayout.controlDepth;
  localLayout.jumpLabels.push_back({exitTarget, localLayout.controlDepth});
  std::vector<uint8_t> body;
  const uint32_t outerPops = localLayout.outerPops;
  if (!emitInstructionRange(
          function, start, end, localLayout, functionTypes, runtime, body, error, nullptr)) {
    return false;
  }
  localLayout.outerPops = outerPops;
  localLayout.jumpLabels.pop_back();
  --localLayout.controlDepth;
  if (!localLayout.typeState.stack.empty()) {
    error = unsupportedControlFlow(function, start);
    return false;
  }
  out.push_back(WasmOpBlock);
  out.push_back(WasmBlockTypeVoid);
  out.insert(out.end(), body.begin(), body.end());
  out.push_back(WasmOpEnd);
  if (outDiverges != nullptr) {
    *outDiverges = false;
  }
  return true;
}

// The join of an `if` whose then arm [thenStart, elseStart) ends in a loop's back edge: the farthest forward target of
// a jump in the arm that lies past the else arm's start, up to `end`; `NoExitTarget` when the arm has none.
size_t loopArmJoin(const IrFunction &function, size_t thenStart, size_t elseStart, size_t end) {
  size_t join = NoExitTarget;
  for (size_t p = thenStart; p < elseStart; ++p) {
    const IrInstruction &inst = function.instructions[p];
    if ((inst.op != IrOpcode::Jump && inst.op != IrOpcode::JumpIfZero) || inst.imm <= elseStart ||
        inst.imm > end) {
      continue;
    }
    if (join == NoExitTarget || inst.imm > join) {
      join = static_cast<size_t>(inst.imm);
    }
  }
  return join;
}

bool emitIfRegion(const IrFunction &function,
                  size_t conditionIndex,
                  size_t trueStart,
                  size_t trueEnd,
                  size_t falseStart,
                  size_t falseEnd,
                  size_t exitTarget,
                  WasmLocalLayout &localLayout,
                  const std::vector<WasmFunctionType> &functionTypes,
                  const WasmRuntimeContext &runtime,
                  std::vector<uint8_t> &out,
                  std::string &error,
                  bool *outDiverges,
                  bool wrapTrueArm = false) {
  (void)conditionIndex;
  if (!consumeWasmCondition(localLayout, out, error, function.name)) {
    return false;
  }
  // Both arms are emitted apart first: a value an arm leaves on the stack gives the `if` its result type, which the
  // block type in front of the arms must name.
  std::vector<uint8_t> outerStack = enterWasmBlock(localLayout);
  ++localLayout.controlDepth;
  std::vector<uint8_t> trueCode;
  bool trueDiverges = false;
  if (!emitIfArm(function,
                 trueStart,
                 trueEnd,
                 exitTarget,
                 localLayout,
                 functionTypes,
                 runtime,
                 trueCode,
                 error,
                 &trueDiverges,
                 wrapTrueArm)) {
    return false;
  }
  const std::vector<uint8_t> trueStack = localLayout.typeState.stack;
  const bool hasElse = falseStart < falseEnd;
  std::vector<uint8_t> falseCode;
  std::vector<uint8_t> falseStack;
  bool falseDiverges = false;
  if (hasElse) {
    localLayout.typeState.stack.clear();
    if (!emitIfArm(function,
                   falseStart,
                   falseEnd,
                   exitTarget,
                   localLayout,
                   functionTypes,
                   runtime,
                   falseCode,
                   error,
                   &falseDiverges)) {
      return false;
    }
    falseStack = localLayout.typeState.stack;
  }
  --localLayout.controlDepth;

  uint8_t resultType = WasmBlockTypeVoid;
  if (hasElse) {
    const std::vector<uint8_t> *yielded[2] = {trueDiverges ? nullptr : &trueStack,
                                              falseDiverges ? nullptr : &falseStack};
    uint8_t merged = WasmTypeUnknown;
    size_t yielding = 0;
    size_t valueCount = 0;
    for (const std::vector<uint8_t> *stack : yielded) {
      if (stack == nullptr) {
        continue;
      }
      if (yielding > 0 && stack->size() != valueCount) {
        error = unsupportedControlFlow(function, trueStart);
        return false;
      }
      valueCount = stack->size();
      ++yielding;
      if (valueCount == 1 && !mergeWasmTypes(merged, stack->back(), merged)) {
        error = "wasm emitter value type mismatch in function: " + function.name;
        return false;
      }
    }
    if (valueCount > 1) {
      error = unsupportedControlFlow(function, trueStart);
      return false;
    }
    if (valueCount == 1) {
      resultType = merged == WasmTypeUnknown ? WasmTypeI32 : merged;
      // Each arm that falls through converts its value to the merged type (an i32 arm of an i64 `if`).
      for (size_t arm = 0; arm < 2; ++arm) {
        if (yielded[arm] == nullptr) {
          continue;
        }
        localLayout.typeState.stack = *yielded[arm];
        if (!coerceWasmTopValue(
                localLayout, resultType, arm == 0 ? trueCode : falseCode, error, function.name)) {
          return false;
        }
      }
    }
  }

  out.push_back(WasmOpIf);
  out.push_back(resultType == WasmBlockTypeVoid ? resultType : wasmValueTypeByte(resultType));
  out.insert(out.end(), trueCode.begin(), trueCode.end());
  if (hasElse) {
    out.push_back(WasmOpElse);
    out.insert(out.end(), falseCode.begin(), falseCode.end());
  }
  out.push_back(WasmOpEnd);
  leaveWasmBlock(localLayout, std::move(outerStack));
  if (resultType != WasmBlockTypeVoid) {
    localLayout.typeState.stack.push_back(resultType);
  }
  if (outDiverges != nullptr) {
    *outDiverges = hasElse && trueDiverges && falseDiverges;
  }
  return true;
}

// A loop without a guard: `block { loop { body; br 0 } }`, where a jump to the end of the loop leaves by `br` of the
// `block` and a jump to its head (a `continue`) is a `br` of the `loop`.
bool emitUnguardedLoop(const IrFunction &function,
                       size_t head,
                       const LoopRegion &region,
                       WasmLocalLayout &localLayout,
                       const std::vector<WasmFunctionType> &functionTypes,
                       const WasmRuntimeContext &runtime,
                       std::vector<uint8_t> &out,
                       std::string &error) {
  if (region.leaves) {
    out.push_back(WasmOpBlock);
    out.push_back(WasmBlockTypeVoid);
  }
  out.push_back(WasmOpLoop);
  out.push_back(WasmBlockTypeVoid);
  std::vector<uint8_t> outerStack = enterWasmBlock(localLayout);
  const size_t labelBase = localLayout.jumpLabels.size();
  const size_t outerHead = localLayout.unguardedLoopHead;
  const uint32_t frames = region.leaves ? 2 : 1;
  if (region.leaves) {
    ++localLayout.controlDepth;
    localLayout.jumpLabels.push_back({region.endIndex, localLayout.controlDepth});
  }
  ++localLayout.controlDepth;
  localLayout.jumpLabels.push_back({head, localLayout.controlDepth});
  localLayout.unguardedLoopHead = head;
  const bool ok = emitInstructionRange(
      function, head, region.tailJumpIndex, localLayout, functionTypes, runtime, out, error);
  localLayout.unguardedLoopHead = outerHead;
  localLayout.jumpLabels.resize(labelBase);
  localLayout.controlDepth -= frames;
  if (!ok) {
    return false;
  }
  out.push_back(WasmOpBr);
  appendU32Leb(0, out);
  out.push_back(WasmOpEnd);
  if (region.leaves) {
    out.push_back(WasmOpEnd);
  }
  leaveWasmBlock(localLayout, std::move(outerStack));
  if (!region.leaves) {
    // Only a return leaves the loop: what follows it never runs.
    out.push_back(WasmOpUnreachable);
  }
  return true;
}

} // namespace

bool emitInstructionRange(const IrFunction &function,
                          size_t start,
                          size_t end,
                          WasmLocalLayout &localLayout,
                          const std::vector<WasmFunctionType> &functionTypes,
                          const WasmRuntimeContext &runtime,
                          std::vector<uint8_t> &out,
                          std::string &error,
                          bool *outDiverges) {
  size_t index = start;
  bool diverges = false;
  std::vector<RangeBoundary> boundaries;
  while (index < end) {
    diverges = false;
    boundaries.push_back({index, out.size(), localLayout.typeState.stack.size()});
    LoopRegion loopRegion;
    const bool isLoop =
        index != localLayout.unguardedLoopHead &&
        detectCanonicalLoopRegion(function, localLayout, index, end, loopRegion, error);
    const IrOpcode firstOp = function.instructions[index].op;
    if (isLoop || firstOp == IrOpcode::JumpIfZero || firstOp == IrOpcode::Jump) {
      const size_t operands = firstOp == IrOpcode::JumpIfZero ? 1 : 0;
      const size_t stackSize = localLayout.typeState.stack.size();
      const RangeBoundary *blockStart =
          stackSize >= operands ? findBlockStart(function, boundaries, index, stackSize - operands)
                                : nullptr;
      const std::vector<size_t> joins =
          blockStart == nullptr
              ? std::vector<size_t>()
              : findEscapeJoins(function,
                                localLayout,
                                index,
                                constructEnd(function, index, end, isLoop ? &loopRegion : nullptr),
                                end);
      if (!joins.empty()) {
        const RangeBoundary boundary = *blockStart;
        if (!emitJoinBlocks(function,
                            index,
                            joins,
                            boundary,
                            localLayout,
                            functionTypes,
                            runtime,
                            out,
                            error)) {
          return false;
        }
        boundaries.clear();
        index = joins.front();
        continue;
      }
    }
    if (isLoop && loopRegion.unguarded) {
      if (!emitUnguardedLoop(
              function, index, loopRegion, localLayout, functionTypes, runtime, out, error)) {
        return false;
      }
      index = loopRegion.endIndex;
      continue;
    }
    if (isLoop) {
      const uint32_t loopDepth = loopRegion.exitsToLabel ? 1 : 2;
      if (!loopRegion.exitsToLabel) {
        out.push_back(WasmOpBlock);
        out.push_back(WasmBlockTypeVoid);
      }
      out.push_back(WasmOpLoop);
      out.push_back(WasmBlockTypeVoid);
      std::vector<uint8_t> outerStack = enterWasmBlock(localLayout);
      localLayout.controlDepth += loopDepth;

      if (!emitInstructionRange(
              function,
              index,
              loopRegion.guardIndex,
              localLayout,
              functionTypes,
              runtime,
              out,
              error)) {
        return false;
      }
      if (!consumeWasmCondition(localLayout, out, error, function.name)) {
        return false;
      }
      out.push_back(WasmOpI32Eqz);
      out.push_back(WasmOpBrIf);
      if (loopRegion.exitsToLabel) {
        appendU32Leb(localLayout.controlDepth -
                         findJumpLabel(localLayout, loopRegion.exitTarget)->depth,
                     out);
      } else {
        appendU32Leb(1, out);
      }

      if (!emitInstructionRange(
              function,
              loopRegion.guardIndex + 1,
              loopRegion.tailJumpIndex,
              localLayout,
              functionTypes,
              runtime,
              out,
              error)) {
        return false;
      }
      out.push_back(WasmOpBr);
      appendU32Leb(0, out);
      out.push_back(WasmOpEnd);
      if (!loopRegion.exitsToLabel) {
        out.push_back(WasmOpEnd);
      }
      localLayout.controlDepth -= loopDepth;
      leaveWasmBlock(localLayout, std::move(outerStack));

      index = loopRegion.endIndex;
      continue;
    }

    const IrInstruction &inst = function.instructions[index];

    if (inst.op == IrOpcode::JumpIfZero) {
      size_t target = 0;
      if (!decodeJumpTarget(function, inst, target)) {
        error = "wasm emitter malformed jump target in function: " + function.name;
        return false;
      }
      target = clampSharedJoin(function, target, end);
      if (target <= index || target > end) {
        error = unsupportedControlFlow(function, index);
        return false;
      }

      // `first || (a && b)`: the chain becomes one condition value, and the then-part starts where the chain ends.
      size_t thenStart = index + 1;
      WasmShortCircuitCondition shortCircuit;
      if (target == index + 2 &&
          findWasmShortCircuitCondition(function, index, end, shortCircuit)) {
        if (!emitWasmShortCircuitCondition(
                function, shortCircuit, localLayout, functionTypes, runtime, out, error)) {
          return false;
        }
        thenStart = shortCircuit.thenStart;
        target = clampSharedJoin(function, shortCircuit.elseStart, end);
      }

      if (target > 0 && target - 1 >= thenStart) {
        const IrInstruction &tail = function.instructions[target - 1];
        // A back edge to a head inside the then part ends a loop the part holds, not the part itself.
        const bool endsInnerLoop = tail.imm >= thenStart && tail.imm <= target - 1;
        if (tail.op == IrOpcode::Jump && !endsInnerLoop) {
          const size_t jumpTarget = static_cast<size_t>(tail.imm);
          if (jumpTarget <= target - 1) {
            // The then arm ends in a loop's back edge: it never falls through, and its exits go to the join past the
            // else arm that follows it.
            const size_t join = loopArmJoin(function, thenStart, target, end);
            if (join == NoExitTarget) {
              error = unsupportedControlFlow(function, index);
              return false;
            }
            if (!emitIfRegion(function,
                              index,
                              thenStart,
                              target,
                              target,
                              join,
                              join,
                              localLayout,
                              functionTypes,
                              runtime,
                              out,
                              error,
                              nullptr,
                              true)) {
              return false;
            }
            diverges = false;
            index = join;
            continue;
          }
          if (jumpTarget > end) {
            // The body ends in a jump out of the enclosing `if`/`else` (an early exit of one of its arms).
            const WasmJumpLabel *label = findJumpLabel(localLayout, jumpTarget);
            if (label == nullptr) {
              error = unsupportedControlFlow(function, index);
              return false;
            }
            if (!emitIfThenBranch(
                    function, thenStart, target, localLayout, functionTypes, runtime, out, error)) {
              return false;
            }
            diverges = false;
            index = target;
            continue;
          }

          // wasm's `if` executes its then-slot when the popped condition is
          // non-zero - exactly IrOpcode::JumpIfZero's own fall-through
          // condition (see decodeJumpTarget's caller: JumpIfZero jumps to
          // `target` when the value is zero, falls through to index+1
          // otherwise), so the already-computed condition on the wasm
          // stack is used as-is. An earlier version of this function
          // pushed `i32.eqz` here, inverting the condition without
          // swapping which IR range fills the then/else slots below -
          // that put the fall-through-when-true content in the slot wasm
          // only runs when the condition is *false*, executing the wrong
          // branch (or producing an unbalanced stack that fails wasm
          // validation) for essentially any if/else or early-return-from-
          // if pattern. See TODO-4748.
          bool ifDiverges = false;
          if (!emitIfRegion(function,
                            index,
                            thenStart,
                            target - 1,
                            target,
                            jumpTarget,
                            jumpTarget,
                            localLayout,
                            functionTypes,
                            runtime,
                            out,
                            error,
                            &ifDiverges)) {
            return false;
          }
          if (ifDiverges) {
            // Both arms end in an explicit Return* - wasm's own validator
            // does not infer that code is unreachable here just because
            // neither arm falls through normally (the void if/else's own
            // `end` still resumes the *outer* frame in normal, reachable
            // state, which then needs whatever fallthru type that outer
            // frame expects - e.g. the enclosing function's declared
            // return type, if this if/else is the function's last
            // construct). An explicit `unreachable` here tells the
            // validator so, matching this range's actual dynamic
            // behavior. See TODO-4748.
            out.push_back(WasmOpUnreachable);
          }
          diverges = ifDiverges;
          index = jumpTarget;
          continue;
        }
      }

      // Same reasoning as above - no else branch here (falseStart==falseEnd
      // below), but the condition still must not be inverted. An `if`
      // without an `else` never diverges: the implicit empty else always
      // reaches the end normally, so no `unreachable` hint is needed or
      // correct here.
      if (!emitIfRegion(function,
                        index,
                        thenStart,
                        target,
                        target,
                        target,
                        NoExitTarget,
                        localLayout,
                        functionTypes,
                        runtime,
                        out,
                        error,
                        nullptr)) {
        return false;
      }
      diverges = false;
      index = target;
      continue;
    }

    if (inst.op == IrOpcode::Jump) {
      size_t target = 0;
      if (!decodeJumpTarget(function, inst, target)) {
        error = "wasm emitter malformed jump target in function: " + function.name;
        return false;
      }
      if (target == index + 1) {
        // A jump to the next instruction (the end of an inlined body that returns a value) does nothing.
        ++index;
        continue;
      }
      if (const WasmJumpLabel *label = findJumpLabel(localLayout, target)) {
        appendBranchToLabel(localLayout, *label, out);
        diverges = true;
        ++index;
        continue;
      }
      error = unsupportedControlFlow(function, index);
      return false;
    }

    if (!emitTypedInstruction(
            inst, localLayout, functionTypes, runtime, out, error, function.name)) {
      return false;
    }
    diverges = inst.op == IrOpcode::ReturnVoid || inst.op == IrOpcode::ReturnI32 ||
               inst.op == IrOpcode::ReturnI64 || inst.op == IrOpcode::ReturnF32 ||
               inst.op == IrOpcode::ReturnF64 || inst.op == IrOpcode::Trap;
    ++index;
  }

  if (outDiverges != nullptr) {
    *outDiverges = diverges;
  }
  return true;
}

} // namespace primec
