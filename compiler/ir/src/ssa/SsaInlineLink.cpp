#include "primec/ir/ssa/SsaInlineLink.h"

#include "primec/ir/IrOperandTable.h"
#include "primec/ir/ssa/SsaFromPsir.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace primec {
namespace {

constexpr size_t NotMerged = std::numeric_limits<size_t>::max();

// ---------------------------------------------------------------------------
// Leaf inlining helpers (matching IrInliner.cpp semantics on SsaModule)
// ---------------------------------------------------------------------------

bool isCallOpcode(IrOpcode op) {
  return op == IrOpcode::Call || op == IrOpcode::CallVoid || op == IrOpcode::CallIndirect ||
         op == IrOpcode::CallIndirectVoid || op == IrOpcode::TaskSpawn;
}

bool isReturnTerminator(SsaTerminatorKind kind) {
  return kind == SsaTerminatorKind::Ret || kind == SsaTerminatorKind::RetVoid;
}

bool hasCallInstruction(const SsaFunction &function) {
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Op && isCallOpcode(inst.op)) {
        return true;
      }
    }
  }
  return false;
}

bool isLeafInlineable(const SsaFunction &function) {
  if (function.isImport || function.blocks.size() != 1) {
    return false;
  }
  if (function.computeInfo.isCompute || function.computeDispatchInfo.isDispatchWrapper ||
      function.name == "/__ps_gpu_sync" || function.name == "/__ps_gpu_atomic_add_f32" ||
      function.name == "/__ps_gpu_atomic_add_i32" || function.name == "/__ps_gpu_has_raytracing" ||
      function.name == "/__ps_gpu_accel_intersect_triangles") {
    return false;
  }
  const SsaBlock &entry = function.blocks[0];
  if (entry.params.size() != function.parameterTypes.size()) {
    return false;
  }
  if (!isReturnTerminator(entry.terminator.kind)) {
    return false;
  }
  return !hasCallInstruction(function);
}

uint64_t computeLocalCount(const SsaFunction &function) {
  uint64_t count = function.parameterTypes.size();
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Op && irOperandClass(inst.op) == IrOperandClass::Local) {
        const uint64_t required = inst.imm == std::numeric_limits<uint64_t>::max()
                                      ? inst.imm
                                      : inst.imm + 1;
        count = std::max(count, required);
      }
    }
  }
  for (const IrLocalDebugSlot &slot : function.localDebugSlots) {
    count = std::max<uint64_t>(count, uint64_t{slot.slotIndex} + 1);
  }
  return count;
}

void replaceValueUses(SsaFunction &function, SsaValueId from, SsaValueId to) {
  for (SsaBlock &block : function.blocks) {
    for (SsaInstruction &inst : block.instructions) {
      for (SsaValueId &operand : inst.operands) {
        if (operand == from) {
          operand = to;
        }
      }
    }
    SsaTerminator &term = block.terminator;
    if (term.value == from) {
      term.value = to;
    }
    for (SsaBranchTarget *edge : {&term.onTrue, &term.onFalse}) {
      for (SsaValueId &arg : edge->args) {
        if (arg == from) {
          arg = to;
        }
      }
    }
  }
}

void refreshBlockValueIndices(SsaFunction &function, SsaBlockId blockId) {
  SsaBlock &block = function.blocks[blockId];
  for (uint32_t i = 0; i < block.instructions.size(); ++i) {
    const SsaValueId result = block.instructions[i].result;
    if (result != SsaNoValue) {
      function.values[result].isBlockParam = false;
      function.values[result].block = blockId;
      function.values[result].index = i;
    }
  }
}

void compactFunctionValues(SsaFunction &function) {
  std::vector<bool> defined(function.values.size(), false);
  for (const SsaBlock &block : function.blocks) {
    for (const SsaValueId param : block.params) {
      if (param < defined.size()) {
        defined[param] = true;
      }
    }
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.result != SsaNoValue && inst.result < defined.size()) {
        defined[inst.result] = true;
      }
    }
  }

  std::vector<SsaValueId> remap(function.values.size(), SsaNoValue);
  std::vector<SsaValue> newValues;
  newValues.reserve(function.values.size());
  for (size_t i = 0; i < function.values.size(); ++i) {
    if (defined[i]) {
      remap[i] = static_cast<SsaValueId>(newValues.size());
      newValues.push_back(function.values[i]);
    }
  }
  if (newValues.size() == function.values.size()) {
    return;
  }

  for (SsaBlock &block : function.blocks) {
    for (SsaValueId &param : block.params) {
      param = remap[param];
    }
    for (SsaInstruction &inst : block.instructions) {
      for (SsaValueId &operand : inst.operands) {
        if (operand != SsaNoValue) {
          operand = remap[operand];
        }
      }
      if (inst.result != SsaNoValue) {
        inst.result = remap[inst.result];
      }
    }
    SsaTerminator &term = block.terminator;
    if (term.value != SsaNoValue) {
      term.value = remap[term.value];
    }
    for (SsaBranchTarget *edge : {&term.onTrue, &term.onFalse}) {
      for (SsaValueId &arg : edge->args) {
        if (arg != SsaNoValue) {
          arg = remap[arg];
        }
      }
    }
  }
  function.values = std::move(newValues);
}

