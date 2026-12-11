#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec::semantics {

bool TypeCheckerExprs::validateExprCollectionLiteralBuiltins(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    bool &handledOut) {
  auto failCollectionLiteralDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  handledOut = false;
  std::string builtinName;
  if (!getBuiltinCollectionName(expr, builtinName)) {
    return true;
  }
  if (builtinName == internalSoaCollectionTypeName()) {
    builtinName = "soa";
  }

  auto resolveOwnershipContext =
      [&](std::string &namespacePrefixOut,
          const std::vector<std::string> *&definitionTemplateArgsOut) {
        definitionTemplateArgsOut = nullptr;
        namespacePrefixOut = expr.namespacePrefix();
        const Definition *currentDef = nullptr;
        if (!state_.currentValidationState.context.definitionPath.empty()) {
          auto currentDefIt =
              state_.defMap.find(state_.currentValidationState.context.definitionPath);
          if (currentDefIt != state_.defMap.end()) {
            currentDef = currentDefIt->second;
          }
        }
        if (currentDef != nullptr) {
          definitionTemplateArgsOut = &currentDef->templateArgs;
          if (namespacePrefixOut.empty()) {
            namespacePrefixOut = currentDef->namespacePrefix;
          }
        }
      };
  const BuiltinCollectionDispatchResolverAdapters builtinCollectionDispatchResolverAdapters{
      .resolveBindingTarget = [&](const Expr &target, BindingInfo &bindingOut) -> bool {
        if (!(target.kind() == Expr::Kind::Call && target.isFieldAccess &&
              target.args().size() == 1)) {
          return false;
        }
        return nameResolver_.resolveStructFieldBinding(
            params, locals, target.args().front(), target.name(), bindingOut);
      },
      .inferCallBinding = [&](const Expr &target, BindingInfo &bindingOut) -> bool {
        if (target.kind() != Expr::Kind::Call) {
          return false;
        }
        auto defIt = state_.defMap.find(nameResolver_.resolveCalleePath(target));
        return defIt != state_.defMap.end() && defIt->second != nullptr &&
               inference_.inferDefinitionReturnBinding(*defIt->second, bindingOut);
      }};
  const BuiltinCollectionDispatchResolvers builtinCollectionDispatchResolvers =
      nameResolver_.makeBuiltinCollectionDispatchResolvers(
          params, locals, builtinCollectionDispatchResolverAdapters);

  if (builtinName == "map") {
    if (expr.templateArgs().empty()) {
      return true;
    }
    handledOut = true;
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failCollectionLiteralDiagnostic(
          "map constructor does not accept block arguments");
    }
    if (expr.templateArgs().size() != 2) {
      return failCollectionLiteralDiagnostic(
          "map requires exactly two template arguments");
    }
    if (expr.args().size() % 2 != 0) {
      return failCollectionLiteralDiagnostic(
          "map constructor requires key/value argument pairs");
    }
    std::string keyError;
    if (!validateBuiltinComparableKeyType(expr.templateArgs().front(), nullptr, keyError)) {
      return failCollectionLiteralDiagnostic(std::move(keyError));
    }
    for (const auto &arg : expr.args()) {
      if (!validateExpr(params, locals, arg)) {
        return false;
      }
    }
    if (!expr.args().empty()) {
      const std::string &valueType = expr.templateArgs()[1];
      const std::vector<std::string> *definitionTemplateArgs = nullptr;
      std::string definitionNamespacePrefix;
      resolveOwnershipContext(definitionNamespacePrefix, definitionTemplateArgs);
      std::unordered_set<std::string> visitingStructs;
      if (!host_.isRelocationTrivialContainerElementType(
              valueType, definitionNamespacePrefix, definitionTemplateArgs, visitingStructs)) {
        return failCollectionLiteralDiagnostic(
            std::string("map ") +
            "literal requires relocation-trivial map value type until container "
            "move/reallocation semantics are implemented: " +
            valueType);
      }
    }
    for (std::size_t i = 0; i < expr.args().size(); i += 2) {
      if (!validateCollectionElementType(expr.args()[i],
                                         expr.templateArgs()[0],
                                         "map constructor requires key type ",
                                         params,
                                         locals,
                                         builtinCollectionDispatchResolvers)) {
        return false;
      }
      if (!validateCollectionElementType(expr.args()[i + 1],
                                         expr.templateArgs()[1],
                                         "map constructor requires value type ",
                                         params,
                                         locals,
                                         builtinCollectionDispatchResolvers)) {
        return false;
      }
    }
    return true;
  }

  handledOut = true;
  auto collectionLiteralDiagnosticSubject = [&]() -> std::string {
    if (builtinName == "vector") {
      return "collection literal";
    }
    return builtinName + " literal";
  };
  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return failCollectionLiteralDiagnostic(collectionLiteralDiagnosticSubject() +
                                          " does not accept block arguments");
  }
  if (builtinName == "soa") {
    if (expr.templateArgs().size() != 1) {
      return failCollectionLiteralDiagnostic(
          "soa literal requires exactly one template argument");
    }
    if (!isSoaVectorStructElementType(expr.templateArgs().front(),
                                      expr.namespacePrefix(),
                                      state_.structNames,
                                      nameResolver_.importAliases())) {
      return failCollectionLiteralDiagnostic("soa literal requires struct element type");
    }
    if (!inference_.validateSoaVectorElementFieldEnvelopes(expr.templateArgs().front(),
                                                           expr.namespacePrefix())) {
      return false;
    }
    if (!expr.args().empty() &&
        !effectChecker_.requireEffect("heap_alloc", effectCallerContext())) {
      return failCollectionLiteralDiagnostic("soa literal requires heap_alloc effect");
    }
  }
  if (builtinName == "vector" && !expr.args().empty()) {
    if (!effectChecker_.requireEffect("heap_alloc", effectCallerContext())) {
      return failCollectionLiteralDiagnostic(collectionLiteralDiagnosticSubject() +
                                            " requires heap_alloc effect");
    }
  }
  if (expr.templateArgs().size() != 1) {
    if (builtinName == "array" && expr.templateArgs().size() > 1) {
      return failCollectionLiteralDiagnostic(
          "array<T, N> is unsupported; use array<T> (runtime-count array)");
    }
    return failCollectionLiteralDiagnostic(
        collectionLiteralDiagnosticSubject() +
        " requires exactly one template argument");
  }
  for (const auto &arg : expr.args()) {
    if (!validateExpr(params, locals, arg)) {
      return false;
    }
  }
  if ((builtinName == "array" || builtinName == "vector" || builtinName == "soa") &&
      !expr.templateArgs().empty()) {
    const std::string &elemType = expr.templateArgs().front();
    const std::vector<std::string> *definitionTemplateArgs = nullptr;
    std::string definitionNamespacePrefix;
    resolveOwnershipContext(definitionNamespacePrefix, definitionTemplateArgs);
    const std::string experimentalVectorContextPrefix =
        legacyExperimentalVectorCompatibilityPrefix();
    std::string experimentalVectorContextRoot =
        experimentalVectorContextPrefix;
    if (!experimentalVectorContextRoot.empty() &&
        experimentalVectorContextRoot.back() == '/') {
      experimentalVectorContextRoot.pop_back();
    }
    const bool isCollectionVectorContext =
        state_.currentValidationState.context.definitionPath.rfind(experimentalVectorContextPrefix,
                                                                   0) == 0 ||
        definitionNamespacePrefix.rfind(experimentalVectorContextRoot, 0) == 0;
    if (builtinName == "vector" && !expr.args().empty() && !isCollectionVectorContext) {
      std::unordered_set<std::string> visitingStructs;
      if (!host_.isRelocationTrivialContainerElementType(
              elemType, definitionNamespacePrefix, definitionTemplateArgs, visitingStructs)) {
        return failCollectionLiteralDiagnostic(
            collectionLiteralDiagnosticSubject() +
            " requires relocation-trivial collection element type until container "
            "move/reallocation semantics are implemented: " +
            elemType);
      }
    }
    for (const auto &arg : expr.args()) {
      if (!validateCollectionElementType(arg,
                                         elemType,
                                         collectionLiteralDiagnosticSubject() +
                                             " requires element type ",
                                         params,
                                         locals,
                                         builtinCollectionDispatchResolvers)) {
        return false;
      }
    }
  }
  return true;
}

} // namespace primec::semantics
