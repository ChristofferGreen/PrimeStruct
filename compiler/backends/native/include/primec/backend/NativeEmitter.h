#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"

namespace primec {

struct SsaModule;

struct NativeEmitterFunctionInstrumentation {
  uint64_t functionIndex = 0;
  std::string functionName;
  uint64_t instructionTotal = 0;
  uint64_t valueStackPushCount = 0;
  uint64_t valueStackPopCount = 0;
  uint64_t spillCount = 0;
  uint64_t reloadCount = 0;
  // x86_64 register allocation (NativeEmitterOptions::registerAllocation): whether this function
  // was emitted from a register plan, how many spill slots the plan needed, and, when allocation
  // was enabled but the function fell back to the template emitter, why.
  bool registerAllocated = false;
  uint64_t registerAllocationSpillSlots = 0;
  std::string registerAllocationFallback;
};

struct NativeEmitterInstrumentation {
  std::vector<NativeEmitterFunctionInstrumentation> perFunction;
  uint64_t totalInstructionCount = 0;
  uint64_t totalValueStackPushCount = 0;
  uint64_t totalValueStackPopCount = 0;
  uint64_t totalSpillCount = 0;
  uint64_t totalReloadCount = 0;
};

struct NativeEmitterOptimizationInstrumentation {
  bool applied = false;
  uint64_t instructionTotalBefore = 0;
  uint64_t instructionTotalAfter = 0;
  uint64_t valueStackPushCountBefore = 0;
  uint64_t valueStackPushCountAfter = 0;
  uint64_t valueStackPopCountBefore = 0;
  uint64_t valueStackPopCountAfter = 0;
  uint64_t spillCountBefore = 0;
  uint64_t spillCountAfter = 0;
  uint64_t reloadCountBefore = 0;
  uint64_t reloadCountAfter = 0;
};

struct NativeEmitterOptions {
  bool enableRegisterCache = true;
  // x86_64 only: keep the hottest locals that no memory access can reach in
  // machine registers (docs/architecture/OptimizingBackendsPlan.md, Phase 3). Off unless the
  // backend turns it on for -O1 and above.
  bool promoteLocals = false;
  // x86_64 only: defer pushes of constants and register-resident locals and
  // compute on registers and immediates, writing operands to the memory stack
  // only where they must outlive an instruction sequence.
  bool deferOperands = false;
  // x86_64 only: allocate registers for every value of a function, locals and operands alike
  // (compiler/backends/native/src/NativeEmitterRegAlloc.h), instead of promoting locals and deferring
  // operands. The PRIMESTRUCT_NATIVE_REGALLOC environment variable forces it on (1) or off (0).
  bool registerAllocation = false;
  // arm64 macOS only: libraries the executable loads (LC_LOAD_DYLIB install paths, for example
  // "@executable_path/libps_ui_appkit.dylib") and takes the program's host functions from, besides libSystem.
  std::vector<std::string> dylibs;
  // arm64 only: the SSA form of the module passed to the emitter, the same program. A function it register-allocates
  // is planned from the SSA function of the same index and emitted by walking it; the others are emitted from the
  // module as before. Null plans every function from the module.
  const SsaModule *ssa = nullptr;
};

// Code to run inside this process (Linux x86_64; compiler/backends/native/include/primec/backend/NativeJit.h runs it):
// the functions, string data and a trampoline, then one page of read-write data the code
// addresses RIP-relative. The image is position-independent.
struct NativeJitImage {
  std::vector<uint8_t> bytes;
  size_t codeBytes = 0; // executable prefix (code and strings), page-aligned
  size_t trampolineOffset = 0;
  size_t dataOffset = 0;   // equal to codeBytes
  uint64_t stackBytes = 0; // machine stack the deepest call chain the VM allows needs
};

class NativeEmitter {
 public:
   // Emits `module` for in-process execution with the VM's fault semantics (see JitFault in
   // compiler/backends/native/src/NativeEmitterInternalsX64.h). Fails when the backend cannot emit it or a
   // function cannot be register-allocated.
   bool emitJitImage(const IrModule &module, NativeJitImage &image, std::string &error) const;
   bool
   emitExecutable(const IrModule &module, const std::string &outputPath, std::string &error) const;
   bool emitExecutable(const IrModule &module,
                       const std::string &outputPath,
                       std::string &error,
                       NativeEmitterInstrumentation *instrumentation) const;
   bool emitExecutable(const IrModule &module,
                       const std::string &outputPath,
                       std::string &error,
                       NativeEmitterInstrumentation *instrumentation,
                       const NativeEmitterOptions &options) const;
};

std::string formatNativeEmitterDebugDump(
    const NativeEmitterInstrumentation &instrumentation,
    const NativeEmitterOptimizationInstrumentation &optimization = NativeEmitterOptimizationInstrumentation{});

// Text for --opt-report on the native backend: one line per function saying whether it was
// register-allocated (with its spill slot count) or emitted by the template path (with the
// reason when allocation was enabled), in function index order.
std::string
formatNativeRegisterAllocationReport(const NativeEmitterInstrumentation &instrumentation);

} // namespace primec
