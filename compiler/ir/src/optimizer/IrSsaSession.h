#pragma once

#include <optional>
#include <string>
#include <utility>

#include "primec/ir/IrOptimizer.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Runs the optimization passes written on the typed SSA form (primec/ir/ssa/SsaModule.h) over a PSIR module.
//
// The session converts the module to SSA the first time an SSA pass runs and keeps that copy for the passes that follow,
// so a run of consecutive SSA passes converts once. After a pass changed a function, the function is written back to the
// PSIR module (the module is always current: the pass report counts its instructions and the verifier reads it). A pass
// that works on PSIR changes the module behind the session's back; the caller says so with `invalidate`, and the next
// SSA pass converts again.
class IrSsaSession {
public:
  enum class Outcome {
    // The pass ran (and `changed` says whether it did anything).
    Ran,
    // The module cannot be converted; nothing ran and the caller falls back to the PSIR form of the pass.
    Unsupported,
    // The pass failed; `error` says how.
    Failed,
  };

  Outcome run(IrModule &module,
              const IrOptimizationPass &pass,
              const IrPassContext &context,
              bool verify,
              bool &changed,
              std::string &error);

  // Moves the SSA copy out when it is current (the PSIR module reads exactly as it does); `out` stays empty otherwise.
  // The session needs no further use after this.
  void release(std::optional<SsaModule> &out) {
    if (valid_ && !unsupported_) {
      out = std::move(ssa_);
      valid_ = false;
    }
  }

  void invalidate() {
    valid_ = false;
    unsupported_ = false;
  }

private:
  SsaModule ssa_;
  bool valid_ = false;
  bool unsupported_ = false;
};

} // namespace primec
