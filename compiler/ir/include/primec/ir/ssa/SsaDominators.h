#pragma once

#include <vector>

#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// The dominator tree of one function's blocks (entry block 0), computed with the iterative algorithm of Cooper, Harvey
// and Kennedy over reverse post-order. A block no path from the entry reaches is unreachable: it has no immediate
// dominator and dominates nothing.
struct SsaDominators {
  // Immediate dominator of each block; the entry's is itself, an unreachable block's is SsaNoBlock.
  std::vector<SsaBlockId> immediateDominator;
  // Reverse post-order of the reachable blocks, the entry first.
  std::vector<SsaBlockId> reversePostOrder;
  // The position of each block in reversePostOrder, or SsaNoBlock for an unreachable one.
  std::vector<uint32_t> order;

  bool isReachable(SsaBlockId block) const;
  // True when every path from the entry to `block` passes through `dominator` (a block dominates itself). False when
  // either block is unreachable.
  bool dominates(SsaBlockId dominator, SsaBlockId block) const;
};

// A branch to a block id out of range is ignored here: the verifier reports it.
SsaDominators computeSsaDominators(const SsaFunction &function);

} // namespace primec
