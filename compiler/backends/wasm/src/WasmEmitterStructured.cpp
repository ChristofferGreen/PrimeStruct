#include "WasmEmitterStructured.h"

#include "primec/ir/ssa/SsaFromPsir.h"

#include <algorithm>
#include <map>
#include <utility>

namespace primec {

namespace {

constexpr uint8_t WasmBlockTypeVoid = 0x40;
constexpr uint8_t WasmOpBlock = 0x02;
constexpr uint8_t WasmOpLoop = 0x03;
constexpr uint8_t WasmOpIf = 0x04;
constexpr uint8_t WasmOpElse = 0x05;
constexpr uint8_t WasmOpEnd = 0x0b;
constexpr uint8_t WasmOpBr = 0x0c;

using Kind = SsaStructureNode::Kind;
using Nodes = std::vector<SsaStructureNode>;

bool hasEndTerminator(const SsaFunction &function) {
  for (const SsaBlock &block : function.blocks) {
    if (block.terminator.kind == SsaTerminatorKind::End) {
      return true;
    }
  }
  return false;
}

bool takesLocalAddress(const IrFunction &function) {
  for (const IrInstruction &instruction : function.instructions) {
    if (instruction.op == IrOpcode::AddressOfLocal) {
      return true;
    }
  }
  return false;
}

// A branch whose jump the structure drops: it leaves the end of the last frame it is in, which the code reaches by
// falling through, so only the edge's stores remain.
constexpr uint32_t FallsThrough = UINT32_MAX;

// True when every branch in `body` that leaves `level` frames (the frame the body belongs to, counting the frames
// nested inside it) is the last thing the body does, so that falling off the end of the body does the same.
bool leavesOnlyAtTheEnd(const Nodes &body, uint32_t level, bool atEnd) {
  for (size_t index = 0; index < body.size(); ++index) {
    const SsaStructureNode &node = body[index];
    const bool last = atEnd && index + 1 == body.size();
    switch (node.kind) {
    case Kind::Branch:
      if (node.depth == level && !last) {
        return false;
      }
      break;
    case Kind::Block:
    case Kind::Loop:
      if (!leavesOnlyAtTheEnd(node.body, level + 1, last)) {
        return false;
      }
      break;
    case Kind::If:
      if (!leavesOnlyAtTheEnd(node.body, level + 1, last) ||
          !leavesOnlyAtTheEnd(node.elseBody, level + 1, last)) {
        return false;
      }
      break;
    default:
      break;
    }
  }
  return true;
}

// Removes the frame that `body` runs in: the branches that left it (at `level`) fall through now, and the branches
// that left a frame outside it leave one frame fewer.
void removeFrame(Nodes &body, uint32_t level) {
  for (SsaStructureNode &node : body) {
    if (node.kind == Kind::Branch) {
      if (node.depth == level) {
        node.depth = FallsThrough;
      } else if (node.depth > level && node.depth != FallsThrough) {
        --node.depth;
      }
    }
    removeFrame(node.body, level + 1);
    removeFrame(node.elseBody, level + 1);
  }
}

bool leavesToFrame(const Nodes &body, uint32_t level) {
  for (const SsaStructureNode &node : body) {
    if ((node.kind == Kind::Branch && node.depth == level) || leavesToFrame(node.body, level + 1) ||
        leavesToFrame(node.elseBody, level + 1)) {
      return true;
    }
  }
  return false;
}

// True when the last node of `body` ends the function (a return or a trap): what follows the body is not reached.
bool endsTheFunction(const Nodes &body) {
  return !body.empty() && body.back().kind == Kind::Terminate;
}

// A `block` whose only exits are at the end of its body is no frame at all: `if (c) { A; br 1 } else { br 1 }` as the
// last thing of a block is `if (c) { A }`. Inner frames first, so that an outer block sees what is left of them.
void dropFramesWithoutExits(Nodes &nodes) {
  Nodes result;
  for (SsaStructureNode &node : nodes) {
    dropFramesWithoutExits(node.body);
    dropFramesWithoutExits(node.elseBody);
    if (node.kind == Kind::If && !node.elseBody.empty() && endsTheFunction(node.body) &&
        !leavesToFrame(node.elseBody, 0)) {
      // What follows an arm that ends the function is the other arm's code: it needs no `else`.
      Nodes rest = std::move(node.elseBody);
      node.elseBody.clear();
      removeFrame(rest, 0);
      result.push_back(std::move(node));
      for (SsaStructureNode &inner : rest) {
        result.push_back(std::move(inner));
      }
      continue;
    }
    if (node.kind != Kind::Block || !leavesOnlyAtTheEnd(node.body, 0, true)) {
      result.push_back(std::move(node));
      continue;
    }
    removeFrame(node.body, 0);
    if (node.edgeFrom != SsaNoBlock) {
      if (node.body.empty() || node.body.front().edgeFrom != SsaNoBlock) {
        result.push_back(std::move(node));
        continue;
      }
      node.body.front().edgeFrom = node.edgeFrom;
      node.body.front().edgeIsTrue = node.edgeIsTrue;
    }
    for (SsaStructureNode &inner : node.body) {
      result.push_back(std::move(inner));
    }
  }
  nodes = std::move(result);
}

class StructuredEmitter {
public:
  StructuredEmitter(const IrFunction &function,
                    const WasmStructuredFunction &structured,
                    WasmLocalLayout &localLayout,
                    const std::vector<WasmFunctionType> &functionTypes,
                    const WasmRuntimeContext &runtime,
                    std::vector<uint8_t> &out,
                    std::string &error)
      : function_(function), layout_(structured.layout), localLayout_(localLayout),
        functionTypes_(functionTypes), runtime_(runtime), out_(out), error_(error) {
    for (const IrInstruction &instruction : function.instructions) {
      if (instruction.op == IrOpcode::LoadLocal) {
        ++loads_[instruction.imm];
      } else if (instruction.op == IrOpcode::StoreLocal) {
        ++stores_[instruction.imm];
      } else if (instruction.op == IrOpcode::FileReadByte) {
        ++loads_[instruction.imm];
        ++stores_[instruction.imm];
      }
    }
  }

