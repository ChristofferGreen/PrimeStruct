#pragma once

#include "primec/ir/Ir.h"

#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace primec::optcpp::compute_msl {

inline constexpr uint64_t ComputeSlotBytes = 16ull;

enum class ComputeValType : uint8_t {
  Void = 0,
  I32,
  U32,
  I64,
  U64,
  F32,
  Bool,
  BufferPtr,
  BufferElemPtr,
};

struct AddrInfo {
  bool isBufferBase = false;
  bool isBufferElem = false;
  uint32_t bufferParamIndex = 0;
  std::string elemIndexExpr; // empty for offset 0 (count header)
  bool isHeader = false;
};

struct ConstInfo {
  bool known = false;
  uint64_t bits = 0;
  ComputeValType type = ComputeValType::I32;
};

inline std::string mslTypeStr(ComputeValType type) {
  switch (type) {
  case ComputeValType::I32:
    return "int";
  case ComputeValType::U32:
    return "uint";
  case ComputeValType::I64:
    return "long";
  case ComputeValType::U64:
    return "ulong";
  case ComputeValType::F32:
    return "float";
  case ComputeValType::Bool:
    return "bool";
  default:
    return "int";
  }
}

inline std::string mslElemTypeStr(IrValueType type) {
  switch (type) {
  case IrValueType::F32:
    return "float";
  case IrValueType::Bool:
    return "int";
  default:
    return "int";
  }
}

inline std::string formatMslFloat(float v) {
  if (v != v) {
    return "NAN";
  }
  if (v == std::numeric_limits<float>::infinity()) {
    return "INFINITY";
  }
  if (v == -std::numeric_limits<float>::infinity()) {
    return "-INFINITY";
  }
  std::ostringstream ss;
  ss << std::setprecision(9) << v;
  std::string s = ss.str();
  if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
      s.find('E') == std::string::npos) {
    s += ".0";
  }
  s += 'f';
  return s;
}

inline std::string valName(SsaValueId id) {
  return "v" + std::to_string(id);
}

inline std::string blockParamName(SsaBlockId blockId, size_t paramIdx) {
  return "bp_" + std::to_string(blockId) + "_" + std::to_string(paramIdx);
}

inline std::string localName(uint64_t slot) {
  return "l" + std::to_string(slot);
}

inline std::string bufName(uint32_t paramIdx) {
  return "ps_buf_" + std::to_string(paramIdx);
}

inline std::string bufCountName(uint32_t paramIdx) {
  return "ps_params.count_" + std::to_string(paramIdx);
}

inline std::string scalarParamName(uint32_t paramIdx) {
  return "ps_params.scalar_" + std::to_string(paramIdx);
}

inline std::string castValue(const std::string &expr, ComputeValType from, ComputeValType to) {
  if (from == to || to == ComputeValType::Void) {
    return expr;
  }
  if (to == ComputeValType::Bool) {
    return from == ComputeValType::F32 ? "((" + expr + ") != 0.0f)" : "((" + expr + ") != 0)";
  }
  if (from == ComputeValType::Bool) {
    if (to == ComputeValType::F32) {
      return "((" + expr + ") ? as_type<float>(1u) : 0.0f)";
    }
    return "(" + mslTypeStr(to) + "((" + expr + ") ? 1 : 0))";
  }
  if (from == ComputeValType::F32) {
    if (to == ComputeValType::I32 || to == ComputeValType::U32) {
      return "as_type<" + mslTypeStr(to) + ">(" + expr + ")";
    }
    if (to == ComputeValType::I64) {
      return "long(as_type<uint>(" + expr + "))";
    }
    if (to == ComputeValType::U64) {
      return "ulong(as_type<uint>(" + expr + "))";
    }
  }
  if (to == ComputeValType::F32) {
    if (from == ComputeValType::I32 || from == ComputeValType::U32) {
      return "as_type<float>(" + expr + ")";
    }
    if (from == ComputeValType::I64 || from == ComputeValType::U64) {
      return "as_type<float>(uint(" + expr + "))";
    }
  }
  return mslTypeStr(to) + "(" + expr + ")";
}

inline ComputeValType valueTypeFromSsa(SsaType type) {
  switch (type) {
  case SsaType::I32:
    return ComputeValType::I32;
  case SsaType::I64:
    return ComputeValType::I64;
  case SsaType::F32:
    return ComputeValType::F32;
  default:
    return ComputeValType::I32;
  }
}

inline ComputeValType valueTypeFromIr(IrValueType type) {
  switch (type) {
  case IrValueType::F32:
    return ComputeValType::F32;
  case IrValueType::Bool:
    return ComputeValType::Bool;
  case IrValueType::I64:
    return ComputeValType::I64;
  case IrValueType::U64:
    return ComputeValType::U64;
  default:
    return ComputeValType::I32;
  }
}

struct ComputeMslSuperblockPlan {
  std::vector<uint32_t> predCount;
  std::vector<size_t> superblockOf;
  std::vector<size_t> superblockEntries;
  std::vector<std::vector<size_t>> chains; // indexed by superblock entry block id
  std::vector<uint8_t> crossSuperblock;

  bool isCrossSuperblock(SsaValueId id) const {
    return id != SsaNoValue && id < crossSuperblock.size() && crossSuperblock[id] != 0;
  }
};

