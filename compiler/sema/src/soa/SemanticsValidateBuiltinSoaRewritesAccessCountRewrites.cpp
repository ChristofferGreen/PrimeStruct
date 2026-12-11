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

namespace {

// One row of the table of SoA helper calls this file rewrites: `values.count()` and `get(values, i)`
// become calls of the helper the SoA collection defines.
struct BuiltinSoaHelperRule {
  size_t arity;
  std::string (*helperName)(std::string_view rawName);
  std::string (*borrowedHelperName)(std::string_view helperName);
  // Helper names a user-defined root helper of the same name takes over.
  std::vector<std::string_view> userOverridable;
  // Helper names that resolve to the public SoA helper when the program defines one.
  std::vector<std::string_view> publicSoaHelpers;
  // Whether a plain vector receiver is rewritten when no SoA receiver was found.
  bool (*rewritesVectorReceiver)(const Expr &call);
};

bool rewritesAnyVectorReceiver(const Expr &) {
  return true;
}

bool rewritesExplicitSoaCountOnVector(const Expr &call) {
  return isOldExplicitSoaCountHelperName(call.name());
}

const BuiltinSoaHelperRule &accessRule() {
  static const BuiltinSoaHelperRule rule{
      2,
      builtinSoaAccessHelperName,
      borrowedBuiltinSoaAccessHelperName,
      {"get", collection_helpers::kGetRef, "ref", collection_helpers::kRefRef},
      {collection_helpers::kGetRef, collection_helpers::kRefRef},
      rewritesAnyVectorReceiver};
  return rule;
}

const BuiltinSoaHelperRule &countRule() {
  static const BuiltinSoaHelperRule rule{1,
                                         builtinSoaCountHelperName,
                                         borrowedBuiltinSoaCountHelperName,
                                         {"count", collection_helpers::kCountRef},
                                         {collection_helpers::kCountRef},
                                         rewritesExplicitSoaCountOnVector};
  return rule;
}

// What a rule reads from the program: the helpers the user overrides and the public ones it defines.
struct BuiltinSoaHelperRuleFlags {
  std::unordered_set<std::string> userOverridden;
  std::unordered_set<std::string> visiblePublicSoaHelpers;
};

BuiltinSoaHelperRuleFlags collectHelperRuleFlags(const Program &program,
                                                 const BuiltinSoaHelperRule &rule) {
  BuiltinSoaHelperRuleFlags flags;
  for (std::string_view helperName : rule.userOverridable) {
    if (hasVisibleRootSoaHelper(program, helperName)) {
      flags.userOverridden.insert(std::string(helperName));
    }
  }
  for (std::string_view helperName : rule.publicSoaHelpers) {
    if (hasVisiblePublicSoaHelperDefinition(program, helperName)) {
      flags.visiblePublicSoaHelpers.insert(std::string(helperName));
    }
  }
  return flags;
}

void rewriteBuiltinSoaHelperExpr(Expr &expr,
                                 const SoaBindingMap &bindings,
                                 const BuiltinSoaRewriteScope &scope,
                                 const BuiltinSoaHelperRule &rule,
                                 const BuiltinSoaHelperRuleFlags &flags) {
  for (Expr &arg : expr.mutableArgsSpan()) {
    rewriteBuiltinSoaHelperExpr(arg, bindings, scope, rule, flags);
  }
  if (expr.kind() != Expr::Kind::Call || expr.args().size() != rule.arity ||
      !expr.templateArgs().empty() || semantics::hasNamedArguments(expr.argNames()) ||
      expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return;
  }
  const std::string helperName = rule.helperName(expr.name());
  if (helperName.empty()) {
    return;
  }
  const auto receiverBinding =
      findBuiltinSoaReceiverValueBinding(expr.args().front(), bindings, scope);
  const std::string resolvedHelperName = receiverBinding.has_value() && receiverBinding->borrowed
                                             ? rule.borrowedHelperName(helperName)
                                             : helperName;
  if (resolvedHelperName.empty()) {
    return;
  }
  if (helperName == resolvedHelperName && flags.userOverridden.count(resolvedHelperName) > 0) {
    return;
  }
  const auto fallbackVectorBinding =
      receiverBinding.has_value() || !rule.rewritesVectorReceiver(expr)
          ? std::optional<semantics::BindingInfo>{}
          : findBuiltinVectorValueBinding(expr.args().front(), bindings, scope);
  if (!receiverBinding.has_value() && !fallbackVectorBinding.has_value()) {
    return;
  }

  expr.isMethodCall = false;
  expr.isFieldAccess = false;
  expr.setName(flags.visiblePublicSoaHelpers.count(resolvedHelperName) > 0
                   ? semantics::publicSoaHelperTargetPath(resolvedHelperName)
                   : semantics::compatibilitySoaHelperTargetPath(resolvedHelperName));
  expr.mutableNamespacePrefix().clear();
  expr.mutableTemplateArgs().clear();
  if (receiverBinding.has_value() && !receiverBinding->binding.typeTemplateArg.empty()) {
    expr.mutableTemplateArgs().push_back(receiverBinding->binding.typeTemplateArg);
  } else if (fallbackVectorBinding.has_value() && !fallbackVectorBinding->typeTemplateArg.empty()) {
    expr.mutableTemplateArgs().push_back(fallbackVectorBinding->typeTemplateArg);
  }
}

bool rewriteBuiltinSoaHelperCalls(Program &program,
                                  const BuiltinSoaHelperRule &rule,
                                  std::string &error) {
  error.clear();
  const BuiltinSoaHelperRuleFlags flags = collectHelperRuleFlags(program, rule);
  rewriteBuiltinSoaDefinitions(
      program,
      extractBuiltinSoaVectorOrBorrowedReturnBinding,
      [&](Expr &expr, const SoaBindingMap &bindings, const BuiltinSoaRewriteScope &scope) {
        rewriteBuiltinSoaHelperExpr(expr, bindings, scope, rule, flags);
      });
  return true;
}

} // namespace

bool rewriteBuiltinSoaAccessCalls(Program &program, std::string &error) {
  return rewriteBuiltinSoaHelperCalls(program, accessRule(), error);
}

bool rewriteBuiltinSoaCountCalls(Program &program, std::string &error) {
  return rewriteBuiltinSoaHelperCalls(program, countRule(), error);
}

} // namespace primec