  bool emit(const Nodes &nodes) {
    for (size_t index = 0; index < nodes.size(); ++index) {
      const SsaStructureNode &node = nodes[index];
      if (node.edgeFrom != SsaNoBlock && !edge(node.edgeFrom, node.edgeIsTrue)) {
        return false;
      }
      following_ = nullptr;
      for (size_t next = index + 1; next < nodes.size(); ++next) {
        const SsaStructureNode &candidate = nodes[next];
        const bool empty = candidate.kind == Kind::Code && candidate.edgeFrom == SsaNoBlock &&
                           candidate.block != 0 &&
                           layout_.blockStart[candidate.block] >= layout_.codeEnd[candidate.block];
        if (!empty) {
          following_ = &candidate;
          break;
        }
      }
      if (!emitNode(node)) {
        return false;
      }
    }
    return true;
  }

private:
  bool range(size_t begin, size_t end) {
    if (begin >= end) {
      return true; // an empty range: a block with no code starts where its edge does
    }
    if (begin == yieldedAt_) {
      ++begin; // the load of the value the `if` before it yielded: it is on the stack already
      yieldedAt_ = SIZE_MAX;
      if (begin >= end) {
        return true;
      }
    }
    const size_t start = out_.size();
    if (!emitInstructionRange(
            function_, begin, end, localLayout_, functionTypes_, runtime_, out_, error_)) {
      return false;
    }
    // A store whose value the next range loads again at once (a value passed on to the parameter of the next block)
    // is a `local.tee`.
    constexpr uint8_t OpLocalGet = 0x20;
    constexpr uint8_t OpLocalSet = 0x21;
    constexpr uint8_t OpLocalTee = 0x22;
    if (start == storedAt_ && function_.instructions[begin].op == IrOpcode::LoadLocal &&
        start >= 2 && out_.size() >= start + 2 && out_[start - 2] == OpLocalSet &&
        out_[start] == OpLocalGet && out_[start - 1] < 0x80 && out_[start + 1] == out_[start - 1]) {
      out_[start - 2] = OpLocalTee;
      out_.erase(out_.begin() + static_cast<std::ptrdiff_t>(start),
                 out_.begin() + static_cast<std::ptrdiff_t>(start + 2));
    }
    storedAt_ = function_.instructions[end - 1].op == IrOpcode::StoreLocal ? out_.size() : SIZE_MAX;
    return true;
  }

