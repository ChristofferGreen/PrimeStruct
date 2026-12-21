#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "definitions/SemanticsFieldModifiers.h"
#include "ownership/SemanticsReadOnlyRoots.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace primec::semantics {

namespace {

bool isCanonicalMapConstructorResolvedPath(const std::string &resolvedPath) {
  return isResolvedCanonicalKeyValueConstructorPath(resolvedPath);
}

std::vector<std::string> explicitMapConstructorTemplateArgs(const Expr &expr) {
  if (!expr.templateArgs().empty()) {
    return expr.templateArgs();
  }
  auto parseSpelledTemplateArgs = [](const std::string &name) {
    std::vector<std::string> parsed;
    const size_t anglePos = name.find('<');
    if (anglePos == std::string::npos) {
      return parsed;
    }
    const size_t endAnglePos = name.rfind('>');
    if (endAnglePos == std::string::npos || endAnglePos <= anglePos) {
      return parsed;
    }
    const std::string templateArgText =
        name.substr(anglePos + 1, endAnglePos - anglePos - 1);
    (void)splitTopLevelTemplateArgs(templateArgText, parsed);
    return parsed;
  };
  std::vector<std::string> parsed = parseSpelledTemplateArgs(expr.name());
  if (!parsed.empty()) {
    return parsed;
  }
  return parseSpelledTemplateArgs(expr.sourceName());
}

} // namespace