bool inlineLeafCallSite(SsaFunction &caller,
                        SsaBlockId blockId,
                        size_t callIndex,
                        const SsaFunction &callee,
                        uint64_t localBase,
                        size_t &insertedCount,
                        std::string &error) {
  insertedCount = 0;
  const SsaInstruction call = caller.blocks[blockId].instructions[callIndex];
  const SsaBlock &calleeBlock = callee.blocks[0];
  if (call.operands.size() != callee.parameterTypes.size()) {
    error = "IR inlining operand count mismatch";
    return false;
  }

  std::vector<SsaInstruction> spliced;
  spliced.reserve(calleeBlock.instructions.size() + call.operands.size() + 2);

  std::vector<SsaValueId> valMap(callee.values.size(), SsaNoValue);
  for (size_t p = 0; p < callee.parameterTypes.size(); ++p) {
    const SsaValueId arg = call.operands[p];
    if (arg == SsaNoValue || arg >= caller.values.size()) {
      error = "IR inlining encountered invalid argument value";
      return false;
    }
    const SsaType expectedType = callee.parameterTypes[p];
    if (caller.values[arg].type == expectedType) {
      valMap[calleeBlock.params[p]] = arg;
    } else {
      SsaInstruction castInst;
      castInst.kind = SsaInstructionKind::Cast;
      castInst.debugId = call.debugId;
      castInst.operands = {arg};
      castInst.result = caller.addValue(expectedType, false, blockId, 0);
      valMap[calleeBlock.params[p]] = castInst.result;
      spliced.push_back(std::move(castInst));
    }
  }

  for (const SsaInstruction &src : calleeBlock.instructions) {
    SsaInstruction cloned = src;
    if (cloned.kind == SsaInstructionKind::Op &&
        irOperandClass(cloned.op) == IrOperandClass::Local) {
      if (cloned.imm > (std::numeric_limits<uint64_t>::max() - localBase)) {
        error = "IR inlining local index overflow";
        return false;
      }
      cloned.imm += localBase;
    }
    for (SsaValueId &operand : cloned.operands) {
      if (operand == SsaNoValue || operand >= valMap.size() || valMap[operand] == SsaNoValue) {
        error = "IR inlining encountered unmapped callee value";
        return false;
      }
      operand = valMap[operand];
    }
    if (cloned.result != SsaNoValue) {
      if (cloned.result >= callee.values.size()) {
        error = "IR inlining encountered out-of-range callee result";
        return false;
      }
      const SsaValueId newResult = caller.addValue(callee.values[cloned.result].type, false, blockId, 0);
      valMap[cloned.result] = newResult;
      cloned.result = newResult;
    }
    spliced.push_back(std::move(cloned));
  }

  const bool pushReturnValue = call.op == IrOpcode::Call;
  SsaValueId replacement = SsaNoValue;
  const SsaTerminator &term = calleeBlock.terminator;
  if (term.kind == SsaTerminatorKind::Ret) {
    if (term.value == SsaNoValue || term.value >= valMap.size() ||
        valMap[term.value] == SsaNoValue) {
      error = "IR inlining encountered invalid callee return value";
      return false;
    }
    if (pushReturnValue) {
      if (call.result == SsaNoValue || call.result >= caller.values.size()) {
        error = "IR inlining Call instruction has no result value";
        return false;
      }
      replacement = valMap[term.value];
      const SsaType wantType = caller.values[call.result].type;
      if (caller.values[replacement].type != wantType) {
        SsaInstruction castInst;
        castInst.kind = SsaInstructionKind::Cast;
        castInst.debugId = term.debugId != 0 ? term.debugId : call.debugId;
        castInst.operands = {replacement};
        castInst.result = caller.addValue(wantType, false, blockId, 0);
        replacement = castInst.result;
        spliced.push_back(std::move(castInst));
      }
    }
  } else if (term.kind == SsaTerminatorKind::RetVoid) {
    if (pushReturnValue) {
      if (call.result == SsaNoValue || call.result >= caller.values.size()) {
        error = "IR inlining Call instruction has no result value";
        return false;
      }
      SsaInstruction pushZero;
      pushZero.kind = SsaInstructionKind::Op;
      pushZero.op = IrOpcode::PushI32;
      pushZero.imm = 0;
      pushZero.debugId = term.debugId;
      pushZero.result = caller.addValue(SsaType::I32, false, blockId, 0);
      replacement = pushZero.result;
      spliced.push_back(std::move(pushZero));

      const SsaType wantType = caller.values[call.result].type;
      if (wantType != SsaType::I32) {
        SsaInstruction castInst;
        castInst.kind = SsaInstructionKind::Cast;
        castInst.debugId = term.debugId;
        castInst.operands = {replacement};
        castInst.result = caller.addValue(wantType, false, blockId, 0);
        replacement = castInst.result;
        spliced.push_back(std::move(castInst));
      }
    }
  } else {
    error = "IR inlining requires callee to end with return";
    return false;
  }

  auto &instructions = caller.blocks[blockId].instructions;
  insertedCount = spliced.size();
  instructions.erase(instructions.begin() + static_cast<std::ptrdiff_t>(callIndex));
  instructions.insert(instructions.begin() + static_cast<std::ptrdiff_t>(callIndex),
                      std::make_move_iterator(spliced.begin()),
                      std::make_move_iterator(spliced.end()));
  refreshBlockValueIndices(caller, blockId);

  if (replacement != SsaNoValue) {
    replaceValueUses(caller, call.result, replacement);
  }
  return true;
}