  // What the edge of `block` passes to its target: loads of the arguments and stores to the target's parameters.
  bool edge(SsaBlockId block, bool isTrue) {
    return isTrue ? range(layout_.trueEdgeBegin[block], layout_.trueEdgeEnd[block])
                  : range(layout_.falseEdgeBegin[block], layout_.falseEdgeEnd[block]);
  }

  bool frame(uint8_t opcode, const Nodes &body) {
    out_.push_back(opcode);
    out_.push_back(WasmBlockTypeVoid);
    ++localLayout_.controlDepth;
    const bool ok = emit(body);
    --localLayout_.controlDepth;
    if (!ok) {
      return false;
    }
    out_.push_back(WasmOpEnd);
    return true;
  }

  bool emitNode(const SsaStructureNode &node) {
    switch (node.kind) {
    case Kind::Code: {
      // The entry block begins with the stores that bind the arguments; wasm has bound them already.
      const size_t begin =
          node.block == 0 ? function_.parameterCount : layout_.blockStart[node.block];
      return range(begin, layout_.codeEnd[node.block]);
    }
    case Kind::Block:
      return frame(WasmOpBlock, node.body);
    case Kind::Loop:
      return frame(WasmOpLoop, node.body);
    case Kind::If: {
      if (!consumeWasmCondition(localLayout_, out_, error_, function_.name)) {
        return false;
      }
      const int64_t yielded = yieldedLocal(node);
      if (yielded >= 0) {
        const size_t outSize = out_.size();
        const WasmTypeState typeState = localLayout_.typeState;
        const size_t stored = storedAt_;
        if (emitYieldingIf(node, static_cast<uint32_t>(yielded))) {
          return true;
        }
        if (!error_.empty()) {
          return false;
        }
        out_.resize(outSize);
        localLayout_.typeState = typeState;
        storedAt_ = stored;
        localLayout_.controlDepth = savedDepth_;
      }
      out_.push_back(WasmOpIf);
      out_.push_back(WasmBlockTypeVoid);
      ++localLayout_.controlDepth;
      bool ok = emit(node.body);
      if (ok && !node.elseBody.empty()) {
        const size_t elseAt = out_.size();
        out_.push_back(WasmOpElse);
        ok = emit(node.elseBody);
        if (ok && out_.size() == elseAt + 1) {
          out_.pop_back(); // the other arm emitted nothing
        }
      }
      --localLayout_.controlDepth;
      if (!ok) {
        return false;
      }
      out_.push_back(WasmOpEnd);
      return true;
    }
    case Kind::Branch:
      if (!edge(node.block, node.trueEdge)) {
        return false;
      }
      if (node.depth != FallsThrough) {
        out_.push_back(WasmOpBr);
        appendU32Leb(node.depth, out_);
      }
      return true;
    case Kind::Terminate:
      return range(layout_.codeEnd[node.block], layout_.codeEnd[node.block] + 1);
    }
    return true;
  }

