#include "IrSsaSession.h"

#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include <vector>

namespace primec {

IrSsaSession::Outcome IrSsaSession::runOnActiveSsa(IrModule *module,
                                                   const IrOptimizationPass &pass,
                                                   const IrPassContext &context,
                                                   bool verify,
                                                   bool &changed,
                                                   std::string &error) {
  changed = false;
  if (pass.runSsa == nullptr && pass.runSsaModule == nullptr) {
    return Outcome::Unsupported;
  }
  SsaModule &ssa = activeSsa();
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
  } else {
    for (size_t index = 0; index < ssa.functions.size(); ++index) {
      SsaFunction &function = ssa.functions[index];
      if (function.isImport || function.blocks.empty()) {
        continue;
      }
      bool functionChanged = false;
      if (!pass.runSsa(function, ssa, context, functionChanged, error)) {
        // The function may be half rewritten: the copy is no longer worth keeping.
        valid_ = false;
        return Outcome::Failed;
      }
      if (module != nullptr && !functionChanged && pass.ssaCanonicalizes) {
        IrFunction emitted;
        std::string emitError;
        functionChanged =
            convertSsaFunctionToPsir(function, emitted, emitError) &&
            emitted.instructions.size() < module->functions[index].instructions.size();
      }
      if (functionChanged) {
        changedFunctions.push_back(index);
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
