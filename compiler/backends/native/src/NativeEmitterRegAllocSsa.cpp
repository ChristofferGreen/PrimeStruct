#include "NativeEmitterRegAllocSsa.h"

#include "primec/ir/IrLocalEscape.h"
#include "primec/ir/IrSimd.h"

#include <algorithm>
#include <map>

namespace primec::native_emitter {
namespace {

constexpr size_t NoBlock = static_cast<size_t>(-1);

IrOpcode returnOpcode(SsaType type) {
  switch (type) {
  case SsaType::I32:
    return IrOpcode::ReturnI32;
  case SsaType::F32:
    return IrOpcode::ReturnF32;
  case SsaType::F64:
    return IrOpcode::ReturnF64;
  default:
    return IrOpcode::ReturnI64;
  }
}

bool isCast(const SsaInstruction &instruction) {
  return instruction.kind == SsaInstructionKind::Cast;
}

bool isPush(IrOpcode op) {
  return op == IrOpcode::PushI32 || op == IrOpcode::PushI64 || op == IrOpcode::PushF32 ||
         op == IrOpcode::PushF64;
}

// The constant a push stands for, as the PSIR front end reads it: an i32 sign-extended, an f32 as its 32 bits.
uint64_t pushedBits(IrOpcode op, uint64_t imm) {
  switch (op) {
  case IrOpcode::PushI32:
    return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(imm)));
  case IrOpcode::PushF32:
    return static_cast<uint32_t>(imm);
  default:
    return imm;
  }
}

struct LocalValue {
  uint32_t local = 0;
  uint32_t value = 0;
};

// The flat view of a function and the register form built over it. One instance builds one plan.
class SsaRegisterForm {
public:
  SsaRegisterForm(const SsaFunction &function, bool promoteLocals, RegAllocSsaPlan &out)
      : function_(function), promoteLocals_(promoteLocals), out_(out) {
  }

  bool build(const std::vector<uint8_t> &pool,
             const RegAllocFloatRegisters &floatRegisters,
             const RegAllocSimdRegisters &simdRegisters,
             std::string &error);

private:
  void findReachableBlocks();
  void flatten();
  size_t terminatorPositions(size_t block) const;
  void findPromotedLocals();
  void computeLocalLiveness();
  void numberValues();
  bool linkAliases(size_t block, std::string &error);
  void resolveAliases();
  void foldBlock(size_t block);
  bool buildEdges(size_t block, std::string &error);
  bool splitCrossBlockValues(std::string &error);

  uint32_t newValue() {
    const uint32_t value = static_cast<uint32_t>(folded_.canonical.size());
    folded_.canonical.push_back(value);
    folded_.isConstant.push_back(false);
    folded_.constant.push_back(0);
    return value;
  }
  uint32_t canon(uint32_t value) const {
    return folded_.canonical[value];
  }
  uint32_t planValue(SsaValueId value) const {
    return canon(out_.valueOf[value]);
  }
  bool isPromoted(const SsaInstruction &instruction) const {
    return isLocalOp(instruction) && instruction.imm < promoted_.size() &&
           promoted_[static_cast<size_t>(instruction.imm)];
  }
  static bool isLocalOp(const SsaInstruction &instruction) {
    return instruction.kind == SsaInstructionKind::Op &&
           (instruction.op == IrOpcode::LoadLocal || instruction.op == IrOpcode::StoreLocal);
  }
  const SsaBlock &ssaBlock(size_t block) const {
    return function_.blocks[out_.blockIds[block]];
  }
  // The edge moves into `target` along an edge that passes `arguments`, then one per promoted local live into it.
  bool
  edgeTo(size_t block, size_t target, const std::vector<SsaValueId> &arguments, std::string &error);

  const SsaFunction &function_;
  const bool promoteLocals_;
  RegAllocSsaPlan &out_;
  RegAllocFolded folded_;

  // Plan block of an SSA block, NoBlock for one no path reaches.
  std::vector<size_t> planBlock_;
  // Per plan block: the first stream position, the number of positions the terminator adds.
  std::vector<size_t> blockStart_;
  std::vector<size_t> terminatorCount_;
  std::vector<bool> promoted_;
  std::vector<std::vector<uint32_t>> liveIn_;
  std::vector<std::vector<uint32_t>> liveOut_;
  // Per plan block: the values of its parameters and of the promoted locals live into it.
  std::vector<std::vector<uint32_t>> entryParams_;
  std::vector<std::vector<LocalValue>> entryLocals_;
  // Per plan block: the value of each promoted local at the block's end.
  std::vector<std::map<uint32_t, uint32_t>> exitLocals_;
  // Per plan block and instruction: the value a promoted StoreLocal gives its local.
  std::vector<std::vector<uint32_t>> storedValue_;
};

