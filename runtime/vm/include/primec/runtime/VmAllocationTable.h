#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace primec {

// Where a live heap block was allocated (docs/architecture/VmInspectorPlan.md section 3, the allocation table). `sequence` counts
// the blocks the session has allocated, from 1; a block moved by `HeapRealloc` keeps its site and its sequence.
struct VmAllocationSite {
  size_t functionIndex = 0;
  size_t instructionPointer = 0;
  // The task that ran the allocating step (1 is the main task).
  uint64_t task = 1;
  uint64_t sequence = 0;
};

// A side table of a debug session, filled only at `HeapAlloc`, `HeapAllocBytes`, `HeapRealloc` and `HeapFree`; the
// heap itself neither knows nor stores it. The session names the step's site with `beginSite` before it steps one of
// those opcodes, and the session's kernel host reports the addresses the heap answered. Lookups only: nothing
// iterates the table, so its order cannot reach an output.
class VmAllocationTable {
public:
  void beginSite(size_t functionIndex, size_t instructionPointer, uint64_t task) {
    site_.functionIndex = functionIndex;
    site_.instructionPointer = instructionPointer;
    site_.task = task;
  }

  // A new block at `address` allocated at the current site. Address 0 (an empty allocation) has no block.
  void recordAllocation(uint64_t address) {
    if (address == 0) {
      return;
    }
    VmAllocationSite site = site_;
    site.sequence = ++allocated_;
    sites_[address] = site;
  }

  void recordFree(uint64_t address) {
    sites_.erase(address);
  }

  // The block at `oldAddress` now lives at `newAddress`: its record moves with it. A block the table never saw (a
  // realloc of address 0) is a new allocation at the current site.
  void recordRealloc(uint64_t oldAddress, uint64_t newAddress) {
    const auto found = sites_.find(oldAddress);
    if (found == sites_.end()) {
      recordAllocation(newAddress);
      return;
    }
    if (oldAddress == newAddress) {
      return;
    }
    const VmAllocationSite site = found->second;
    sites_.erase(found);
    if (newAddress != 0) {
      sites_[newAddress] = site;
    }
  }

  const VmAllocationSite *find(uint64_t address) const {
    const auto found = sites_.find(address);
    return found == sites_.end() ? nullptr : &found->second;
  }

  void clear() {
    sites_.clear();
    allocated_ = 0;
    site_ = {};
  }

private:
  VmAllocationSite site_;
  uint64_t allocated_ = 0;
  std::unordered_map<uint64_t, VmAllocationSite> sites_;
};

} // namespace primec
