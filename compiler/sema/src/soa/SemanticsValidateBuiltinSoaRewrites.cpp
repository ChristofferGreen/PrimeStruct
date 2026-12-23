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

void rewriteBuiltinSoaConversionMethodExpr(Expr &expr,
                                           const SoaBindingMap &bindings,
                                           const BuiltinSoaRewriteScope &scope) {
  const SoaBindingMap &vectorReturnDefinitions = scope.vectorReturnDefinitions;
  const SoaBindingMap &soaCollectionReturnDefinitions = scope.soaCollectionReturnDefinitions;
  const std::string &definitionNamespace = scope.definitionNamespace;
  for (Expr &arg : expr.mutableArgsSpan()) {
    rewriteBuiltinSoaConversionMethodExpr(arg, bindings, scope);
  }
  if (expr.kind() != Expr::Kind::Call || !expr.isMethodCall || expr.args().empty() ||
      expr.args().front().kind() == Expr::Kind::Literal) {
    return;
  }
  const std::string helperName = builtinSoaConversionMethodName(expr.name());
  if (helperName.empty()) {
    return;
  }
  auto matchesBuiltinReceiverBinding = [&](const semantics::BindingInfo &binding) {
    if (helperName == "to_soa") {
      return isBuiltinVectorBinding(binding);
    }
    if (helperName == collection_helpers::kToAos) {
      return isBuiltinSoaVectorBinding(binding);
    }
    return false;
  };
  const auto &returnDefinitions =
      helperName == "to_soa" ? vectorReturnDefinitions : soaCollectionReturnDefinitions;
  std::optional<semantics::BindingInfo> receiverBinding;
  const Expr &receiver = expr.args().front();
  if (receiver.kind() == Expr::Kind::Name) {
    auto bindingIt = bindings.find(receiver.name());
    if (bindingIt != bindings.end() && matchesBuiltinReceiverBinding(bindingIt->second)) {
      receiverBinding = bindingIt->second;
    }
  } else if (receiver.kind() == Expr::Kind::Call && !receiver.isBinding) {
    std::vector<std::string> candidatePaths;
    if (!receiver.name().empty() && receiver.name().front() == '/') {
      candidatePaths.push_back(receiver.name());
    } else {
      if (!receiver.namespacePrefix().empty()) {
        candidatePaths.push_back(receiver.namespacePrefix() + "/" + receiver.name());
      }
      if (!definitionNamespace.empty()) {
        candidatePaths.push_back(definitionNamespace + "/" + receiver.name());
      }
      candidatePaths.push_back("/" + receiver.name());
      candidatePaths.push_back(receiver.name());
    }
    for (const std::string &candidatePath : candidatePaths) {
      auto returnIt = returnDefinitions.find(candidatePath);
      if (returnIt != returnDefinitions.end() && matchesBuiltinReceiverBinding(returnIt->second)) {
        receiverBinding = returnIt->second;
        break;
      }
    }
  }
  if (!receiverBinding.has_value()) {
    return;
  }

  expr.isMethodCall = false;
  expr.isFieldAccess = false;
  expr.setName(helperName);
  expr.mutableNamespacePrefix().clear();
}

bool rewriteBuiltinSoaConversionMethods(Program &program, std::string &error) {
  error.clear();
  rewriteBuiltinSoaDefinitions(
      program,
      extractBuiltinSoaVectorReturnBinding,
      [&](Expr &expr, const SoaBindingMap &bindings, const BuiltinSoaRewriteScope &scope) {
        rewriteBuiltinSoaConversionMethodExpr(expr, bindings, scope);
      });
  return true;
}

struct BuiltinSoaToAosPreserveFlags {
  bool visibleRootSoaHelper = false;
  bool visibleRootVectorHelper = false;
};

void rewriteBuiltinSoaToAosCallExpr(Expr &expr,
                                    const SoaBindingMap &bindings,
                                    const BuiltinSoaRewriteScope &scope,
                                    const BuiltinSoaToAosPreserveFlags &flags) {
  const bool preserveVisibleRootSoaHelper = flags.visibleRootSoaHelper;
  const bool preserveVisibleRootVectorHelper = flags.visibleRootVectorHelper;
  auto findBuiltinVectorValueBinding = [&](const Expr &candidate) {
    return primec::findBuiltinVectorValueBinding(candidate, bindings, scope);
  };
  auto findBuiltinSoaValueBinding = [&](const Expr &candidate) {
    return findBuiltinSoaToAosReceiverBinding(candidate, bindings, scope);
  };

  for (Expr &arg : expr.mutableArgsSpan()) {
    rewriteBuiltinSoaToAosCallExpr(arg, bindings, scope, flags);
  }
  if (expr.kind() != Expr::Kind::Call || expr.args().size() != 1 || !expr.templateArgs().empty() ||
      semantics::hasNamedArguments(expr.argNames()) || expr.hasBodyArguments ||
      !expr.bodyArguments().empty() ||
      builtinSoaConversionMethodName(expr.name()) != collection_helpers::kToAos) {
    return;
  }

  const bool hasBuiltinSoaReceiver = findBuiltinSoaValueBinding(expr.args().front()).has_value();
  const bool hasBuiltinVectorReceiver =
      findBuiltinVectorValueBinding(expr.args().front()).has_value();
  if (!hasBuiltinSoaReceiver && !hasBuiltinVectorReceiver) {
    return;
  }
  const bool isExplicitRootToAosSurface = !expr.name().empty() && expr.name().front() == '/';
  if (isExplicitRootToAosSurface) {
    if (expr.isMethodCall && ((hasBuiltinSoaReceiver && preserveVisibleRootSoaHelper) ||
                              (hasBuiltinVectorReceiver && preserveVisibleRootVectorHelper))) {
      expr.isMethodCall = false;
      expr.isFieldAccess = false;
      expr.setName(collection_helpers::kRootedToAos);
      expr.mutableNamespacePrefix().clear();
      expr.mutableTemplateArgs().clear();
    }
    return;
  }
  if (hasBuiltinVectorReceiver && preserveVisibleRootVectorHelper && expr.isMethodCall) {
    expr.isMethodCall = false;
    expr.isFieldAccess = false;
    expr.setName(collection_helpers::kRootedToAos);
    expr.mutableNamespacePrefix().clear();
    expr.mutableTemplateArgs().clear();
    return;
  }
  if ((hasBuiltinSoaReceiver && preserveVisibleRootSoaHelper) ||
      (hasBuiltinVectorReceiver && preserveVisibleRootVectorHelper)) {
    return;
  }

  expr.isMethodCall = false;
  expr.isFieldAccess = false;
  expr.setName(semantics::compatibilitySoaHelperTargetPath(collection_helpers::kToAos));
  expr.mutableNamespacePrefix().clear();
  expr.mutableTemplateArgs().clear();
}

bool rewriteBuiltinSoaToAosCalls(Program &program, std::string &error) {
  error.clear();
  const BuiltinSoaToAosPreserveFlags flags{
      hasVisibleRootSoaHelperForReceiverType(
          program, collection_helpers::kToAos, semantics::internalSoaCollectionTypeName()),
      hasVisibleRootSoaHelperForReceiverType(program, collection_helpers::kToAos, "vector")};
  rewriteBuiltinSoaDefinitions(
      program,
      extractBuiltinSoaVectorReturnBinding,
      [&](Expr &expr, const SoaBindingMap &bindings, const BuiltinSoaRewriteScope &scope) {
        rewriteBuiltinSoaToAosCallExpr(expr, bindings, scope, flags);
      });
  return true;
}

} // namespace primec