void SsaRegisterForm::findReachableBlocks() {
  std::vector<bool> reached(function_.blocks.size(), false);
  std::vector<SsaBlockId> work = {0};
  reached[0] = true;
  while (!work.empty()) {
    const SsaBlockId block = work.back();
    work.pop_back();
    for (const SsaBlockId successor : ssaSuccessors(function_.blocks[block])) {
      if (successor < reached.size() && !reached[successor]) {
        reached[successor] = true;
        work.push_back(successor);
      }
    }
  }
  planBlock_.assign(function_.blocks.size(), NoBlock);
  for (SsaBlockId block = 0; block < function_.blocks.size(); ++block) {
    if (reached[block]) {
      planBlock_[block] = out_.blockIds.size();
      out_.blockIds.push_back(block);
    }
  }
}

// How many stream positions the terminator of plan block `block` takes.
size_t SsaRegisterForm::terminatorPositions(size_t block) const {
  const SsaBlock &ssa = ssaBlock(block);
  size_t instructions = 0;
  for (const SsaInstruction &instruction : ssa.instructions) {
    instructions += isCast(instruction) ? 0 : 1;
  }
  const bool hasNext = block + 1 < out_.blockIds.size();
  switch (ssa.terminator.kind) {
  case SsaTerminatorKind::Br:
    return planBlock_[ssa.terminator.onTrue.block] == block + 1 && instructions > 0 ? 0 : 1;
  case SsaTerminatorKind::CondBr:
    // The jump to the true target, unless it follows.
    return planBlock_[ssa.terminator.onTrue.block] == block + 1 ||
                   ssa.terminator.onTrue.block == ssa.terminator.onFalse.block
               ? 1
               : 2;
  case SsaTerminatorKind::End:
    return hasNext || instructions == 0 ? 1 : 0;
  default:
    return 1;
  }
}

void SsaRegisterForm::flatten() {
  const size_t blocks = out_.blockIds.size();
  blockStart_.assign(blocks, 0);
  terminatorCount_.assign(blocks, 0);
  size_t position = 0;
  for (size_t block = 0; block < blocks; ++block) {
    blockStart_[block] = position;
    for (const SsaInstruction &instruction : ssaBlock(block).instructions) {
      position += isCast(instruction) ? 0 : 1;
    }
    terminatorCount_[block] = terminatorPositions(block);
    position += terminatorCount_[block];
  }
  const size_t total = position;

  IrFunction &stream = out_.opStream;
  stream.name = function_.name;
  stream.parameterCount = static_cast<uint32_t>(function_.parameterTypes.size());
  stream.instructions.reserve(total);
  out_.positions.reserve(total);
  const auto add = [&](IrOpcode op,
                       uint64_t imm,
                       uint32_t debugId,
                       bool isString,
                       SsaBlockId block,
                       uint32_t index) {
    IrInstruction instruction;
    instruction.op = op;
    instruction.imm = imm;
    instruction.debugId = debugId;
    instruction.isStringLiteral = isString;
    stream.instructions.push_back(instruction);
    out_.positions.push_back({block, index});
  };
  for (size_t block = 0; block < blocks; ++block) {
    const SsaBlockId id = out_.blockIds[block];
    const SsaBlock &ssa = ssaBlock(block);
    for (uint32_t index = 0; index < ssa.instructions.size(); ++index) {
      const SsaInstruction &instruction = ssa.instructions[index];
      if (!isCast(instruction)) {
        add(instruction.op,
            instruction.imm,
            instruction.debugId,
            instruction.isStringLiteral,
            id,
            index);
      }
    }
    if (terminatorCount_[block] == 0) {
      continue;
    }
    const SsaTerminator &terminator = ssa.terminator;
    const uint32_t debugId = terminator.debugId;
    const auto startOf = [&](SsaBlockId target) { return blockStart_[planBlock_[target]]; };
    switch (terminator.kind) {
    case SsaTerminatorKind::Br:
      add(IrOpcode::Jump,
          startOf(terminator.onTrue.block),
          debugId,
          false,
          id,
          RegAllocSsaPosition::Terminator);
      break;
    case SsaTerminatorKind::CondBr:
      add(IrOpcode::JumpIfZero,
          startOf(terminator.onFalse.block),
          debugId,
          false,
          id,
          RegAllocSsaPosition::Terminator);
      if (terminatorCount_[block] == 2) {
        add(IrOpcode::Jump,
            startOf(terminator.onTrue.block),
            debugId,
            false,
            id,
            RegAllocSsaPosition::Terminator);
      }
      break;
    case SsaTerminatorKind::Ret:
      add(returnOpcode(function_.returnType),
          0,
          debugId,
          false,
          id,
          RegAllocSsaPosition::Terminator);
      break;
    case SsaTerminatorKind::RetVoid:
      add(IrOpcode::ReturnVoid, 0, debugId, false, id, RegAllocSsaPosition::Terminator);
      break;
    case SsaTerminatorKind::Trap:
      add(IrOpcode::Trap, terminator.imm, debugId, false, id, RegAllocSsaPosition::Terminator);
      break;
    case SsaTerminatorKind::End:
    case SsaTerminatorKind::None:
      add(IrOpcode::Jump, total, debugId, false, id, RegAllocSsaPosition::Terminator);
      break;
    }
  }
}

