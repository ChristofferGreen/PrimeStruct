#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/runtime/Vm.h"

namespace primec {

// The typed state of a stopped debug session (docs/spec/vm-design.md, State snapshot): per task its frames with
// locals by name and type, and the heap the tasks share. Locals take their names and types from
// `IrLocalDebugSlot`; the slots the lowerer names `local.field` are the fields of the struct local `local`
// (compiler/ir/lowerer/core/IrLowererLocalDebugNames.h).

// One local or one field of a struct local. `slot` is the frame slot that holds the value; a struct value has
// `fields` and no value of its own (`raw` is 0).
struct VmStateValue {
  uint32_t slot = 0;
  std::string name;
  std::string typeName;
  uint64_t raw = 0;
  // `raw` read as `typeName` (a signed `i32`, a `f64`, a `bool`, an address in hex); the decimal `raw` for a type
  // without a reading.
  std::string value;
  std::vector<VmStateValue> fields;
};

struct VmStateFrame {
  size_t functionIndex = 0;
  std::string function;
  size_t instructionPointer = 0;
  // 0 when the instruction has no source position.
  uint32_t line = 0;
  uint32_t column = 0;
  std::string sourceUnit;
  std::vector<VmStateValue> locals;
  // The raw 64 bits of every slot of the frame (the walk of VmHeapOwners.h reads stack addresses through them); not in
  // the JSON.
  std::vector<uint64_t> slots;
};

struct VmStateTask {
  uint64_t id = 1;
  std::string name;
  // The innermost call first.
  std::vector<VmStateFrame> frames;
};

// Where a live heap block was allocated, from the session's allocation table (VmAllocationTable.h). `known` is false
// for a block the table has no record of.
struct VmHeapCreatedBy {
  bool known = false;
  std::string function;
  size_t functionIndex = 0;
  size_t instructionPointer = 0;
  // 0 when the instruction has no source position.
  uint32_t line = 0;
  uint32_t column = 0;
  // The task that ran the allocating step, and the block's number among the session's allocations (from 1).
  uint64_t task = 0;
  uint64_t sequence = 0;
};

// The owner of one live heap block (VmHeapOwners.h). `owned` is false for a block no typed path reaches: a leak, or
// memory held only through a raw pointer.
struct VmHeapBlockOwner {
  bool owned = false;
  // Where the path starts: the task and the function of the frame whose local it names.
  uint64_t task = 0;
  std::string function;
  // From the local, through fields and elements: `seg.items.data`, `rows.data[2].name`.
  std::string path;
  // What one element of the block is: `i32`, `/Point`, `Pointer<i32>`. Empty when no walk typed the block.
  std::string typeName;
  uint64_t elements = 0;
  // The block's own bytes plus those of every block reached through it.
  uint64_t retainedBytes = 0;
  VmHeapCreatedBy createdBy;
};

struct VmStateSnapshot {
  VmDebugSessionState state = VmDebugSessionState::Idle;
  // The task that runs next, and so the one a stop is in.
  uint64_t stoppedTask = 1;
  // In task id order.
  std::vector<VmStateTask> tasks;
  // The heap is one for all tasks; both lists are in address order.
  VmHeapDescription heap;
  // One entry per `heap.blocks` entry, same order.
  std::vector<VmHeapBlockOwner> owners;
};

// Reads the state of a session at its stop. False with `error` when a frame names a function the module lacks.
bool collectVmStateSnapshot(const VmDebugSession &session,
                            const IrModule &module,
                            VmStateSnapshot &out,
                            std::string &error);

// The snapshot as one JSON object without line breaks (the shape is in docs/spec/vm-design.md).
std::string encodeVmStateSnapshotJson(const VmStateSnapshot &snapshot);

} // namespace primec
