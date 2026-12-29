#include "IrToOptCppSsaFunction.h"

#include "IrToOptCppNames.h"
#include "IrToOptCppSimd.h"

#include <algorithm>

namespace primec::optcpp {

namespace {

// The blocks reachable from the entry in reverse post-order, so a value is defined before the blocks that read it
// (every definition dominates its uses). The true edge of a branch is visited last, so it follows its block.
std::vector<SsaBlockId> blocksInOrder(const SsaFunction &function) {
  std::vector<SsaBlockId> post;
  if (function.blocks.empty()) {
    return post;
  }
  struct Frame {
    SsaBlockId block = 0;
    std::vector<SsaBlockId> successors;
    size_t next = 0;
  };
  std::vector<bool> seen(function.blocks.size(), false);
  std::vector<Frame> stack;
  const auto visit = [&](SsaBlockId block) {
    seen[block] = true;
    Frame frame;
    frame.block = block;
    frame.successors = ssaSuccessors(function.blocks[block]);
    std::reverse(frame.successors.begin(), frame.successors.end());
    stack.push_back(std::move(frame));
  };
  visit(0);
  while (!stack.empty()) {
    Frame &frame = stack.back();
    if (frame.next < frame.successors.size()) {
      const SsaBlockId successor = frame.successors[frame.next++];
      if (successor < function.blocks.size() && !seen[successor]) {
        visit(successor);
      }
      continue;
    }
    post.push_back(frame.block);
    stack.pop_back();
  }
  std::reverse(post.begin(), post.end());
  return post;
}

} // namespace

SsaFunctionEmitter::SsaFunctionEmitter(
    const SsaModule &module,
    size_t index,
    bool usesTasks,
    std::ostringstream &out,
    const std::unordered_map<uint32_t, const IrInstructionSourceMapEntry *> *sourceMap)
    : module_(module), function_(module.functions[index]), index_(index), usesTasks_(usesTasks),
      out_(out), sourceMap_(sourceMap) {
}

std::string SsaFunctionEmitter::frameArgs() const {
  // This frame's first local and local count for ps_resolve: an unaddressable frame matches no address itself.
  return addressable_ ? "frame, psBase, " + std::to_string(localCount_) : "frame, 0, 0";
}

std::string SsaFunctionEmitter::local(uint64_t index) const {
  return frameMode_ ? "frame[" + std::to_string(index) + "]" : "l" + std::to_string(index);
}

std::string SsaFunctionEmitter::stringRef(const std::string &index) const {
  return "ps_string(ps_strings, PsStringCount, " + index + ")";
}

std::string SsaFunctionEmitter::label(SsaBlockId block) {
  labels_.insert(block);
  return "L" + std::to_string(block);
}

// Locals are scalars unless the function can address its frame (AddressOfLocal) or reads through an address
// (LoadIndirect/StoreIndirect, which resolve against this frame first).
void SsaFunctionEmitter::scanLocals() {
  localCount_ = 0;
  frameMode_ = false;
  addressable_ = false;
  for (const SsaBlock &block : function_.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      if (instruction.kind != SsaInstructionKind::Op) {
        continue;
      }
      switch (instruction.op) {
      case IrOpcode::LoadLocal:
      case IrOpcode::StoreLocal:
        localCount_ = std::max<uint32_t>(localCount_, static_cast<uint32_t>(instruction.imm) + 1);
        break;
      case IrOpcode::AddressOfLocal:
      case IrOpcode::AddressOfLocalBytes:
        localCount_ = std::max<uint32_t>(localCount_, static_cast<uint32_t>(instruction.imm) + 1);
        frameMode_ = true;
        addressable_ = true;
        break;
      case IrOpcode::LoadIndirect:
      case IrOpcode::StoreIndirect:
      case IrOpcode::LoadWidth:
      case IrOpcode::StoreWidth:
      case IrOpcode::LoadU8:
      case IrOpcode::StoreU8:
      case IrOpcode::AtomicLoad:
      case IrOpcode::AtomicStore:
      case IrOpcode::AtomicAdd:
      case IrOpcode::AtomicExchange:
      case IrOpcode::AtomicCompareExchange:
      case IrOpcode::MutexLock:
      case IrOpcode::MutexUnlock:
      case IrOpcode::ConditionWait:
      case IrOpcode::ConditionNotify:
        frameMode_ = true;
        break;
      default:
        break;
      }
    }
  }
}

