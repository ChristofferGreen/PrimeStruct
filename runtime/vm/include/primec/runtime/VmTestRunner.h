#pragma once

// One run of a test module on the VM for `primec --test` (compiler/driver/include/primec/pipeline/TestCommand.h). A plain run takes the
// VM's normal path. A run that collects coverage steps the module through a debug session and counts each instruction
// at its `before` hook, so a run that does not ask installs no hook and pays nothing.

#include "primec/ir/Ir.h"

#include <cstdint>
#include <string>
#include <vector>

namespace primec {

struct VmTestRunResult {
  // False when the VM stopped with a fault or could not start; `error` then holds the text.
  bool completed = false;
  int exitCode = 0;
  std::string error;
  // With coverage: the times each instruction of each function ran, `hits[function][instruction]`.
  std::vector<std::vector<uint64_t>> hits;
};

VmTestRunResult runVmTest(const IrModule &module, bool collectCoverage);

} // namespace primec
