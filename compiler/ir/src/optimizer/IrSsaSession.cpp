#include "primec/ir/optimizer/IrSsaSession.h"
#include "primec/ir/optimizer/SsaFunctionOptCache.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"
#include "primec/support/CompilerSourceId.h"

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>
#if defined(__APPLE__)
#include <pthread.h>
#endif

namespace primec {
namespace {

constexpr size_t ParallelMinFunctions = 8;
constexpr uint64_t ParallelMinInstructions = 256;
constexpr size_t MaxParallelWorkers = 8;

size_t computeWorkerCount(size_t maxWorkers) {
  if (maxWorkers <= 1) {
    return 1;
  }
  const unsigned hw = std::thread::hardware_concurrency();
  const size_t hardwareCount = hw == 0 ? 1u : static_cast<size_t>(hw);
  return std::min({hardwareCount, MaxParallelWorkers, maxWorkers});
}

uint64_t countFunctionInstructions(const SsaFunction &function) {
  uint64_t total = 0;
  for (const SsaBlock &block : function.blocks) {
    total += block.instructions.size();
  }
  return total;
}

struct PerFunctionPassResult {
  bool ok = true;
  bool changed = false;
  std::string error;
};

} // namespace

IrSsaSession::Outcome IrSsaSession::runOnActiveSsa(IrModule *module,
                                                   const IrOptimizationPass &pass,
                                                   const IrPassContext &context,
                                                   bool verify,
                                                   bool &changed,
                                                   std::string &error) {
  changed = false;
  lastPassRanInParallel_ = false;
  if (pass.runSsa == nullptr && pass.runSsaModule == nullptr) {
    return Outcome::Unsupported;
  }
  SsaModule &ssa = activeSsa();
  if (functionVersions_.size() != ssa.functions.size()) {
    functionVersions_.assign(ssa.functions.size(), 1);
    passCleanVersions_.clear();
  }
  std::vector<size_t> changedFunctions;
  if (pass.runSsaModule != nullptr) {
    bool moduleChanged = false;
    if (!pass.runSsaModule(ssa, context, moduleChanged, changedFunctions, error)) {
      valid_ = false;
      return Outcome::Failed;
    }
    if (!moduleChanged || changedFunctions.empty()) {
      return Outcome::Ran;
    }
    if (ssa.functions.size() != functionVersions_.size()) {
      functionVersions_.assign(ssa.functions.size(), 1);
      passCleanVersions_.clear();
    } else {
      for (const size_t index : changedFunctions) {
        if (index < functionVersions_.size()) {
          ++functionVersions_[index];
        }
      }
    }
  } else {
    SsaFunctionOptCache *const activeCache =
        useDefaultCache_ ? &globalSsaFunctionOptCache() : cache_;
    const bool useCache = activeCache != nullptr && pass.ssaCacheable && !pass.info.name.empty();
    const bool trackIntraSessionClean =
        activeCache == nullptr && pass.ssaCacheable && !pass.info.name.empty();
    std::vector<uint64_t> *cleanVersions = nullptr;
    if (trackIntraSessionClean) {
      cleanVersions = &passCleanVersions_[pass.info.name];
      if (cleanVersions->size() != ssa.functions.size()) {
        cleanVersions->assign(ssa.functions.size(), 0);
      }
    }

    std::vector<size_t> eligible;
    eligible.reserve(ssa.functions.size());
    uint64_t totalInstructions = 0;
    for (size_t index = 0; index < ssa.functions.size(); ++index) {
      const SsaFunction &function = ssa.functions[index];
      if (function.isImport || function.blocks.empty()) {
        continue;
      }
      if (cleanVersions != nullptr && (*cleanVersions)[index] == functionVersions_[index]) {
        continue;
      }
      eligible.push_back(index);
      totalInstructions += countFunctionInstructions(function);
    }
    if (eligible.empty()) {
      return Outcome::Ran;
    }

    const std::string &compilerSourceId = compilerSourceBuildId();

    std::vector<PerFunctionPassResult> results(eligible.size());
    auto runOne = [&](size_t pos) {
      const size_t index = eligible[pos];
      SsaFunction &function = ssa.functions[index];
      PerFunctionPassResult &slot = results[pos];

      bool functionChanged = false;
      bool cacheHit = false;
      SsaFunctionOptCacheKey cacheKey;
      if (useCache) {
        cacheKey = makeSsaFunctionOptCacheKey(
            compilerSourceId, context.target, pass.info.name, hashSsaFunctionForOptCache(function));
        cacheHit = activeCache->lookup(cacheKey, functionChanged, function);
      }

      if (!cacheHit) {
        std::string functionError;
        if (!pass.runSsa(function, ssa, context, functionChanged, functionError)) {
          slot.ok = false;
          slot.error = std::move(functionError);
          return;
        }
        if (useCache) {
          activeCache->store(cacheKey, functionChanged, function);
        }
      }

      if (module != nullptr && !functionChanged && pass.ssaCanonicalizes) {
        IrFunction emitted;
        std::string emitError;
        functionChanged =
            convertSsaFunctionToPsir(function, emitted, emitError) &&
            emitted.instructions.size() < module->functions[index].instructions.size();
      }
      slot.changed = functionChanged;
    };

    const size_t workerCount = computeWorkerCount(maxWorkers_);
    const bool runParallel = workerCount > 1 && eligible.size() >= ParallelMinFunctions &&
                             totalInstructions >= ParallelMinInstructions;
    if (runParallel) {
      lastPassRanInParallel_ = true;
      const size_t spawnedCount = std::min(workerCount, eligible.size()) - 1;
      std::atomic<size_t> nextPos{0};
      auto worker = [&]() {
        for (;;) {
          const size_t pos = nextPos.fetch_add(1, std::memory_order_relaxed);
          if (pos >= eligible.size()) {
            break;
          }
          runOne(pos);
        }
      };
#if defined(__APPLE__)
      // macOS secondary pthreads default to a 512 KB stack; match the main thread's 8 MB stack so
      // deep dominator-tree passes (CVP, GVN) never SIGBUS on large functions.
      constexpr size_t WorkerStackBytes = 8u * 1024u * 1024u;
      pthread_attr_t attr;
      pthread_attr_init(&attr);
      pthread_attr_setstacksize(&attr, WorkerStackBytes);
      using WorkerFn = decltype(worker);
      auto trampoline = [](void *arg) -> void * {
        (*static_cast<WorkerFn *>(arg))();
        return nullptr;
      };
      std::vector<pthread_t> threads;
      threads.reserve(spawnedCount);
      for (size_t i = 0; i < spawnedCount; ++i) {
        pthread_t tid{};
        if (pthread_create(&tid, &attr, trampoline, &worker) == 0) {
          threads.push_back(tid);
        }
      }
      pthread_attr_destroy(&attr);
      worker();
      for (pthread_t tid : threads) {
        pthread_join(tid, nullptr);
      }
#else
      std::vector<std::thread> threads;
      threads.reserve(spawnedCount);
      for (size_t i = 0; i < spawnedCount; ++i) {
        threads.emplace_back(worker);
      }
      worker();
      for (std::thread &thread : threads) {
        thread.join();
      }
#endif
    } else {
      for (size_t pos = 0; pos < eligible.size(); ++pos) {
        runOne(pos);
      }
    }

    // Deterministic reduction: report the lowest-index error and keep changedFunctions sorted.
    for (size_t pos = 0; pos < eligible.size(); ++pos) {
      if (!results[pos].ok) {
        error = std::move(results[pos].error);
        valid_ = false;
        return Outcome::Failed;
      }
      const size_t index = eligible[pos];
      if (results[pos].changed) {
        changedFunctions.push_back(index);
        ++functionVersions_[index];
      } else if (cleanVersions != nullptr) {
        (*cleanVersions)[index] = functionVersions_[index];
      }
    }
  }
  if (changedFunctions.empty()) {
    return Outcome::Ran;
  }
  changed = true;
  if (verify) {
    std::string verifyError;
    if (!verifySsaModule(ssa, verifyError)) {
      error = std::string("the SSA form is invalid after ") + std::string(pass.info.name) + ": " +
              verifyError;
      valid_ = false;
      return Outcome::Failed;
    }
  }
  if (module != nullptr) {
    if (ssa.functions.size() != module->functions.size() || ssa.entryIndex != module->entryIndex) {
      if (!convertSsaToPsir(ssa, *module, error)) {
        valid_ = false;
        return Outcome::Failed;
      }
    } else {
      for (const size_t index : changedFunctions) {
        if (!convertSsaFunctionToPsir(ssa.functions[index], module->functions[index], error)) {
          valid_ = false;
          return Outcome::Failed;
        }
      }
    }
  }
  return Outcome::Ran;
}

IrSsaSession::Outcome IrSsaSession::run(IrModule &module,
                                        const IrOptimizationPass &pass,
                                        const IrPassContext &context,
                                        bool verify,
                                        bool &changed,
                                        std::string &error) {
  changed = false;
  if (unsupported_) {
    return Outcome::Unsupported;
  }
  if (!valid_) {
    std::string conversionError;
    if (!convertPsirToSsa(module, ssa_, conversionError, nullptr, {true})) {
      unsupported_ = true;
      return Outcome::Unsupported;
    }
    valid_ = true;
  }
  return runOnActiveSsa(&module, pass, context, verify, changed, error);
}

IrSsaSession::Outcome IrSsaSession::run(const IrOptimizationPass &pass,
                                        const IrPassContext &context,
                                        bool verify,
                                        bool &changed,
                                        std::string &error) {
  changed = false;
  if (!valid_ || unsupported_) {
    return Outcome::Unsupported;
  }
  return runOnActiveSsa(nullptr, pass, context, verify, changed, error);
}

} // namespace primec
