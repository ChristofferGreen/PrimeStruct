#pragma once

#include <functional>

#include "primec/runtime/VmStateSnapshot.h"

namespace primec {

// The 64 bits of the live heap slot at an address; false when the address names none.
using VmHeapSlotReader = std::function<bool(uint64_t address, uint64_t &value)>;

// The typed walk of docs/architecture/VmInspectorPlan.md section 3: gives each live heap block of `snapshot.heap` its owner and
// type in `snapshot.owners` (one entry per block, in block order). The roots are the locals of every frame; the walk
// follows the `Pointer<T>`, `Reference<T>` and `Ref<T>` values that hold a heap address, then inside a reached block
// the fields of its struct elements through the struct layouts of `module`. A block is owned by the first path that
// reaches it (tasks by id, frames innermost first, locals in slot order); a block no path reaches keeps
// `owned == false`. `retainedBytes` of a block is its own size plus that of every block reached through it.
void assignHeapOwners(VmStateSnapshot &snapshot,
                      const IrModule &module,
                      const VmHeapSlotReader &readSlot);

} // namespace primec