// ---------------------------------------------------------------------------
// Linking helpers (matching IrLinker.cpp / IrForeignLink.cpp semantics)
// ---------------------------------------------------------------------------

struct SsaLinkMaps {
  std::vector<size_t> functions;
  std::vector<bool> copyFunction;
  std::vector<size_t> hostImports;
  std::vector<size_t> foreignImports;
  std::vector<uint64_t> strings;
  uint32_t debugShift = 0;
};

bool sameField(const IrStructField &a, const IrStructField &b) {
  return a.name == b.name && a.envelope == b.envelope && a.offsetBytes == b.offsetBytes &&
         a.sizeBytes == b.sizeBytes && a.alignmentBytes == b.alignmentBytes &&
         a.paddingKind == b.paddingKind && a.category == b.category &&
         a.visibility == b.visibility && a.isStatic == b.isStatic;
}

bool sameLayout(const IrStructLayout &a, const IrStructLayout &b) {
  return a.name == b.name && a.totalSizeBytes == b.totalSizeBytes &&
         a.alignmentBytes == b.alignmentBytes &&
         std::equal(a.fields.begin(), a.fields.end(), b.fields.begin(), b.fields.end(), sameField);
}

bool sameHostSignature(const IrHostImport &a, const IrHostImport &b) {
  return a.name == b.name && a.parameters == b.parameters && a.returnKind == b.returnKind;
}

