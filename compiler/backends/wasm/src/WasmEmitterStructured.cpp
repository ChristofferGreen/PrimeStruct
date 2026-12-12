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
    return emitInstructionRange(
        function_, begin, end, localLayout_, functionTypes_, runtime_, out_, error_);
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
      if (ok) {
        out_.push_back(WasmOpElse);
        ok = emit(node.elseBody);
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
      out_.push_back(WasmOpBr);
      appendU32Leb(node.depth, out_);
      return true;
    case Kind::Terminate:
      return range(layout_.codeEnd[node.block], layout_.codeEnd[node.block] + 1);
    }
    return true;
  }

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
    const SsaFunction &function = ssa.functions[index];
    if (std::find(names.begin(), names.end(), original.name) == names.end() || original.isImport ||
        function.blocks.empty() || takesLocalAddress(original) || hasEndTerminator(function)) {
      continue;
    }
    WasmStructuredFunction result;
    IrFunction converted;
    if (!buildSsaStructure(function, result.structure, error) ||
        !convertSsaFunctionToPsir(function, converted, error, options, &result.layout) ||
        converted.parameterCount != original.parameterCount) {
      continue;
    }
    result.structured = true;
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
