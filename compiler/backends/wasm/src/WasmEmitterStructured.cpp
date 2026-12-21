#include "WasmEmitterStructured.h"

#include "primec/ir/ssa/SsaFromPsir.h"

#include <algorithm>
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
  }

  bool emit(const Nodes &nodes) {
    for (const SsaStructureNode &node : nodes) {
      if (node.edgeFrom != SsaNoBlock && !edge(node.edgeFrom, node.edgeIsTrue)) {
        return false;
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
      return true;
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
