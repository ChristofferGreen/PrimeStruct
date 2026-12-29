#include "primec/ir/ssa/SsaPhiCoalesce.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace primec {
namespace {

struct EdgePair {
  SsaValueId param = SsaNoValue;
  SsaValueId arg = SsaNoValue;
};

struct Bitset {
  std::vector<uint64_t> words;

  explicit Bitset(size_t numWords = 0) : words(numWords, 0) {
  }

  void clear() {
    std::fill(words.begin(), words.end(), uint64_t{0});
  }

  bool test(size_t bit) const {
    return ((words[bit >> 6] >> (bit & 63)) & 1u) != 0;
  }

  void set(size_t bit) {
    words[bit >> 6] |= (uint64_t{1} << (bit & 63));
  }

  void reset(size_t bit) {
    words[bit >> 6] &= ~(uint64_t{1} << (bit & 63));
  }

  bool orWith(const Bitset &other) {
    bool changed = false;
    for (size_t i = 0; i < words.size(); ++i) {
      const uint64_t before = words[i];
      words[i] |= other.words[i];
      changed = changed || (words[i] != before);
    }
    return changed;
  }

  bool intersects(const Bitset &other) const {
    for (size_t i = 0; i < words.size(); ++i) {
      if ((words[i] & other.words[i]) != 0) {
        return true;
      }
    }
    return false;
  }

  template <typename Fn> void forEachSetBit(Fn &&fn) const {
    for (size_t w = 0; w < words.size(); ++w) {
      uint64_t word = words[w];
      while (word != 0) {
        const uint32_t bit = static_cast<uint32_t>(__builtin_ctzll(word));
        fn((w << 6) + bit);
        word &= (word - 1);
      }
    }
  }
};

bool isTrivialConstantDef(const SsaFunction &function, SsaValueId value) {
  if (value == SsaNoValue || value >= function.values.size()) {
    return false;
  }
  const SsaValue &meta = function.values[value];
  if (meta.isBlockParam || meta.block >= function.blocks.size()) {
    return false;
  }
  const SsaBlock &block = function.blocks[meta.block];
  if (meta.index >= block.instructions.size()) {
    return false;
  }
  return ssaIsTrivialConstant(block.instructions[meta.index]);
}

bool isEntryParam(const SsaFunction &function, SsaValueId value) {
  if (value == SsaNoValue || value >= function.values.size()) {
    return false;
  }
  const SsaValue &meta = function.values[value];
  return meta.isBlockParam && meta.block == 0;
}

std::vector<SsaBlockId> computeReachableBlocks(const SsaFunction &function) {
  std::vector<SsaBlockId> order;
  if (function.blocks.empty()) {
    return order;
  }
  std::vector<uint8_t> seen(function.blocks.size(), 0);
  std::vector<SsaBlockId> work = {0};
  seen[0] = 1;
  while (!work.empty()) {
    const SsaBlockId block = work.back();
    work.pop_back();
    for (const SsaBlockId succ : ssaSuccessors(function.blocks[block])) {
      if (succ < seen.size() && !seen[succ]) {
        seen[succ] = 1;
        work.push_back(succ);
      }
    }
  }
  for (SsaBlockId b = 0; b < seen.size(); ++b) {
    if (seen[b]) {
      order.push_back(b);
    }
  }
  return order;
}

bool edgeCarriesValues(const SsaTerminator &terminator, bool emptyStackBetweenBlocks) {
  if (terminator.kind == SsaTerminatorKind::Br) {
    return true;
  }
  if (terminator.kind != SsaTerminatorKind::CondBr) {
    return false;
  }
  if (emptyStackBetweenBlocks) {
    return true;
  }
  return terminator.onTrue.args != terminator.onFalse.args;
}

void initIdentity(const SsaFunction &function, SsaPhiCoalesceResult &result) {
  const size_t valueCount = function.values.size();
  result.webRoot.resize(valueCount);
  result.webOfValue.resize(valueCount);
  for (size_t v = 0; v < valueCount; ++v) {
    result.webRoot[v] = static_cast<SsaValueId>(v);
    result.webOfValue[v] = static_cast<uint32_t>(v);
  }
  result.webCount = static_cast<uint32_t>(valueCount);
}

} // namespace