void SsaFunctionEmitter::countUses() {
  useCount_.assign(function_.values.size(), 0);
  useBlock_.assign(function_.values.size(), SsaNoBlock);
  const auto use = [&](SsaValueId value, SsaBlockId block) {
    if (value >= useCount_.size()) {
      return;
    }
    ++useCount_[value];
    useBlock_[value] = block;
  };
  for (size_t blockIndex = 0; blockIndex < function_.blocks.size(); ++blockIndex) {
    const SsaBlock &block = function_.blocks[blockIndex];
    const SsaBlockId id = static_cast<SsaBlockId>(blockIndex);
    for (const SsaInstruction &instruction : block.instructions) {
      for (const SsaValueId operand : instruction.operands) {
        use(operand, id);
      }
    }
    const SsaTerminator &terminator = block.terminator;
    if (terminator.value != SsaNoValue) {
      use(terminator.value, id);
    }
    for (const SsaValueId argument : terminator.onTrue.args) {
      use(argument, id);
    }
    for (const SsaValueId argument : terminator.onFalse.args) {
      use(argument, id);
    }
  }
}

// Epilogue shared by every return: pop the frame, then yield the value.
void SsaFunctionEmitter::emitReturn(const std::string &value) {
  if (addressable_) {
    line("--rt.frameCount;");
  }
  if (localCount_ > 0) {
    line("rt.localsTop = psBase;");
  }
  line("--rt.depth;");
  line("return " + value + ";");
}

void SsaFunctionEmitter::emitReturnValue(SsaValueId value) {
  const EmittedValue::Kind kind = values_[value].kind;
  const std::string text = takeOne(value);
  std::string result = text;
  switch (function_.returnType) {
  case SsaType::I32:
    result = "static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(" + text + ")))";
    break;
  case SsaType::F32:
    result = "static_cast<uint64_t>(static_cast<uint32_t>(" + text + "))";
    break;
  default:
    break;
  }
  if (kind == EmittedValue::Kind::Pending) {
    // The value is read before the frame goes.
    line("{");
    line("  const uint64_t psResult = " + result + ";");
    const std::string saved = indent_;
    indent_ += "  ";
    emitReturn("psResult");
    indent_ = saved;
    line("}");
    return;
  }
  emitReturn(result);
}

void SsaFunctionEmitter::emitEdgeArguments(const SsaBranchTarget &target) {
  if (target.block >= function_.blocks.size()) {
    return;
  }
  const std::vector<SsaValueId> &parameters = function_.blocks[target.block].params;
  struct Move {
    SsaValueId parameter = SsaNoValue;
    std::string text;
    std::vector<SsaValueId> refs;
  };
  std::vector<Move> moves;
  for (size_t at = 0; at < target.args.size() && at < parameters.size(); ++at) {
    Move move;
    move.parameter = parameters[at];
    move.refs = values_[target.args[at]].refs;
    move.text = takeOne(target.args[at]);
    declared_.insert(move.parameter);
    if (move.text == variable(move.parameter)) {
      continue;
    }
    moves.push_back(std::move(move));
  }
  // Assigned one after the other, a later argument that reads a parameter an earlier move wrote would see the new value.
  bool overlaps = false;
  for (size_t later = 0; later < moves.size() && !overlaps; ++later) {
    for (size_t earlier = 0; earlier < later && !overlaps; ++earlier) {
      overlaps = std::binary_search(
          moves[later].refs.begin(), moves[later].refs.end(), moves[earlier].parameter);
    }
  }
  if (!overlaps) {
    for (const Move &move : moves) {
      line(variable(move.parameter) + " = " + move.text + ";");
    }
    return;
  }
  line("{");
  for (size_t at = 0; at < moves.size(); ++at) {
    const char *type =
        isOptCppSimdType(function_.values[moves[at].parameter].type) ? "PsSimd128" : "uint64_t";
    line(std::string("  const ") + type + " t" + std::to_string(at) + " = " + moves[at].text + ";");
  }
  for (size_t at = 0; at < moves.size(); ++at) {
    line("  " + variable(moves[at].parameter) + " = t" + std::to_string(at) + ";");
  }
  line("}");
}