std::set<std::string> splitCommaList(const std::string &text) {
  std::set<std::string> parts;
  size_t start = 0;
  while (start <= text.size()) {
    const size_t end = text.find(',', start);
    const size_t stop = end == std::string::npos ? text.size() : end;
    if (stop > start) {
      parts.insert(text.substr(start, stop - start));
    }
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  return parts;
}

std::string mergeCommaList(const std::string &a, const std::string &b) {
  std::set<std::string> parts = splitCommaList(a);
  const std::set<std::string> more = splitCommaList(b);
  parts.insert(more.begin(), more.end());
  std::string out;
  for (const std::string &part : parts) {
    out += out.empty() ? "" : ",";
    out += part;
  }
  return out;
}

std::string foreignSignatureText(const IrForeignImport &import) {
  std::string text = "(";
  for (size_t i = 0; i < import.parameters.size(); ++i) {
    text += (i == 0 ? "" : ", ");
    text += irForeignValueKindName(import.parameters[i]);
    if (i < import.parameterPointees.size() && !import.parameterPointees[i].empty()) {
      text += "<" + import.parameterPointees[i] + ">";
    }
  }
  return text + ") -> " + irForeignValueKindName(import.returnKind);
}

bool sameForeignFunction(const IrForeignImport &a, const IrForeignImport &b) {
  auto pointees = [](const IrForeignImport &import) {
    std::vector<std::string> list = import.parameterPointees;
    list.resize(import.parameters.size());
    return list;
  };
  return a.abi == b.abi && a.symbol == b.symbol && a.threading == b.threading &&
         a.parameters == b.parameters && pointees(a) == pointees(b) && a.returnKind == b.returnKind;
}

bool mergeStructLayouts(SsaModule &module, const SsaModule &library, std::string &error) {
  std::unordered_map<std::string, size_t> byName;
  for (size_t index = 0; index < module.structLayouts.size(); ++index) {
    byName.emplace(module.structLayouts[index].name, index);
  }
  for (const IrStructLayout &layout : library.structLayouts) {
    const auto found = byName.find(layout.name);
    if (found == byName.end()) {
      byName.emplace(layout.name, module.structLayouts.size());
      module.structLayouts.push_back(layout);
    } else if (!sameLayout(module.structLayouts[found->second], layout)) {
      error = "struct layout of " + layout.name + " differs between the modules";
      return false;
    }
  }
  return true;
}

bool mergeHostImports(SsaModule &module,
                      const SsaModule &library,
                      const std::vector<bool> *used,
                      SsaLinkMaps &maps,
                      std::string &error) {
  std::unordered_map<std::string, size_t> byName;
  for (size_t index = 0; index < module.hostImports.size(); ++index) {
    byName.emplace(module.hostImports[index].name, index);
  }
  for (size_t at = 0; at < library.hostImports.size(); ++at) {
    const IrHostImport &import = library.hostImports[at];
    if (used != nullptr && !(*used)[at]) {
      maps.hostImports.push_back(NotMerged);
      continue;
    }
    const auto found = byName.find(import.name);
    if (found == byName.end()) {
      byName.emplace(import.name, module.hostImports.size());
      maps.hostImports.push_back(module.hostImports.size());
      module.hostImports.push_back(import);
    } else if (!sameHostSignature(module.hostImports[found->second], import)) {
      error = "host import " + import.name + " has two signatures";
      return false;
    } else {
      maps.hostImports.push_back(found->second);
    }
  }
  return true;
}

bool mergeForeignImports(SsaModule &module,
                         const SsaModule &library,
                         const std::vector<bool> *used,
                         std::vector<size_t> &map,
                         std::string &error) {
  std::map<std::pair<std::string, std::string>, size_t> byName;
  for (size_t index = 0; index < module.foreignImports.size(); ++index) {
    byName.emplace(
        std::make_pair(module.foreignImports[index].abi, module.foreignImports[index].symbol),
        index);
  }
  for (size_t at = 0; at < library.foreignImports.size(); ++at) {
    const IrForeignImport &import = library.foreignImports[at];
    if (used != nullptr && !(*used)[at]) {
      map.push_back(NotMerged);
      continue;
    }
    const auto key = std::make_pair(import.abi, import.symbol);
    const auto found = byName.find(key);
    if (found == byName.end()) {
      byName.emplace(key, module.foreignImports.size());
      map.push_back(module.foreignImports.size());
      module.foreignImports.push_back(import);
      continue;
    }
    IrForeignImport &existing = module.foreignImports[found->second];
    if (!sameForeignFunction(existing, import)) {
      std::string first = foreignSignatureText(existing);
      std::string second = foreignSignatureText(import);
      if (second < first) {
        std::swap(first, second);
      }
      error = "foreign import " + import.symbol + " (abi " + import.abi +
              ") has two signatures: " + first + " and " + second;
      return false;
    }
    existing.lib = mergeCommaList(existing.lib, import.lib);
    existing.header = mergeCommaList(existing.header, import.header);
    map.push_back(found->second);
  }
  return true;
}

bool isSharedFunction(const IrLinkOptions *options, const std::string &name) {
  if (options == nullptr) {
    return false;
  }
  for (const std::string &root : options->sharedRoots) {
    if (name.size() > root.size() && name.compare(0, root.size(), root) == 0 &&
        name[root.size()] == '/') {
      return true;
    }
  }
  return false;
}

bool isInstantiationName(const std::string &name) {
  size_t at = name.find("__t");
  while (at != std::string::npos) {
    size_t end = at + 3;
    while (end < name.size() && std::isxdigit(static_cast<unsigned char>(name[end])) != 0) {
      ++end;
    }
    if (end - (at + 3) >= 8 && (end == name.size() || name[end] == '/')) {
      return true;
    }
    at = name.find("__t", at + 3);
  }
  return false;
}

const std::string *stringOf(const SsaModule &module, uint64_t index) {
  return index < module.stringTable.size() ? &module.stringTable[static_cast<size_t>(index)]
                                           : nullptr;
}

bool sameStringOperand(const SsaModule &a, uint64_t left, const SsaModule &b, uint64_t right) {
  const std::string *first = stringOf(a, left);
  const std::string *second = stringOf(b, right);
  return first != nullptr && second != nullptr && *first == *second;
}

bool sameSsaInstruction(const SsaModule &moduleA,
                        const SsaInstruction &a,
                        const SsaModule &moduleB,
                        const SsaInstruction &b) {
  if (a.kind != b.kind || a.operands != b.operands || a.result != b.result) {
    return false;
  }
  if (a.kind == SsaInstructionKind::Cast) {
    return true;
  }
  if (a.op != b.op || a.isStringLiteral != b.isStringLiteral) {
    return false;
  }
  switch (irOperandClass(a.op)) {
  case IrOperandClass::Function:
    return a.imm < moduleA.functions.size() && b.imm < moduleB.functions.size() &&
           moduleA.functions[static_cast<size_t>(a.imm)].name ==
               moduleB.functions[static_cast<size_t>(b.imm)].name;
  case IrOperandClass::HostImport:
    return a.imm < moduleA.hostImports.size() && b.imm < moduleB.hostImports.size() &&
           moduleA.hostImports[static_cast<size_t>(a.imm)].name ==
               moduleB.hostImports[static_cast<size_t>(b.imm)].name;
  case IrOperandClass::ForeignImport:
    return a.imm < moduleA.foreignImports.size() && b.imm < moduleB.foreignImports.size() &&
           sameForeignFunction(moduleA.foreignImports[static_cast<size_t>(a.imm)],
                               moduleB.foreignImports[static_cast<size_t>(b.imm)]);
  case IrOperandClass::String:
    return sameStringOperand(moduleA, a.imm, moduleB, b.imm);
  case IrOperandClass::PrintString:
    return decodePrintFlags(a.imm) == decodePrintFlags(b.imm) &&
           sameStringOperand(
               moduleA, decodePrintStringIndex(a.imm), moduleB, decodePrintStringIndex(b.imm));
  case IrOperandClass::Constant:
    return a.isStringLiteral ? sameStringOperand(moduleA, a.imm, moduleB, b.imm) : a.imm == b.imm;
  default:
    return a.imm == b.imm;
  }
}

bool sameBranchTarget(const SsaBranchTarget &a, const SsaBranchTarget &b) {
  return a.block == b.block && a.args == b.args;
}

bool sameTerminator(const SsaTerminator &a, const SsaTerminator &b) {
  return a.kind == b.kind && a.value == b.value && a.imm == b.imm &&
         sameBranchTarget(a.onTrue, b.onTrue) && sameBranchTarget(a.onFalse, b.onFalse);
}

bool sameSsaFunction(const SsaModule &moduleA,
                     const SsaFunction &a,
                     const SsaModule &moduleB,
                     const SsaFunction &b) {
  if (a.parameterTypes != b.parameterTypes || a.returnType != b.returnType ||
      a.values.size() != b.values.size() || a.blocks.size() != b.blocks.size()) {
    return false;
  }
  for (size_t v = 0; v < a.values.size(); ++v) {
    if (a.values[v].type != b.values[v].type || a.values[v].isBlockParam != b.values[v].isBlockParam ||
        a.values[v].block != b.values[v].block || a.values[v].index != b.values[v].index) {
      return false;
    }
  }
  for (size_t bi = 0; bi < a.blocks.size(); ++bi) {
    const SsaBlock &ba = a.blocks[bi];
    const SsaBlock &bb = b.blocks[bi];
    if (ba.params != bb.params || ba.instructions.size() != bb.instructions.size() ||
        !sameTerminator(ba.terminator, bb.terminator)) {
      return false;
    }
    for (size_t ii = 0; ii < ba.instructions.size(); ++ii) {
      if (!sameSsaInstruction(moduleA, ba.instructions[ii], moduleB, bb.instructions[ii])) {
        return false;
      }
    }
  }
  return true;
}

bool mergeFunctionSlots(SsaModule &module,
                        const SsaModule &library,
                        const IrLinkOptions *options,
                        SsaLinkMaps &maps,
                        std::string &error) {
  std::unordered_map<std::string, size_t> byName;
  for (size_t index = 0; index < module.functions.size(); ++index) {
    byName.emplace(module.functions[index].name, index);
  }
  for (const SsaFunction &function : library.functions) {
    if (options != nullptr && options->onlyFunctions != nullptr &&
        options->onlyFunctions->count(function.name) == 0) {
      maps.functions.push_back(NotMerged);
      maps.copyFunction.push_back(false);
      continue;
    }
    const auto found = byName.find(function.name);
    if (found == byName.end()) {
      byName.emplace(function.name, module.functions.size());
      maps.functions.push_back(module.functions.size());
      maps.copyFunction.push_back(true);
      SsaFunction stub;
      stub.name = function.name;
      stub.parameterTypes = function.parameterTypes;
      stub.returnType = function.returnType;
      stub.isImport = function.isImport;
      stub.importLibrary = function.importLibrary;
      module.functions.push_back(std::move(stub));
      continue;
    }
    SsaFunction &existing = module.functions[found->second];
    if (existing.parameterTypes.size() != function.parameterTypes.size()) {
      error = "function " + function.name + " takes " +
              std::to_string(existing.parameterTypes.size()) + " parameters in one module and " +
              std::to_string(function.parameterTypes.size()) + " in the other";
      return false;
    }
    if (!existing.isImport && !function.isImport) {
      if (isSharedFunction(options, function.name)) {
        maps.functions.push_back(found->second);
        maps.copyFunction.push_back(false);
        continue;
      }
      if (isInstantiationName(function.name)) {
        if (!sameSsaFunction(module, existing, library, function)) {
          error = "instantiation " + function.name + " differs between the modules";
          return false;
        }
        maps.functions.push_back(found->second);
        maps.copyFunction.push_back(false);
        continue;
      }
      error = "duplicate definition of " + function.name;
      return false;
    }
    maps.functions.push_back(found->second);
    maps.copyFunction.push_back(existing.isImport && !function.isImport);
  }
  return true;
}

uint32_t maxDebugId(const SsaModule &module) {
  uint32_t most = 0;
  for (const IrInstructionSourceMapEntry &entry : module.instructionSourceMap) {
    most = std::max(most, entry.debugId);
  }
  for (const SsaFunction &function : module.functions) {
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        most = std::max(most, inst.debugId);
      }
      most = std::max(most, block.terminator.debugId);
    }
  }
  return most;
}

