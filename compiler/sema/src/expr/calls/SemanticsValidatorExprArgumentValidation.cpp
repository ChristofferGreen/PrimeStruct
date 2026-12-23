#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace primec::semantics {

namespace {

bool isCollectionLikeTemplateBase(std::string_view baseName) {
  const std::string normalizedBase = normalizeBindingTypeName(std::string(baseName));
  return normalizedBase == "array" || normalizedBase == "vector" || normalizedBase == "soa" ||
         normalizedBase == "map" || isKeyValueSurfaceTypeName(normalizedBase);
}

bool resolveCanonicalArgumentValidationKeyValueAccessHelper(std::string_view path,
                                                            std::string &helperNameOut) {
  helperNameOut.clear();
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr || path.empty()) {
    return false;
  }
  std::string normalizedPath(path);
  if (!normalizedPath.empty() && normalizedPath.front() != '/') {
    normalizedPath.insert(normalizedPath.begin(), '/');
  }
  const size_t leafStart = normalizedPath.find_last_of('/');
  const size_t suffixSearchStart = leafStart == std::string::npos ? 0 : leafStart + 1;
  if (const size_t templateSuffix = normalizedPath.find("__t", suffixSearchStart);
      templateSuffix != std::string::npos) {
    normalizedPath.erase(templateSuffix);
  } else if (const size_t overloadSuffix = normalizedPath.find("__ov", suffixSearchStart);
             overloadSuffix != std::string::npos) {
    normalizedPath.erase(overloadSuffix);
  }
  const std::string canonicalRoot(metadata->canonicalPath);
  if (normalizedPath.size() <= canonicalRoot.size() ||
      normalizedPath.rfind(canonicalRoot + "/", 0) != 0) {
    return false;
  }
  const std::string_view helperName = resolveStdlibSurfaceMemberName(*metadata, normalizedPath);
  if (!collection_helpers::isTryAtHelperName(helperName) &&
      !collection_helpers::isAtHelperName(helperName) &&
      !collection_helpers::isAtUnsafeHelperName(helperName)) {
    return false;
  }
  helperNameOut.assign(helperName);
  return true;
}

bool isExperimentalMapBackingTemplateBaseForArgumentValidation(std::string base) {
  base = normalizeBindingTypeName(std::move(base));
  if (!base.empty() && base.front() == '/') {
    base.erase(base.begin());
  }
  const size_t leafStart = base.find_last_of('/');
  const std::string leaf = leafStart == std::string::npos ? base : base.substr(leafStart + 1);
  return leaf == "Map" && isExperimentalCollectionBackingTypeName("map", "Map", base);
}

} // namespace

std::string
TypeCheckerExprs::argumentStructMismatchDiagnostic(std::string_view diagnosticResolved,
                                                   std::string_view paramName,
                                                   const std::string &expectedTypePath,
                                                   const std::string &actualTypePath) const {
  const std::string prefix = "argument type mismatch for " + std::string(diagnosticResolved) +
                             " parameter " + std::string(paramName) + ": ";
  if (isImplicitMatrixQuaternionConversion(expectedTypePath, actualTypePath)) {
    return prefix + implicitMatrixQuaternionConversionDiagnostic(expectedTypePath, actualTypePath);
  }
  return prefix + "expected " + expectedTypePath + " got " + actualTypePath;
}

bool TypeCheckerExprs::vectorElementTypesMatch(const std::string &expectedElemType,
                                               const std::string &actualElemType,
                                               const std::string &namespacePrefix) const {
  const std::string expected = normalizeBindingTypeName(expectedElemType);
  const std::string actual = normalizeBindingTypeName(actualElemType);
  if (expected == actual) {
    return true;
  }
  auto structPathOf = [&](const std::string &typeName) {
    std::string path = resolveStructTypePath(typeName, namespacePrefix, state_.structNames);
    if (!path.empty()) {
      return path;
    }
    for (const auto *aliases : {&nameResolver_.directImportAliases(),
                                &nameResolver_.transitiveImportAliases(),
                                &nameResolver_.importAliases()}) {
      const auto aliasIt = aliases->find(typeName);
      if (aliasIt != aliases->end() && state_.structNames.count(aliasIt->second) > 0) {
        return aliasIt->second;
      }
    }
    return std::string();
  };
  const std::string expectedPath = structPathOf(expected);
  return !expectedPath.empty() && expectedPath == structPathOf(actual);
}

bool TypeCheckerExprs::validateCollectionElementType(
    const Expr &arg,
    const std::string &typeName,
    const std::string &errorPrefix,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const BuiltinCollectionDispatchResolvers &dispatchResolvers) {
  auto failCollectionPredicateDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(arg, std::move(message));
  };
  const std::string normalizedType = normalizeBindingTypeName(typeName);
  if (normalizedType == "string") {
    if (!nameResolver_.isStringExprForArgumentValidation(arg, dispatchResolvers)) {
      return failCollectionPredicateDiagnostic(errorPrefix + typeName);
    }
    return true;
  }
  ReturnKind expectedKind = returnKindForTypeName(normalizedType);
  if (expectedKind == ReturnKind::Unknown) {
    return true;
  }
  if (nameResolver_.isStringExprForArgumentValidation(arg, dispatchResolvers)) {
    return failCollectionPredicateDiagnostic(errorPrefix + typeName);
  }
  ReturnKind argKind = inference_.inferExprReturnKind(arg, params, locals);
  if (argKind != ReturnKind::Unknown && argKind != expectedKind) {
    return failCollectionPredicateDiagnostic(errorPrefix + typeName);
  }
  return true;
}

