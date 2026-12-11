#include "soa/SemanticsValidateBuiltinSoaRewrites.h"

#include "helpers/SemanticsHelpers.h"
#include "soa/SemanticsValidateBuiltinSoaMetadata.h"
#include "soa/SemanticsValidateSoaRewriteSupport.h"
#include "soa/SemanticsValidateSoaBindingExtraction.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace primec {

struct BuiltinSoaMutatorPreserveFlags {
  bool pushHelper = false;
  bool reserveHelper = false;
  bool vectorPushHelper = false;
  bool vectorReserveHelper = false;
};

void rewriteBuiltinSoaMutatorExpr(Expr &expr,
                                  const SoaBindingMap &bindings,
                                  const BuiltinSoaRewriteScope &scope,
                                  const BuiltinSoaMutatorPreserveFlags &flags) {
  const bool preservePushHelper = flags.pushHelper;
  const bool preserveReserveHelper = flags.reserveHelper;
  const bool preserveVectorPushHelper = flags.vectorPushHelper;
  const bool preserveVectorReserveHelper = flags.vectorReserveHelper;
  auto findBuiltinVectorValueBinding = [&](const Expr &candidate) {
    return primec::findBuiltinVectorValueBinding(candidate, bindings, scope);
  };
  auto findBuiltinSoaValueBinding = [&](const Expr &candidate) {
    return findBuiltinSoaMutatorReceiverBinding(candidate, bindings, scope);
  };

  for (Expr &arg : expr.mutableArgsSpan()) {
    rewriteBuiltinSoaMutatorExpr(arg, bindings, scope, flags);
  }
  if (expr.kind() != Expr::Kind::Call || expr.args().size() != 2 || !expr.templateArgs().empty() ||
      semantics::hasNamedArguments(expr.argNames()) || expr.hasBodyArguments ||
      !expr.bodyArguments().empty()) {
    return;
  }
  const std::string rawHelperName =
      expr.namespacePrefix().empty() ? expr.name() : expr.namespacePrefix() + "/" + expr.name();
  const std::string helperName = builtinSoaMutatorHelperName(rawHelperName);
  if (helperName.empty()) {
    return;
  }
  if ((helperName == "push" && preservePushHelper) ||
      (helperName == "reserve" && preserveReserveHelper)) {
    return;
  }
  const auto receiverBinding = findBuiltinSoaValueBinding(expr.args().front());
  const auto fallbackVectorBinding = receiverBinding.has_value()
                                         ? std::optional<semantics::BindingInfo>{}
                                         : findBuiltinVectorValueBinding(expr.args().front());
  const std::string explicitOldHelperName = oldExplicitSoaMutatorHelperName(rawHelperName);
  const bool preserveVectorHelper =
      (helperName == "push" && preserveVectorPushHelper) ||
      (helperName == "reserve" && preserveVectorReserveHelper);
  if (fallbackVectorBinding.has_value() && preserveVectorHelper) {
    if (expr.isMethodCall) {
      expr.isMethodCall = false;
      expr.isFieldAccess = false;
      expr.setName(semantics::samePathSoaHelperTargetPath(helperName));
      expr.mutableNamespacePrefix().clear();
      expr.mutableTemplateArgs().clear();
    }
    return;
  }
  if (fallbackVectorBinding.has_value() && explicitOldHelperName.empty()) {
    return;
  }
  if (!receiverBinding.has_value() && !fallbackVectorBinding.has_value()) {
    return;
  }

  expr.isMethodCall = false;
  expr.isFieldAccess = false;
  expr.setName(semantics::compatibilitySoaHelperTargetPath(helperName));
  expr.mutableNamespacePrefix().clear();
  expr.mutableTemplateArgs().clear();
  if (receiverBinding.has_value() && !receiverBinding->typeTemplateArg.empty()) {
    expr.mutableTemplateArgs().push_back(receiverBinding->typeTemplateArg);
  } else if (fallbackVectorBinding.has_value() &&
             !fallbackVectorBinding->typeTemplateArg.empty()) {
    expr.mutableTemplateArgs().push_back(fallbackVectorBinding->typeTemplateArg);
  }
}

bool rewriteBuiltinSoaMutatorCalls(Program &program, std::string &error) {
  error.clear();
  const BuiltinSoaMutatorPreserveFlags flags{
      hasVisibleRootSoaHelper(program, "push"),
      hasVisibleRootSoaHelper(program, "reserve"),
      hasVisibleRootSoaHelperForReceiverType(program, "push", "vector"),
      hasVisibleRootSoaHelperForReceiverType(program, "reserve", "vector")};
  rewriteBuiltinSoaDefinitions(
      program,
      extractBuiltinSoaVectorReturnBinding,
      [&](Expr &expr, const SoaBindingMap &bindings, const BuiltinSoaRewriteScope &scope) {
        rewriteBuiltinSoaMutatorExpr(expr, bindings, scope, flags);
      });
  return true;
}

} // namespace primec