bool failRelocation(const SsaFunction &function, const char *what, std::string &error) {
  error = std::string("invalid ") + what + " in " + function.name + " of the library";
  return false;
}

bool relocateInstruction(SsaInstruction &inst,
                         const SsaModule &library,
                         const SsaFunction &function,
                         const SsaLinkMaps &maps,
                         std::string &error) {
  if (inst.kind != SsaInstructionKind::Op) {
    return true;
  }
  switch (irOperandClass(inst.op)) {
  case IrOperandClass::Function:
    if (inst.imm >= maps.functions.size() ||
        maps.functions[static_cast<size_t>(inst.imm)] == NotMerged) {
      return failRelocation(function, "function index", error);
    }
    inst.imm = maps.functions[static_cast<size_t>(inst.imm)];
    return true;
  case IrOperandClass::HostImport:
    if (inst.imm >= maps.hostImports.size() ||
        maps.hostImports[static_cast<size_t>(inst.imm)] == NotMerged) {
      return failRelocation(function, "host import index", error);
    }
    inst.imm = maps.hostImports[static_cast<size_t>(inst.imm)];
    return true;
  case IrOperandClass::String:
    if (inst.imm >= library.stringTable.size()) {
      return failRelocation(function, "string index", error);
    }
    inst.imm = maps.strings[static_cast<size_t>(inst.imm)];
    return true;
  case IrOperandClass::PrintString:
    if (decodePrintStringIndex(inst.imm) >= library.stringTable.size()) {
      return failRelocation(function, "string index", error);
    }
    inst.imm = encodePrintStringImm(
        maps.strings[static_cast<size_t>(decodePrintStringIndex(inst.imm))],
        decodePrintFlags(inst.imm));
    return true;
  case IrOperandClass::Constant:
    if (inst.isStringLiteral) {
      if (inst.imm >= library.stringTable.size()) {
        return failRelocation(function, "string index", error);
      }
      inst.imm = maps.strings[static_cast<size_t>(inst.imm)];
      if (inst.op == IrOpcode::PushI32 &&
          inst.imm > static_cast<uint64_t>(std::numeric_limits<int32_t>::max())) {
        error = "string index of " + function.name + " does not fit a PushI32 after the link";
        return false;
      }
    }
    return true;
  case IrOperandClass::None:
  case IrOperandClass::Local:
  case IrOperandClass::Jump:
  case IrOperandClass::PrintFlags:
  case IrOperandClass::Width:
  case IrOperandClass::ExitCode:
  case IrOperandClass::ParameterCount:
  case IrOperandClass::MemoryKind:
  case IrOperandClass::Simd:
    return true;
  case IrOperandClass::ForeignImport:
    if (inst.imm >= maps.foreignImports.size() ||
        maps.foreignImports[static_cast<size_t>(inst.imm)] == NotMerged) {
      return failRelocation(function, "foreign import index", error);
    }
    inst.imm = maps.foreignImports[static_cast<size_t>(inst.imm)];
    return true;
  case IrOperandClass::Unclassified:
    break;
  }
  error = "unclassified opcode in " + function.name + " of the library";
  return false;
}