SsaPhiCoalesceResult coalesceSsaPhiWebs(const SsaFunction &function,
                                        bool emptyStackBetweenBlocks,
                                        const SsaPhiCoalesceOptions &options) {
  SsaPhiCoalesceResult result;
  initIdentity(function, result);

  if (function.isImport || function.blocks.empty() || function.values.empty()) {
    result.computed = true;
    return result;
  }
  if (function.blocks.size() > options.maxBlocks || function.values.size() > options.maxValues) {
    return result;
  }

  const std::vector<SsaBlockId> order = computeReachableBlocks(function);
  if (order.empty()) {
    result.computed = true;
    return result;
  }
  std::vector<uint8_t> reachable(function.blocks.size(), 0);
  for (const SsaBlockId b : order) {
    reachable[b] = 1;
  }

  // Collect candidate same-type (blockParam, incomingEdgeArg) pairs on reachable edges.
  std::vector<EdgePair> pairs;
  std::vector<uint32_t> candOfValue(function.values.size(), UINT32_MAX);
  std::vector<SsaValueId> valueOfCand;
  const auto ensureCand = [&](SsaValueId v) -> bool {
    if (v == SsaNoValue || v >= candOfValue.size()) {
      return false;
    }
    if (candOfValue[v] != UINT32_MAX) {
      return true;
    }
    if (valueOfCand.size() >= options.maxCandidates) {
      return false;
    }
    candOfValue[v] = static_cast<uint32_t>(valueOfCand.size());
    valueOfCand.push_back(v);
    return true;
  };

  for (const SsaBlockId blockId : order) {
    const SsaTerminator &term = function.blocks[blockId].terminator;
    if (term.kind != SsaTerminatorKind::Br && term.kind != SsaTerminatorKind::CondBr) {
      continue;
    }
    const size_t edgeCount = term.kind == SsaTerminatorKind::Br ? 1 : 2;
    const SsaBranchTarget *edges[2] = {&term.onTrue, &term.onFalse};
    for (size_t e = 0; e < edgeCount; ++e) {
      const SsaBranchTarget *edge = edges[e];
      if (edge->block == SsaNoBlock || edge->block >= function.blocks.size() ||
          !reachable[edge->block]) {
        continue;
      }
      const SsaBlock &target = function.blocks[edge->block];
      const size_t count = std::min(target.params.size(), edge->args.size());
      for (size_t k = 0; k < count; ++k) {
        const SsaValueId param = target.params[k];
        const SsaValueId arg = edge->args[k];
        if (param == arg || param == SsaNoValue || arg == SsaNoValue ||
            param >= function.values.size() || arg >= function.values.size()) {
          continue;
        }
        if (!options.allowEntryParams &&
            (isEntryParam(function, param) || isEntryParam(function, arg))) {
          continue;
        }
        if (function.values[param].type != function.values[arg].type) {
          continue;
        }
        if (isTrivialConstantDef(function, arg)) {
          continue;
        }
        if (pairs.size() >= options.maxEdgePairs) {
          return result;
        }
        if (!ensureCand(param) || !ensureCand(arg)) {
          return result;
        }
        pairs.push_back({param, arg});
      }
    }
  }

  if (pairs.empty()) {
    result.computed = true;
    return result;
  }

  const size_t candCount = valueOfCand.size();
  const size_t numWords = (candCount + 63) >> 6;
  const size_t blockCount = function.blocks.size();

  // Compute block-level liveIn and liveOut bitsets over reachable blocks.
  std::vector<Bitset> gen(blockCount, Bitset(numWords));
  std::vector<Bitset> kill(blockCount, Bitset(numWords));
  std::vector<Bitset> liveIn(blockCount, Bitset(numWords));
  std::vector<Bitset> liveOut(blockCount, Bitset(numWords));

  const auto instIndexAt = [&](SsaBlockId blockId, size_t step) -> uint32_t {
    if (options.instructionOrder != nullptr && blockId < options.instructionOrder->size() &&
        step < (*options.instructionOrder)[blockId].size()) {
      return (*options.instructionOrder)[blockId][step];
    }
    return static_cast<uint32_t>(step);
  };
  const auto instCountOf = [&](SsaBlockId blockId) -> size_t {
    if (options.instructionOrder != nullptr && blockId < options.instructionOrder->size()) {
      return (*options.instructionOrder)[blockId].size();
    }
    return function.blocks[blockId].instructions.size();
  };

  for (const SsaBlockId blockId : order) {
    const SsaBlock &block = function.blocks[blockId];
    Bitset &bGen = gen[blockId];
    Bitset &bKill = kill[blockId];

    for (const SsaValueId param : block.params) {
      if (param < candOfValue.size() && candOfValue[param] != UINT32_MAX) {
        bKill.set(candOfValue[param]);
      }
    }
    const size_t n = instCountOf(blockId);
    for (size_t step = 0; step < n; ++step) {
      const SsaInstruction &inst = block.instructions[instIndexAt(blockId, step)];
      for (const SsaValueId op : inst.operands) {
        if (op < candOfValue.size() && candOfValue[op] != UINT32_MAX) {
          const uint32_t c = candOfValue[op];
          if (!bKill.test(c)) {
            bGen.set(c);
          }
        }
      }
      if (inst.result != SsaNoValue && inst.result < candOfValue.size() &&
          candOfValue[inst.result] != UINT32_MAX) {
        bKill.set(candOfValue[inst.result]);
      }
    }
    const SsaTerminator &term = block.terminator;
    if ((term.kind == SsaTerminatorKind::CondBr || term.kind == SsaTerminatorKind::Ret) &&
        term.value != SsaNoValue && term.value < candOfValue.size() &&
        candOfValue[term.value] != UINT32_MAX) {
      const uint32_t c = candOfValue[term.value];
      if (!bKill.test(c)) {
        bGen.set(c);
      }
    }
    if (term.kind == SsaTerminatorKind::Br || term.kind == SsaTerminatorKind::CondBr) {
      const size_t edgeCount = term.kind == SsaTerminatorKind::Br ? 1 : 2;
      const SsaBranchTarget *edges[2] = {&term.onTrue, &term.onFalse};
      for (size_t e = 0; e < edgeCount; ++e) {
        for (const SsaValueId arg : edges[e]->args) {
          if (arg != SsaNoValue && arg < candOfValue.size() && candOfValue[arg] != UINT32_MAX) {
            const uint32_t c = candOfValue[arg];
            if (!bKill.test(c)) {
              bGen.set(c);
            }
          }
        }
      }
    }
    liveIn[blockId] = bGen;
  }

  // Backward fixed-point iteration over reachable blocks.
  constexpr size_t MaxDataflowRounds = 256;
  bool converged = false;
  Bitset scratch(numWords);
  for (size_t round = 0; round < MaxDataflowRounds; ++round) {
    bool changed = false;
    for (size_t idx = order.size(); idx-- > 0;) {
      const SsaBlockId blockId = order[idx];
      const SsaBlock &block = function.blocks[blockId];
      for (const SsaBlockId succ : ssaSuccessors(block)) {
        if (succ < blockCount && reachable[succ]) {
          changed |= liveOut[blockId].orWith(liveIn[succ]);
        }
      }
      // liveIn[b] = gen[b] | (liveOut[b] \ kill[b])
      for (size_t w = 0; w < numWords; ++w) {
        const uint64_t next =
            gen[blockId].words[w] | (liveOut[blockId].words[w] & ~kill[blockId].words[w]);
        if ((next & ~liveIn[blockId].words[w]) != 0) {
          liveIn[blockId].words[w] |= next;
          changed = true;
        }
      }
    }
    if (!changed) {
      converged = true;
      break;
    }
  }
  if (!converged) {
    return result;
  }

  // Build exact symmetric interference matrix among candidate values.
  std::vector<Bitset> interfere(candCount, Bitset(numWords));
  const auto addInterfere = [&](uint32_t a, uint32_t b) {
    if (a != b) {
      interfere[a].set(b);
      interfere[b].set(a);
    }
  };
  const auto addInterfereWithLive = [&](uint32_t def, const Bitset &live) {
    live.forEachSetBit([&](size_t other) { addInterfere(def, static_cast<uint32_t>(other)); });
  };

  for (const SsaBlockId blockId : order) {
    const SsaBlock &block = function.blocks[blockId];
    scratch = liveOut[blockId];

    const SsaTerminator &term = block.terminator;
    if ((term.kind == SsaTerminatorKind::CondBr || term.kind == SsaTerminatorKind::Ret) &&
        term.value != SsaNoValue && term.value < candOfValue.size() &&
        candOfValue[term.value] != UINT32_MAX) {
      scratch.set(candOfValue[term.value]);
    }
    if (term.kind == SsaTerminatorKind::Br || term.kind == SsaTerminatorKind::CondBr) {
      const size_t edgeCount = term.kind == SsaTerminatorKind::Br ? 1 : 2;
      const SsaBranchTarget *edges[2] = {&term.onTrue, &term.onFalse};
      const bool parallelCopies = edgeCarriesValues(term, emptyStackBetweenBlocks);
      for (size_t e = 0; e < edgeCount; ++e) {
        const SsaBranchTarget *edge = edges[e];
        for (const SsaValueId arg : edge->args) {
          if (arg != SsaNoValue && arg < candOfValue.size() && candOfValue[arg] != UINT32_MAX) {
            scratch.set(candOfValue[arg]);
          }
        }
        // Parallel edge copy interference: distinct destinations interfere with each other,
        // and each source arg_j interferes with every other destination param_k (k != j).
        if (parallelCopies && edge->block != SsaNoBlock && edge->block < blockCount &&
            reachable[edge->block]) {
          const SsaBlock &target = function.blocks[edge->block];
          const size_t count = std::min(target.params.size(), edge->args.size());
          for (size_t k = 0; k < count; ++k) {
            const SsaValueId pk = target.params[k];
            if (pk == SsaNoValue || pk >= candOfValue.size() || candOfValue[pk] == UINT32_MAX) {
              continue;
            }
            const uint32_t cpk = candOfValue[pk];
            for (size_t j = 0; j < count; ++j) {
              if (j == k) {
                continue;
              }
              const SsaValueId pj = target.params[j];
              if (pj != SsaNoValue && pj < candOfValue.size() && candOfValue[pj] != UINT32_MAX) {
                addInterfere(cpk, candOfValue[pj]);
              }
              const SsaValueId aj = edge->args[j];
              if (aj != SsaNoValue && aj != pk && aj < candOfValue.size() &&
                  candOfValue[aj] != UINT32_MAX) {
                addInterfere(cpk, candOfValue[aj]);
              }
            }
          }
        }
      }
    }

    // Walk instructions backwards.
    const size_t n = instCountOf(blockId);
    for (size_t step = n; step-- > 0;) {
      const SsaInstruction &inst = block.instructions[instIndexAt(blockId, step)];
      if (inst.result != SsaNoValue && inst.result < candOfValue.size() &&
          candOfValue[inst.result] != UINT32_MAX) {
        const uint32_t def = candOfValue[inst.result];
        addInterfereWithLive(def, scratch);
        scratch.reset(def);
      }
      for (const SsaValueId op : inst.operands) {
        if (op != SsaNoValue && op < candOfValue.size() && candOfValue[op] != UINT32_MAX) {
          scratch.set(candOfValue[op]);
        }
      }
    }

    // Block parameters are defined simultaneously at block entry.
    for (size_t i = 0; i < block.params.size(); ++i) {
      const SsaValueId p = block.params[i];
      if (p == SsaNoValue || p >= candOfValue.size() || candOfValue[p] == UINT32_MAX) {
        continue;
      }
      const uint32_t cp = candOfValue[p];
      addInterfereWithLive(cp, scratch);
      for (size_t j = i + 1; j < block.params.size(); ++j) {
        const SsaValueId q = block.params[j];
        if (q != SsaNoValue && q < candOfValue.size() && candOfValue[q] != UINT32_MAX) {
          addInterfere(cp, candOfValue[q]);
        }
      }
      scratch.reset(cp);
    }
  }

  // Greedy union-find coalescing over same-type non-interfering (param, arg) pairs.
  std::vector<uint32_t> parent(candCount);
  std::vector<Bitset> members(candCount, Bitset(numWords));
  for (size_t c = 0; c < candCount; ++c) {
    parent[c] = static_cast<uint32_t>(c);
    members[c].set(c);
  }
  const auto findRoot = [&](uint32_t c) -> uint32_t {
    while (parent[c] != c) {
      parent[c] = parent[parent[c]];
      c = parent[c];
    }
    return c;
  };
  const auto prefersRoot = [&](uint32_t a, uint32_t b) -> bool {
    const SsaValueId va = valueOfCand[a];
    const SsaValueId vb = valueOfCand[b];
    const bool ea = isEntryParam(function, va);
    const bool eb = isEntryParam(function, vb);
    if (ea != eb) {
      return ea;
    }
    return va < vb;
  };

  for (const EdgePair &pair : pairs) {
    const uint32_t ra = findRoot(candOfValue[pair.param]);
    const uint32_t rb = findRoot(candOfValue[pair.arg]);
    if (ra == rb) {
      continue;
    }
    if (function.values[valueOfCand[ra]].type != function.values[valueOfCand[rb]].type) {
      continue;
    }
    if (interfere[ra].intersects(members[rb])) {
      continue;
    }
    const uint32_t keep = prefersRoot(ra, rb) ? ra : rb;
    const uint32_t drop = keep == ra ? rb : ra;
    parent[drop] = keep;
    interfere[keep].orWith(interfere[drop]);
    members[keep].orWith(members[drop]);
    ++result.mergedPairs;
  }

  // Materialize webRoot and dense webOfValue tables.
  std::vector<uint32_t> webIdOfRoot(function.values.size(), UINT32_MAX);
  for (size_t c = 0; c < candCount; ++c) {
    const uint32_t r = findRoot(static_cast<uint32_t>(c));
    const SsaValueId v = valueOfCand[c];
    result.webRoot[v] = valueOfCand[r];
  }
  uint32_t nextWeb = 0;
  for (size_t v = 0; v < function.values.size(); ++v) {
    const SsaValueId r = result.webRoot[v];
    if (webIdOfRoot[r] == UINT32_MAX) {
      webIdOfRoot[r] = nextWeb++;
    }
    result.webOfValue[v] = webIdOfRoot[r];
  }
  result.webCount = nextWeb;
  result.computed = true;
  return result;
}

} // namespace primec