  // The local that `if` node hands to the code after it, or -1: both arms end by storing to it, the next node is the
  // code of the block that loads it first, and nothing else reads or writes it. The value then stays on the wasm stack
  // as the result of the `if`.
  // The index of the first instruction the node emits, or SIZE_MAX when it emits none or has no fixed start.
  size_t firstInstruction(const SsaStructureNode &node) const {
    if (node.edgeFrom != SsaNoBlock) {
      return SIZE_MAX;
    }
    if (node.kind == Kind::Code && node.block != 0) {
      return layout_.blockStart[node.block] < layout_.codeEnd[node.block]
                 ? layout_.blockStart[node.block]
                 : SIZE_MAX;
    }
    if (node.kind == Kind::Branch) {
      const size_t begin =
          node.trueEdge ? layout_.trueEdgeBegin[node.block] : layout_.falseEdgeBegin[node.block];
      const size_t end =
          node.trueEdge ? layout_.trueEdgeEnd[node.block] : layout_.falseEdgeEnd[node.block];
      return begin < end ? begin : SIZE_MAX;
    }
    return SIZE_MAX;
  }

  int64_t yieldedLocal(const SsaStructureNode &node) const {
    if (node.elseBody.empty() || following_ == nullptr) {
      return -1;
    }
    const size_t at = firstInstruction(*following_);
    if (at == SIZE_MAX) {
      return -1;
    }
    const IrInstruction &first = function_.instructions[at];
    if (first.op != IrOpcode::LoadLocal || first.imm >= 0x80) {
      return -1;
    }
    const auto loads = loads_.find(first.imm);
    const auto stores = stores_.find(first.imm);
    if (loads == loads_.end() || stores == stores_.end() || loads->second != 1 ||
        stores->second != 2) {
      return -1;
    }
    return static_cast<int64_t>(first.imm);
  }

  // Whether the output ends with the store to local `index` that `range` just emitted.
  bool endsWithStore(uint32_t index) const {
    return storedAt_ == out_.size() && out_.size() >= 2 && out_[out_.size() - 2] == 0x21 &&
           out_[out_.size() - 1] == index;
  }

  // An `if` whose arms leave the value they stored to local `index` on the stack (`if (result t)`). False, with the
  // output and state for the caller to restore, when an arm does not end that way or the local's type is not known.
  bool emitYieldingIf(const SsaStructureNode &node, uint32_t index) {
    if (index >= localLayout_.localTypes.size() ||
        localLayout_.localTypes[index] == WasmTypeUnknown) {
      return false;
    }
    const uint8_t type = localLayout_.localTypes[index];
    const size_t next = firstInstruction(*following_);
    const std::vector<uint8_t> entry = localLayout_.typeState.stack;
    savedDepth_ = localLayout_.controlDepth;
    out_.push_back(WasmOpIf);
    const size_t typeAt = out_.size();
    out_.push_back(WasmBlockTypeVoid);
    ++localLayout_.controlDepth;
    storedAt_ = SIZE_MAX;
    const auto arm = [&](const Nodes &body) {
      if (!emit(body) || !endsWithStore(index) || localLayout_.typeState.stack != entry) {
        return false;
      }
      out_.resize(out_.size() - 2);
      return true;
    };
    if (!arm(node.body)) {
      return false;
    }
    out_.push_back(WasmOpElse);
    storedAt_ = SIZE_MAX;
    if (!arm(node.elseBody)) {
      return false;
    }
    --localLayout_.controlDepth;
    out_.push_back(WasmOpEnd);
    out_[typeAt] = wasmValueTypeByte(type);
    localLayout_.typeState.stack = entry;
    localLayout_.typeState.stack.push_back(type);
    yieldedAt_ = next;
    storedAt_ = SIZE_MAX;
    return true;
  }

