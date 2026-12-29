#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "primec/ir/IrOptimizer.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec::ir_opt {

// The optimization passes written on the typed SSA form, one translation unit each. A pass rewrites one function in
// place, sets `changed` when it did, and returns false with `error` set only for an internal failure; `module` is the
// whole module, for what a function needs to know about its callees. They leave a function the SSA verifier accepts.
bool runPeepholeSsa(SsaFunction &function,
                    const SsaModule &module,
                    const IrPassContext &context,
                    bool &changed,
                    std::string &error);

bool runConstFoldSsa(SsaFunction &function,
                     const SsaModule &module,
                     const IrPassContext &context,
                     bool &changed,
                     std::string &error);

bool runCfgSimplifySsa(SsaFunction &function,
                       const SsaModule &module,
                       const IrPassContext &context,
                       bool &changed,
                       std::string &error);

bool runDeadStoreSsa(SsaFunction &function,
                     const SsaModule &module,
                     const IrPassContext &context,
                     bool &changed,
                     std::string &error);

bool runCopyPropSsa(SsaFunction &function,
                    const SsaModule &module,
                    const IrPassContext &context,
                    bool &changed,
                    std::string &error);

bool runLoopRotateSsa(SsaFunction &function,
                      const SsaModule &module,
                      const IrPassContext &context,
                      bool &changed,
                      std::string &error);

bool runLicmSsa(SsaFunction &function,
                const SsaModule &module,
                const IrPassContext &context,
                bool &changed,
                std::string &error);

bool runIfConvertSsa(SsaFunction &function,
                     const SsaModule &module,
                     const IrPassContext &context,
                     bool &changed,
                     std::string &error);

bool runSimdVectorizeSsa(SsaFunction &function,
                         const SsaModule &module,
                         const IrPassContext &context,
                         bool &changed,
                         std::string &error);

bool runLocalSroaSsa(SsaFunction &function,
                     const SsaModule &module,
                     const IrPassContext &context,
                     bool &changed,
                     std::string &error);

bool runMem2RegSsa(SsaFunction &function,
                   const SsaModule &module,
                   const IrPassContext &context,
                   bool &changed,
                   std::string &error);

bool runTailMergeSsa(SsaFunction &function,
                     const SsaModule &module,
                     const IrPassContext &context,
                     bool &changed,
                     std::string &error);

bool runTailSelfLoopSsa(SsaFunction &function,
                        const SsaModule &module,
                        const IrPassContext &context,
                        bool &changed,
                        std::string &error);

bool runSccpSsa(SsaFunction &function,
                const SsaModule &module,
                const IrPassContext &context,
                bool &changed,
                std::string &error);

bool runCvpSsa(SsaFunction &function,
               const SsaModule &module,
               const IrPassContext &context,
               bool &changed,
               std::string &error);

bool runGvnSsa(SsaFunction &function,
               const SsaModule &module,
               const IrPassContext &context,
               bool &changed,
               std::string &error);

// Module-level SSA pass: budgeted direct-call function inlining.
bool runInlineSsaModule(SsaModule &module,
                        const IrPassContext &context,
                        bool &changed,
                        std::vector<size_t> &changedFunctions,
                        std::string &error);

// Module-level SSA pass: interprocedural dead-function elimination from entryIndex.
bool runDeadFunctionsSsaModule(SsaModule &module,
                               const IrPassContext &context,
                               bool &changed,
                               std::vector<size_t> &changedFunctions,
                               std::string &error);

bool runMemForwardSsa(SsaFunction &function,
                      const SsaModule &module,
                      const IrPassContext &context,
                      bool &changed,
                      std::string &error);

bool runIvElimSsa(SsaFunction &function,
                  const SsaModule &module,
                  const IrPassContext &context,
                  bool &changed,
                  std::string &error);

// Module-level SSA pass: eliminates SextI32 instructions whose operand is proved in
// [INT32_MIN, INT32_MAX] by Tier 1 SsaRangeAnalysis.
bool runSextElimSsaModule(SsaModule &module,
                          const IrPassContext &context,
                          bool &changed,
                          std::vector<size_t> &changedFunctions,
                          std::string &error);

// Module-level SSA pass: runs Tier 1 SsaRangeAnalysis once across the module and erases proved
// Bounds/Contract (including explicit zero-guard) branches into fault blocks.
bool runEraseProvedChecksSsaModule(SsaModule &module,
                                   const IrPassContext &context,
                                   bool &changed,
                                   std::vector<size_t> &changedFunctions,
                                   std::string &error);

} // namespace primec::ir_opt