// Groups single-predecessor linear basic-block chains into superblocks and
// identifies which SSA values escape their defining superblock.
inline ComputeMslSuperblockPlan
buildComputeMslSuperblockPlan(const SsaFunction &fn,
                              const std::unordered_map<SsaValueId, AddrInfo> &addrInfo) {
  ComputeMslSuperblockPlan plan;
  const size_t numBlocks = fn.blocks.size();
  const size_t numValues = fn.values.size();
  constexpr size_t kNoBlock = static_cast<size_t>(-1);

  plan.predCount.assign(numBlocks, 0);
  plan.superblockOf.assign(numBlocks, 0);
  plan.chains.resize(numBlocks);
  plan.crossSuperblock.assign(numValues, 0);

  if (numBlocks == 0) {
    return plan;
  }

  // Count incoming edges for each block; block 0 has an implicit entry edge.
  plan.predCount[0] = 1;
  for (size_t b = 0; b < numBlocks; ++b) {
    const auto &term = fn.blocks[b].terminator;
    if (term.kind == SsaTerminatorKind::Br) {
      if (term.onTrue.block < numBlocks) {
        plan.predCount[term.onTrue.block] += 1;
      }
    } else if (term.kind == SsaTerminatorKind::CondBr) {
      if (term.onTrue.block < numBlocks) {
        plan.predCount[term.onTrue.block] += 1;
      }
      if (term.onFalse.block < numBlocks) {
        plan.predCount[term.onFalse.block] += 1;
      }
    }
  }

  // Identify unique single-predecessor fallthrough target for each block.
  std::vector<size_t> chainNext(numBlocks, kNoBlock);
  std::vector<uint8_t> isContinuation(numBlocks, 0);
  for (size_t b = 0; b < numBlocks; ++b) {
    const auto &term = fn.blocks[b].terminator;
    if (term.kind != SsaTerminatorKind::Br) {
      continue;
    }
    const size_t target = term.onTrue.block;
    if (target != 0 && target != b && target < numBlocks && plan.predCount[target] == 1) {
      chainNext[b] = target;
      isContinuation[target] = 1;
    }
  }

  std::vector<uint8_t> visited(numBlocks, 0);
  auto buildChainFrom = [&](size_t entry) {
    if (visited[entry] != 0) {
      return;
    }
    plan.superblockEntries.push_back(entry);
    std::vector<size_t> &chain = plan.chains[entry];
    size_t cur = entry;
    while (cur != kNoBlock && visited[cur] == 0) {
      visited[cur] = 1;
      plan.superblockOf[cur] = entry;
      chain.push_back(cur);
      cur = chainNext[cur];
    }
  };

  // Start chains from natural superblock entries first, preserving ascending order.
  for (size_t b = 0; b < numBlocks; ++b) {
    if (isContinuation[b] == 0) {
      buildChainFrom(b);
    }
  }
  // Handle any unreachable cycles consisting solely of predCount == 1 blocks.
  for (size_t b = 0; b < numBlocks; ++b) {
    if (visited[b] == 0) {
      buildChainFrom(b);
    }
  }

  // Map each instruction-defined SSA value to its defining block.
  std::vector<size_t> defBlock(numValues, kNoBlock);
  for (size_t b = 0; b < numBlocks; ++b) {
    for (const SsaInstruction &inst : fn.blocks[b].instructions) {
      if (inst.result != SsaNoValue && inst.result < numValues) {
        defBlock[inst.result] = b;
      }
    }
  }

  auto markUse = [&](SsaValueId v, size_t uBlock) {
    if (v == SsaNoValue || v >= numValues) {
      return;
    }
    const size_t dBlock = defBlock[v];
    if (dBlock == kNoBlock) {
      return;
    }
    if (plan.superblockOf[dBlock] != plan.superblockOf[uBlock]) {
      plan.crossSuperblock[v] = 1;
    }
  };

  for (size_t b = 0; b < numBlocks; ++b) {
    const SsaBlock &block = fn.blocks[b];
    for (const SsaInstruction &inst : block.instructions) {
      for (const SsaValueId op : inst.operands) {
        markUse(op, b);
      }
    }
    const auto &term = block.terminator;
    if (term.kind == SsaTerminatorKind::Br) {
      for (const SsaValueId arg : term.onTrue.args) {
        markUse(arg, b);
      }
    } else if (term.kind == SsaTerminatorKind::CondBr) {
      markUse(term.value, b);
      for (const SsaValueId arg : term.onTrue.args) {
        markUse(arg, b);
      }
      for (const SsaValueId arg : term.onFalse.args) {
        markUse(arg, b);
      }
    }
  }

  // Propagate cross-superblock liveness backwards through elided address/cast
  // expressions (elemIdxExprs / addrInfo) so any referenced offset value is
  // declared at function scope when consumed in another superblock.
  bool changed = true;
  while (changed) {
    changed = false;
    for (const SsaBlock &block : fn.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.result == SsaNoValue || inst.result >= numValues ||
            plan.crossSuperblock[inst.result] == 0) {
          continue;
        }
        const bool isElidedAddr = (inst.kind == SsaInstructionKind::Cast) ||
                                  (inst.kind == SsaInstructionKind::Op &&
                                   (inst.op == IrOpcode::AddI64 || inst.op == IrOpcode::AddI32));
        if (!isElidedAddr || !addrInfo.contains(inst.result)) {
          continue;
        }
        for (const SsaValueId op : inst.operands) {
          if (op != SsaNoValue && op < numValues && defBlock[op] != kNoBlock &&
              plan.crossSuperblock[op] == 0) {
            plan.crossSuperblock[op] = 1;
            changed = true;
          }
        }
      }
    }
  }

  return plan;
}

} // namespace primec::optcpp::compute_msl
