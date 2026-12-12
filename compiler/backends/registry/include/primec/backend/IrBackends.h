#pragma once

#include "primec/support/Diagnostics.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrBackendCapabilities.h"
#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/support/Options.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace primec {

struct IrBackendDiagnostics {
  DiagnosticCode loweringDiagnosticCode = DiagnosticCode::LoweringError;
  DiagnosticCode validationDiagnosticCode = DiagnosticCode::LoweringError;
  DiagnosticCode inliningDiagnosticCode = DiagnosticCode::LoweringError;
  DiagnosticCode emitDiagnosticCode = DiagnosticCode::EmitError;
  const char *loweringErrorPrefix = "";
  const char *validationErrorPrefix = "";
  const char *inliningErrorPrefix = "";
  const char *emitErrorPrefix = "";
  const char *backendTag = "";
  // How a lowering error names the target (`wasm backend ...`): the lowerer words its errors `native backend`
  // for every target, and `normalizeLoweringError` swaps the name. Empty or `native` leaves the text.
  const char *loweringBackendName = "";
};

struct IrBackendEmitOptions {
  std::string outputPath;
  std::string inputPath;
  // --wasm-profile browser: the wasm backend imports nothing from WASI.
  bool wasmBrowserProfile = false;
  std::vector<std::string> programArgs;
  // Optimization level (0..3) the optexe kinds pass to the host C++ compiler.
  int hostOptimizationLevel = 2;
  // Extra arguments (host libraries, search paths, sources) the exe and optexe kinds append
  // to the host C++ compiler command that links the program (--link-arg).
  std::vector<std::string> linkArgs;
  // IR optimization level the module was prepared at; the native backend keeps
  // locals in registers from -O1.
  int optimizationLevel = 0;
  // --opt-report: backends that make their own optimization decisions describe them in
  // IrBackendEmitResult::report (the native backend lists which functions it register-allocated).
  bool collectReport = false;
  // The VM's task schedule (--vm-schedule-seed); none is the eager default.
  std::optional<uint64_t> vmScheduleSeed;
  // --vm-threads: each VM task runs on an OS thread of its own (docs/spec/vm-design.md, Tasks on threads).
  bool vmThreads = false;
  // --vm-record-sync and --vm-replay-sync: the files of the run's sync-order log (docs/spec/vm-design.md).
  std::string vmRecordSyncPath;
  std::string vmReplaySyncPath;
};

struct IrBackendEmitResult {
  int exitCode = 0;
  std::string report;
};

class IrBackend {
public:
  virtual ~IrBackend() = default;
  virtual std::string_view emitKind() const = 0;
  virtual const IrBackendDiagnostics &diagnostics() const = 0;
  virtual IrValidationTarget validationTarget(const Options &options) const = 0;
  virtual bool requiresOutputPath() const = 0;
  virtual void normalizeLoweringError(std::string &error) const;
  virtual bool emit(const IrModule &module,
                    const IrBackendEmitOptions &options,
                    IrBackendEmitResult &result,
                    std::string &error) const = 0;
  // True for a backend that runs from the typed SSA form of the optimized module (primec/ir/ssa/SsaModule.h): the
  // pipeline then asks the preparation for it and calls `emitSsa` when it has one (the optimizer ran on SSA and the
  // module converts), and `emit` with the PSIR module otherwise. The other backends read PSIR only.
  virtual bool emitsFromSsa() const {
    return false;
  }
  // Emits from SSA; the same module `emit` would get, so the result is the same. Only called when `emitsFromSsa`.
  // `psir` is the PSIR form of `module` that the optimizer's write-back already holds (it writes every function a pass
  // changed back from SSA), so a backend whose target is PSIR runs it as it is and converts nothing a second time.
  virtual bool emitSsa(const SsaModule &module,
                       const IrModule &psir,
                       const IrBackendEmitOptions &options,
                       IrBackendEmitResult &result,
                       std::string &error) const;
};

const IrBackend *findIrBackend(std::string_view emitKind);
std::vector<std::string_view> listIrBackendKinds();

} // namespace primec