// The promoted locals are those no memory access reaches; the escape analysis reads them off the flat view.
void SsaRegisterForm::findPromotedLocals() {
  if (!promoteLocals_) {
    return;
  }
  const IrLocalEscapeInfo escape = analyzeIrLocalEscape(out_.opStream);
  promoted_.assign(escape.localCount, true);
  for (const uint32_t pinned : escape.pinnedSlots) {
    promoted_[pinned] = false;
  }
}

// Backward liveness of the promoted locals over the blocks: which of them some path still reads at each block's entry
// and exit.
void SsaRegisterForm::computeLocalLiveness() {
  const size_t blocks = out_.blockIds.size();
  liveIn_.assign(blocks, {});
  liveOut_.assign(blocks, {});
  if (promoted_.empty()) {
    return;
  }
  std::vector<std::vector<bool>> useBeforeDef(blocks, std::vector<bool>(promoted_.size(), false));
  std::vector<std::vector<bool>> defined(blocks, std::vector<bool>(promoted_.size(), false));
  for (size_t block = 0; block < blocks; ++block) {
    for (const SsaInstruction &instruction : ssaBlock(block).instructions) {
      if (!isPromoted(instruction)) {
        continue;
      }
      const size_t local = static_cast<size_t>(instruction.imm);
      if (instruction.op == IrOpcode::LoadLocal) {
        if (!defined[block][local]) {
          useBeforeDef[block][local] = true;
        }
      } else {
        defined[block][local] = true;
      }
    }
  }
  std::vector<std::vector<bool>> in(blocks, std::vector<bool>(promoted_.size(), false));
  std::vector<std::vector<bool>> out(blocks, std::vector<bool>(promoted_.size(), false));
  bool changed = true;
  while (changed) {
    changed = false;
    for (size_t block = blocks; block > 0; --block) {
      const size_t b = block - 1;
      for (size_t local = 0; local < promoted_.size(); ++local) {
        bool live = false;
        for (const SsaBlockId successor : ssaSuccessors(ssaBlock(b))) {
          live = live || in[planBlock_[successor]][local];
        }
        const bool liveEntry = useBeforeDef[b][local] || (live && !defined[b][local]);
        if (live != out[b][local] || liveEntry != in[b][local]) {
          out[b][local] = live;
          in[b][local] = liveEntry;
          changed = true;
        }
      }
    }
  }
  for (size_t block = 0; block < blocks; ++block) {
    for (size_t local = 0; local < promoted_.size(); ++local) {
      if (in[block][local]) {
        liveIn_[block].push_back(static_cast<uint32_t>(local));
      }
      if (out[block][local]) {
        liveOut_[block].push_back(static_cast<uint32_t>(local));
      }
    }
  }
}

