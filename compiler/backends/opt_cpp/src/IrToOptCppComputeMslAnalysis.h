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

enum class RegionNodeKind : uint8_t {
  Block,      // Emit instructions of blockId
  JumpArgs,   // Emit block-param assignments from srcBlock's edge (useFalseArm) to blockId
  IfElse,     // Emit `if ([!]cond_of_blockId) { thenNodes } [else { elseNodes }]`
  SwitchJump, // Emit `_ps_bb = blockId; continue;`
  Return,     // Emit `return;`
};

struct RegionNode {
  RegionNodeKind kind = RegionNodeKind::Block;
  size_t blockId = 0;
  size_t srcBlock = 0;
  bool useFalseArm = false; // for JumpArgs: false=onTrue, true=onFalse
  bool negateCond = false;  // for IfElse
  std::vector<size_t> thenNodes;
  std::vector<size_t> elseNodes;
};

enum class ValueScopeKind : uint8_t {
  LocalConst = 0,      // const T v = ...; at definition point
  SuperblockScope = 1, // T v = 0; at top of case sbEntry: { ... }
  CrossSuperblock = 2, // T v = 0; at function scope
};

struct ComputeMslSuperblockPlan {
  static constexpr size_t kNoBlock = static_cast<size_t>(-1);

  std::vector<uint8_t> reachable;
  std::vector<size_t> rpoOrder;
  std::vector<size_t> rpoIndex;
  std::vector<uint32_t> predCount;
  std::vector<size_t> superblockOf;
  std::vector<size_t> superblockEntries;
  std::vector<std::vector<size_t>> superblockBlocks; // indexed by superblock entry block id
  std::vector<std::vector<size_t>> superblockRoots;  // top-level RegionNode indices per superblock
  std::vector<RegionNode> nodes;

  // Lexical scope tree for SSA value scoping inside structured if/else trees.
  std::vector<size_t> scopeParent;
  std::vector<size_t> blockScope; // indexed by block id
  std::vector<ValueScopeKind> valueScope;
  std::vector<std::vector<SsaValueId>> superblockScopedValues; // indexed by superblock entry

  // Superblock-local scoping for locals and block params.
  // Value is kNoBlock if unused, a superblock entry if confined to one superblock,
  // or kCrossSuperblockScope if accessed across >= 2 superblocks.
  static constexpr size_t kCrossSuperblockScope = static_cast<size_t>(-2);
  std::unordered_map<uint64_t, size_t> localScope;
  std::vector<size_t> blockParamScope; // indexed by block id (same for all params of a block)

  bool isCrossSuperblock(SsaValueId id) const {
    return id != SsaNoValue && id < valueScope.size() &&
           valueScope[id] == ValueScopeKind::CrossSuperblock;
  }

  bool isSuperblockScoped(SsaValueId id) const {
    return id != SsaNoValue && id < valueScope.size() &&
           valueScope[id] == ValueScopeKind::SuperblockScope;
  }

  bool isAncestorScope(size_t defScope, size_t useScope) const {
    size_t cur = useScope;
    while (cur != kNoBlock) {
      if (cur == defScope) {
        return true;
      }
      cur = scopeParent[cur];
    }
    return false;
  }
};

namespace detail {

struct RegionBuilder {
  const SsaFunction &fn;
  ComputeMslSuperblockPlan &plan;
  size_t numBlocks = 0;
  size_t kFindCandidate = 0;
  static constexpr size_t kNoBlock = ComputeMslSuperblockPlan::kNoBlock;
  static constexpr int kMaxDepth = 64;

  std::vector<uint8_t> claimed;
  std::vector<size_t> claimTrail;

  enum class ExitKind : uint8_t {
    Failed = 0,
    AllReturn,
    ExitToBlock,
    Stopped,
  };

  struct Result {
    ExitKind kind = ExitKind::Failed;
    size_t exitBlock = kNoBlock;
    uint32_t exitEdges = 0;
  };

  bool isForward(size_t from, size_t to) const {
    return to < numBlocks && plan.reachable[to] != 0 && plan.rpoIndex[to] > plan.rpoIndex[from];
  }

