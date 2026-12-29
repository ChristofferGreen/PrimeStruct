#include "WasmEmitterStructured.h"

#include "primec/ir/ssa/SsaFromPsir.h"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace primec {

namespace {

using Kind = SsaStructureNode::Kind;
using Nodes = std::vector<SsaStructureNode>;

// A branch whose jump the structure drops: it leaves the end of the last frame it is in, which the code reaches by
// falling through, so only the edge's stores remain.
constexpr uint32_t FallsThrough = UINT32_MAX;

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

bool endsTheFunction(const Nodes &body) {
  return !body.empty() && body.back().kind == Kind::Terminate;
}

void dropFramesWithoutExits(Nodes &nodes) {
  Nodes result;
  for (SsaStructureNode &node : nodes) {
    dropFramesWithoutExits(node.body);
    dropFramesWithoutExits(node.elseBody);
    if (node.kind == Kind::If && !node.elseBody.empty() && endsTheFunction(node.body) &&
        !leavesToFrame(node.elseBody, 0)) {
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
        function.blocks.empty()) {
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

void structureWasmSsaModule(const SsaModule &ssa,
                            IrModule &outModule,
                            std::vector<WasmStructuredFunction> &out) {
  outModule = {};
  outModule.schemaVersion = ssa.schemaVersion;
  outModule.entryIndex = ssa.entryIndex;
  outModule.stringTable = ssa.stringTable;
  outModule.structLayouts = ssa.structLayouts;
  outModule.instructionSourceMap = ssa.instructionSourceMap;
  outModule.hostImports = ssa.hostImports;
  outModule.foreignImports = ssa.foreignImports;
  outModule.stringPushesMarked = ssa.stringPushesMarked;
  outModule.functions.resize(ssa.functions.size());
  out.assign(ssa.functions.size(), WasmStructuredFunction{});

  SsaToPsirOptions options;
  options.emptyStackBetweenBlocks = true;
  options.argumentsInLocals = true;
  std::string error;
  for (size_t index = 0; index < ssa.functions.size(); ++index) {
    SsaFunction function = ssa.functions[index];
    IrFunction converted;
    if (function.isImport || function.blocks.empty()) {
      (void)convertSsaFunctionToPsir(function, converted, error, options, nullptr);
      outModule.functions[index] = std::move(converted);
      continue;
    }
    WasmStructuredFunction result;
    forwardSinglePredecessorParameters(function);
    if (!buildSsaStructure(function, result.structure, error) ||
        !convertSsaFunctionToPsir(function, converted, error, options, &result.layout)) {
      (void)convertSsaFunctionToPsir(ssa.functions[index], converted, error);
      outModule.functions[index] = std::move(converted);
      continue;
    }
    dropFramesWithoutExits(result.structure.nodes);
    result.structured = true;
    result.ssa = std::move(function);
    outModule.functions[index] = std::move(converted);
    out[index] = std::move(result);
  }
}

void groupStructuredLocalsByType(IrFunction &function,
                                 SsaFunction &ssa,
                                 std::vector<uint8_t> &localTypes) {
  const size_t first = function.parameterCount;
  if (localTypes.size() <= first + 1 || wasmFunctionTakesLocalAddress(function)) {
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
  for (SsaBlock &block : ssa.blocks) {
    for (SsaInstruction &instruction : block.instructions) {
      if (instruction.kind == SsaInstructionKind::Op &&
          (instruction.op == IrOpcode::LoadLocal || instruction.op == IrOpcode::StoreLocal ||
           instruction.op == IrOpcode::FileReadByte) &&
          instruction.imm < renumbered.size()) {
        instruction.imm = renumbered[instruction.imm];
      }
    }
  }
  localTypes = std::move(types);
}

} // namespace primec