bool TypeCheckerExprs::validateExprResolvedCallArguments(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::string &resolved,
    const ExprResolvedCallArgumentContext &context,
    bool &handledOut) {
  handledOut = false;
  if (context.calleeParams == nullptr ||
      context.argumentValidationContext == nullptr ||
      context.diagnosticResolved == nullptr) {
    return true;
  }
  auto failResolvedCallArgumentDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };

  Expr reorderedCallExpr;
  Expr trimmedTypeNamespaceCallExpr;
  const std::vector<Expr> *orderedCallArgs = &expr.args();
  const std::vector<std::optional<std::string>> *orderedCallArgNames = &expr.argNames();
  if (nameResolver_.isTypeNamespaceMethodCall(params, locals, expr, resolved)) {
    trimmedTypeNamespaceCallExpr = expr;
    trimmedTypeNamespaceCallExpr.mutableArgs().erase(trimmedTypeNamespaceCallExpr.args().begin());
    if (!trimmedTypeNamespaceCallExpr.argNames().empty()) {
      trimmedTypeNamespaceCallExpr.mutableArgNames().erase(
          trimmedTypeNamespaceCallExpr.argNames().begin());
    }
    orderedCallArgs = &trimmedTypeNamespaceCallExpr.mutableArgs();
    orderedCallArgNames = &trimmedTypeNamespaceCallExpr.mutableArgNames();
  } else if (context.hasMethodReceiverIndex && context.methodReceiverIndex > 0 &&
             context.methodReceiverIndex < expr.args().size()) {
    std::string calleeKeyType;
    std::string calleeValueType;
    const bool calleeFirstParamIsMap =
        !context.calleeParams->empty() &&
        extractKeyValueCollectionTypes(context.calleeParams->front().binding,
                                       calleeKeyType, calleeValueType);
    const std::string canonicalAtUnsafe =
        metadataBackedCanonicalKeyValueHelperPath("at_unsafe");
    if (!expr.isMethodCall && expr.name() == "at_unsafe" && calleeFirstParamIsMap &&
        !canonicalAtUnsafe.empty()) {
      return failResolvedCallArgumentDiagnostic(
          "argument type mismatch for " + canonicalAtUnsafe);
    }
    reorderedCallExpr = expr;
    std::swap(reorderedCallExpr.mutableArgs()[0],
              reorderedCallExpr.mutableArgs()[context.methodReceiverIndex]);
    if (reorderedCallExpr.argNames().size() < reorderedCallExpr.args().size()) {
      reorderedCallExpr.mutableArgNames().resize(reorderedCallExpr.args().size());
    }
    std::swap(reorderedCallExpr.mutableArgNames()[0],
              reorderedCallExpr.mutableArgNames()[context.methodReceiverIndex]);
    orderedCallArgs = &reorderedCallExpr.mutableArgs();
    orderedCallArgNames = &reorderedCallExpr.mutableArgNames();
  }

  const auto &calleeParams = *context.calleeParams;
  if (!validateNamedArgumentsAgainstParams(
          calleeParams, *orderedCallArgNames, diagnostics_.error())) {
    if (diagnostics_.error().find("argument count mismatch") != std::string::npos) {
      return failResolvedCallArgumentDiagnostic("argument count mismatch for " +
                                                *context.diagnosticResolved);
    }
    return false;
  }

  std::vector<const Expr *> orderedArgs;
  std::vector<const Expr *> packedArgs;
  size_t packedParamIndex = calleeParams.size();
  std::string orderError;
  if (!buildOrderedArguments(calleeParams, *orderedCallArgs, *orderedCallArgNames,
                             orderedArgs, packedArgs, packedParamIndex,
                             orderError)) {
    if (orderError.find("argument count mismatch") != std::string::npos) {
      return failResolvedCallArgumentDiagnostic("argument count mismatch for " +
                                                *context.diagnosticResolved);
    } else {
      return failResolvedCallArgumentDiagnostic(orderError);
    }
  }

  for (const auto *arg : orderedArgs) {
    if (!arg) {
      continue;
    }
    if (!validateExpr(params, locals, *arg)) {
      return false;
    }
  }
  for (const auto *arg : packedArgs) {
    if (!arg) {
      continue;
    }
    if (!validateExpr(params, locals, *arg)) {
      return false;
    }
  }

  for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
    const ParameterInfo &param = calleeParams[paramIndex];
    if (paramIndex == packedParamIndex) {
      std::string packElementTypeText;
      if (!getArgsPackElementType(param.binding, packElementTypeText)) {
        continue;
      }
      std::string packElementTypeName = packElementTypeText;
      std::string packBase;
      std::string packArgs;
      if (splitTemplateTypeName(packElementTypeText, packBase, packArgs)) {
        packElementTypeName = packBase;
      }
      if (!validateArgumentsForParameter(param,
                                         packElementTypeName,
                                         packElementTypeText,
                                         packedArgs,
                                         *context.argumentValidationContext)) {
        return false;
      }
      continue;
    }
    const Expr *arg =
        paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
    if (arg == nullptr) {
      continue;
    }
    if (arg == param.defaultExpr) {
      continue;
    }
    const std::string &expectedTypeName = param.binding.typeName;
    const std::string expectedTypeText = expectedBindingTypeText(param.binding);
    std::string expectedExperimentalVectorElemType;
    if (context.argumentValidationContext->dispatchResolvers != nullptr &&
        nameResolver_.extractCollectionVectorElementType(param.binding,
                                                         expectedExperimentalVectorElemType)) {
      std::string actualElemType;
      std::string actualVectorSurface;
      const auto &dispatchResolvers =
          *context.argumentValidationContext->dispatchResolvers;
      if (dispatchResolvers.resolveVectorTarget != nullptr &&
          dispatchResolvers.resolveVectorTarget(*arg, actualElemType)) {
        actualVectorSurface = "vector";
      } else if (dispatchResolvers.resolveSoaVectorTarget != nullptr &&
                 dispatchResolvers.resolveSoaVectorTarget(*arg, actualElemType)) {
        actualVectorSurface = "soa";
      } else if (dispatchResolvers.resolveArrayTarget != nullptr &&
                 dispatchResolvers.resolveArrayTarget(*arg, actualElemType)) {
        actualVectorSurface = "array";
      } else {
        std::string actualTypeText;
        if (inference_.inferQueryExprTypeText(*arg, params, locals, actualTypeText)) {
          std::string actualBase;
          std::string actualArgText;
          if (splitTemplateTypeName(actualTypeText, actualBase, actualArgText)) {
            std::vector<std::string> actualTypeArgs;
            if (splitTopLevelTemplateArgs(actualArgText, actualTypeArgs) &&
                actualTypeArgs.size() == 1) {
              const std::string normalizedActualBase =
                  normalizeBindingTypeName(actualBase);
              if (normalizedActualBase == "vector" ||
                  normalizedActualBase == "Vector" ||
                  isLegacyExperimentalVectorCompatibilityPath(
                      "/" + normalizedActualBase)) {
                actualVectorSurface = "vector";
                actualElemType = actualTypeArgs.front();
              } else if (normalizedActualBase == "soa") {
                actualVectorSurface = "soa";
                actualElemType = actualTypeArgs.front();
              } else if (normalizedActualBase == "array") {
                actualVectorSurface = "array";
                actualElemType = actualTypeArgs.front();
              }
            }
          }
        }
      }
      if (!actualVectorSurface.empty() &&
          (actualVectorSurface != "vector" ||
           !vectorElementTypesMatch(
               expectedExperimentalVectorElemType, actualElemType, arg->namespacePrefix()))) {
        return failResolvedCallArgumentDiagnostic(
            "argument type mismatch for " + *context.diagnosticResolved +
            " parameter " + param.name + ": expected " + expectedTypeText +
            " got " + actualVectorSurface + "<" + actualElemType + ">");
      }
    }
    if (!validateArgumentTypeAgainstParam(
            *arg, param, expectedTypeName, expectedTypeText, *context.argumentValidationContext)) {
      return false;
    }
  }

  auto isReferenceTypeText = [](const std::string &typeName,
                                const std::string &typeText) {
    if (normalizeBindingTypeName(typeName) == "Reference") {
      return true;
    }
    std::string base;
    std::string argText;
    return splitTemplateTypeName(typeText, base, argText) &&
           normalizeBindingTypeName(base) == "Reference";
  };
  auto isStandaloneSoaRefCall = [&](const Expr &arg,
                                    const Expr *&receiverOut) -> bool {
    receiverOut = nullptr;
    if (arg.kind() != Expr::Kind::Call || arg.args().size() != 2) {
      return false;
    }
    if (arg.isMethodCall) {
      if (!collection_helpers::isRefHelperName(arg.name())) {
        return false;
      }
      receiverOut = &arg.args().front();
      return true;
    }
    const std::string resolvedPath = nameResolver_.resolveCalleePath(arg);
    const std::string resolvedPathCanonical =
        canonicalizeLegacySoaRefHelperPath(resolvedPath);
    const bool matchesCanonicalSoaRefHelperPath =
        isCanonicalSoaRefLikeHelperPath(resolvedPathCanonical);
    const bool matchesExperimentalSoaRefHelperPath =
        isExperimentalSoaRefLikeHelperPath(resolvedPathCanonical);
    if (!isSimpleCallName(arg, "ref") &&
        !isSimpleCallName(arg, collection_helpers::kRefRef) &&
        !matchesCanonicalSoaRefHelperPath &&
        !matchesExperimentalSoaRefHelperPath) {
      return false;
    }
    receiverOut = &arg.args().front();
    return true;
  };
  auto isSoaFieldViewTypeText = [&](const std::string &typeText) -> bool {
    return isSoaFieldViewTypePath(typeText);
  };
  auto isStandaloneSoaFieldViewCall = [&](const Expr &arg,
                                          const Expr *&receiverOut) -> bool {
    receiverOut = nullptr;
    std::string fieldName;
    if (!nameResolver_.isBuiltinSoaFieldViewExpr(arg, params, locals, &fieldName)) {
      return false;
    }
    if (arg.kind() != Expr::Kind::Call || arg.args().empty()) {
      return false;
    }
    receiverOut = &arg.args().front();
    return true;
  };
  auto isReferenceEscapeCandidate = [&](const Expr &arg,
                                        const ParameterInfo &param) -> bool {
    const std::string expectedTypeText =
        param.binding.typeTemplateArg.empty()
            ? param.binding.typeName
            : param.binding.typeName + "<" + param.binding.typeTemplateArg + ">";
    if (!isReferenceTypeText(param.binding.typeName, expectedTypeText)) {
      return false;
    }
    const Expr *receiverExpr = nullptr;
    if (!isStandaloneSoaRefCall(arg, receiverExpr)) {
      return false;
    }
    if (receiverExpr == nullptr) {
      return false;
    }
    return receiverExpr->kind() != Expr::Kind::Name;
  };
  auto checkStandaloneSoaRefEscapes = [&](const Expr &arg, const ParameterInfo &param) -> bool {
    if (const auto pendingPath =
            nameResolver_.builtinSoaDirectPendingHelperPath(arg, params, locals)) {
      if (pendingPath->find(collection_helpers::kCanonicalSoaRef) == 0 ||
          pendingPath->find(collection_helpers::kCanonicalSoaRef) == 0) {
        return failResolvedCallArgumentDiagnostic(
            soaUnavailableMethodDiagnostic(*pendingPath));
      }
    }
    if (!isReferenceEscapeCandidate(arg, param)) {
      return true;
    }
    return failResolvedCallArgumentDiagnostic(
        "reference escapes via argument to " + resolved);
  };
  auto checkStandaloneSoaFieldViewEscapes = [&](const Expr &arg,
                                                const ParameterInfo &param) -> bool {
    if (const auto pendingPath =
            nameResolver_.builtinSoaDirectPendingHelperPath(arg, params, locals)) {
      std::string pendingFieldName;
      if (splitSoaFieldViewHelperPath(*pendingPath, &pendingFieldName)) {
        return failResolvedCallArgumentDiagnostic(
            "field-view escapes via argument to " + resolved);
      }
    }
    const std::string expectedTypeText =
        param.binding.typeTemplateArg.empty()
            ? param.binding.typeName
            : param.binding.typeName + "<" + param.binding.typeTemplateArg + ">";
    if (!isSoaFieldViewTypeText(expectedTypeText)) {
      return true;
    }
    const Expr *receiverExpr = nullptr;
    if (!isStandaloneSoaFieldViewCall(arg, receiverExpr)) {
      return true;
    }
    if (receiverExpr == nullptr) {
      return true;
    }
    return failResolvedCallArgumentDiagnostic(
        "field-view escapes via argument to " + resolved);
  };

  for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
    if (paramIndex == packedParamIndex) {
      for (const Expr *arg : packedArgs) {
        if (arg != nullptr &&
            !checkStandaloneSoaRefEscapes(*arg, calleeParams[paramIndex])) {
          return false;
        }
        if (arg != nullptr &&
            !checkStandaloneSoaFieldViewEscapes(*arg, calleeParams[paramIndex])) {
          return false;
        }
      }
      continue;
    }
    const Expr *arg =
        paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
    if (arg == nullptr) {
      continue;
    }
    if (!checkStandaloneSoaRefEscapes(*arg, calleeParams[paramIndex])) {
      return false;
    }
    if (!checkStandaloneSoaFieldViewEscapes(*arg, calleeParams[paramIndex])) {
      return false;
    }
  }

  // Parameter modes (docs/spec/value-lifecycle.md, Parameter Passing): a `mut` parameter borrows its
  // argument mutably, so the argument must be a mutable place, and that place cannot also be passed
  // to another parameter of the same call.
  auto isMutableBorrowParam = [&](const ParameterInfo &param) {
    if (!param.binding.isMutable || param.binding.isCopy || param.binding.isMove) {
      return false;
    }
    // References, pointers and capability views (`Slice<T, ReadWrite>`) carry their own write access.
    const std::string typeName = normalizeBindingTypeName(param.binding.typeName);
    return typeName != "Reference" && typeName != "Pointer" &&
           param.binding.typeCapabilityArg.empty();
  };
  auto bindingForName = [&](const std::string &name) -> const BindingInfo * {
    if (const BindingInfo *paramBinding = findParamBinding(params, name)) {
      return paramBinding;
    }
    const auto it = locals.find(name);
    return it == locals.end() ? nullptr : &it->second;
  };
  // A `copy` parameter duplicates its argument, which a move-only type cannot do.
  for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
    const ParameterInfo &param = calleeParams[paramIndex];
    const Expr *arg = paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
    if (paramIndex == packedParamIndex || arg == nullptr || arg == param.defaultExpr || !param.binding.isCopy) {
      continue;
    }
    if (borrowChecker_.failIfMoveOnlyCopy(*arg, *arg, params, locals, borrowReadContext())) {
      return false;
    }
  }
  // A `move` parameter takes ownership: a named argument of an owning type is moved-from after the
  // call (values of other types are copied), and a borrowed parameter cannot be handed over.
  for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
    const ParameterInfo &param = calleeParams[paramIndex];
    const Expr *arg = paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
    if (paramIndex == packedParamIndex || arg == nullptr || arg == param.defaultExpr ||
        !param.binding.isMove || arg->kind() != Expr::Kind::Name ||
        state_.currentValidationState.context.definitionIsUnsafe) {
      continue;
    }
    if (borrowChecker_.isOwningBorrowedParameter(
            params, *arg, expr.namespacePrefix(), borrowReadContext())) {
      return failResolvedCallArgumentDiagnostic("borrowed parameter cannot be moved: " +
                                                arg->name());
    }
    if (state_.currentValidationState.borrowState.lentPickPayloadBinders.count(arg->name()) > 0) {
      return failResolvedCallArgumentDiagnostic("borrowed pick payload cannot be moved: " +
                                                arg->name());
    }
    const BindingInfo *binding = bindingForName(arg->name());
    if (binding == nullptr || !borrowChecker_.bindingOwnsResources(
                                  *binding,
                                  expr.namespacePrefix(),
                                  state_.currentValidationState.context.definitionPath)) {
      continue;
    }
    // A reference, view or pointer to the argument that is used after the call would dangle once the callee owns it.
    if (const std::string sink = borrowChecker_.activeBorrowSinkOf(
            params, locals, arg->name(), "", true, borrowReadContext());
        !sink.empty()) {
      return failResolvedCallArgumentDiagnostic("borrowed binding: " + arg->name() +
                                                " (root: " + arg->name() + ", sink: " + sink + ")");
    }
    for (size_t otherIndex = 0; otherIndex < orderedArgs.size(); ++otherIndex) {
      const Expr *other = orderedArgs[otherIndex];
      if (otherIndex != paramIndex && other != nullptr && other->kind() == Expr::Kind::Name &&
          other->name() == arg->name()) {
        return failResolvedCallArgumentDiagnostic("borrow conflict: " + arg->name() + " (root: " +
                                                  arg->name() + ", sink: " + param.name + ")");
      }
    }
    auto &moveSites = state_.currentValidationState.borrowState.moveArgumentSites;
    if (state_.currentValidationState.borrowState.movedBindings.count(arg->name()) > 0) {
      const auto site = moveSites.find(arg->name());
      if (site != moveSites.end() && site->second.matches(*arg)) {
        continue;
      }
      return failResolvedCallArgumentDiagnostic(
          borrowChecker_.useAfterMoveMessage(arg->name(), params, locals, borrowReadContext()));
    }
    borrowChecker_.recordMovedBinding(*arg, arg->name(), state_.currentValidationState.borrowState);
  }

  // A pointer to a local handed to a `move`/`copy` parameter can be stored into a place the same
  // call borrows mutably (a container push or insert); that place must not outlive the local.
  if (!state_.currentValidationState.context.definitionIsUnsafe) {
    for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
      const ParameterInfo &param = calleeParams[paramIndex];
      const Expr *arg = paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
      std::string localPointerRoot;
      if (paramIndex == packedParamIndex || arg == nullptr || arg == param.defaultExpr ||
          (!param.binding.isMove && !param.binding.isCopy) ||
          !borrowChecker_.resolveEscapingLocalPointerRoot(params, locals, *arg, localPointerRoot)) {
        continue;
      }
      for (size_t sinkIndex = 0; sinkIndex < calleeParams.size(); ++sinkIndex) {
        const Expr *sinkArg = sinkIndex < orderedArgs.size() ? orderedArgs[sinkIndex] : nullptr;
        std::string sink;
        const ParameterInfo &sinkParam = calleeParams[sinkIndex];
        // A method's receiver arrives as a `this` reference it can store into.
        const bool sinkWritable = isMutableBorrowParam(sinkParam) || sinkParam.name == "this";
        if (sinkIndex == paramIndex || sinkIndex == packedParamIndex || sinkArg == nullptr ||
            !sinkWritable ||
            !borrowChecker_.resolveOutlivingLocalSink(
                params, locals, *sinkArg, localPointerRoot, true, sink)) {
          continue;
        }
        std::string callee = *context.diagnosticResolved;
        for (size_t specialization = callee.find("__t"); specialization != std::string::npos;
             specialization = callee.find("__t", specialization)) {
          callee.erase(specialization, callee.find('/', specialization) - specialization);
        }
        return failResolvedCallArgumentDiagnostic("pointer escapes via argument to " + callee +
                                                  " (root: " + localPointerRoot + ")");
      }
    }
  }

  const auto makeReadOnlyRootLookup = [&]() {
    ReadOnlyRootLookup lookup;
    lookup.bindingOf = [&](const std::string &name, bool &isParameter) -> const BindingInfo * {
      isParameter = findParamBinding(params, name) != nullptr;
      return bindingForName(name);
    };
    lookup.fieldOf = [&](const Expr &receiver,
                         const std::string &fieldName,
                         BindingInfo &fieldOut) {
      return nameResolver_.resolveStructFieldBinding(params, locals, receiver, fieldName, fieldOut);
    };
    lookup.typeOf = [&](const Expr &typed, BindingInfo &typeOut) {
      return inference_.inferBindingTypeFromInitializer(typed, params, locals, typeOut);
    };
    lookup.inClosureBody = isClosureCallPath(state_.currentValidationState.context.definitionPath);
    return lookup;
  };

  for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
    const ParameterInfo &param = calleeParams[paramIndex];
    const Expr *arg = paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
    if (paramIndex == packedParamIndex || arg == nullptr || arg == param.defaultExpr ||
        !isMutableBorrowParam(param)) {
      continue;
    }
    if (arg->kind() != Expr::Kind::Name) {
      // A field or an element of a read-only root is changed through the parameter: the read-only roots rule.
      // Literals and other temporaries are not places.
      if (const auto root = findReadOnlyRoot(*arg, makeReadOnlyRootLookup(), true)) {
        return failResolvedCallArgumentDiagnostic(readOnlyArgumentDiagnostic(*arg, *root));
      }
      continue;
    }
    const BindingInfo *binding = bindingForName(arg->name());
    if (binding == nullptr) {
      continue;
    }
    const std::string typeName = normalizeBindingTypeName(binding->typeName);
    if (!binding->isMutable && typeName != "Reference" && typeName != "Pointer") {
      return failResolvedCallArgumentDiagnostic("mut parameter requires a mutable place: " +
                                                arg->name());
    }
    for (size_t otherIndex = 0; otherIndex < orderedArgs.size(); ++otherIndex) {
      const Expr *other = orderedArgs[otherIndex];
      if (otherIndex == paramIndex || other == nullptr || other->kind() != Expr::Kind::Name ||
          other->name() != arg->name()) {
        continue;
      }
      return failResolvedCallArgumentDiagnostic("borrow conflict: " + arg->name() + " (root: " +
                                                arg->name() + ", sink: " + param.name + ")");
    }
  }

  // Exclusivity of `Reference<T> mut` (docs/spec/pointers-and-references.md): a place passed to a `mut` parameter
  // is not borrowed again by another borrowing parameter of the same call (`location(p)` and `location(p.x)`
  // overlap; `location(p.x)` and `location(p.y)` do not). Plain by-value arguments are read before the call.
  if (!state_.currentValidationState.context.definitionIsUnsafe) {
    const auto isReferenceParam = [&](const ParameterInfo &param) {
      return normalizeBindingTypeName(param.binding.typeName) == "Reference" && !param.binding.isMove &&
             !param.binding.isCopy;
    };
    const auto isExclusiveParam = [&](const ParameterInfo &param) {
      return isMutableBorrowParam(param) || (isReferenceParam(param) && param.binding.isMutable);
    };
    const auto borrowedPlaceOf = [&](size_t paramIndex, std::string &placeOut) -> bool {
      const ParameterInfo &param = calleeParams[paramIndex];
      const Expr *arg = paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
      if (paramIndex == packedParamIndex || arg == nullptr || arg == param.defaultExpr) {
        return false;
      }
      if (!isMutableBorrowParam(param) && !isReferenceParam(param)) {
        return false;
      }
      std::string builtinPointerName;
      if (arg->kind() == Expr::Kind::Call && arg->args().size() == 1 &&
          getBuiltinPointerName(*arg, builtinPointerName) && builtinPointerName == "location") {
        return BorrowChecker::placePathOf(arg->args().front(), placeOut);
      }
      if (arg->kind() == Expr::Kind::Name) {
        const BindingInfo *argBinding = bindingForName(arg->name());
        if (argBinding != nullptr && normalizeBindingTypeName(argBinding->typeName) == "Reference") {
          placeOut = argBinding->referenceRoot;
          return !placeOut.empty();
        }
        if (argBinding != nullptr && normalizeBindingTypeName(argBinding->typeName) == "Pointer") {
          return false;
        }
      }
      return BorrowChecker::placePathOf(*arg, placeOut) && isMutableBorrowParam(param);
    };
    for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
      if (!isExclusiveParam(calleeParams[paramIndex])) {
        continue;
      }
      std::string place;
      if (!borrowedPlaceOf(paramIndex, place)) {
        continue;
      }
      for (size_t otherIndex = 0; otherIndex < calleeParams.size(); ++otherIndex) {
        std::string otherPlace;
        if (otherIndex == paramIndex || !borrowedPlaceOf(otherIndex, otherPlace) ||
            !BorrowChecker::placesOverlap(place, otherPlace)) {
          continue;
        }
        return failResolvedCallArgumentDiagnostic(
            "borrow conflict: " + place + " (root: " + place + ", sink: " + calleeParams[paramIndex].name +
            "); " + place + " is also borrowed by parameter " + calleeParams[otherIndex].name +
            " of the same call");
      }
    }
  }

  // A `[mut]` method changes its receiver, so the receiver cannot be rooted at a read-only binding: a non-`mut`
  // local, a `[T]` or `[T copy]` parameter, or the `this` of a method that is not `[mut]`. A lifecycle helper
  // sets up `this`, and a `Reference` carries its own write access. The `call` of a `Function`, and of a closure
  // with `mut` state, is such a method.
  if (!calleeParams.empty() && calleeParams.front().name == "this" &&
      calleeParams.front().binding.isMutable && packedParamIndex != 0 && !orderedArgs.empty() &&
      orderedArgs.front() != nullptr && orderedArgs.front() != calleeParams.front().defaultExpr &&
      !isLifecycleHelperPath(state_.currentValidationState.context.definitionPath)) {
    const ReadOnlyRootLookup lookup = makeReadOnlyRootLookup();
    if (const auto root = findReadOnlyRoot(*orderedArgs.front(), lookup, true)) {
      const std::string &callee = *context.diagnosticResolved;
      return failResolvedCallArgumentDiagnostic(
          isClosureCallPath(callee)
              ? readOnlyCallableDiagnostic(*orderedArgs.front(), *root, isFunctionCallPath(callee))
              : readOnlyReceiverDiagnostic(*orderedArgs.front(), expr.name(), *root));
    }
  }

  // What a `[mut]` method or a `mut` parameter changes is its argument, so an element of a stdlib `Vector` on
  // the way to it is a place (SemanticsVectorElementPlaces.h). An argument of a `mut` parameter rooted at a
  // read-only binding is the diagnostic above, so what is left here is a place that may be written.
  for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
    const ParameterInfo &param = calleeParams[paramIndex];
    const Expr *arg = paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
    const bool isMutableReceiver =
        paramIndex == 0 && param.name == "this" && param.binding.isMutable;
    if (paramIndex == packedParamIndex || arg == nullptr || arg == param.defaultExpr ||
        arg->kind() != Expr::Kind::Call || (!isMutableReceiver && !isMutableBorrowParam(param))) {
      continue;
    }
    noteVectorElementPlaces(state_.currentValidationState.context.definitionPath,
                            *arg,
                            true,
                            state_.vectorElementPlaceSites);
  }

  // Changing a container (a `mut` or `move` argument rooted at it) while a read-only view of it is
  // still used later could leave the view on freed storage.
  for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
    const ParameterInfo &param = calleeParams[paramIndex];
    const Expr *arg = paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
    // A `[Reference<T> mut]` parameter is the one the callee may write through. A plain `Reference<T>` still lets
    // the callee call `mut` helpers (docs/spec/pointers-and-references.md), so it counts when its body changes
    // the container structurally, directly or through callees.
    const bool isReferenceParam = normalizeBindingTypeName(param.binding.typeName) == "Reference" &&
                                  !param.binding.isMove && !param.binding.isCopy;
    const bool takesReference =
        isReferenceParam &&
        (param.binding.isMutable ||
         (paramIndex != packedParamIndex && arg != nullptr && arg != param.defaultExpr &&
          referenceParameterEffects_.changesStructurally(resolved, paramIndex)));
    if (paramIndex == packedParamIndex || arg == nullptr || arg == param.defaultExpr ||
        (!param.binding.isMove && !isMutableBorrowParam(param) && !takesReference)) {
      continue;
    }
    const Expr *root = arg;
    std::string builtinPointerName;
    if (takesReference && root->kind() == Expr::Kind::Call && root->args().size() == 1 &&
        getBuiltinPointerName(*root, builtinPointerName) && builtinPointerName == "location") {
      root = &root->args().front();
    }
    while (root->kind() == Expr::Kind::Call && root->isFieldAccess && root->args().size() == 1) {
      root = &root->args().front();
    }
    if (root->kind() != Expr::Kind::Name) {
      continue;
    }
    std::string rootName = root->name();
    if (takesReference && root == arg) {
      // A `Reference` local passed on is the place it aliases (`[Reference<vector<i32>>] r{location(v)}`, `wipe(r)`).
      const BindingInfo *aliasBinding = bindingForName(rootName);
      if (aliasBinding != nullptr &&
          normalizeBindingTypeName(aliasBinding->typeName) == "Reference" &&
          !aliasBinding->referenceRoot.empty()) {
        rootName = aliasBinding->referenceRoot;
      }
    }
    const std::string view =
        borrowChecker_.liveContainerViewOf(params, locals, rootName, borrowReadContext());
    if (!view.empty()) {
      return failResolvedCallArgumentDiagnostic("borrowed binding: " + rootName +
                                                " (root: " + rootName + ", sink: " + view + ")");
    }
  }

  bool calleeIsUnsafe = false;
  if (context.resolvedDefinition != nullptr) {
    for (const auto &transform : context.resolvedDefinition->transforms) {
      if (transform.name == "unsafe_api" &&
          !state_.currentValidationState.context.definitionIsUnsafe) {
        // An `[unsafe_api]` definition can break memory safety when misused; only unsafe code may
        // call it (docs/spec/type-system.md, Ownership and Mutability).
        return failResolvedCallArgumentDiagnostic("calling " + resolved +
                                                  " requires an unsafe definition");
      }
      if (transform.name == "unsafe" || transform.name == "unsafe_api") {
        calleeIsUnsafe = true;
        break;
      }
    }
  }

  if (state_.currentValidationState.context.definitionIsUnsafe && !calleeIsUnsafe) {
    for (size_t i = 0; i < calleeParams.size(); ++i) {
      const ParameterInfo &param = calleeParams[i];
      if (i == packedParamIndex) {
        std::string packElementTypeText;
        if (!getArgsPackElementType(param.binding, packElementTypeText)) {
          continue;
        }
        std::string packElementTypeName = packElementTypeText;
        std::string packBase;
        std::string packArgs;
        if (splitTemplateTypeName(packElementTypeText, packBase, packArgs)) {
          packElementTypeName = packBase;
        }
        if (!isReferenceTypeText(packElementTypeName, packElementTypeText)) {
          continue;
        }
        for (const Expr *arg : packedArgs) {
          if (!arg || !borrowChecker_.isUnsafeReferenceExpr(params, locals, *arg)) {
            continue;
          }
          return failResolvedCallArgumentDiagnostic(
              "unsafe reference escapes across safe boundary to " + resolved);
        }
        continue;
      }

      const Expr *arg = i < orderedArgs.size() ? orderedArgs[i] : nullptr;
      if (arg == nullptr) {
        continue;
      }
      const std::string expectedTypeText =
          param.binding.typeTemplateArg.empty()
              ? param.binding.typeName
              : param.binding.typeName + "<" + param.binding.typeTemplateArg +
                    ">";
      if (!isReferenceTypeText(param.binding.typeName, expectedTypeText)) {
        continue;
      }
      if (!borrowChecker_.isUnsafeReferenceExpr(params, locals, *arg)) {
        continue;
      }
      return failResolvedCallArgumentDiagnostic(
          "unsafe reference escapes across safe boundary to " + resolved);
    }
  }

  auto keyValueConstructorArgumentMatchesExactType =
      [&](const Expr &arg, const std::string &expectedTypeText,
          std::string &actualTypeTextOut) -> bool {
    actualTypeTextOut.clear();
    const std::string normalizedExpected =
        normalizeBindingTypeName(expectedTypeText);
    if (normalizedExpected.empty()) {
      return true;
    }

    if (context.argumentValidationContext->dispatchResolvers != nullptr &&
        nameResolver_.isStringExprForArgumentValidation(
            arg, *context.argumentValidationContext->dispatchResolvers)) {
      actualTypeTextOut = "string";
      return normalizedExpected == "string";
    }

    const ReturnKind expectedKind = returnKindForTypeName(normalizedExpected);
    if (expectedKind != ReturnKind::Unknown) {
      const ReturnKind actualKind = inference_.inferExprReturnKind(arg, params, locals);
      if (actualKind != ReturnKind::Unknown) {
        actualTypeTextOut = typeNameForReturnKind(actualKind);
        return actualKind == expectedKind;
      }
    }

    std::string inferredTypeText;
    if (inference_.inferQueryExprTypeText(arg, params, locals, inferredTypeText) &&
        !inferredTypeText.empty()) {
      actualTypeTextOut = inferredTypeText;
      return normalizeBindingTypeName(inferredTypeText) == normalizedExpected;
    }

    const std::string actualStructPath = inference_.inferStructReturnPath(arg, params, locals);
    if (!actualStructPath.empty()) {
      actualTypeTextOut = actualStructPath;
      const std::string expectedStructPath =
          resolveStructTypePath(expectedTypeText, expr.namespacePrefix(), state_.structNames);
      if (!expectedStructPath.empty()) {
        return actualStructPath == expectedStructPath;
      }
      return normalizeBindingTypeName(actualStructPath) == normalizedExpected;
    }

    return true;
  };

  auto validateExplicitCanonicalKeyValueConstructorArguments = [&]() -> bool {
    if (context.resolvedDefinition == nullptr || !isCanonicalMapConstructorResolvedPath(resolved) ||
        orderedArgs.empty() || !packedArgs.empty() || orderedArgs.size() != expr.args().size() ||
        orderedArgs.size() % 2 != 0) {
      return true;
    }

    std::vector<std::string> effectiveTemplateArgs =
        explicitMapConstructorTemplateArgs(expr);
    if (effectiveTemplateArgs.size() != 2) {
      return true;
    }

    for (size_t argIndex = 0; argIndex < orderedArgs.size(); ++argIndex) {
      const Expr *arg = orderedArgs[argIndex];
      if (arg == nullptr || arg->isSpread) {
        continue;
      }
      const std::string &expectedTypeText = effectiveTemplateArgs[argIndex % 2];
      std::string actualTypeText;
      if (keyValueConstructorArgumentMatchesExactType(*arg, expectedTypeText,
                                                      actualTypeText)) {
        continue;
      }

      const std::string paramName =
          argIndex < calleeParams.size() && !calleeParams[argIndex].name.empty()
              ? calleeParams[argIndex].name
              : (argIndex % 2 == 0 ? "key" : "value");
      std::string message = "argument type mismatch for " +
                            *context.diagnosticResolved + " parameter " +
                            paramName + ": expected " + expectedTypeText;
      if (!actualTypeText.empty()) {
        message += " got " + actualTypeText;
      }
      return failResolvedCallArgumentDiagnostic(std::move(message));
    }

    return true;
  };

  if (!validateExplicitCanonicalKeyValueConstructorArguments()) {
    return false;
  }

  handledOut = true;
  return true;
}

} // namespace primec::semantics