// Gives every value an id: per block its parameters and the promoted locals live into it first, as the PSIR front end
// numbers them, then the result of each instruction (a Cast and a promoted load get one that aliases another value) and
// the value a promoted store gives its local.
void SsaRegisterForm::numberValues() {
  const size_t blocks = out_.blockIds.size();
  entryParams_.assign(blocks, {});
  entryLocals_.assign(blocks, {});
  storedValue_.assign(blocks, {});
  for (size_t block = 0; block < blocks; ++block) {
    for (const SsaValueId param : ssaBlock(block).params) {
      const uint32_t value = newValue();
      out_.valueOf[param] = value;
      entryParams_[block].push_back(value);
    }
    for (const uint32_t local : liveIn_[block]) {
      entryLocals_[block].push_back({local, newValue()});
    }
  }
  for (size_t block = 0; block < blocks; ++block) {
    const SsaBlock &ssa = ssaBlock(block);
    storedValue_[block].assign(ssa.instructions.size(), 0);
    for (size_t index = 0; index < ssa.instructions.size(); ++index) {
      const SsaInstruction &instruction = ssa.instructions[index];
      if (instruction.result != SsaNoValue) {
        out_.valueOf[instruction.result] = newValue();
      }
      if (isPromoted(instruction) && instruction.op == IrOpcode::StoreLocal) {
        storedValue_[block][index] = newValue();
      }
    }
  }
}

// Records which values are copies of others (a Cast, a promoted local's load and store) and the value of each promoted
// local at the block's end. A value may copy one that a later block defines, so the roots are found afterwards.
bool SsaRegisterForm::linkAliases(size_t block, std::string &error) {
  const SsaBlock &ssa = ssaBlock(block);
  std::map<uint32_t, uint32_t> currentLocal;
  for (const LocalValue &entry : entryLocals_[block]) {
    currentLocal[entry.local] = entry.value;
  }
  for (size_t index = 0; index < ssa.instructions.size(); ++index) {
    const SsaInstruction &instruction = ssa.instructions[index];
    if (isCast(instruction)) {
      folded_.canonical[out_.valueOf[instruction.result]] = out_.valueOf[instruction.operands[0]];
    } else if (isPromoted(instruction) && instruction.op == IrOpcode::LoadLocal) {
      const auto current = currentLocal.find(static_cast<uint32_t>(instruction.imm));
      if (current == currentLocal.end()) {
        error = "the value of local " + std::to_string(instruction.imm) + " is lost";
        return false;
      }
      folded_.canonical[out_.valueOf[instruction.result]] = current->second;
    } else if (isPromoted(instruction)) {
      const uint32_t value = storedValue_[block][index];
      folded_.canonical[value] = out_.valueOf[instruction.operands[0]];
      currentLocal[static_cast<uint32_t>(instruction.imm)] = value;
    }
  }
  for (const uint32_t local : liveOut_[block]) {
    if (currentLocal.find(local) == currentLocal.end()) {
      error = "the value of local " + std::to_string(local) + " is lost at a block exit";
      return false;
    }
  }
  exitLocals_[block] = std::move(currentLocal);
  return true;
}

void SsaRegisterForm::resolveAliases() {
  std::vector<uint32_t> &canonical = folded_.canonical;
  for (uint32_t value = 0; value < canonical.size(); ++value) {
    uint32_t root = value;
    while (canonical[root] != root) {
      root = canonical[root];
    }
    uint32_t walk = value;
    while (canonical[walk] != root) {
      const uint32_t next = canonical[walk];
      canonical[walk] = root;
      walk = next;
    }
  }
}

bool SsaRegisterForm::edgeTo(size_t block,
                             size_t target,
                             const std::vector<SsaValueId> &arguments,
                             std::string &error) {
  RegAllocEdge edge;
  edge.successorBlock = target;
  if (arguments.size() != entryParams_[target].size()) {
    error = "a branch passes " + std::to_string(arguments.size()) + " arguments to a block of " +
            std::to_string(entryParams_[target].size()) + " parameters";
    return false;
  }
  for (size_t index = 0; index < arguments.size(); ++index) {
    edge.moves.push_back({planValue(arguments[index]), entryParams_[target][index]});
  }
  for (const LocalValue &entry : entryLocals_[target]) {
    const auto source = exitLocals_[block].find(entry.local);
    if (source == exitLocals_[block].end()) {
      error = "local " + std::to_string(entry.local) +
              " is live into a block but not out of its predecessor";
      return false;
    }
    edge.moves.push_back({canon(source->second), entry.value});
  }
  out_.plan.blocks[block].edges.push_back(std::move(edge));
  return true;
}