bool TypeCheckerExprs::validateArgumentTypeAgainstParam(
    const Expr &arg,
    const ParameterInfo &param,
    const std::string &expectedTypeName,
    const std::string &expectedTypeText,
    const ExprArgumentValidationContext &context) {
  const Expr &callExpr = *context.callExpr;
  const std::string &resolved = *context.resolved;
  const std::string &diagnosticResolved = *context.diagnosticResolved;
  const auto &params = *context.params;
  const auto &locals = *context.locals;
  const auto &dispatchResolvers = *context.dispatchResolvers;
  auto failArgumentValidation = [&](const Expr &diagnosticExpr, std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(diagnosticExpr, std::move(message));
  };
  auto inferCollectionBindingType =
      [&](const Expr &candidate, std::string &baseOut, std::vector<std::string> &argsOut) -> bool {
    auto inferFromCallCollection = [&](const Expr &callCandidate) -> bool {
      if (callCandidate.kind() != Expr::Kind::Call) {
        return false;
      }
      std::string collectionTypePath;
      if (!nameResolver_.resolveCallCollectionTypePath(
              callCandidate, params, locals, collectionTypePath)) {
        return false;
      }
      baseOut = normalizeBindingTypeName(collectionTypePath);
      if (!baseOut.empty() && baseOut.front() == '/') {
        baseOut.erase(baseOut.begin());
      }
      if (baseOut.empty()) {
        return false;
      }
      std::vector<std::string> resolvedArgs;
      if (nameResolver_.resolveCallCollectionTemplateArgs(
              callCandidate, baseOut, params, locals, resolvedArgs)) {
        argsOut = std::move(resolvedArgs);
      }
      return true;
    };
    baseOut.clear();
    argsOut.clear();
    BindingInfo inferredBinding;
    if (!inference_.inferBindingTypeFromInitializer(candidate, params, locals, inferredBinding)) {
      return inferFromCallCollection(candidate);
    }
    const std::string inferredTypeText = expectedBindingTypeText(inferredBinding);
    if (inferredTypeText.empty()) {
      return inferFromCallCollection(candidate);
    }
    std::string argText;
    if (!splitTemplateTypeName(inferredTypeText, baseOut, argText)) {
      if (inferFromCallCollection(candidate)) {
        return true;
      }
      baseOut = normalizeBindingTypeName(inferredTypeText);
      return !baseOut.empty();
    }
    baseOut = normalizeBindingTypeName(baseOut);
    return splitTopLevelTemplateArgs(argText, argsOut);
  };
  // Fix (round 7, caller-scoped): `inferCollectionBindingType` above can
  // answer the bare experimental map surface spelling ("Map" followed by
  // an angle-bracketed key/value template-argument pair) for a candidate
  // purely through `inferBindingTypeFromInitializer`'s entry-pack
  // shape-based fallback (SemanticsValidatorBuildInitializerInference.cpp),
  // which fires whenever the primary defMap_-backed
  // `inferCallInitializerBinding` chain fails to find a specialized
  // definition - as happens for a pair-shaped `map(...)` call rewritten to
  // entries at monomorph time, since defMap_ was built before that
  // specialized definition was minted. That fallback is shape-only: it
  // never threads a real backing struct to IR lowering for this
  // parameter-typed-argument case, so accepting the match here (because
  // the text "Map" happens to equal that bare experimental map surface
  // parameter spelling) previously let a call through that then corrupted
  // memory at VM runtime. Detect precisely that "fallback is the only
  // reason this resolved" case - a candidate that is itself directly an
  // entry-pack-shaped call (so the shape fallback applies) and for which
  // the primary `inferCallInitializerBinding` chain does NOT independently
  // resolve it (so a real, already-working candidate, such as a genuine
  // variadic `map<K, V>(entry(...), ...)` call passed directly, is left
  // untouched) - and refuse to treat it as a compatible experimental
  // key/value receiver, so the call is correctly rejected with the normal
  // argument-type-mismatch diagnostic instead of being silently accepted.
  auto isEntryPackShapeFallbackOnlyBinding = [&](const Expr &candidate) -> bool {
    std::string entryPackKeyType;
    std::string entryPackValueType;
    const bool isEntryPackShaped = nameResolver_.deriveKeyValueTypesFromEntryPackCall(
        candidate, entryPackKeyType, entryPackValueType);
    BindingInfo primaryBinding;
    const bool primaryResolved =
        isEntryPackShaped &&
        inference_.inferCallInitializerBinding(candidate, params, locals, primaryBinding);
    return isEntryPackShaped && !primaryResolved;
  };
  auto maybePreferExplicitCanonicalKeyValueKeyDiagnostic =
      [&](const std::vector<std::string> &expectedTemplateArgs) -> bool {
    std::string canonicalKeyValueAccessHelperName;
    if (param.name != "values" || callExpr.isMethodCall || hasNamedArguments(callExpr.argNames()) ||
        callExpr.args().size() != 2 ||
        !resolveCanonicalArgumentValidationKeyValueAccessHelper(
            diagnosticResolved, canonicalKeyValueAccessHelperName)) {
      return false;
    }

    std::string receiverKeyType;
    std::string receiverValueType;
    if (!nameResolver_.resolveKeyValueKeyType(
            callExpr.args()[1], dispatchResolvers, receiverKeyType) ||
        !nameResolver_.resolveKeyValueValueType(
            callExpr.args()[1], dispatchResolvers, receiverValueType) ||
        normalizeBindingTypeName(receiverKeyType) !=
            normalizeBindingTypeName(expectedTemplateArgs[0]) ||
        normalizeBindingTypeName(receiverValueType) !=
            normalizeBindingTypeName(expectedTemplateArgs[1])) {
      return false;
    }

    std::string misplacedReceiverKeyType;
    std::string misplacedReceiverValueType;
    if (nameResolver_.resolveKeyValueKeyType(
            callExpr.args()[0], dispatchResolvers, misplacedReceiverKeyType) &&
        nameResolver_.resolveKeyValueValueType(
            callExpr.args()[0], dispatchResolvers, misplacedReceiverValueType)) {
      return false;
    }

    const std::string normalizedExpectedKeyType = normalizeBindingTypeName(expectedTemplateArgs[0]);
    if (normalizedExpectedKeyType == "string") {
      if (!nameResolver_.isStringExprForArgumentValidation(callExpr.args()[0], dispatchResolvers)) {
        (void)failArgumentValidation(callExpr.args()[0],
                                     "argument type mismatch for " + diagnosticResolved +
                                         " parameter key");
        return true;
      }
      return false;
    }

    const ReturnKind expectedKeyKind = returnKindForTypeName(normalizedExpectedKeyType);
    if (expectedKeyKind == ReturnKind::Unknown) {
      return false;
    }

    if (nameResolver_.isStringExprForArgumentValidation(callExpr.args()[0], dispatchResolvers)) {
      (void)failArgumentValidation(callExpr.args()[0],
                                   "argument type mismatch for " + diagnosticResolved +
                                       " parameter key");
      return true;
    }

    const ReturnKind actualKeyKind =
        inference_.inferExprReturnKind(callExpr.args()[0], params, locals);
    if (actualKeyKind != ReturnKind::Unknown && actualKeyKind != expectedKeyKind) {
      (void)failArgumentValidation(callExpr.args()[0],
                                   "argument type mismatch for " + diagnosticResolved +
                                       " parameter key");
      return true;
    }

    return false;
  };

  auto validateCanonicalKeyValueAccessKeyArgument = [&]() -> bool {
    std::string canonicalKeyValueAccessHelperName;
    if (param.name != "key" || hasNamedArguments(callExpr.argNames()) ||
        callExpr.args().size() != 2 ||
        !resolveCanonicalArgumentValidationKeyValueAccessHelper(
            diagnosticResolved, canonicalKeyValueAccessHelperName)) {
      return true;
    }
    std::string receiverKeyType;
    if (!nameResolver_.resolveKeyValueKeyType(
            callExpr.args().front(), dispatchResolvers, receiverKeyType) ||
        receiverKeyType.empty()) {
      return true;
    }
    auto failKeyArgument = [&]() {
      if (collection_helpers::isTryAtHelperName(canonicalKeyValueAccessHelperName)) {
        if (normalizeBindingTypeName(receiverKeyType) == "string") {
          return failArgumentValidation(arg, "tryAt requires string map key");
        }
        return failArgumentValidation(arg, "tryAt requires map key type " + receiverKeyType);
      }
      return failArgumentValidation(
          arg, "argument type mismatch for " + diagnosticResolved + " parameter key");
    };
    if (normalizeBindingTypeName(receiverKeyType) == "string") {
      if (!nameResolver_.isStringExprForArgumentValidation(arg, dispatchResolvers)) {
        return failKeyArgument();
      }
      return true;
    }
    const ReturnKind receiverKeyKind =
        returnKindForTypeName(normalizeBindingTypeName(receiverKeyType));
    if (receiverKeyKind == ReturnKind::Unknown) {
      return true;
    }
    if (nameResolver_.isStringExprForArgumentValidation(arg, dispatchResolvers)) {
      return failKeyArgument();
    }
    const ReturnKind actualKeyKind = inference_.inferExprReturnKind(arg, params, locals);
    if (actualKeyKind != ReturnKind::Unknown && actualKeyKind != receiverKeyKind) {
      return failKeyArgument();
    }
    return true;
  };

  if (!validateCanonicalKeyValueAccessKeyArgument()) {
    return false;
  }
  if (expectedTypeName.empty() || expectedTypeName == "auto") {
    return true;
  }
  {
    bool handledSumInitializer = false;
    if (!validateTargetTypedSumInitializer(expectedTypeText,
                                           arg,
                                           params,
                                           locals,
                                           callExpr.namespacePrefix(),
                                           handledSumInitializer)) {
      return false;
    }
    if (handledSumInitializer) {
      return true;
    }
  }
  if (normalizeBindingTypeName(expectedTypeName) == "string") {
    if (!nameResolver_.isStringExprForArgumentValidation(arg, dispatchResolvers)) {
      return failArgumentValidation(arg,
                                    "argument type mismatch for " + diagnosticResolved +
                                        " parameter " + param.name + ": expected string");
    }
    return true;
  }
  if (nameResolver_.isStringExprForArgumentValidation(arg, dispatchResolvers)) {
    return failArgumentValidation(arg,
                                  "argument type mismatch for " + diagnosticResolved +
                                      " parameter " + param.name + ": expected " +
                                      expectedTypeText);
  }

  std::string expectedBase;
  std::string expectedArgText;
  if (splitTemplateTypeName(expectedTypeText, expectedBase, expectedArgText)) {
    const std::string normalizedExpectedBase = normalizeBindingTypeName(expectedBase);
    std::vector<std::string> expectedTemplateArgs;
    if (splitTopLevelTemplateArgs(expectedArgText, expectedTemplateArgs)) {
      if (normalizedExpectedBase == "array" && expectedTemplateArgs.size() == 1) {
        std::string actualElemType;
        // The array resolver also takes a vector (both index alike), so a vector argument is told apart first: a
        // vector is not an array argument.
        if (dispatchResolvers.resolveVectorTarget != nullptr &&
            dispatchResolvers.resolveVectorTarget(arg, actualElemType)) {
          return failArgumentValidation(
              arg,
              "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                  ": expected " + expectedTypeText + " got vector<" + actualElemType + ">");
        }
        if (dispatchResolvers.resolveArrayTarget != nullptr &&
            dispatchResolvers.resolveArrayTarget(arg, actualElemType)) {
          if (normalizeBindingTypeName(expectedTemplateArgs.front()) ==
              normalizeBindingTypeName(actualElemType)) {
            return true;
          }
          return failArgumentValidation(
              arg,
              "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                  ": expected " + expectedTypeText + " got array<" + actualElemType + ">");
        }
        if (dispatchResolvers.resolveSoaVectorTarget != nullptr &&
            dispatchResolvers.resolveSoaVectorTarget(arg, actualElemType)) {
          return failArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got soa<" + actualElemType + ">");
        }
      } else if (normalizedExpectedBase == "vector" && expectedTemplateArgs.size() == 1) {
        std::string actualElemType;
        if (dispatchResolvers.resolveVectorTarget != nullptr &&
            dispatchResolvers.resolveVectorTarget(arg, actualElemType)) {
          if (normalizeBindingTypeName(expectedTemplateArgs.front()) ==
              normalizeBindingTypeName(actualElemType)) {
            return true;
          }
          return failArgumentValidation(
              arg,
              "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                  ": expected " + expectedTypeText + " got vector<" + actualElemType + ">");
        }
        if (dispatchResolvers.resolveSoaVectorTarget != nullptr &&
            dispatchResolvers.resolveSoaVectorTarget(arg, actualElemType)) {
          return failArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got soa<" + actualElemType + ">");
        }
        if (dispatchResolvers.resolveArrayTarget != nullptr &&
            dispatchResolvers.resolveArrayTarget(arg, actualElemType)) {
          return failArgumentValidation(
              arg,
              "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                  ": expected " + expectedTypeText + " got array<" + actualElemType + ">");
        }
        std::string inferredBase;
        std::vector<std::string> inferredArgs;
        if (inferCollectionBindingType(arg, inferredBase, inferredArgs) &&
            inferredArgs.size() == 1) {
          const std::string normalizedInferredBase = normalizeBindingTypeName(inferredBase);
          const std::string normalizedExpectedArg =
              normalizeBindingTypeName(expectedTemplateArgs.front());
          const std::string normalizedInferredArg = normalizeBindingTypeName(inferredArgs.front());
          if (normalizedInferredBase == "vector") {
            if (normalizedExpectedArg == normalizedInferredArg) {
              return true;
            }
            return failArgumentValidation(
                arg,
                "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                    ": expected " + expectedTypeText + " got vector<" + inferredArgs.front() + ">");
          }
          if (normalizedInferredBase == "soa") {
            return failArgumentValidation(
                arg,
                "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                    ": expected " + expectedTypeText + " got soa<" + inferredArgs.front() + ">");
          }
          if (normalizedInferredBase == "array") {
            return failArgumentValidation(
                arg,
                "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                    ": expected " + expectedTypeText + " got array<" + inferredArgs.front() + ">");
          }
        } else if (inferCollectionBindingType(arg, inferredBase, inferredArgs)) {
          std::string inferredStructPath = inferredBase;
          if (!inferredStructPath.empty() && inferredStructPath.front() != '/') {
            inferredStructPath.insert(inferredStructPath.begin(), '/');
          }
          std::string actualElemType;
          if (nameResolver_.extractCollectionVectorElementTypeFromStructPath(inferredStructPath,
                                                                             actualElemType)) {
            if (normalizeBindingTypeName(expectedTemplateArgs.front()) ==
                normalizeBindingTypeName(actualElemType)) {
              return true;
            }
            return failArgumentValidation(
                arg,
                "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                    ": expected " + expectedTypeText + " got vector<" + actualElemType + ">");
          }
        }
      } else if ((normalizedExpectedBase == "Vector" ||
                  isLegacyExperimentalVectorCompatibilityPath("/" + normalizedExpectedBase)) &&
                 expectedTemplateArgs.size() == 1) {
        std::string actualElemType;
        if (dispatchResolvers.resolveVectorTarget != nullptr &&
            dispatchResolvers.resolveVectorTarget(arg, actualElemType)) {
          if (normalizeBindingTypeName(expectedTemplateArgs.front()) ==
              normalizeBindingTypeName(actualElemType)) {
            return true;
          }
          return failArgumentValidation(
              arg,
              "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                  ": expected " + expectedTypeText + " got vector<" + actualElemType + ">");
        }
        if (dispatchResolvers.resolveSoaVectorTarget != nullptr &&
            dispatchResolvers.resolveSoaVectorTarget(arg, actualElemType)) {
          return failArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got soa<" + actualElemType + ">");
        }
        if (dispatchResolvers.resolveArrayTarget != nullptr &&
            dispatchResolvers.resolveArrayTarget(arg, actualElemType)) {
          return failArgumentValidation(
              arg,
              "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                  ": expected " + expectedTypeText + " got array<" + actualElemType + ">");
        }
      } else if (normalizedExpectedBase == "soa" && expectedTemplateArgs.size() == 1) {
        std::string actualElemType;
        if (dispatchResolvers.resolveSoaVectorTarget != nullptr &&
            dispatchResolvers.resolveSoaVectorTarget(arg, actualElemType)) {
          if (normalizeBindingTypeName(expectedTemplateArgs.front()) ==
              normalizeBindingTypeName(actualElemType)) {
            return true;
          }
          return failArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got soa<" + actualElemType + ">");
        }
        if (dispatchResolvers.resolveVectorTarget != nullptr &&
            dispatchResolvers.resolveVectorTarget(arg, actualElemType)) {
          return failArgumentValidation(
              arg,
              "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                  ": expected " + expectedTypeText + " got vector<" + actualElemType + ">");
        }
        if (dispatchResolvers.resolveArrayTarget != nullptr &&
            dispatchResolvers.resolveArrayTarget(arg, actualElemType)) {
          return failArgumentValidation(
              arg,
              "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                  ": expected " + expectedTypeText + " got array<" + actualElemType + ">");
        }
      } else if (isKeyValueCollectionTypeName(normalizedExpectedBase) &&
                 expectedTemplateArgs.size() == 2) {
        std::string actualKeyType;
        std::string actualValueType;
        if (nameResolver_.resolveKeyValueKeyType(arg, dispatchResolvers, actualKeyType) &&
            nameResolver_.resolveKeyValueValueType(arg, dispatchResolvers, actualValueType) &&
            (normalizeBindingTypeName(expectedTemplateArgs[0]) !=
                 normalizeBindingTypeName(actualKeyType) ||
             normalizeBindingTypeName(expectedTemplateArgs[1]) !=
                 normalizeBindingTypeName(actualValueType))) {
          return failArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got map<" + actualKeyType + ", " +
                                            actualValueType + ">");
        }
        if (maybePreferExplicitCanonicalKeyValueKeyDiagnostic(expectedTemplateArgs)) {
          return false;
        }
      } else if (isExperimentalMapBackingTemplateBaseForArgumentValidation(
                     normalizedExpectedBase) &&
                 expectedTemplateArgs.size() == 2) {
        std::string actualKeyType;
        std::string actualValueType;
        if (nameResolver_.resolveKeyValueKeyType(arg, dispatchResolvers, actualKeyType) &&
            nameResolver_.resolveKeyValueValueType(arg, dispatchResolvers, actualValueType)) {
          if (normalizeBindingTypeName(expectedTemplateArgs[0]) ==
                  normalizeBindingTypeName(actualKeyType) &&
              normalizeBindingTypeName(expectedTemplateArgs[1]) ==
                  normalizeBindingTypeName(actualValueType)) {
            return true;
          }
          return failArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got map<" + actualKeyType + ", " +
                                            actualValueType + ">");
        }

        std::string inferredBase;
        std::vector<std::string> inferredArgs;
        if (inferCollectionBindingType(arg, inferredBase, inferredArgs) &&
            inferredArgs.size() == 2) {
          const std::string normalizedInferredBase = normalizeBindingTypeName(inferredBase);
          if (isKeyValueCollectionTypeName(normalizedInferredBase) ||
              isExperimentalMapBackingTemplateBaseForArgumentValidation(normalizedInferredBase)) {
            if (normalizeBindingTypeName(expectedTemplateArgs[0]) ==
                    normalizeBindingTypeName(inferredArgs[0]) &&
                normalizeBindingTypeName(expectedTemplateArgs[1]) ==
                    normalizeBindingTypeName(inferredArgs[1])) {
              return true;
            }
            return failArgumentValidation(arg,
                                          "argument type mismatch for " + diagnosticResolved +
                                              " parameter " + param.name + ": expected " +
                                              expectedTypeText + " got map<" + inferredArgs[0] +
                                              ", " + inferredArgs[1] + ">");
          }
        }
      }
    }
    if (isCollectionLikeTemplateBase(normalizedExpectedBase)) {
      std::string actualTypeText;
      if (inference_.inferQueryExprTypeText(arg, params, locals, actualTypeText) &&
          !actualTypeText.empty()) {
        std::string actualBase;
        std::string actualArgText;
        if (!splitTemplateTypeName(actualTypeText, actualBase, actualArgText)) {
          if (normalizedExpectedBase == "vector" && expectedTemplateArgs.size() == 1) {
            std::string actualStructPath = actualTypeText;
            if (!actualStructPath.empty() && actualStructPath.front() != '/') {
              actualStructPath.insert(actualStructPath.begin(), '/');
            }
            std::string actualElemType;
            if (nameResolver_.extractCollectionVectorElementTypeFromStructPath(actualStructPath,
                                                                               actualElemType)) {
              if (normalizeBindingTypeName(actualElemType) ==
                  normalizeBindingTypeName(expectedTemplateArgs.front())) {
                return true;
              }
              return failArgumentValidation(
                  arg,
                  "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
                      ": expected " + expectedTypeText + " got vector<" + actualElemType + ">");
            }
          }
          return failArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got " +
                                            normalizeBindingTypeName(actualTypeText));
        }
        actualBase = normalizeBindingTypeName(actualBase);
        if (isCollectionLikeTemplateBase(actualBase) &&
            normalizeBindingTypeName(actualTypeText) !=
                normalizeBindingTypeName(expectedTypeText)) {
          return failArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got " +
                                            normalizeBindingTypeName(actualTypeText));
        }
      } else if (expectedTemplateArgs.size() == 2 &&
                 isExperimentalMapBackingTemplateBaseForArgumentValidation(
                     normalizedExpectedBase)) {
        // Round 7 fix: inferQueryExprTypeText does not recognize a
        // pair-shaped map(...) call rewritten to entries at monomorph time
        // (TemplateMonomorphExpressionRewrite.cpp's pair-to-entry rewrite,
        // used once the pair constructor ladder is deleted), so it returns
        // false here and this whole comparison block is silently skipped -
        // letting execution fall through to the unrelated
        // expectedStructPath resolution below, which also can't resolve a
        // bare experimental map surface parameter spelling (`Map` plus an
        // angle-bracketed key/value pair) to a concrete struct path and so
        // trivially accepts *any* argument. A raw map(...) constructor
        // call passed directly as an argument was never a supported way
        // to satisfy that bare experimental map surface parameter
        // spelling in the first place (see
        // resolveMapTarget's own isRootMapConstructorAliasPath exclusion
        // for the same call shape) - derive its key/value types from its
        // entry-pack shape purely to report the same rejection diagnostic
        // this scenario already produced before the pair ladder was
        // deleted (when the call resolved directly to a pair overload
        // whose return type text didn't match the bare `Map` spelling).
        std::string entryPackKeyType;
        std::string entryPackValueType;
        if (nameResolver_.deriveKeyValueTypesFromEntryPackCall(
                arg, entryPackKeyType, entryPackValueType)) {
          return failArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got map<" + entryPackKeyType +
                                            ", " + entryPackValueType + ">");
        }
      }
    }
  }

  std::string expectedExplicitVectorElemType;
  if (nameResolver_.extractCollectionVectorElementType(param.binding,
                                                       expectedExplicitVectorElemType)) {
    std::string actualElemType;
    if (dispatchResolvers.resolveVectorTarget != nullptr &&
        dispatchResolvers.resolveVectorTarget(arg, actualElemType)) {
      if (vectorElementTypesMatch(
              expectedExplicitVectorElemType, actualElemType, arg.namespacePrefix())) {
        return true;
      }
      return failArgumentValidation(arg,
                                    "argument type mismatch for " + diagnosticResolved +
                                        " parameter " + param.name + ": expected " +
                                        expectedTypeText + " got vector<" + actualElemType + ">");
    }
    if (dispatchResolvers.resolveSoaVectorTarget != nullptr &&
        dispatchResolvers.resolveSoaVectorTarget(arg, actualElemType)) {
      return failArgumentValidation(arg,
                                    "argument type mismatch for " + diagnosticResolved +
                                        " parameter " + param.name + ": expected " +
                                        expectedTypeText + " got soa<" + actualElemType + ">");
    }
    if (dispatchResolvers.resolveArrayTarget != nullptr &&
        dispatchResolvers.resolveArrayTarget(arg, actualElemType)) {
      return failArgumentValidation(arg,
                                    "argument type mismatch for " + diagnosticResolved +
                                        " parameter " + param.name + ": expected " +
                                        expectedTypeText + " got array<" + actualElemType + ">");
    }
  }

  const ReturnKind expectedKind = returnKindForTypeName(normalizeBindingTypeName(expectedTypeName));
  if (expectedKind != ReturnKind::Unknown) {
    const ReturnKind actualKind = inference_.inferExprReturnKind(arg, params, locals);
    if (actualKind == ReturnKind::Array && nameResolver_.isBuiltinCollectionLiteralExpr(arg)) {
      return true;
    }
    const bool keyValueConstructorCall = isResolvedKeyValueConstructorPath(diagnosticResolved) ||
                                         isResolvedKeyValueConstructorPath(resolved);
    if (keyValueConstructorCall && actualKind == ReturnKind::Bool &&
        expectedKind != ReturnKind::Bool) {
      return failArgumentValidation(arg,
                                    "argument type mismatch for " + diagnosticResolved +
                                        " parameter " + param.name + ": expected " +
                                        typeNameForReturnKind(expectedKind) + " got bool");
    }
    // A float of the other width, an integer or a bool converts to a float parameter only explicitly.
    const bool floatParam =
        expectedKind == ReturnKind::Float32 || expectedKind == ReturnKind::Float64;
    const bool needsFloatConvert =
        floatParam && actualKind != expectedKind &&
        (actualKind == ReturnKind::Float32 || actualKind == ReturnKind::Float64 ||
         isFixedWidthIntegerReturnKind(actualKind) || actualKind == ReturnKind::Bool ||
         actualKind == ReturnKind::Integer);
    if (needsFloatConvert) {
      return failArgumentValidation(arg,
                                    "argument type mismatch for " + diagnosticResolved +
                                        " parameter " + param.name + ": expected " +
                                        typeNameForReturnKind(expectedKind) + " got " +
                                        typeNameForReturnKind(actualKind) + "; write convert<" +
                                        typeNameForReturnKind(expectedKind) + ">(...)");
    }
    // A typed integer value of another width converts only explicitly; an integer literal keeps adapting.
    auto isFixedIntegerKind = [](ReturnKind kind) { return isFixedWidthIntegerReturnKind(kind); };
    if (isFixedIntegerKind(expectedKind) && isFixedIntegerKind(actualKind) &&
        actualKind != expectedKind && arg.kind() != Expr::Kind::Literal) {
      return failArgumentValidation(arg,
                                    "argument type mismatch for " + diagnosticResolved +
                                        " parameter " + param.name + ": expected " +
                                        typeNameForReturnKind(expectedKind) + " got " +
                                        typeNameForReturnKind(actualKind) + "; write convert<" +
                                        typeNameForReturnKind(expectedKind) + ">(...)");
    }
    if (isSoftwareNumericParamCompatible(expectedKind, actualKind)) {
      return true;
    }
    if (actualKind != ReturnKind::Unknown && actualKind != expectedKind) {
      return failArgumentValidation(arg,
                                    "argument type mismatch for " + diagnosticResolved +
                                        " parameter " + param.name + ": expected " +
                                        typeNameForReturnKind(expectedKind) + " got " +
                                        typeNameForReturnKind(actualKind));
    }
    return true;
  }

  std::string expectedStructPath =
      resolveStructTypePath(expectedTypeName, callExpr.namespacePrefix(), state_.structNames);
  if (expectedStructPath.empty()) {
    const size_t calleeSlash = resolved.find_last_of('/');
    if (calleeSlash != std::string::npos && calleeSlash > 0) {
      expectedStructPath = resolveStructTypePath(
          expectedTypeName, resolved.substr(0, calleeSlash), state_.structNames);
    }
  }
  if (expectedStructPath.empty()) {
    // Neither the call site's nor the callee's namespace resolved the
    // parameter's bare type name to a struct path directly (e.g. a
    // wildcard-imported type like ImageError whose real definition lives
    // under /std/image, not at the root). Fall back to the file's import
    // alias tables, which map every wildcard-imported name to its actual
    // definition path.
    auto resolveViaImportAlias =
        [&](const std::unordered_map<std::string, std::string> &aliases) -> bool {
      const auto aliasIt = aliases.find(expectedTypeName);
      if (aliasIt != aliases.end() && state_.structNames.count(aliasIt->second) > 0) {
        expectedStructPath = aliasIt->second;
        return true;
      }
      return false;
    };
    if (!resolveViaImportAlias(nameResolver_.directImportAliases()) &&
        !resolveViaImportAlias(nameResolver_.transitiveImportAliases())) {
      resolveViaImportAlias(nameResolver_.importAliases());
    }
  }
  if (expectedStructPath.empty()) {
    return true;
  }

  std::string expectedKeyValueKeyType;
  std::string expectedKeyValueValueType;
  std::string actualKeyValueKeyType;
  std::string actualKeyValueValueType;
  std::string actualKeyValueBase;
  std::vector<std::string> actualKeyValueTemplateArgs;
  std::string expectedExperimentalVectorElemType;
  std::string expectedExperimentalSoaVectorElemType;
  std::string actualVectorElemType;
  std::string actualSoaVectorElemType;
  const bool isCompatibleExperimentalKeyValueReceiver =
      nameResolver_.extractExperimentalKeyValueFieldTypesFromStructPath(
          expectedStructPath,
          expectedKeyValueKeyType,
          expectedKeyValueValueType,
          /*includeCanonicalMapValue=*/true) &&
      ((nameResolver_.resolveKeyValueKeyType(arg, dispatchResolvers, actualKeyValueKeyType) &&
        nameResolver_.resolveKeyValueValueType(arg, dispatchResolvers, actualKeyValueValueType) &&
        normalizeBindingTypeName(expectedKeyValueKeyType) ==
            normalizeBindingTypeName(actualKeyValueKeyType) &&
        normalizeBindingTypeName(expectedKeyValueValueType) ==
            normalizeBindingTypeName(actualKeyValueValueType)) ||
       (inferCollectionBindingType(arg, actualKeyValueBase, actualKeyValueTemplateArgs) &&
        actualKeyValueTemplateArgs.size() == 2 &&
        (isKeyValueCollectionTypeName(normalizeBindingTypeName(actualKeyValueBase)) ||
         isExperimentalMapBackingTemplateBaseForArgumentValidation(actualKeyValueBase)) &&
        !isEntryPackShapeFallbackOnlyBinding(arg) &&
        normalizeBindingTypeName(expectedKeyValueKeyType) ==
            normalizeBindingTypeName(actualKeyValueTemplateArgs[0]) &&
        normalizeBindingTypeName(expectedKeyValueValueType) ==
            normalizeBindingTypeName(actualKeyValueTemplateArgs[1])));
  const bool isCompatibleCanonicalVectorReceiver = [&] {
    if (!(nameResolver_.extractCollectionVectorElementType(param.binding,
                                                           expectedExperimentalVectorElemType) ||
          nameResolver_.extractCollectionVectorElementTypeFromStructPath(
              expectedStructPath, expectedExperimentalVectorElemType))) {
      return false;
    }
    if (dispatchResolvers.resolveVectorTarget != nullptr &&
        dispatchResolvers.resolveVectorTarget(arg, actualVectorElemType) &&
        vectorElementTypesMatch(
            expectedExperimentalVectorElemType, actualVectorElemType, arg.namespacePrefix())) {
      return true;
    }
    std::string inferredBase;
    std::vector<std::string> inferredArgs;
    if (inferCollectionBindingType(arg, inferredBase, inferredArgs) && inferredArgs.size() == 1) {
      std::string normalizedInferredBase = normalizeBindingTypeName(inferredBase);
      if (!normalizedInferredBase.empty() && normalizedInferredBase.front() == '/') {
        normalizedInferredBase.erase(normalizedInferredBase.begin());
      }
      if ((normalizedInferredBase == "vector" || normalizedInferredBase == "Vector" ||
           isLegacyExperimentalVectorCompatibilityPath("/" + normalizedInferredBase)) &&
          vectorElementTypesMatch(
              expectedExperimentalVectorElemType, inferredArgs.front(), arg.namespacePrefix())) {
        return true;
      }
    }
    std::vector<std::string> resolvedVectorArgs;
    if (nameResolver_.resolveCallCollectionTemplateArgs(
            arg, "vector", params, locals, resolvedVectorArgs) &&
        resolvedVectorArgs.size() == 1 &&
        vectorElementTypesMatch(expectedExperimentalVectorElemType,
                                resolvedVectorArgs.front(),
                                arg.namespacePrefix())) {
      return true;
    }
    std::string inferredTypeText;
    if (!inference_.inferQueryExprTypeText(arg, params, locals, inferredTypeText) ||
        inferredTypeText.empty()) {
      return false;
    }
    std::string inferredBaseText;
    std::string inferredArgText;
    if (!splitTemplateTypeName(inferredTypeText, inferredBaseText, inferredArgText)) {
      return false;
    }
    std::vector<std::string> inferredTypeArgs;
    if (!splitTopLevelTemplateArgs(inferredArgText, inferredTypeArgs) ||
        inferredTypeArgs.size() != 1) {
      return false;
    }
    std::string normalizedInferredBase = normalizeBindingTypeName(inferredBaseText);
    if (!normalizedInferredBase.empty() && normalizedInferredBase.front() == '/') {
      normalizedInferredBase.erase(normalizedInferredBase.begin());
    }
    return (normalizedInferredBase == "vector" || normalizedInferredBase == "Vector" ||
            isLegacyExperimentalVectorCompatibilityPath("/" + normalizedInferredBase)) &&
           vectorElementTypesMatch(
               expectedExperimentalVectorElemType, inferredTypeArgs.front(), arg.namespacePrefix());
  }();
  const bool isCompatibleExperimentalSoaVectorReceiver = [&] {
    if (!nameResolver_.extractExperimentalSoaVectorElementTypeFromStructPath(
            expectedStructPath, expectedExperimentalSoaVectorElemType)) {
      return false;
    }
    if (dispatchResolvers.resolveSoaVectorTarget != nullptr &&
        dispatchResolvers.resolveSoaVectorTarget(arg, actualSoaVectorElemType) &&
        normalizeBindingTypeName(expectedExperimentalSoaVectorElemType) ==
            normalizeBindingTypeName(actualSoaVectorElemType)) {
      return true;
    }
    std::string inferredBase;
    std::vector<std::string> inferredArgs;
    if (inferCollectionBindingType(arg, inferredBase, inferredArgs) && inferredArgs.size() == 1) {
      std::string normalizedInferredBase = normalizeBindingTypeName(inferredBase);
      if (!normalizedInferredBase.empty() && normalizedInferredBase.front() == '/') {
        normalizedInferredBase.erase(normalizedInferredBase.begin());
      }
      return normalizedInferredBase == "soa" &&
             normalizeBindingTypeName(expectedExperimentalSoaVectorElemType) ==
                 normalizeBindingTypeName(inferredArgs.front());
    }
    return false;
  }();
  const std::string actualStructPath = inference_.inferStructReturnPath(arg, params, locals);
  if (!actualStructPath.empty() && actualStructPath != expectedStructPath) {
    auto stripGeneratedSuffix = [](std::string path) {
      const size_t suffix = path.find("__");
      if (suffix != std::string::npos) {
        path.erase(suffix);
      }
      return path;
    };
    if (param.name == "entries" &&
        stripGeneratedSuffix(diagnosticResolved) == collection_helpers::kCanonicalMapContains &&
        (collection_helpers::isCollectionFamilyRoot(actualStructPath,
                                                    collection_helpers::CollectionFamily::Map) ||
         actualStructPath == collection_helpers::kCanonicalMap ||
         actualStructPath.rfind("/std/collections/map<", 0) == 0)) {
      return failArgumentValidation(
          arg, std::string("unknown call target: ") + collection_helpers::kCanonicalMapContains);
    }
    if (param.name == "entries" &&
        stripGeneratedSuffix(diagnosticResolved) == collection_helpers::kCanonicalMapTryAt &&
        (collection_helpers::isCollectionFamilyRoot(actualStructPath,
                                                    collection_helpers::CollectionFamily::Map) ||
         actualStructPath == collection_helpers::kCanonicalMap ||
         actualStructPath.rfind("/std/collections/map<", 0) == 0)) {
      return true;
    }
    if (isCompatibleExperimentalKeyValueReceiver || isCompatibleCanonicalVectorReceiver ||
        isCompatibleExperimentalSoaVectorReceiver) {
      return true;
    }
    return failArgumentValidation(
        arg,
        argumentStructMismatchDiagnostic(
            diagnosticResolved, param.name, expectedStructPath, actualStructPath));
  }
  if (actualStructPath.empty()) {
    if (isCompatibleExperimentalKeyValueReceiver || isCompatibleCanonicalVectorReceiver ||
        isCompatibleExperimentalSoaVectorReceiver) {
      return true;
    }
    const BindingInfo *actualBinding = nullptr;
    if (arg.kind() == Expr::Kind::Name) {
      actualBinding = findParamBinding(params, arg.name());
      if (actualBinding == nullptr) {
        auto it = locals.find(arg.name());
        if (it != locals.end()) {
          actualBinding = &it->second;
        }
      }
    }
    if (actualBinding != nullptr &&
        (normalizeBindingTypeName(actualBinding->typeName) == "Reference" ||
         normalizeBindingTypeName(actualBinding->typeName) == "Pointer") &&
        !actualBinding->typeTemplateArg.empty()) {
      std::string actualTargetStructPath = resolveStructTypePath(
          actualBinding->typeTemplateArg, arg.namespacePrefix(), state_.structNames);
      if (actualTargetStructPath.empty()) {
        const size_t calleeSlash = resolved.find_last_of('/');
        if (calleeSlash != std::string::npos && calleeSlash > 0) {
          actualTargetStructPath = resolveStructTypePath(
              actualBinding->typeTemplateArg, resolved.substr(0, calleeSlash), state_.structNames);
        }
      }
      if (actualTargetStructPath == expectedStructPath) {
        return true;
      }
    }
    const ReturnKind actualKind = inference_.inferExprReturnKind(arg, params, locals);
    if (actualKind != ReturnKind::Unknown) {
      return failArgumentValidation(
          arg,
          "argument type mismatch for " + diagnosticResolved + " parameter " + param.name +
              ": expected " + expectedStructPath + " got " + typeNameForReturnKind(actualKind));
    }
  }
  return true;
}

bool TypeCheckerExprs::validateSpreadArgumentTypeAgainstParam(
    const Expr &arg,
    const ParameterInfo &param,
    const std::string &expectedTypeName,
    const std::string &expectedTypeText,
    const ExprArgumentValidationContext &context) {
  const Expr &callExpr = *context.callExpr;
  const std::string &diagnosticResolved = *context.diagnosticResolved;
  const auto &params = *context.params;
  const auto &locals = *context.locals;
  auto failSpreadArgumentValidation = [&](const Expr &diagnosticExpr, std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(diagnosticExpr, std::move(message));
  };

  std::string actualElementTypeText;
  if (!resolveArgsPackElementTypeForExpr(arg, params, locals, actualElementTypeText)) {
    return failSpreadArgumentValidation(arg, "spread argument requires args<T> value");
  }
  const ReturnKind expectedKind = returnKindForTypeName(expectedTypeName);
  if (expectedKind != ReturnKind::Unknown) {
    const ReturnKind actualKind = returnKindForTypeName(actualElementTypeText);
    if (actualKind == ReturnKind::Unknown || actualKind == expectedKind ||
        isSoftwareNumericParamCompatible(expectedKind, actualKind)) {
      return true;
    }
    return failSpreadArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            typeNameForReturnKind(expectedKind) + " got " +
                                            typeNameForReturnKind(actualKind));
  }

  const std::string expectedStructPath =
      resolveStructTypePath(expectedTypeName, callExpr.namespacePrefix(), state_.structNames);
  if (!expectedStructPath.empty()) {
    const std::string actualStructPath =
        resolveStructTypePath(actualElementTypeText, arg.namespacePrefix(), state_.structNames);
    if (!actualStructPath.empty() && actualStructPath != expectedStructPath) {
      return failSpreadArgumentValidation(
          arg,
          argumentStructMismatchDiagnostic(
              diagnosticResolved, param.name, expectedStructPath, actualStructPath));
    }
    if (actualStructPath.empty() &&
        normalizeBindingTypeName(actualElementTypeText) != expectedStructPath) {
      return failSpreadArgumentValidation(arg,
                                          "argument type mismatch for " + diagnosticResolved +
                                              " parameter " + param.name + ": expected " +
                                              expectedStructPath + " got " +
                                              normalizeBindingTypeName(actualElementTypeText));
    }
    return true;
  }
  if (normalizeBindingTypeName(actualElementTypeText) !=
      normalizeBindingTypeName(expectedTypeText)) {
    return failSpreadArgumentValidation(arg,
                                        "argument type mismatch for " + diagnosticResolved +
                                            " parameter " + param.name + ": expected " +
                                            expectedTypeText + " got " +
                                            normalizeBindingTypeName(actualElementTypeText));
  }
  return true;
}

bool TypeCheckerExprs::validateArgumentsForParameter(
    const ParameterInfo &param,
    const std::string &expectedTypeName,
    const std::string &expectedTypeText,
    const std::vector<const Expr *> &argsToValidate,
    const ExprArgumentValidationContext &context) {
  for (const Expr *arg : argsToValidate) {
    if (arg == nullptr) {
      continue;
    }
    if (arg->isSpread) {
      if (!validateSpreadArgumentTypeAgainstParam(
              *arg, param, expectedTypeName, expectedTypeText, context)) {
        return false;
      }
      continue;
    }
    if (!validateArgumentTypeAgainstParam(
            *arg, param, expectedTypeName, expectedTypeText, context)) {
      return false;
    }
  }
  return true;
}

} // namespace primec::semantics