  const SsaStructureNode *following_ = nullptr;
  size_t yieldedAt_ = SIZE_MAX;
  uint32_t savedDepth_ = 0;
  std::map<uint64_t, uint32_t> loads_;
  std::map<uint64_t, uint32_t> stores_;
  // The output size where the last range ended with a store to a local, else SIZE_MAX.
  size_t storedAt_ = SIZE_MAX;
  const IrFunction &function_;
  const SsaPsirLayout &layout_;
  WasmLocalLayout &localLayout_;
  const std::vector<WasmFunctionType> &functionTypes_;
  const WasmRuntimeContext &runtime_;
  std::vector<uint8_t> &out_;
  std::string &error_;
};

} // namespace

void structureWasmModule(IrModule &module,
                         const std::vector<std::string> &names,
                         std::vector<WasmStructuredFunction> &out) {
  out.assign(module.functions.size(), WasmStructuredFunction{});
  if (names.empty()) {
    return;
  }
  SsaModule ssa;
  std::string error;
  if (!convertPsirToSsa(module, ssa, error) || ssa.functions.size() != module.functions.size()) {
    return;
  }
  SsaToPsirOptions options;
  options.emptyStackBetweenBlocks = true;
  options.argumentsInLocals = true;
  for (size_t index = 0; index < module.functions.size(); ++index) {
    const IrFunction &original = module.functions[index];
    SsaFunction function = ssa.functions[index];
    if (std::find(names.begin(), names.end(), original.name) == names.end() || original.isImport ||
        function.blocks.empty() || takesLocalAddress(original) || hasEndTerminator(function)) {
      continue;
    }
    WasmStructuredFunction result;
    IrFunction converted;
    forwardSinglePredecessorParameters(function);
    if (!buildSsaStructure(function, result.structure, error) ||
        !convertSsaFunctionToPsir(function, converted, error, options, &result.layout) ||
        converted.parameterCount != original.parameterCount) {
      continue;
    }
    dropFramesWithoutExits(result.structure.nodes);
    result.structured = true;
    result.ssa = std::move(function);
    module.functions[index] = std::move(converted);
    out[index] = std::move(result);
  }
}

void groupStructuredLocalsByType(IrFunction &function, std::vector<uint8_t> &localTypes) {
  const size_t first = function.parameterCount;
  if (localTypes.size() <= first + 1) {
    return;
  }
  const auto rank = [](uint8_t type) {
    switch (type) {
    case WasmTypeI64:
    case WasmTypeSlot:
      return 0;
    case WasmTypeF64:
      return 1;
    case WasmTypeF32:
      return 2;
    default:
      return 3;
    }
  };
  std::vector<size_t> order;
  for (size_t index = first; index < localTypes.size(); ++index) {
    order.push_back(index);
  }
  std::stable_sort(order.begin(), order.end(), [&](size_t left, size_t right) {
    return rank(localTypes[left]) < rank(localTypes[right]);
  });
  std::vector<uint64_t> renumbered(localTypes.size());
  std::vector<uint8_t> types = localTypes;
  for (size_t index = 0; index < first; ++index) {
    renumbered[index] = index;
  }
  for (size_t position = 0; position < order.size(); ++position) {
    renumbered[order[position]] = first + position;
    types[first + position] = localTypes[order[position]];
  }
  for (IrInstruction &instruction : function.instructions) {
    if ((instruction.op == IrOpcode::LoadLocal || instruction.op == IrOpcode::StoreLocal ||
         instruction.op == IrOpcode::FileReadByte) &&
        instruction.imm < renumbered.size()) {
      instruction.imm = renumbered[instruction.imm];
    }
  }
  localTypes = std::move(types);
}

bool emitStructuredBody(const IrFunction &function,
                        const WasmStructuredFunction &structured,
                        WasmLocalLayout &localLayout,
                        const std::vector<WasmFunctionType> &functionTypes,
                        const WasmRuntimeContext &runtime,
                        std::vector<uint8_t> &out,
                        std::string &error,
                        bool *endsInReturn) {
  StructuredEmitter emitter(function, structured, localLayout, functionTypes, runtime, out, error);
  if (!emitter.emit(structured.structure.nodes)) {
    return false;
  }
  if (endsInReturn != nullptr) {
    const Nodes &nodes = structured.structure.nodes;
    *endsInReturn = !nodes.empty() && nodes.back().kind == Kind::Terminate;
  }
  return true;
}

} // namespace primec