void SsaRegisterForm::foldBlock(size_t block) {
  const SsaBlock &ssa = ssaBlock(block);
  RegAllocBlock &planBlock = out_.plan.blocks[block];
  planBlock.start = blockStart_[block];
  planBlock.reachable = true;
  planBlock.fallthroughBlock = block + 1;
  if (block == 0) {
    planBlock.entryValues = entryParams_[0];
    for (const LocalValue &entry : entryLocals_[0]) {
      planBlock.zeroValues.push_back(entry.value);
    }
  }

  size_t position = blockStart_[block];
  for (const SsaInstruction &instruction : ssa.instructions) {
    if (isCast(instruction)) {
      continue; // the same 64-bit slot read as another type: no instruction
    }
    RegAllocInstruction entry;
    entry.irIndex = position++;
    if (isPush(instruction.op)) {
      const uint32_t value = out_.valueOf[instruction.result];
      folded_.isConstant[value] = true;
      folded_.constant[value] = pushedBits(instruction.op, instruction.imm);
      entry.folded = true;
    } else if (isPromoted(instruction)) {
      entry.folded = true;
    } else {
      for (const SsaValueId operand : instruction.operands) {
        entry.uses.push_back(planValue(operand));
      }
      if (instruction.result != SsaNoValue) {
        entry.defs.push_back(out_.valueOf[instruction.result]);
      }
    }
    planBlock.instructions.push_back(std::move(entry));
  }

  if (terminatorCount_[block] != 0) {
    const SsaTerminator &terminator = ssa.terminator;
    RegAllocInstruction entry;
    entry.irIndex = position++;
    if (terminator.kind == SsaTerminatorKind::CondBr || terminator.kind == SsaTerminatorKind::Ret) {
      entry.uses.push_back(planValue(terminator.value));
    }
    planBlock.instructions.push_back(std::move(entry));
    if (terminatorCount_[block] == 2) {
      // The jump to the true target stands for the emitter's own handling of the branch before it.
      RegAllocInstruction jump;
      jump.irIndex = position++;
      jump.folded = true;
      planBlock.instructions.push_back(std::move(jump));
    }
  }
  planBlock.end = position;
}

bool SsaRegisterForm::buildEdges(size_t block, std::string &error) {
  const SsaTerminator &terminator = ssaBlock(block).terminator;
  const auto target = [&](const SsaBranchTarget &edge) { return planBlock_[edge.block]; };
  switch (terminator.kind) {
  case SsaTerminatorKind::Br:
    return edgeTo(block, target(terminator.onTrue), terminator.onTrue.args, error);
  case SsaTerminatorKind::CondBr:
    out_.plan.blocks[block].fallthroughBlock = target(terminator.onTrue);
    if (terminator.onTrue.block == terminator.onFalse.block) {
      // One place either way: a branch, when both edges pass the same values.
      if (terminator.onTrue.args != terminator.onFalse.args) {
        error = "a conditional branch passes different arguments to the one block both edges reach";
        return false;
      }
      return edgeTo(block, target(terminator.onTrue), terminator.onTrue.args, error);
    }
    // The branch taken when the condition is zero first, as the jump of the PSIR form has it.
    return edgeTo(block, target(terminator.onFalse), terminator.onFalse.args, error) &&
           edgeTo(block, target(terminator.onTrue), terminator.onTrue.args, error);
  default:
    return true;
  }
}

