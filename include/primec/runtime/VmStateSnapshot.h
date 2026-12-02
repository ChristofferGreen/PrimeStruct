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
// (primec/ir_lowerer/IrLowererLocalDebugNames.h).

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
};

struct VmStateTask {
  uint64_t id = 1;
  std::string name;
  // The innermost call first.
  std::vector<VmStateFrame> frames;
};

struct VmStateSnapshot {
  VmDebugSessionState state = VmDebugSessionState::Idle;
  // The task that runs next, and so the one a stop is in.
  uint64_t stoppedTask = 1;
  // In task id order.
  std::vector<VmStateTask> tasks;
  // The heap is one for all tasks; both lists are in address order.
  VmHeapDescription heap;
};

// Reads the state of a session at its stop. False with `error` when a frame names a function the module lacks.
bool collectVmStateSnapshot(const VmDebugSession &session,
                            const IrModule &module,
                            VmStateSnapshot &out,
                            std::string &error);

// The snapshot as one JSON object without line breaks (the shape is in docs/spec/vm-design.md).
std::string encodeVmStateSnapshotJson(const VmStateSnapshot &snapshot);

} // namespace primec