  bool isAvailable(size_t b) const {
    return b < numBlocks && b != 0 && plan.reachable[b] != 0 && claimed[b] == 0;
  }

  size_t makeNode(RegionNode node) {
    const size_t idx = plan.nodes.size();
    plan.nodes.push_back(std::move(node));
    return idx;
  }

  size_t makeJumpArgs(size_t srcBlock, bool useFalseArm, size_t targetBlock) {
    RegionNode n;
    n.kind = RegionNodeKind::JumpArgs;
    n.srcBlock = srcBlock;
    n.useFalseArm = useFalseArm;
    n.blockId = targetBlock;
    return makeNode(std::move(n));
  }

  void rollback(size_t nodeMark, size_t claimMark) {
    plan.nodes.resize(nodeMark);
    while (claimTrail.size() > claimMark) {
      claimed[claimTrail.back()] = 0;
      claimTrail.pop_back();
    }
  }

  void claim(size_t b) {
    claimed[b] = 1;
    claimTrail.push_back(b);
  }

  Result buildRegion(size_t startBlk, size_t outerStop, std::vector<size_t> &outNodes, int depth) {
    if (depth > kMaxDepth || startBlk >= numBlocks || plan.reachable[startBlk] == 0) {
      return {ExitKind::Failed, kNoBlock, 0};
    }
    size_t cur = startBlk;
    while (true) {
      if (outerStop < numBlocks && cur == outerStop) {
        return {ExitKind::ExitToBlock, outerStop, 0};
      }
      if (claimed[cur] != 0) {
        return {ExitKind::Failed, kNoBlock, 0};
      }
      claim(cur);
      {
        RegionNode bn;
        bn.kind = RegionNodeKind::Block;
        bn.blockId = cur;
        outNodes.push_back(makeNode(std::move(bn)));
      }

      const SsaTerminator &term = fn.blocks[cur].terminator;
      if (term.kind == SsaTerminatorKind::Ret || term.kind == SsaTerminatorKind::RetVoid ||
          term.kind == SsaTerminatorKind::End) {
        RegionNode rn;
        rn.kind = RegionNodeKind::Return;
        outNodes.push_back(makeNode(std::move(rn)));
        return {ExitKind::AllReturn, kNoBlock, 0};
      }

      if (term.kind == SsaTerminatorKind::Br) {
        const size_t target = term.onTrue.block;
        if (target >= numBlocks) {
          RegionNode rn;
          rn.kind = RegionNodeKind::Return;
          outNodes.push_back(makeNode(std::move(rn)));
          return {ExitKind::AllReturn, kNoBlock, 0};
        }
        if (outerStop < numBlocks && target == outerStop) {
          outNodes.push_back(makeJumpArgs(cur, false, target));
          return {ExitKind::ExitToBlock, target, 1};
        }
        if (isForward(cur, target) && isAvailable(target) && plan.predCount[target] == 1) {
          outNodes.push_back(makeJumpArgs(cur, false, target));
          cur = target;
          continue;
        }
        if (outerStop == kFindCandidate && isForward(cur, target)) {
          outNodes.push_back(makeJumpArgs(cur, false, target));
          return {ExitKind::ExitToBlock, target, 1};
        }
        if (outerStop == kNoBlock) {
          outNodes.push_back(makeJumpArgs(cur, false, target));
          RegionNode jn;
          jn.kind = RegionNodeKind::SwitchJump;
          jn.blockId = target;
          outNodes.push_back(makeNode(std::move(jn)));
          return {ExitKind::Stopped, kNoBlock, 0};
        }
        return {ExitKind::Failed, kNoBlock, 0};
      }

      if (term.kind != SsaTerminatorKind::CondBr) {
        RegionNode rn;
        rn.kind = RegionNodeKind::Return;
        outNodes.push_back(makeNode(std::move(rn)));
        return {ExitKind::AllReturn, kNoBlock, 0};
      }

      const size_t tBlk = term.onTrue.block;
      const size_t fBlk = term.onFalse.block;

      auto finishAfterJoin = [&](size_t joinBlk, uint32_t edgesToJoin) -> Result {
        if (outerStop < numBlocks && joinBlk == outerStop) {
          return {ExitKind::ExitToBlock, joinBlk, edgesToJoin};
        }
        if (isAvailable(joinBlk) && edgesToJoin == plan.predCount[joinBlk]) {
          cur = joinBlk;
          return {ExitKind::Failed, joinBlk, 0}; // sentinel: continue loop at cur
        }
        if (outerStop == kNoBlock) {
          RegionNode jn;
          jn.kind = RegionNodeKind::SwitchJump;
          jn.blockId = joinBlk;
          outNodes.push_back(makeNode(std::move(jn)));
          return {ExitKind::Stopped, kNoBlock, 0};
        }
        if (outerStop == kFindCandidate && isForward(cur, joinBlk)) {
          return {ExitKind::ExitToBlock, joinBlk, edgesToJoin};
        }
        return {ExitKind::Failed, kNoBlock, 0};
      };

      // Case A: 2-sided diamond / nested if-else / early-return guard.
      if (tBlk != fBlk && isForward(cur, tBlk) && isForward(cur, fBlk) && isAvailable(tBlk) &&
          isAvailable(fBlk) && plan.predCount[tBlk] == 1 && plan.predCount[fBlk] == 1) {
        const size_t nodeMark = plan.nodes.size();
        const size_t claimMark = claimTrail.size();
        std::vector<size_t> thenNodes;
        thenNodes.push_back(makeJumpArgs(cur, false, tBlk));
        const Result tRes = buildRegion(tBlk, kFindCandidate, thenNodes, depth + 1);
        if (tRes.kind == ExitKind::AllReturn) {
          // Subcase A2: true arm always returns; emit `if (cond) { ... }` and continue inline
          // with fBlk (single predecessor).
          RegionNode ifn;
          ifn.kind = RegionNodeKind::IfElse;
          ifn.blockId = cur;
          ifn.negateCond = false;
          ifn.thenNodes = std::move(thenNodes);
          outNodes.push_back(makeNode(std::move(ifn)));
          outNodes.push_back(makeJumpArgs(cur, true, fBlk));
          cur = fBlk;
          continue;
        }
        if (tRes.kind == ExitKind::ExitToBlock) {
          const size_t joinBlk = tRes.exitBlock;
          std::vector<size_t> elseNodes;
          elseNodes.push_back(makeJumpArgs(cur, true, fBlk));
          const Result fRes = buildRegion(fBlk, joinBlk, elseNodes, depth + 1);
          if (fRes.kind == ExitKind::ExitToBlock || fRes.kind == ExitKind::AllReturn) {
            const uint32_t totalEdges =
                tRes.exitEdges + (fRes.kind == ExitKind::ExitToBlock ? fRes.exitEdges : 0u);
            const size_t outMark = outNodes.size();
            const size_t preJoinNodes = plan.nodes.size();
            RegionNode ifn;
            ifn.kind = RegionNodeKind::IfElse;
            ifn.blockId = cur;
            ifn.negateCond = false;
            ifn.thenNodes = std::move(thenNodes);
            ifn.elseNodes = std::move(elseNodes);
            outNodes.push_back(makeNode(std::move(ifn)));
            const Result jr = finishAfterJoin(joinBlk, totalEdges);
            if (jr.kind == ExitKind::Failed && jr.exitBlock == joinBlk) {
              continue; // claimed joinBlk; keep building in same region
            }
            if (jr.kind != ExitKind::Failed) {
              return jr;
            }
            // Couldn't finish cleanly for outerStop; roll back and try Case B / fallback.
            outNodes.resize(outMark);
            plan.nodes.resize(preJoinNodes);
          }
        }
        rollback(nodeMark, claimMark);

        // Symmetric Subcase A2: false arm always returns.
        {
          const size_t nm2 = plan.nodes.size();
          const size_t cm2 = claimTrail.size();
          std::vector<size_t> fNodes;
          fNodes.push_back(makeJumpArgs(cur, true, fBlk));
          const Result fOnlyRes = buildRegion(fBlk, kFindCandidate, fNodes, depth + 1);
          if (fOnlyRes.kind == ExitKind::AllReturn) {
            RegionNode ifn;
            ifn.kind = RegionNodeKind::IfElse;
            ifn.blockId = cur;
            ifn.negateCond = true;
            ifn.thenNodes = std::move(fNodes);
            outNodes.push_back(makeNode(std::move(ifn)));
            outNodes.push_back(makeJumpArgs(cur, false, tBlk));
            cur = tBlk;
            continue;
          }
          rollback(nm2, cm2);
        }
      }

      // Case B1: 1-sided `if (cond) { tBlk -> fBlk }` triangle.
      auto tryOneSided = [&](size_t bodyBlk, size_t joinBlk, bool bodyIsFalseArm) -> Result {
        if (bodyBlk == joinBlk || !isForward(cur, bodyBlk) || !isForward(cur, joinBlk) ||
            !isAvailable(bodyBlk) || plan.predCount[bodyBlk] != 1) {
          return {ExitKind::Failed, kNoBlock, 0};
        }
        const size_t nodeMark = plan.nodes.size();
        const size_t claimMark = claimTrail.size();
        std::vector<size_t> bodyNodes;
        bodyNodes.push_back(makeJumpArgs(cur, bodyIsFalseArm, bodyBlk));
        const Result bRes = buildRegion(bodyBlk, joinBlk, bodyNodes, depth + 1);
        if (bRes.kind == ExitKind::ExitToBlock || bRes.kind == ExitKind::AllReturn) {
          const uint32_t totalEdges =
              1u + (bRes.kind == ExitKind::ExitToBlock ? bRes.exitEdges : 0u);
          const size_t outMark = outNodes.size();
          const size_t preJoinNodes = plan.nodes.size();
          RegionNode ifn;
          ifn.kind = RegionNodeKind::IfElse;
          ifn.blockId = cur;
          ifn.negateCond = bodyIsFalseArm;
          ifn.thenNodes = std::move(bodyNodes);
          if (joinBlk < numBlocks && !fn.blocks[joinBlk].params.empty()) {
            ifn.elseNodes.push_back(makeJumpArgs(cur, !bodyIsFalseArm, joinBlk));
          }
          outNodes.push_back(makeNode(std::move(ifn)));
          const Result jr = finishAfterJoin(joinBlk, totalEdges);
          if (jr.kind == ExitKind::Failed && jr.exitBlock == joinBlk) {
            return {ExitKind::Failed, joinBlk, 0}; // sentinel: continue loop
          }
          if (jr.kind != ExitKind::Failed) {
            return jr;
          }
          outNodes.resize(outMark);
          plan.nodes.resize(preJoinNodes);
        }
        rollback(nodeMark, claimMark);
        return {ExitKind::Failed, kNoBlock, 0};
      };

      {
        const Result r1 = tryOneSided(tBlk, fBlk, false);
        if (r1.kind == ExitKind::Failed && r1.exitBlock == fBlk) {
          continue;
        }
        if (r1.kind != ExitKind::Failed) {
          return r1;
        }
      }
      {
        const Result r2 = tryOneSided(fBlk, tBlk, true);
        if (r2.kind == ExitKind::Failed && r2.exitBlock == tBlk) {
          continue;
        }
        if (r2.kind != ExitKind::Failed) {
          return r2;
        }
      }

      // Fallback: unstructured / loop header / back-edge CondBr.
      if (outerStop != kNoBlock) {
        return {ExitKind::Failed, kNoBlock, 0};
      }
      RegionNode ifn;
      ifn.kind = RegionNodeKind::IfElse;
      ifn.blockId = cur;
      ifn.negateCond = false;
      if (tBlk < numBlocks) {
        ifn.thenNodes.push_back(makeJumpArgs(cur, false, tBlk));
        RegionNode jn;
        jn.kind = RegionNodeKind::SwitchJump;
        jn.blockId = tBlk;
        ifn.thenNodes.push_back(makeNode(std::move(jn)));
      } else {
        RegionNode rn;
        rn.kind = RegionNodeKind::Return;
        ifn.thenNodes.push_back(makeNode(std::move(rn)));
      }
      if (fBlk < numBlocks) {
        ifn.elseNodes.push_back(makeJumpArgs(cur, true, fBlk));
        RegionNode jn;
        jn.kind = RegionNodeKind::SwitchJump;
        jn.blockId = fBlk;
        ifn.elseNodes.push_back(makeNode(std::move(jn)));
      } else {
        RegionNode rn;
        rn.kind = RegionNodeKind::Return;
        ifn.elseNodes.push_back(makeNode(std::move(rn)));
      }
      outNodes.push_back(makeNode(std::move(ifn)));
      return {ExitKind::Stopped, kNoBlock, 0};
    }
  }
};

inline void assignScopes(const ComputeMslSuperblockPlan &plan,
                         const std::vector<size_t> &nodeList,
                         size_t currentScope,
                         size_t sbEntry,
                         std::vector<size_t> &scopeParent,
                         std::vector<size_t> &blockScope,
                         std::vector<size_t> &superblockOf,
                         std::vector<size_t> &sbBlocks) {
  for (const size_t ni : nodeList) {
    const RegionNode &node = plan.nodes[ni];
    if (node.kind == RegionNodeKind::Block) {
      superblockOf[node.blockId] = sbEntry;
      blockScope[node.blockId] = currentScope;
      sbBlocks.push_back(node.blockId);
    } else if (node.kind == RegionNodeKind::IfElse) {
      if (!node.thenNodes.empty()) {
        const size_t thenScope = scopeParent.size();
        scopeParent.push_back(currentScope);
        assignScopes(plan,
                     node.thenNodes,
                     thenScope,
                     sbEntry,
                     scopeParent,
                     blockScope,
                     superblockOf,
                     sbBlocks);
      }
      if (!node.elseNodes.empty()) {
        const size_t elseScope = scopeParent.size();
        scopeParent.push_back(currentScope);
        assignScopes(plan,
                     node.elseNodes,
                     elseScope,
                     sbEntry,
                     scopeParent,
                     blockScope,
                     superblockOf,
                     sbBlocks);
      }
    }
  }
}

} // namespace detail