bool SsaRegisterForm::splitCrossBlockValues(std::string &error) {
  const size_t blocks = out_.blockIds.size();
  const size_t initialValueCount = folded_.canonical.size();
  std::vector<size_t> defBlock(initialValueCount, NoBlock);
  if (blocks > 0) {
    for (const uint32_t value : out_.plan.blocks[0].entryValues) {
      defBlock[value] = 0;
    }
    for (const uint32_t value : out_.plan.blocks[0].zeroValues) {
      defBlock[value] = 0;
    }
  }
  for (size_t b = 0; b < blocks; ++b) {
    for (const RegAllocInstruction &instruction : out_.plan.blocks[b].instructions) {
      for (const uint32_t def : instruction.defs) {
        defBlock[def] = b;
      }
    }
    for (const RegAllocEdge &edge : out_.plan.blocks[b].edges) {
      for (const RegAllocMove &move : edge.moves) {
        defBlock[move.destination] = edge.successorBlock;
      }
    }
  }

  std::vector<uint32_t> crossRoots;
  std::vector<size_t> crossIndex(initialValueCount, NoBlock);
  const auto recordUse = [&](size_t b, uint32_t value) {
    if (value < initialValueCount && canon(value) == value && !folded_.isConstant[value] &&
        defBlock[value] != NoBlock && defBlock[value] != b && crossIndex[value] == NoBlock) {
      crossIndex[value] = crossRoots.size();
      crossRoots.push_back(value);
    }
  };
  for (size_t b = 0; b < blocks; ++b) {
    const RegAllocBlock &block = out_.plan.blocks[b];
    for (const RegAllocInstruction &instruction : block.instructions) {
      for (const uint32_t use : instruction.uses) {
        recordUse(b, use);
      }
    }
    for (const RegAllocEdge &edge : block.edges) {
      for (const RegAllocMove &move : edge.moves) {
        recordUse(b, move.source);
      }
    }
  }
  if (crossRoots.empty()) {
    return true;
  }

  const size_t crossCount = crossRoots.size();
  std::vector<std::vector<bool>> usedOutsideDef(blocks, std::vector<bool>(crossCount, false));
  const auto markUse = [&](size_t b, uint32_t value) {
    if (value < initialValueCount && crossIndex[value] != NoBlock && defBlock[value] != b) {
      usedOutsideDef[b][crossIndex[value]] = true;
    }
  };
  for (size_t b = 0; b < blocks; ++b) {
    const RegAllocBlock &block = out_.plan.blocks[b];
    for (const RegAllocInstruction &instruction : block.instructions) {
      for (const uint32_t use : instruction.uses) {
        markUse(b, use);
      }
    }
    for (const RegAllocEdge &edge : block.edges) {
      for (const RegAllocMove &move : edge.moves) {
        markUse(b, move.source);
      }
    }
  }

  std::vector<std::vector<bool>> liveIn(blocks, std::vector<bool>(crossCount, false));
  std::vector<std::vector<bool>> liveOut(blocks, std::vector<bool>(crossCount, false));
  bool changed = true;
  while (changed) {
    changed = false;
    for (size_t rev = blocks; rev > 0; --rev) {
      const size_t b = rev - 1;
      for (size_t k = 0; k < crossCount; ++k) {
        bool out = false;
        for (const RegAllocEdge &edge : out_.plan.blocks[b].edges) {
          out = out || liveIn[edge.successorBlock][k];
        }
        const bool in = (defBlock[crossRoots[k]] != b) && (usedOutsideDef[b][k] || out);
        if (out != liveOut[b][k] || in != liveIn[b][k]) {
          liveOut[b][k] = out;
          liveIn[b][k] = in;
          changed = true;
        }
      }
    }
  }

  for (size_t k = 0; k < crossCount; ++k) {
    if (liveIn[0][k]) {
      error = "cross-block SSA value " + std::to_string(crossRoots[k]) +
              " is live at function entry without being defined";
      return false;
    }
  }

  constexpr uint32_t NoValue = static_cast<uint32_t>(-1);
  std::vector<std::vector<uint32_t>> blockVal(blocks, std::vector<uint32_t>(crossCount, NoValue));
  for (size_t k = 0; k < crossCount; ++k) {
    blockVal[defBlock[crossRoots[k]]][k] = crossRoots[k];
  }
  for (size_t b = 0; b < blocks; ++b) {
    for (size_t k = 0; k < crossCount; ++k) {
      if (liveIn[b][k]) {
        blockVal[b][k] = newValue();
      }
    }
  }

  const auto rewriteUse = [&](size_t b, uint32_t &value) {
    if (value < initialValueCount && crossIndex[value] != NoBlock && defBlock[value] != b) {
      value = blockVal[b][crossIndex[value]];
    }
  };
  for (size_t b = 0; b < blocks; ++b) {
    RegAllocBlock &block = out_.plan.blocks[b];
    for (RegAllocInstruction &instruction : block.instructions) {
      for (uint32_t &use : instruction.uses) {
        rewriteUse(b, use);
      }
    }
    for (RegAllocEdge &edge : block.edges) {
      for (RegAllocMove &move : edge.moves) {
        rewriteUse(b, move.source);
      }
    }
  }

  for (size_t b = 0; b < blocks; ++b) {
    for (RegAllocEdge &edge : out_.plan.blocks[b].edges) {
      const size_t succ = edge.successorBlock;
      for (size_t k = 0; k < crossCount; ++k) {
        if (!liveIn[succ][k]) {
          continue;
        }
        const uint32_t src = blockVal[b][k];
        const uint32_t dst = blockVal[succ][k];
        if (src == NoValue) {
          error = "cross-block SSA value " + std::to_string(crossRoots[k]) +
                  " is live into block " + std::to_string(succ) +
                  " but missing on edge from block " + std::to_string(b);
          return false;
        }
        edge.moves.push_back({src, dst});
      }
    }
  }
  return true;
}

