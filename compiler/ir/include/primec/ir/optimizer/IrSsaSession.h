#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "primec/ir/IrOptimizer.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

class SsaFunctionOptCache;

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

  IrSsaSession() = default;
  // Wraps a pre-built SsaModule so SSA passes run directly on it without calling convertPsirToSsa.
  explicit IrSsaSession(SsaModule &module) : externalSsa_(&module), valid_(true) {
  }

  Outcome run(IrModule &module,
              const IrOptimizationPass &pass,
              const IrPassContext &context,
              bool verify,
              bool &changed,
              std::string &error);

  // Runs an SSA pass directly on the session's pre-built SsaModule without converting from PSIR.
  Outcome run(const IrOptimizationPass &pass,
              const IrPassContext &context,
              bool verify,
              bool &changed,
              std::string &error);

  // Moves the SSA copy out when it is current (the PSIR module reads exactly as it does); `out` stays empty otherwise.
  // The session needs no further use after this.
  void release(std::optional<SsaModule> &out) {
    if (valid_ && !unsupported_ && externalSsa_ == nullptr) {
      out = std::move(ssa_);
      valid_ = false;
    }
  }

  void invalidate() {
    valid_ = false;
    unsupported_ = false;
    functionVersions_.clear();
    passCleanVersions_.clear();
  }

  // Controls parallel per-function worker cap (default: min(hardware_concurrency, 8)).
  // Passing 1 forces serial execution.
  void setMaxWorkers(size_t maxWorkers) {
    maxWorkers_ = maxWorkers;
  }

  // Sets the content-addressed per-function optimization cache; pass nullptr to disable caching.
  void setCache(SsaFunctionOptCache *cache) {
    cache_ = cache;
    useDefaultCache_ = false;
  }

  // Returns true when the last `run` executed per-function passes across multiple worker threads.
  bool lastPassRanInParallel() const {
    return lastPassRanInParallel_;
  }

private:
  Outcome runOnActiveSsa(IrModule *module,
                         const IrOptimizationPass &pass,
                         const IrPassContext &context,
                         bool verify,
                         bool &changed,
                         std::string &error);

  SsaModule &activeSsa() {
    return externalSsa_ != nullptr ? *externalSsa_ : ssa_;
  }

  SsaModule ssa_;
  SsaModule *externalSsa_ = nullptr;
  bool valid_ = false;
  bool unsupported_ = false;
  size_t maxWorkers_ = 8;
  SsaFunctionOptCache *cache_ = nullptr;
  bool useDefaultCache_ = false;
  bool lastPassRanInParallel_ = false;
  std::vector<uint64_t> functionVersions_;
  std::unordered_map<std::string_view, std::vector<uint64_t>> passCleanVersions_;
};

} // namespace primec
