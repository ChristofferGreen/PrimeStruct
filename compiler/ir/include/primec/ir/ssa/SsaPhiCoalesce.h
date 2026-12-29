#pragma once

#include "primec/ir/ssa/SsaModule.h"

#include <cstdint>
#include <vector>

namespace primec {

struct SsaPhiCoalesceOptions {
  // When true, entry block parameters (entry.params[k]) may participate in coalescing.
  // Callers that bind entry parameters directly to fixed argument slots/locals (e.g.,
  // WasmEmitterStructured when not frame-addressed) can enable this so the canonical
  // web root prefers the entry parameter.
  bool allowEntryParams = false;
  // Optional instruction order per block (e.g., SsaStackPlan::instructionOrder). When
  // null, each block's instructions are walked in vector order.
  const std::vector<std::vector<uint32_t>> *instructionOrder = nullptr;
  // Deterministic complexity guards against pathological CFGs.
  uint32_t maxBlocks = 512;
  uint32_t maxValues = 4096;
  uint32_t maxCandidates = 1024;
  uint32_t maxEdgePairs = 4096;
};

struct SsaPhiCoalesceResult {
  // Indexed by SsaValueId: canonical web representative (root SsaValueId) for each value.
  // A value not merged with any other satisfies webRoot[v] == v.
  std::vector<SsaValueId> webRoot;
  // Indexed by SsaValueId: dense web ID (0..webCount-1). Values in the same coalesced
  // web share the same webId.
  std::vector<uint32_t> webOfValue;
  uint32_t webCount = 0;
  // True when coalescing ran within bounds (false if skipped due to size limits).
  bool computed = false;
  // Number of candidate (param, arg) pairs merged into existing webs.
  uint32_t mergedPairs = 0;

  SsaValueId rootOf(SsaValueId value) const {
    return value < webRoot.size() ? webRoot[value] : value;
  }

  uint32_t webOf(SsaValueId value) const {
    return value < webOfValue.size() ? webOfValue[value] : UINT32_MAX;
  }
};

// Computes interference-checked coalesced phi webs for `function`.
//
// Only same-type `(blockParam, incomingEdgeArg)` pairs are considered for coalescing,
// skipping trivial non-string constants (which are cheaper to rematerialize). Two webs
// are merged only when no value in one interferes with any value in the other across
// block-level liveness or parallel branch edge copies (including 2/3-cycles and loop
// backedges).
SsaPhiCoalesceResult coalesceSsaPhiWebs(const SsaFunction &function,
                                        bool emptyStackBetweenBlocks = true,
                                        const SsaPhiCoalesceOptions &options = {});

} // namespace primec
