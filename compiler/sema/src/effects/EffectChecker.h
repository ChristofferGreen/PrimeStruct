#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "helpers/SemanticsHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/semantics/EffectCeiling.h"
#include "primec/semantics/Semantics.h"
#include "primec/semantics/EffectInference.h"

namespace primec::semantics {

struct EffectScope {
  std::unordered_set<std::string> &activeEffects;
  std::unordered_set<std::string> previous;

  EffectScope(std::unordered_set<std::string> &activeEffectsIn,
              std::unordered_set<std::string> nextIn)
      : activeEffects(activeEffectsIn), previous(std::move(activeEffectsIn)) {
    activeEffects = std::move(nextIn);
  }

  ~EffectScope() {
    activeEffects = std::move(previous);
  }
};

struct EffectCallerContext {
  const std::unordered_set<std::string> &activeEffects;
  std::string_view definitionPath;
  const Definition *currentDefinition = nullptr;
  const Execution *currentExecution = nullptr;
};

struct EffectCheckerHost {
  const Program &program;
  const std::unordered_map<std::string, const Definition *> &defMap;
  const std::unordered_map<std::string, std::vector<ParameterInfo>> &paramsByDef;
  const std::unordered_set<std::string> &structNames;
  std::function<std::string(const Expr &)> resolveCalleePath;
  std::function<bool(const Expr &, std::string)> failExprDiagnostic;
  std::function<bool(const Definition &, std::string)> failDefinitionDiagnostic;
  std::function<bool(const Execution &, std::string)> failExecutionDiagnostic;
  std::function<bool(std::string)> failUncontextualizedDiagnostic;
};

// Standalone semantic effect/capability checker and effect-demand recorder.
class EffectChecker {
public:
  explicit EffectChecker(EffectCheckerHost host);

  static void expandEffectImplications(std::unordered_set<std::string> &effects);
  static void expandEffectImplications(std::vector<std::string> &effects);
  static std::unordered_set<std::string>
  resolveEffectsWithDefaults(const std::vector<Transform> &transforms,
                             const std::unordered_set<std::string> &defaultEffects,
                             const std::unordered_set<std::string> &entryDefaultEffects,
                             bool isEntry);
  static std::vector<EffectCeilingViolation>
  findCeilingViolations(const Program &program,
                        const std::string &entryPath,
                        const std::vector<std::string> &allowedEffects,
                        const std::vector<std::string> &defaultEffects,
                        const std::vector<std::string> &entryDefaultEffects,
                        const std::function<bool(int, int)> &isTrustedLocation = nullptr);
  static std::string recordingOwner(std::string_view definitionPath,
                                    const Definition *currentDefinition);

  bool initializeDefaultEffects(const std::vector<std::string> &defaultEffects,
                                const std::vector<std::string> &entryDefaultEffects);
  std::unordered_set<std::string> resolveEffects(const std::vector<Transform> &transforms,
                                                 bool isEntry) const;
  bool validateCapabilitiesSubset(const std::vector<Transform> &transforms,
                                  const std::string &context,
                                  const EffectCallerContext &caller) const;
  bool requireEffect(const std::string &effect, const EffectCallerContext &caller);
  bool validateCalleeEffects(const Expr &expr,
                             const Definition &callee,
                             const EffectCallerContext &caller);
  bool validateFunctionBoxEffects(const Expr &expr,
                                  const Expr *diagnosticSite,
                                  const EffectCallerContext &caller);
  bool validateExprTreeFunctionBoxEffects(const Expr &expr,
                                          const Expr &diagnosticSite,
                                          const EffectCallerContext &caller);
  bool resolveExecutionEffects(const Expr &expr,
                               const std::unordered_set<std::string> &enclosingActiveEffects,
                               std::unordered_set<std::string> &effectsOut) const;
  const std::unordered_set<std::string> &everyEffectName();
  InferredEffects inferredEffects() const;
  void mergeDemands(const EffectDemandGraph &other);

  const EffectDemandGraph &effectDemands() const {
    return effectDemands_;
  }
  const std::unordered_set<std::string> &defaultEffectSet() const {
    return defaultEffectSet_;
  }
  const std::unordered_set<std::string> &entryDefaultEffectSet() const {
    return entryDefaultEffectSet_;
  }

private:
  EffectCheckerHost host_;
  std::unordered_set<std::string> defaultEffectSet_;
  std::unordered_set<std::string> entryDefaultEffectSet_;
  std::unordered_set<std::string> everyEffectName_;
  EffectDemandGraph effectDemands_;
};

} // namespace primec::semantics