bool relocateFunction(const SsaModule &library,
                      const SsaFunction &function,
                      const SsaLinkMaps &maps,
                      SsaFunction &out,
                      std::string &error) {
  out = function;
  if (function.isImport) {
    return true;
  }
  for (SsaBlock &block : out.blocks) {
    for (SsaInstruction &inst : block.instructions) {
      if (!relocateInstruction(inst, library, function, maps, error)) {
        return false;
      }
      if (inst.debugId != 0) {
        inst.debugId += maps.debugShift;
      }
    }
    if (block.terminator.debugId != 0) {
      block.terminator.debugId += maps.debugShift;
    }
  }
  return true;
}

struct SsaLibraryUse {
  std::vector<bool> hostImports;
  std::vector<bool> foreignImports;
  std::vector<bool> strings;
  std::unordered_set<uint32_t> debugIds;
};

SsaLibraryUse collectLibraryUse(const SsaModule &library, const SsaLinkMaps &maps) {
  SsaLibraryUse use;
  use.hostImports.assign(library.hostImports.size(), false);
  use.foreignImports.assign(library.foreignImports.size(), false);
  use.strings.assign(library.stringTable.size(), false);
  const auto markString = [&](uint64_t index) {
    if (index < use.strings.size()) {
      use.strings[static_cast<size_t>(index)] = true;
    }
  };
  for (size_t index = 0; index < library.functions.size(); ++index) {
    if (!maps.copyFunction[index]) {
      continue;
    }
    for (const SsaBlock &block : library.functions[index].blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.debugId != 0) {
          use.debugIds.insert(inst.debugId);
        }
        if (inst.kind != SsaInstructionKind::Op) {
          continue;
        }
        switch (irOperandClass(inst.op)) {
        case IrOperandClass::HostImport:
          if (inst.imm < use.hostImports.size()) {
            use.hostImports[static_cast<size_t>(inst.imm)] = true;
          }
          break;
        case IrOperandClass::ForeignImport:
          if (inst.imm < use.foreignImports.size()) {
            use.foreignImports[static_cast<size_t>(inst.imm)] = true;
          }
          break;
        case IrOperandClass::String:
          markString(inst.imm);
          break;
        case IrOperandClass::PrintString:
          markString(decodePrintStringIndex(inst.imm));
          break;
        case IrOperandClass::Constant:
          if (inst.isStringLiteral) {
            markString(inst.imm);
          }
          break;
        default:
          break;
        }
      }
      if (block.terminator.debugId != 0) {
        use.debugIds.insert(block.terminator.debugId);
      }
    }
  }
  return use;
}

} // namespace

