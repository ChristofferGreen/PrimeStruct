#include "SsaFunctionConverter.h"

#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/ssa/SsaBuilder.h"
#include "primec/ir/ssa/SsaOpSignature.h"

#include <bit>

namespace primec {
namespace {

// The reverse post-order of the reachable blocks of `cfg`, the entry first.
std::vector<size_t> reversePostOrder(const IrCfg &cfg) {
  std::vector<size_t> post;
  std::vector<bool> visited(cfg.blocks.size(), false);
  struct Frame {
    size_t block;
    size_t next;
  };
  std::vector<Frame> stack;
  visited[0] = true;
  stack.push_back({0, 0});
  while (!stack.empty()) {
    Frame &frame = stack.back();
    const std::vector<size_t> &successors = cfg.blocks[frame.block].successors;
    if (frame.next < successors.size()) {
      const size_t successor = successors[frame.next++];
      if (!visited[successor]) {
        visited[successor] = true;
        stack.push_back({successor, 0});
      }
      continue;
    }
    post.push_back(frame.block);
    stack.pop_back();
  }
  return std::vector<size_t>(post.rbegin(), post.rend());
}

// `Push c; JumpIfZero L` where nothing else jumps to the test has a known outcome: this path takes `L` or falls through,
// and the other arm is never entered. The operand stack of the dead arm may be deeper or shallower than the live one's at
// a join, which no block of the SSA form could take as parameters, so the pair is rewritten before the blocks are
// formed: the push becomes a jump to the next instruction (it pushes nothing now) and the test a jump to its outcome.
// Instruction indices stay the same, so jump targets and debug ids need no translation.
IrFunction withConstantBranchesFolded(const IrFunction &function) {
  IrFunction folded = function;
  const size_t count = folded.instructions.size();
  std::vector<bool> isTarget(count + 1, false);
  for (const IrInstruction &instruction : folded.instructions) {
    if ((instruction.op == IrOpcode::Jump || instruction.op == IrOpcode::JumpIfZero) &&
        instruction.imm <= count) {
      isTarget[static_cast<size_t>(instruction.imm)] = true;
    }
  }
  for (size_t index = 0; index + 1 < count; ++index) {
    IrInstruction &push = folded.instructions[index];
    IrInstruction &test = folded.instructions[index + 1];
    if (test.op != IrOpcode::JumpIfZero || isTarget[index + 1] || push.isStringLiteral ||
        irOpcodeCategory(push.op) != IrOpCategory::ConstInt) {
      continue;
    }
    const bool zero =
        push.op == IrOpcode::PushI32 ? static_cast<int32_t>(push.imm) == 0 : push.imm == 0;
    push.op = IrOpcode::Jump;
    push.imm = index + 1;
    test.op = IrOpcode::Jump;
    test.imm = zero ? test.imm : index + 2;
  }
  return folded;
}

SsaType returnTypeOfOpcode(IrOpcode op) {
  switch (op) {
  case IrOpcode::ReturnI32:
    return SsaType::I32;
  case IrOpcode::ReturnI64:
    return SsaType::I64;
  case IrOpcode::ReturnF32:
    return SsaType::F32;
  case IrOpcode::ReturnF64:
    return SsaType::F64;
  default:
    return SsaType::Void;
  }
}

// The type a value is cast to when an operand accepts the set `mask` and the value is outside it: the type itself for a
// single one, i64 for a set of integers.
SsaType castTargetFor(SsaTypeMask mask) {
  if (std::popcount(static_cast<unsigned>(mask)) == 1) {
    for (uint8_t type = 1; type < SsaTypeCount; ++type) {
      if (mask == ssaMaskOf(static_cast<SsaType>(type))) {
        return static_cast<SsaType>(type);
      }
    }
  }
  return SsaType::I64;
}

class BodyConverter {
public:
  BodyConverter(const SsaFunctionConversion &conversion, const IrFunction &psir, const IrCfg &cfg)
      : conversion_(conversion), psir_(psir), cfg_(cfg),
        func_(conversion.ssa.functions[conversion.functionIndex]) {
  }

  bool run(std::string &error);

private:
  struct PendingEdge {
    SsaBlockId from;
    bool onFalse;
  };

  SsaType typeOf(SsaValueId id) const {
    return func_.values[id].type;
  }
  std::vector<SsaType> stackTypes() const;

  bool convertBlock(size_t cfgBlock, std::string &error);
  bool convertInstruction(size_t index, size_t cfgBlock, bool &terminated, std::string &error);
  bool convertOperation(const IrInstruction &instruction, std::string &error);

  SsaValueId castTo(SsaBlockId block, SsaValueId value, SsaType type);
  SsaValueId coerce(SsaValueId value, SsaTypeMask mask);
  bool popOperands(size_t count, std::vector<SsaValueId> &out, std::string &error);