void SsaFunctionEmitter::emitBranch(const SsaBranchTarget &target, bool forceGoto) {
  emitEdgeArguments(target);
  const bool fallsThrough = !forceGoto && nextBlock_ == target.block;
  if (!fallsThrough) {
    line("goto " + label(target.block) + ";");
  }
}

bool SsaFunctionEmitter::emitTerminator(const SsaBlock &block, std::string &error) {
  const SsaTerminator &terminator = block.terminator;
  switch (terminator.kind) {
  case SsaTerminatorKind::Br:
    settle(terminator.onTrue.args, true, false);
    emitBranch(terminator.onTrue, false);
    return true;
  case SsaTerminatorKind::CondBr: {
    uint64_t constant = 0;
    if (isLiteral(terminator.value, constant)) {
      const SsaBranchTarget &chosen = constant != 0 ? terminator.onTrue : terminator.onFalse;
      // What only the other edge reads is still evaluated, as the PSIR did before the branch.
      settle(chosen.args, true, false);
      emitBranch(chosen, false);
      return true;
    }
    std::vector<SsaValueId> operands = {terminator.value};
    operands.insert(operands.end(), terminator.onTrue.args.begin(), terminator.onTrue.args.end());
    operands.insert(operands.end(), terminator.onFalse.args.begin(), terminator.onFalse.args.end());
    settle(operands, true, false);
    const std::string condition = takeOne(terminator.value);
    const std::string saved = indent_;
    if (terminator.onTrue.block == nextBlock_ && terminator.onFalse.block != nextBlock_) {
      line("if (" + condition + " == 0) {");
      indent_ += "  ";
      emitBranch(terminator.onFalse, true);
      indent_ = saved;
      line("}");
      emitBranch(terminator.onTrue, false);
      return true;
    }
    line("if (" + condition + " != 0) {");
    indent_ += "  ";
    emitBranch(terminator.onTrue, true);
    indent_ = saved;
    line("}");
    emitBranch(terminator.onFalse, false);
    return true;
  }
  case SsaTerminatorKind::Ret:
    settle({terminator.value}, true, false);
    emitReturnValue(terminator.value);
    return true;
  case SsaTerminatorKind::RetVoid:
    emitReturn("0");
    return true;
  case SsaTerminatorKind::Trap:
    // With tasks the program leaves without running static destructors and atexit handlers, which would run
    // while the other threads still do (as a fault leaves, see ps_fault).
    line("std::fflush(stdout);");
    line(std::string(usesTasks_ ? "std::_Exit(" : "std::exit(") +
         std::to_string(static_cast<int>(static_cast<int32_t>(terminator.imm))) + ");");
    return true;
  case SsaTerminatorKind::End:
    // Falling off the end, or jumping to it, is a fault in the VM too.
    line("ps_fault(\"missing return in IR function " + function_.name + "\");");
    return true;
  case SsaTerminatorKind::None:
    break;
  }
  error = "optexe found a block without a terminator in " + function_.name;
  return false;
}