bool inlineSsaModuleCalls(SsaModule &module, std::string &error) {
  error.clear();
  if (module.functions.empty()) {
    return true;
  }

  const size_t functionCount = module.functions.size();
  std::vector<uint64_t> localCounts(functionCount, 0);
  std::vector<bool> leafInlineable(functionCount, false);
  for (size_t index = 0; index < functionCount; ++index) {
    localCounts[index] = computeLocalCount(module.functions[index]);
    leafInlineable[index] = isLeafInlineable(module.functions[index]);
  }

  const size_t maxPasses = functionCount * 2 + 1;
  for (size_t pass = 0; pass < maxPasses; ++pass) {
    bool changedInPass = false;

    for (size_t functionIndex = 0; functionIndex < functionCount; ++functionIndex) {
      SsaFunction &function = module.functions[functionIndex];
      if (function.isImport || function.blocks.empty()) {
        continue;
      }
      uint64_t nextLocal = localCounts[functionIndex];
      bool changedFunction = false;

      for (SsaBlockId blockId = 0; blockId < function.blocks.size(); ++blockId) {
        size_t instIndex = 0;
        while (instIndex < function.blocks[blockId].instructions.size()) {
          const SsaInstruction &instruction = function.blocks[blockId].instructions[instIndex];
          if (instruction.kind != SsaInstructionKind::Op ||
              (instruction.op != IrOpcode::Call && instruction.op != IrOpcode::CallVoid)) {
            ++instIndex;
            continue;
          }
          if (instruction.imm >= functionCount) {
            std::ostringstream out;
            out << "IR inlining encountered invalid call target " << instruction.imm << " in "
                << function.name;
            error = out.str();
            return false;
          }

          const size_t calleeIndex = static_cast<size_t>(instruction.imm);
          if (calleeIndex == functionIndex || !leafInlineable[calleeIndex]) {
            ++instIndex;
            continue;
          }

          if (localCounts[calleeIndex] > (std::numeric_limits<uint64_t>::max() - nextLocal)) {
            std::ostringstream out;
            out << "IR inlining failed for " << module.functions[calleeIndex].name
                << ": IR inlining local index overflow";
            error = out.str();
            return false;
          }

          size_t insertedCount = 0;
          if (!inlineLeafCallSite(function,
                                  blockId,
                                  instIndex,
                                  module.functions[calleeIndex],
                                  nextLocal,
                                  insertedCount,
                                  error)) {
            std::ostringstream out;
            out << "IR inlining failed for " << module.functions[calleeIndex].name << ": " << error;
            error = out.str();
            return false;
          }
          nextLocal += localCounts[calleeIndex];
          changedFunction = true;
          instIndex += insertedCount;
        }
      }

      if (changedFunction) {
        compactFunctionValues(function);
        localCounts[functionIndex] = nextLocal;
        leafInlineable[functionIndex] = isLeafInlineable(function);
        changedInPass = true;
      }
    }

    if (!changedInPass) {
      break;
    }
  }

  return true;
}