bool SsaRegisterForm::build(const std::vector<uint8_t> &pool,
                            const RegAllocFloatRegisters &floatRegisters,
                            const RegAllocSimdRegisters &simdRegisters,
                            std::string &error) {
  if (function_.isImport || function_.blocks.empty()) {
    error = "the function has no body";
    return false;
  }
  for (const SsaBlock &block : function_.blocks) {
    if (block.terminator.kind == SsaTerminatorKind::End ||
        block.terminator.kind == SsaTerminatorKind::None) {
      error = "control runs off the end of the function";
      return false;
    }
  }
  out_.valueOf.assign(function_.values.size(), SsaNoValue);
  findReachableBlocks();
  flatten();
  findPromotedLocals();
  computeLocalLiveness();
  numberValues();

  const size_t blocks = out_.blockIds.size();
  out_.plan.blocks.resize(blocks);
  exitLocals_.assign(blocks, {});
  for (size_t block = 0; block < blocks; ++block) {
    if (!linkAliases(block, error)) {
      return false;
    }
  }
  resolveAliases();
  for (size_t block = 0; block < blocks; ++block) {
    foldBlock(block);
  }
  for (size_t block = 0; block < blocks; ++block) {
    if (!buildEdges(block, error)) {
      return false;
    }
  }
  if (!splitCrossBlockValues(error)) {
    return false;
  }

  folded_.valueCount = folded_.canonical.size();
  folded_.plan = std::move(out_.plan);
  allocateRegisters(out_.opStream, folded_, pool, floatRegisters, simdRegisters);
  out_.plan = std::move(folded_.plan);
  for (uint32_t &value : out_.valueOf) {
    if (value != SsaNoValue) {
      value = canon(value);
    }
  }
  return true;
}

} // namespace

bool planNativeRegisterAllocationFromSsa(const SsaFunction &function,
                                         const std::vector<uint8_t> &pool,
                                         RegAllocSsaPlan &out,
                                         std::string &error,
                                         bool promoteLocals,
                                         const RegAllocFloatRegisters &floatRegisters,
                                         const RegAllocSimdRegisters &simdRegisters) {
  out = {};
  error.clear();
  SsaRegisterForm form(function, promoteLocals, out);
  if (!form.build(pool, floatRegisters, simdRegisters, error)) {
    error = "register allocation of " + function.name + ": " + error;
    out = {};
    return false;
  }
  return true;
}

bool planNativeFunction(const IrModule &module,
                        const SsaModule *ssa,
                        size_t functionIndex,
                        const std::vector<uint8_t> &pool,
                        RegAllocFunctionPlan &plan,
                        IrFunction &opStream,
                        std::string &error,
                        const RegAllocFloatRegisters &floatRegisters,
                        const RegAllocSimdRegisters &simdRegisters) {
  if (simdRegisters.pool.empty()) {
    for (const IrInstruction &inst : module.functions[functionIndex].instructions) {
      if (isSimdOpcode(inst.op)) {
        error = "register allocator skips functions with 128-bit SIMD opcodes";
        return false;
      }
    }
  }
  const SsaFunction *function = ssa != nullptr && ssa->functions.size() == module.functions.size()
                                    ? &ssa->functions[functionIndex]
                                    : nullptr;
  if (function == nullptr || function->isImport || function->blocks.empty() ||
      function->parameterTypes.size() != module.functions[functionIndex].parameterCount) {
    return planNativeRegisterAllocation(
        module, functionIndex, pool, plan, error, true, floatRegisters, simdRegisters);
  }
  RegAllocSsaPlan planned;
  if (!planNativeRegisterAllocationFromSsa(
          *function, pool, planned, error, true, floatRegisters, simdRegisters)) {
    return false;
  }
  plan = std::move(planned.plan);
  opStream = std::move(planned.opStream);
  return true;
}

} // namespace primec::native_emitter
