#pragma once

// One run of a test module on the VM for `primec --test` (compiler/driver/include/primec/pipeline/TestCommand.h). A plain run takes the
// VM's normal path. A run that collects coverage steps the module through a debug session and counts each instruction
// at its `before` hook, so a run that does not ask installs no hook and pays nothing.

#include "primec/ir/Ir.h"

#include <cstdint>
#include <string>
#include <vector>

namespace primec {

// One instruction a traced run executed: where it is in the module.
struct VmTraceStep {
  size_t function = 0;
  size_t instruction = 0;
};

struct VmTestRunResult {
  // False when the VM stopped with a fault or could not start; `error` then holds the text.
  bool completed = false;
  int exitCode = 0;
  std::string error;
  // With coverage: the times each instruction of each function ran, `hits[function][instruction]`.
  std::vector<std::vector<uint64_t>> hits;
  // With `runVmTrace`: the last instructions the run executed (oldest first) and how many it executed in all.
  std::vector<VmTraceStep> trace;
  uint64_t steps = 0;
};

// `foreignLinkArgs` are the C++ compiler arguments of the bridge to the program's C functions (`--link-arg` and the
// include directory of its headers); a module without foreign imports ignores them.
VmTestRunResult runVmTest(const IrModule &module,
                          bool collectCoverage,
                          const std::vector<std::string> &foreignLinkArgs = {});

// A run that keeps the last `window` instructions it executed (`trace`, ending at the one that faulted when the run
// stops with a fault) and the number executed (`steps`). It steps the module through a debug session, so it is slower
// than `runVmTest`; the property replay of `primec --prove` uses it for one run per failed obligation.
VmTestRunResult runVmTrace(const IrModule &module,
                           size_t window,
                           const std::vector<std::string> &foreignLinkArgs = {});

} // namespace primec
