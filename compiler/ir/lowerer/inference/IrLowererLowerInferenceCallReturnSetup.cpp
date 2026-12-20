#include "inference/IrLowererLowerInferenceSetup.h"
#include "core/IrLowererHirExprView.h"

#include "inference/IrLowererSetupTypeHelpers.h"
#include "inference/IrLowererHirReturnFacts.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

bool runLowerInferenceExprKindCallReturnSetup(const LowerInferenceExprKindCallReturnSetupInput &input,
                                              LowerInferenceSetupBootstrapState &stateInOut,
                                              std::string &errorOut) {
  if (input.defMap == nullptr) {
    errorOut = "native backend missing inference expr-kind call-return setup dependency: defMap";
    return false;
  }
  if (!input.resolveExprPath) {
    errorOut = "native backend missing inference expr-kind call-return setup dependency: resolveExprPath";
    return false;
  }
  if (!input.isArrayCountCall) {
    errorOut = "native backend missing inference expr-kind call-return setup dependency: isArrayCountCall";
    return false;
  }
  if (!input.isStringCountCall) {
    errorOut = "native backend missing inference expr-kind call-return setup dependency: isStringCountCall";
    return false;
  }
  if (!stateInOut.resolveMethodCallDefinition) {
    errorOut = "native backend missing inference expr-kind call-return setup state: resolveMethodCallDefinition";
    return false;
  }

  const auto resolveExprPath = input.resolveExprPath;
  const auto isArrayCountCall = input.isArrayCountCall;
  const auto isStringCountCall = input.isStringCountCall;
  auto isNamespacedCollectionReceiverProbeCall = [](const HirExprView &candidate) {
    if (candidate.kind() != HirExprKind::Call || candidate.isMethodCall ||
        candidate.name().empty()) {
      return false;
    }
    std::string collectionName;
    std::string helperName;
    if (!getNamespacedCollectionHelperName(candidate, collectionName, helperName)) {
      return false;
    }
    if (collectionName == "vector") {
      if (helperName == "at" || helperName == "at_unsafe" || helperName == "push" || helperName == "reserve" ||
          helperName == "remove_at" || helperName == "remove_swap") {
        return candidate.args().size() == 2;
      }
      if (helperName == "count" || helperName == "capacity" || helperName == "pop" || helperName == "clear") {
        return candidate.args().size() == 1;
      }
      return false;
    }
    if (collectionName != "map") {
      return false;
    }
    if (helperName == "at" || helperName == "at_unsafe") {
      return candidate.args().size() == 2;
    }
    if (collection_helpers::isCountHelperName(helperName)) {
      return candidate.args().size() == 1;
    }
    return false;
  };
  auto resolveDefinitionCallReturnKindForCandidate =
      [resolveExprPath](
          const HirExprView &candidate, LocalInfo::ValueKind &candidateKindOut, bool &matchedOut) {
        bool definitionMatched = false;
        const bool resolved = resolveDefinitionCallReturnKindFromHir(
            candidate, resolveExprPath(candidate), false, candidateKindOut, &definitionMatched);
        matchedOut = definitionMatched;
        return resolved;
      };

  stateInOut.inferCallExprDirectReturnKind =
      [isArrayCountCall,
       isStringCountCall,
       isNamespacedCollectionReceiverProbeCall,
       resolveDefinitionCallReturnKindForCandidate](
          const HirExprView &expr, const LocalMap &localsIn, LocalInfo::ValueKind &kindOut) {
        return resolveCallExpressionReturnKind(
            expr,
            localsIn,
            [&](const HirExprView &candidate,
                const LocalMap &,
                LocalInfo::ValueKind &candidateKindOut,
                bool &matchedOut) {
              if (isNamespacedCollectionReceiverProbeCall(candidate)) {
                matchedOut = false;
                return false;
              }
              return resolveDefinitionCallReturnKindForCandidate(candidate, candidateKindOut, matchedOut);
            },
            [&](const HirExprView &candidate,
                const LocalMap &,
                LocalInfo::ValueKind &candidateKindOut,
                bool &matchedOut) {
              bool hirMatched = false;
              const bool hirResolved =
                  resolveCallReturnKindFromHir(candidate, false, candidateKindOut, &hirMatched);
              if (hirMatched) {
                matchedOut = true;
                return hirResolved;
              }
              if (!isNamespacedCollectionReceiverProbeCall(candidate)) {
                matchedOut = false;
                return false;
              }
              return resolveDefinitionCallReturnKindForCandidate(candidate, candidateKindOut, matchedOut);
            },
            [&](const HirExprView &candidate,
                const LocalMap &,
                LocalInfo::ValueKind &candidateKindOut,
                bool &matchedOut) {
              return resolveCallReturnKindFromHir(candidate, false, candidateKindOut, &matchedOut);
            },
            kindOut);
      };
  return true;
}

} // namespace primec::ir_lowerer