bool linkSsaModule(SsaModule &module,
                   const SsaModule &library,
                   std::string &error,
                   const IrLinkOptions *options) {
  error.clear();
  if (!library.stringPushesMarked) {
    error = "the library was written before IR schema v39 and does not mark its string literals; "
            "rebuild it";
    return false;
  }

  SsaModule merged = module;
  SsaLinkMaps maps;
  maps.debugShift = maxDebugId(merged);
  if (maps.debugShift > std::numeric_limits<uint32_t>::max() - maxDebugId(library)) {
    error = "too many debug ids to link";
    return false;
  }

  const bool onlyUsed = options != nullptr && options->onlyFunctions != nullptr;
  if (!mergeStructLayouts(merged, library, error) ||
      !mergeFunctionSlots(merged, library, options, maps, error)) {
    return false;
  }

  const SsaLibraryUse use = collectLibraryUse(library, maps);
  if (!mergeHostImports(merged, library, onlyUsed ? &use.hostImports : nullptr, maps, error)) {
    return false;
  }
  if (!mergeForeignImports(
          merged, library, onlyUsed ? &use.foreignImports : nullptr, maps.foreignImports, error)) {
    return false;
  }

  std::vector<std::string> addedStrings;
  for (size_t at = 0; at < library.stringTable.size(); ++at) {
    if (onlyUsed && !use.strings[at]) {
      maps.strings.push_back(0);
      continue;
    }
    maps.strings.push_back(merged.stringTable.size() + addedStrings.size());
    addedStrings.push_back(library.stringTable[at]);
  }

  for (size_t index = 0; index < library.functions.size(); ++index) {
    if (!maps.copyFunction[index]) {
      continue;
    }
    if (!relocateFunction(library,
                          library.functions[index],
                          maps,
                          merged.functions[maps.functions[index]],
                          error)) {
      return false;
    }
  }

  // Reconcile existing call sites whose imported callee resolved to a
  // definition with different inferred SSA slot types (common when linking
  // PSIR-converted libraries via `linkSsaModuleFromIr`).
  for (SsaFunction &caller : merged.functions) {
    if (caller.isImport || caller.blocks.empty()) {
      continue;
    }
    bool callerModified = false;
    for (SsaBlockId blockId = 0; blockId < caller.blocks.size(); ++blockId) {
      auto &instructions = caller.blocks[blockId].instructions;
      bool blockModified = false;
      for (size_t i = 0; i < instructions.size(); ++i) {
        SsaInstruction &inst = instructions[i];
        if (inst.kind != SsaInstructionKind::Op ||
            (inst.op != IrOpcode::Call && inst.op != IrOpcode::CallVoid) ||
            inst.imm >= merged.functions.size()) {
          continue;
        }
        const SsaFunction &callee = merged.functions[static_cast<size_t>(inst.imm)];
        if (inst.operands.size() != callee.parameterTypes.size()) {
          continue;
        }
        std::vector<SsaInstruction> preCasts;
        for (size_t p = 0; p < inst.operands.size(); ++p) {
          const SsaValueId opVal = inst.operands[p];
          if (opVal == SsaNoValue || opVal >= caller.values.size()) {
            continue;
          }
          const SsaType wantType = callee.parameterTypes[p];
          if (caller.values[opVal].type != wantType) {
            SsaInstruction castInst;
            castInst.kind = SsaInstructionKind::Cast;
            castInst.debugId = inst.debugId;
            castInst.operands = {opVal};
            castInst.result = caller.addValue(wantType, false, blockId, 0);
            inst.operands[p] = castInst.result;
            preCasts.push_back(std::move(castInst));
          }
        }
        if (!preCasts.empty()) {
          const size_t insertCount = preCasts.size();
          instructions.insert(instructions.begin() + static_cast<std::ptrdiff_t>(i),
                              std::make_move_iterator(preCasts.begin()),
                              std::make_move_iterator(preCasts.end()));
          i += insertCount;
          blockModified = true;
          callerModified = true;
        }
        SsaInstruction &callAfter = instructions[i];
        if (callAfter.op == IrOpcode::Call && callAfter.result != SsaNoValue &&
            callAfter.result < caller.values.size() && callee.returnType != SsaType::Void &&
            caller.values[callAfter.result].type != callee.returnType) {
          const SsaValueId oldRes = callAfter.result;
          const SsaType callerWant = caller.values[oldRes].type;
          const SsaValueId rawRes = caller.addValue(callee.returnType, false, blockId, 0);
          callAfter.result = rawRes;
          SsaInstruction postCast;
          postCast.kind = SsaInstructionKind::Cast;
          postCast.debugId = callAfter.debugId;
          postCast.operands = {rawRes};
          postCast.result = oldRes;
          instructions.insert(instructions.begin() + static_cast<std::ptrdiff_t>(i + 1),
                              std::move(postCast));
          caller.values[oldRes].type = callerWant;
          ++i;
          blockModified = true;
          callerModified = true;
        }
      }
      if (blockModified) {
        refreshBlockValueIndices(caller, blockId);
      }
    }
    (void)callerModified;
  }

  merged.stringTable.insert(merged.stringTable.end(), addedStrings.begin(), addedStrings.end());
  for (IrInstructionSourceMapEntry entry : library.instructionSourceMap) {
    if (onlyUsed && entry.debugId != 0 && use.debugIds.count(entry.debugId) == 0) {
      continue;
    }
    if (entry.debugId != 0) {
      entry.debugId += maps.debugShift;
    }
    merged.instructionSourceMap.push_back(std::move(entry));
  }
  merged.schemaVersion = IrSchemaVersion;
  merged.stringPushesMarked = module.stringPushesMarked && library.stringPushesMarked;
  module = std::move(merged);
  return true;
}

bool linkSsaModuleFromIr(SsaModule &module,
                         const IrModule &libraryIr,
                         std::string &error,
                         const IrLinkOptions *options) {
  error.clear();
  if (!libraryIr.stringPushesMarked) {
    error = "the library was written before IR schema v39 and does not mark its string literals; "
            "rebuild it";
    return false;
  }
  SsaModule librarySsa;
  if (!convertPsirToSsa(libraryIr, librarySsa, error, nullptr, {true})) {
    return false;
  }
  return linkSsaModule(module, librarySsa, error, options);
}

bool checkSsaImportsResolved(const SsaModule &module, std::string &error) {
  for (const SsaFunction &function : module.functions) {
    if (function.isImport) {
      error = "undefined symbol " + function.name + " (library " + function.importLibrary + ")";
      return false;
    }
  }
  return true;
}

} // namespace primec
