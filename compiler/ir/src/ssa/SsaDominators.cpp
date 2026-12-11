#include "primec/ir/ssa/SsaDominators.h"

#include <algorithm>

namespace primec {
namespace {

std::vector<SsaBlockId> validSuccessors(const SsaFunction &function, SsaBlockId block) {
  std::vector<SsaBlockId> successors = ssaSuccessors(function.blocks[block]);
  successors.erase(std::remove_if(successors.begin(),
                                  successors.end(),
                                  [&function](SsaBlockId id) { return id >= function.blocks.size(); }),
                   successors.end());
  return successors;
}

// Depth-first post-order from the entry without recursion (the stack holds a block and the next successor to visit).
std::vector<SsaBlockId> postOrder(const SsaFunction &function) {
  std::vector<SsaBlockId> order;
  std::vector<bool> visited(function.blocks.size(), false);
  struct Frame {
    SsaBlockId block;
    std::vector<SsaBlockId> successors;
    size_t next;
  };
  std::vector<Frame> stack;
  visited[0] = true;
  stack.push_back({0, validSuccessors(function, 0), 0});
  while (!stack.empty()) {
    Frame &frame = stack.back();
    if (frame.next < frame.successors.size()) {
      const SsaBlockId successor = frame.successors[frame.next++];
      if (!visited[successor]) {
        visited[successor] = true;
        stack.push_back({successor, validSuccessors(function, successor), 0});
      }
      continue;
    }
    order.push_back(frame.block);
    stack.pop_back();
  }
  return order;
}

SsaBlockId intersect(const SsaDominators &dominators, SsaBlockId first, SsaBlockId second) {
  while (first != second) {
    while (dominators.order[first] > dominators.order[second]) {
      first = dominators.immediateDominator[first];
    }
    while (dominators.order[second] > dominators.order[first]) {
      second = dominators.immediateDominator[second];
    }
  }
  return first;
}

} // namespace

bool SsaDominators::isReachable(SsaBlockId block) const {
  return block < order.size() && order[block] != SsaNoBlock;
}

bool SsaDominators::dominates(SsaBlockId dominator, SsaBlockId block) const {
  if (!isReachable(dominator) || !isReachable(block)) {
    return false;
  }
  for (SsaBlockId current = block;; current = immediateDominator[current]) {
    if (current == dominator) {
      return true;
    }
    if (current == immediateDominator[current]) {
      return false;
    }
  }
}

SsaDominators computeSsaDominators(const SsaFunction &function) {
  SsaDominators result;
  const size_t blockCount = function.blocks.size();
  result.immediateDominator.assign(blockCount, SsaNoBlock);
  result.order.assign(blockCount, SsaNoBlock);
  if (blockCount == 0) {
    return result;
  }

  std::vector<SsaBlockId> post = postOrder(function);
  result.reversePostOrder.assign(post.rbegin(), post.rend());
  for (size_t position = 0; position < result.reversePostOrder.size(); ++position) {
    result.order[result.reversePostOrder[position]] = static_cast<uint32_t>(position);
  }

  std::vector<std::vector<SsaBlockId>> predecessors(blockCount);
  for (const SsaBlockId block : result.reversePostOrder) {
    for (const SsaBlockId successor : validSuccessors(function, block)) {
      predecessors[successor].push_back(block);
    }
  }

  result.immediateDominator[0] = 0;
  bool changed = true;
  while (changed) {
    changed = false;
    for (const SsaBlockId block : result.reversePostOrder) {
      if (block == 0) {
        continue;
      }
      SsaBlockId candidate = SsaNoBlock;
      for (const SsaBlockId predecessor : predecessors[block]) {
        if (result.immediateDominator[predecessor] == SsaNoBlock) {
          continue;
        }
        candidate = candidate == SsaNoBlock ? predecessor : intersect(result, predecessor, candidate);
      }
      if (candidate != result.immediateDominator[block]) {
        result.immediateDominator[block] = candidate;
        changed = true;
      }
    }
  }
  return result;
}

} // namespace primec