bool SsaFunctionEmitter::emit(std::string &error) {
  values_.assign(function_.values.size(), {});
  const uint32_t parameterCount = static_cast<uint32_t>(function_.parameterTypes.size());
  out_ << "uint64_t " << functionSymbol(index_) << "(" << parameterList(parameterCount, true)
       << ") {\n";
  if (function_.blocks.empty()) {
    out_ << "  ps_fault(\"missing return in IR function " << function_.name << "\");\n}\n\n";
    return true;
  }
  scanLocals();
  countUses();
  const std::vector<SsaBlockId> order = blocksInOrder(function_);

  // The entry block's parameters are the function's; the others are variables the edges assign.
  const std::vector<SsaValueId> &entryParams = function_.blocks[0].params;
  for (size_t at = 0; at < entryParams.size(); ++at) {
    bindNamed(entryParams[at], "a" + std::to_string(at));
  }
  for (size_t at = 1; at < order.size(); ++at) {
    for (const SsaValueId parameter : function_.blocks[order[at]].params) {
      declared_.insert(parameter);
      bindNamed(parameter, variable(parameter));
    }
  }

  std::vector<std::string> texts(order.size());
  for (size_t at = 0; at < order.size(); ++at) {
    const SsaBlock &block = function_.blocks[order[at]];
    nextBlock_ = at + 1 < order.size() ? order[at + 1] : SsaNoBlock;
    current_.clear();
    pending_.clear();
    for (const SsaInstruction &instruction : block.instructions) {
      activeDebugId_ = instruction.debugId;
      if (!emitInstruction(instruction, error)) {
        return false;
      }
    }
    activeDebugId_ = block.terminator.debugId;
    if (!emitTerminator(block, error)) {
      return false;
    }
    activeDebugId_ = 0;
    texts[at] = std::move(current_);
    current_.clear();
  }

  if (frameMode_) {
    out_ << "  uint64_t frame[" << std::max<uint32_t>(localCount_, 1) << "] = {};\n";
    // The slot an address names, for the loads and stores of the folded statements.
    out_ << "#define PS_R(address) ps_resolve(rt, " << frameArgs() << ", (address))\n";
    out_ << "#define PS_FRAME_ARGS " << frameArgs() << "\n";
  } else if (localCount_ > 0) {
    out_ << "  uint64_t ";
    for (uint32_t local = 0; local < localCount_; ++local) {
      out_ << (local == 0 ? "" : ", ") << "l" << local << " = 0";
    }
    out_ << ";\n";
  }
  // The variables, which are assigned before they are read on every path (SSA), so they need no value.
  size_t perLine = 0;
  for (const SsaValueId id : declared_) {
    if (isOptCppSimdType(function_.values[id].type)) {
      continue;
    }
    out_ << (perLine == 0 ? "  uint64_t " : ", ") << variable(id);
    if (++perLine == 16) {
      out_ << ";\n";
      perLine = 0;
    }
  }
  if (perLine != 0) {
    out_ << ";\n";
  }
  size_t simdPerLine = 0;
  for (const SsaValueId id : declared_) {
    if (!isOptCppSimdType(function_.values[id].type)) {
      continue;
    }
    out_ << (simdPerLine == 0 ? "  PsSimd128 " : ", ") << variable(id);
    if (++simdPerLine == 8) {
      out_ << ";\n";
      simdPerLine = 0;
    }
  }
  if (simdPerLine != 0) {
    out_ << ";\n";
  }
  out_ << "  if (rt.depth >= PsMaxCallDepth) {\n    ps_fault(\"VM call stack overflow\");\n  }\n";
  out_ << "  ++rt.depth;\n";
  // Locals are numbered as in the VM: this frame's first local follows the caller's last. A frame whose locals
  // have addresses is registered, so a callee can reach them through those addresses.
  if (localCount_ > 0) {
    out_ << "  const uint64_t psBase = rt.localsTop;\n";
    out_ << "  rt.localsTop = psBase + " << localCount_ << ";\n";
  }
  if (addressable_) {
    out_ << "  rt.frames[rt.frameCount++] = PsFrameRef{psBase, " << localCount_ << ", frame};\n";
  }
  // A label is written only where an emitted jump goes; the C++ compiler has no use for the others.
  for (size_t at = 0; at < order.size(); ++at) {
    if (labels_.count(order[at]) != 0) {
      out_ << "L" << order[at] << ":;\n";
    }
    out_ << texts[at];
  }
  // The end of the function is a fault in the VM too, and the C++ compiler sees no path out of the body without
  // a return.
  const std::string endFault =
      "ps_fault(\"missing return in IR function " + function_.name + "\");\n";
  if (texts.empty() || !texts.back().ends_with(endFault)) {
    out_ << "  " << endFault;
  }
  if (frameMode_) {
    out_ << "#undef PS_R\n#undef PS_FRAME_ARGS\n";
  }
  out_ << "}\n\n";
  return true;
}

} // namespace primec::optcpp