// Structures acyclic single-entry regions (1-sided ifs, 2-sided if/else diamonds,
// nested diamonds, and early-return guards) into superblocks, and computes exact
// lexical scoping for SSA values, locals, and block parameters.
inline ComputeMslSuperblockPlan
buildComputeMslSuperblockPlan(const SsaFunction &fn,
                              const std::unordered_map<SsaValueId, AddrInfo> &addrInfo) {
  ComputeMslSuperblockPlan plan;
  constexpr size_t kNoBlock = ComputeMslSuperblockPlan::kNoBlock;
  const size_t numBlocks = fn.blocks.size();
  const size_t numValues = fn.values.size();

  plan.reachable.assign(numBlocks, 0);
  plan.rpoIndex.assign(numBlocks, kNoBlock);
  plan.predCount.assign(numBlocks, 0);
  plan.superblockOf.assign(numBlocks, kNoBlock);
  plan.superblockBlocks.resize(numBlocks);
  plan.superblockRoots.resize(numBlocks);
  plan.blockScope.assign(numBlocks, kNoBlock);
  plan.valueScope.assign(numValues, ValueScopeKind::LocalConst);
  plan.superblockScopedValues.resize(numBlocks);
  plan.blockParamScope.assign(numBlocks, kNoBlock);

  if (numBlocks == 0) {
    return plan;
  }

  // Iterative DFS postorder from entry block 0 to compute reachability and RPO.
  std::vector<uint8_t> seen(numBlocks, 0);
  std::vector<std::pair<size_t, uint8_t>> dfs;
  std::vector<size_t> postorder;
  seen[0] = 1;
  dfs.push_back({0, 0});
  while (!dfs.empty()) {
    auto &[b, stage] = dfs.back();
    const auto &term = fn.blocks[b].terminator;
    if (stage == 0) {
      stage = 1;
      if (term.kind == SsaTerminatorKind::Br || term.kind == SsaTerminatorKind::CondBr) {
        const size_t t = term.onTrue.block;
        if (t < numBlocks && seen[t] == 0) {
          seen[t] = 1;
          dfs.push_back({t, 0});
          continue;
        }
      }
    }
    if (stage == 1) {
      stage = 2;
      if (term.kind == SsaTerminatorKind::CondBr) {
        const size_t f = term.onFalse.block;
        if (f < numBlocks && seen[f] == 0) {
          seen[f] = 1;
          dfs.push_back({f, 0});
          continue;
        }
      }
    }
    postorder.push_back(b);
    dfs.pop_back();
  }
  plan.rpoOrder.assign(postorder.rbegin(), postorder.rend());
  for (size_t i = 0; i < plan.rpoOrder.size(); ++i) {
    const size_t b = plan.rpoOrder[i];
    plan.reachable[b] = 1;
    plan.rpoIndex[b] = i;
  }

  // Count incoming edges over reachable blocks only; block 0 has an implicit entry edge.
  plan.predCount[0] = 1;
  for (const size_t b : plan.rpoOrder) {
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

  // Build structured superblocks in RPO order so dominating headers claim their
  // acyclic regions before any dominated block starts its own superblock.
  detail::RegionBuilder builder{fn, plan, numBlocks, numBlocks + 2, {}, {}};
  builder.claimed.assign(numBlocks, 0);
  for (const size_t entry : plan.rpoOrder) {
    if (builder.claimed[entry] != 0) {
      continue;
    }
    plan.superblockEntries.push_back(entry);
    builder.buildRegion(entry, kNoBlock, plan.superblockRoots[entry], 0);
    const size_t rootScope = plan.scopeParent.size();
    plan.scopeParent.push_back(kNoBlock);
    detail::assignScopes(plan,
                         plan.superblockRoots[entry],
                         rootScope,
                         entry,
                         plan.scopeParent,
                         plan.blockScope,
                         plan.superblockOf,
                         plan.superblockBlocks[entry]);
  }

  // Map each instruction-defined SSA value to its defining block.
  std::vector<size_t> defBlock(numValues, kNoBlock);
  for (const size_t b : plan.rpoOrder) {
    for (const SsaInstruction &inst : fn.blocks[b].instructions) {
      if (inst.result != SsaNoValue && inst.result < numValues) {
        defBlock[inst.result] = b;
      }
    }
  }

  auto widenScope = [&](SsaValueId v, ValueScopeKind kind) {
    if (v != SsaNoValue &&
        v<numValues &&static_cast<uint8_t>(kind)> static_cast<uint8_t>(plan.valueScope[v])) {
      plan.valueScope[v] = kind;
    }
  };

  auto markUse = [&](SsaValueId v, size_t uBlock) {
    if (v == SsaNoValue || v >= numValues) {
      return;
    }
    const size_t dBlock = defBlock[v];
    if (dBlock == kNoBlock) {
      return;
    }
    if (plan.superblockOf[dBlock] != plan.superblockOf[uBlock]) {
      widenScope(v, ValueScopeKind::CrossSuperblock);
    } else if (!plan.isAncestorScope(plan.blockScope[dBlock], plan.blockScope[uBlock])) {
      widenScope(v, ValueScopeKind::SuperblockScope);
    }
  };

  for (const size_t b : plan.rpoOrder) {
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

  // Propagate wider liveness backwards through elided address/cast expressions
  // so any offset operand referenced in elemIdxExprs stays live at its consumer.
  bool changed = true;
  while (changed) {
    changed = false;
    for (const size_t b : plan.rpoOrder) {
      for (const SsaInstruction &inst : fn.blocks[b].instructions) {
        if (inst.result == SsaNoValue || inst.result >= numValues ||
            plan.valueScope[inst.result] == ValueScopeKind::LocalConst) {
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
              static_cast<uint8_t>(plan.valueScope[op]) <
                  static_cast<uint8_t>(plan.valueScope[inst.result])) {
            plan.valueScope[op] = plan.valueScope[inst.result];
            changed = true;
          }
        }
      }
    }
  }

  for (SsaValueId v = 0; v < numValues; ++v) {
    if (plan.valueScope[v] == ValueScopeKind::SuperblockScope && defBlock[v] != kNoBlock) {
      plan.superblockScopedValues[plan.superblockOf[defBlock[v]]].push_back(v);
    }
  }

  // Scope StoreLocal/LoadLocal slots to their single enclosing superblock when possible.
  for (const size_t b : plan.rpoOrder) {
    const size_t sb = plan.superblockOf[b];
    for (const SsaInstruction &inst : fn.blocks[b].instructions) {
      if (inst.kind != SsaInstructionKind::Op ||
          (inst.op != IrOpcode::StoreLocal && inst.op != IrOpcode::LoadLocal)) {
        continue;
      }
      auto it = plan.localScope.find(inst.imm);
      if (it == plan.localScope.end()) {
        plan.localScope.emplace(inst.imm, sb);
      } else if (it->second != sb) {
        it->second = ComputeMslSuperblockPlan::kCrossSuperblockScope;
      }
    }
  }

  // Scope block parameters to their single enclosing superblock when the block,
  // all of its reachable predecessors, and all uses of its params share one superblock.
  auto recordBlockParamSb = [&](size_t target, size_t sb) {
    if (target >= numBlocks || plan.reachable[target] == 0) {
      return;
    }
    if (plan.blockParamScope[target] == kNoBlock) {
      plan.blockParamScope[target] = sb;
    } else if (plan.blockParamScope[target] != sb) {
      plan.blockParamScope[target] = ComputeMslSuperblockPlan::kCrossSuperblockScope;
    }
  };
  for (const size_t b : plan.rpoOrder) {
    if (!fn.blocks[b].params.empty()) {
      recordBlockParamSb(b, plan.superblockOf[b]);
    }
    const auto &term = fn.blocks[b].terminator;
    if (term.kind == SsaTerminatorKind::Br) {
      recordBlockParamSb(term.onTrue.block, plan.superblockOf[b]);
    } else if (term.kind == SsaTerminatorKind::CondBr) {
      recordBlockParamSb(term.onTrue.block, plan.superblockOf[b]);
      recordBlockParamSb(term.onFalse.block, plan.superblockOf[b]);
    }
  }
  std::vector<size_t> paramOwnerBlock(numValues, kNoBlock);
  for (size_t b = 1; b < numBlocks; ++b) {
    if (plan.reachable[b] == 0) {
      continue;
    }
    for (const SsaValueId pid : fn.blocks[b].params) {
      if (pid < numValues) {
        paramOwnerBlock[pid] = b;
      }
    }
  }
  for (const size_t b : plan.rpoOrder) {
    const size_t sb = plan.superblockOf[b];
    const SsaBlock &block = fn.blocks[b];
    for (const SsaInstruction &inst : block.instructions) {
      for (const SsaValueId op : inst.operands) {
        if (op != SsaNoValue && op < numValues && paramOwnerBlock[op] != kNoBlock) {
          recordBlockParamSb(paramOwnerBlock[op], sb);
        }
      }
    }
    const auto &term = block.terminator;
    if (term.kind == SsaTerminatorKind::Br) {
      for (const SsaValueId arg : term.onTrue.args) {
        if (arg != SsaNoValue && arg < numValues && paramOwnerBlock[arg] != kNoBlock) {
          recordBlockParamSb(paramOwnerBlock[arg], sb);
        }
      }
    } else if (term.kind == SsaTerminatorKind::CondBr) {
      if (term.value != SsaNoValue && term.value < numValues &&
          paramOwnerBlock[term.value] != kNoBlock) {
        recordBlockParamSb(paramOwnerBlock[term.value], sb);
      }
      for (const SsaValueId arg : term.onTrue.args) {
        if (arg != SsaNoValue && arg < numValues && paramOwnerBlock[arg] != kNoBlock) {
          recordBlockParamSb(paramOwnerBlock[arg], sb);
        }
      }
      for (const SsaValueId arg : term.onFalse.args) {
        if (arg != SsaNoValue && arg < numValues && paramOwnerBlock[arg] != kNoBlock) {
          recordBlockParamSb(paramOwnerBlock[arg], sb);
        }
      }
    }
  }

  return plan;
}

} // namespace primec::optcpp::compute_msl
