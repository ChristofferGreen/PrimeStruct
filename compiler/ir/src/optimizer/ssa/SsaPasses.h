#pragma once

#include <string>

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

bool runIfConvertSsa(SsaFunction &function,
                     const SsaModule &module,
                     const IrPassContext &context,
                     bool &changed,
                     std::string &error);

bool runLocalSroaSsa(SsaFunction &function,
                     const SsaModule &module,
                     const IrPassContext &context,
                     bool &changed,
                     std::string &error);

} // namespace primec::ir_opt