  SsaBranchTarget edgeToBlock(size_t targetCfg, bool onFalse);
  SsaBranchTarget edgeToEnd();
  SsaBranchTarget edgeToInstruction(uint64_t target, bool onFalse);
  SsaBranchTarget fallthroughEdge(size_t cfgBlock, bool onFalse);
  void finishEdges();

  const SsaFunctionConversion &conversion_;
  const IrFunction &psir_;
  const IrCfg &cfg_;
  SsaFunction &func_;

  bool needsEntryBlock_ = false;
  std::vector<SsaBlockId> ssaBlockOf_;
  std::vector<bool> hasIncoming_;
  std::vector<std::vector<SsaType>> incoming_;
  std::vector<PendingEdge> pending_;

  SsaBlockId current_ = 0;
  std::vector<SsaValueId> stack_;
  std::map<std::pair<SsaValueId, SsaType>, SsaValueId> castCache_;
};

std::vector<SsaType> BodyConverter::stackTypes() const {
  std::vector<SsaType> types;
  types.reserve(stack_.size());
  for (const SsaValueId id : stack_) {
    types.push_back(typeOf(id));
  }
  return types;
}

SsaValueId BodyConverter::castTo(SsaBlockId block, SsaValueId value, SsaType type) {
  const auto key = std::make_pair(value, type);
  const auto found = castCache_.find(key);
  if (found != castCache_.end()) {
    return found->second;
  }
  const SsaValueId result = ssaAppendCast(func_, block, value, type);
  ++conversion_.castCount;
  castCache_.emplace(key, result);
  return result;
}

SsaValueId BodyConverter::coerce(SsaValueId value, SsaTypeMask mask) {
  if (ssaMaskHas(mask, typeOf(value))) {
    return value;
  }
  return castTo(current_, value, castTargetFor(mask));
}

bool BodyConverter::popOperands(size_t count, std::vector<SsaValueId> &out, std::string &error) {
  if (stack_.size() < count) {
    error = "operand stack underflow while converting " + func_.name;
    return false;
  }
  out.assign(stack_.end() - static_cast<std::ptrdiff_t>(count), stack_.end());
  stack_.resize(stack_.size() - count);
  return true;
}

SsaBranchTarget BodyConverter::edgeToBlock(size_t targetCfg, bool onFalse) {
  SsaBranchTarget target;
  target.block = ssaBlockOf_[targetCfg];
  target.args = stack_;
  if (!hasIncoming_[targetCfg]) {
    hasIncoming_[targetCfg] = true;
    incoming_[targetCfg] = stackTypes();
  }
  pending_.push_back({current_, onFalse});
  return target;
}

SsaBranchTarget BodyConverter::edgeToEnd() {
  // A jump to the end of the function, or code that runs off it: a block of its own that only ends the function.
  SsaBranchTarget target;
  target.block = ssaAddBlock(func_, stackTypes());
  ssaSetEnd(func_, target.block);
  target.args = stack_;
  return target;
}

SsaBranchTarget BodyConverter::edgeToInstruction(uint64_t targetIndex, bool onFalse) {
  if (targetIndex >= psir_.instructions.size()) {
    return edgeToEnd();
  }
  return edgeToBlock(irCfgBlockIndexForInstruction(cfg_, static_cast<size_t>(targetIndex)),
                     onFalse);
}

SsaBranchTarget BodyConverter::fallthroughEdge(size_t cfgBlock, bool onFalse) {
  if (cfgBlock + 1 >= cfg_.blocks.size()) {
    return edgeToEnd();
  }
  return edgeToBlock(cfgBlock + 1, onFalse);
}

bool BodyConverter::convertOperation(const IrInstruction &instruction, std::string &error) {
  SsaOpSignature signature;
  switch (ssaOpSignature(conversion_.ssa, instruction.op, instruction.imm, signature)) {
  case SsaSignatureStatus::Ok:
    break;
  case SsaSignatureStatus::NoInstructionForm:
    error =
        std::string("opcode ") + irOpcodeInfo(instruction.op)->name + " has no instruction form";
    return false;
  case SsaSignatureStatus::BadImmediate: {
    const char *what = "an immediate";
    if (instruction.op == IrOpcode::Call || instruction.op == IrOpcode::CallVoid ||
        instruction.op == IrOpcode::TaskSpawn) {
      what = "a call target";
    } else if (instruction.op == IrOpcode::CallHost) {
      what = "a host import";
    } else if (instruction.op == IrOpcode::CallForeign) {
      what = "a foreign import";
    } else if (instruction.op == IrOpcode::FunctionAddress) {
      what = "a function address";
    }
    error = std::string("opcode ") + irOpcodeInfo(instruction.op)->name + " in " + func_.name +
            " has " + what + " the module does not define";
  }
    return false;
  }
  std::vector<SsaValueId> operands;
  if (!popOperands(signature.operands.size(), operands, error)) {
    return false;
  }
  const size_t function = conversion_.functionIndex;
  if (instruction.op == IrOpcode::StoreLocal) {
    conversion_.observed.observeSlot(function, instruction.imm, typeOf(operands[0]));
  } else if (instruction.op == IrOpcode::Call || instruction.op == IrOpcode::CallVoid ||
             instruction.op == IrOpcode::TaskSpawn) {
    for (size_t index = 0; index < operands.size(); ++index) {
      conversion_.observed.observeParam(
          static_cast<size_t>(instruction.imm), index, typeOf(operands[index]));
    }
  }
  for (size_t index = 0; index < operands.size(); ++index) {
    operands[index] = coerce(operands[index], signature.operands[index]);
  }

  SsaType resultType = SsaType::Void;
  switch (signature.resultKind) {
  case SsaResultKind::None:
    break;
  case SsaResultKind::Fixed:
    resultType = signature.result;
    break;
  case SsaResultKind::SameAsOperand:
    resultType = typeOf(operands[signature.resultOperand]);
    break;
  case SsaResultKind::Free:
    resultType = instruction.op == IrOpcode::LoadLocal
                     ? conversion_.table.slotType(function, instruction.imm)
                     : SsaType::I64;
    break;
  }
  const SsaValueId result = ssaAppend(func_,
                                      current_,
                                      instruction.op,
                                      instruction.imm,
                                      std::move(operands),
                                      resultType,
                                      instruction.debugId);
  func_.blocks[current_].instructions.back().isStringLiteral = instruction.isStringLiteral;
  if (result != SsaNoValue) {
    stack_.push_back(result);
  }
  return true;
}

bool BodyConverter::convertInstruction(size_t index,
                                       size_t cfgBlock,
                                       bool &terminated,
                                       std::string &error) {
  const IrInstruction &instruction = psir_.instructions[index];
  std::vector<SsaValueId> operands;
  switch (instruction.op) {
  case IrOpcode::Dup:
    if (stack_.empty()) {
      error = "Dup on an empty operand stack in " + func_.name;
      return false;
    }
    stack_.push_back(stack_.back());
    return true;
  case IrOpcode::Pop:
    return popOperands(1, operands, error);
  case IrOpcode::Jump: {
    ssaSetBr(func_, current_, edgeToInstruction(instruction.imm, false));
    func_.blocks[current_].terminator.debugId = instruction.debugId;
    terminated = true;
    return true;
  }
  case IrOpcode::JumpIfZero: {
    if (!popOperands(1, operands, error)) {
      return false;
    }
    const SsaValueId condition = coerce(operands[0], SsaMaskIntLike);
    // A non-zero condition falls through; zero jumps.
    SsaBranchTarget onTrue = fallthroughEdge(cfgBlock, false);
    SsaBranchTarget onFalse = edgeToInstruction(instruction.imm, true);
    ssaSetCondBr(func_, current_, condition, std::move(onTrue), std::move(onFalse));
    func_.blocks[current_].terminator.debugId = instruction.debugId;
    terminated = true;
    return true;
  }
  case IrOpcode::ReturnVoid:
    ssaSetRetVoid(func_, current_);
    func_.blocks[current_].terminator.debugId = instruction.debugId;
    terminated = true;
    return true;
  case IrOpcode::ReturnI32:
  case IrOpcode::ReturnI64:
  case IrOpcode::ReturnF32:
  case IrOpcode::ReturnF64: {
    if (!popOperands(1, operands, error)) {
      return false;
    }
    SsaType type = returnTypeOfOpcode(instruction.op);
    if (type == SsaType::I32 && func_.returnType == SsaType::I64) {
      type = SsaType::I64;
    }
    ssaSetRet(func_, current_, coerce(operands[0], ssaMaskOf(type)));
    func_.blocks[current_].terminator.debugId = instruction.debugId;
    terminated = true;
    return true;
  }
  case IrOpcode::Trap:
    ssaSetTrap(func_, current_, instruction.imm);
    func_.blocks[current_].terminator.debugId = instruction.debugId;
    terminated = true;
    return true;
  default:
    return convertOperation(instruction, error);
  }
}

bool BodyConverter::convertBlock(size_t cfgBlock, std::string &error) {
  current_ = ssaBlockOf_[cfgBlock];
  stack_.clear();
  castCache_.clear();
  if (cfgBlock == 0 && !needsEntryBlock_) {
    stack_ = func_.blocks[current_].params;
  } else {
    if (!hasIncoming_[cfgBlock]) {
      error = "block reached before any predecessor in " + func_.name;
      return false;
    }
    for (const SsaType type : incoming_[cfgBlock]) {
      stack_.push_back(ssaAddBlockParam(func_, current_, type));
    }
  }
  const IrCfgBlock &block = cfg_.blocks[cfgBlock];
  bool terminated = false;
  for (size_t index = block.start; index < block.end && !terminated; ++index) {
    if (!convertInstruction(index, cfgBlock, terminated, error)) {
      return false;
    }
  }
  if (!terminated) {
    // The block ends where another begins: control continues into the next block, or off the end of the function.
    if (cfgBlock + 1 < cfg_.blocks.size()) {
      ssaSetBr(func_, current_, edgeToBlock(cfgBlock + 1, false));
    } else {
      ssaSetEnd(func_, current_);
    }
  }
  return true;
}

void BodyConverter::finishEdges() {
  // An edge passes the stack as it was; where the target's parameter has another type than the value, the value is read
  // through a Cast placed at the end of the branching block. The edges of one block are recorded one after the other,
  // so the casts of a block are shared and the cache restarts with the next block.
  castCache_.clear();
  SsaBlockId cacheBlock = SsaNoBlock;
  for (const PendingEdge &edge : pending_) {
    if (edge.from != cacheBlock) {
      castCache_.clear();
      cacheBlock = edge.from;
    }
    SsaTerminator &terminator = func_.blocks[edge.from].terminator;
    SsaBranchTarget &branch = edge.onFalse ? terminator.onFalse : terminator.onTrue;
    const SsaBlock &target = func_.blocks[branch.block];
    for (size_t index = 0; index < target.params.size() && index < branch.args.size(); ++index) {
      const SsaType want = typeOf(target.params[index]);
      if (typeOf(branch.args[index]) != want) {
        // Appending a cast grows the value table and the block's instruction list, not the block list.
        branch.args[index] = castTo(edge.from, branch.args[index], want);
      }
    }
  }
}

bool BodyConverter::run(std::string &error) {
  func_.blocks.clear();
  if (cfg_.blocks.empty()) {
    const SsaBlockId only = ssaAddBlock(func_, func_.parameterTypes);
    ssaSetEnd(func_, only);
    return true;
  }
  needsEntryBlock_ = !cfg_.blocks[0].predecessors.empty();
  ssaBlockOf_.assign(cfg_.blocks.size(), SsaNoBlock);
  hasIncoming_.assign(cfg_.blocks.size(), false);
  incoming_.assign(cfg_.blocks.size(), {});

  SsaBlockId syntheticEntry = SsaNoBlock;
  if (needsEntryBlock_) {
    syntheticEntry = ssaAddBlock(func_, func_.parameterTypes);
  }
  for (size_t index = 0; index < cfg_.blocks.size(); ++index) {
    if (!cfg_.blocks[index].reachable) {
      func_.droppedUnreachableCode = true;
      continue;
    }
    const bool isEntry = index == 0 && !needsEntryBlock_;
    ssaBlockOf_[index] =
        ssaAddBlock(func_, isEntry ? func_.parameterTypes : std::vector<SsaType>{});
  }
  if (needsEntryBlock_) {
    // A loop back to the first instruction: the entry block receives the parameters and hands them on.
    current_ = syntheticEntry;
    stack_ = func_.blocks[syntheticEntry].params;
    ssaSetBr(func_, syntheticEntry, edgeToBlock(0, false));
  }
  for (const size_t block : reversePostOrder(cfg_)) {
    if (!convertBlock(block, error)) {
      return false;
    }
  }
  finishEdges();
  return true;
}

} // namespace

bool convertPsirFunctionBody(const SsaFunctionConversion &conversion, std::string &error) {
  const IrFunction &original = conversion.module.functions[conversion.functionIndex];
  const IrFunction psir =
      conversion.foldConstantBranches ? withConstantBranchesFolded(original) : original;
  IrCfg cfg;
  IrCfgError cfgError;
  if (!buildIrCfg(psir, conversion.module, cfg, cfgError)) {
    const char *reason = "inconsistent or underflowing operand stack";
    switch (cfgError.kind) {
    case IrCfgErrorKind::InvalidJumpTarget:
      reason = "jump target out of range";
      break;
    case IrCfgErrorKind::UnsupportedOpcode:
      reason = "unsupported opcode";
      break;
    case IrCfgErrorKind::StackUnderflow:
      reason = "inconsistent or underflowing operand stack (underflow)";
      break;
    case IrCfgErrorKind::InvalidDup:
      reason = "inconsistent or underflowing operand stack (Dup on an empty stack)";
      break;
    default:
      break;
    }
    error = "function " + psir.name + ": the control-flow graph is not well formed (instruction " +
            std::to_string(cfgError.instructionIndex) + "): " + reason;
    return false;
  }
  BodyConverter converter(conversion, psir, cfg);
  return converter.run(error);
}

} // namespace primec
