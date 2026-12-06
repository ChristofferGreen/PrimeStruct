#include "SemanticsValidator.h"
#include "SemanticsFieldModifiers.h"
#include "SemanticsReadOnlyRoots.h"
#include "SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include <algorithm>
#include "StdlibCollectionSurfaceHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <array>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace primec::semantics {

bool SemanticsValidator::validateExprMutationBorrowBuiltins(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    bool &handledOut) {
  handledOut = false;
  auto failMutationBorrowDiagnostic = [&](std::string message) -> bool {
    return failExprDiagnostic(expr, std::move(message));
  };
  auto failBorrowedBindingDiagnostic =
      [&](const std::string &borrowRoot, const std::string &sinkName) -> bool {
        const std::string sink = sinkName.empty() ? borrowRoot : sinkName;
        return failMutationBorrowDiagnostic("borrowed binding: " + borrowRoot +
                                            " (root: " + borrowRoot +
                                            ", sink: " + sink + ")");
      };
  // The binding a live view or reference holds on `root`, named as the sink so the user can find what to end.
  auto failBorrowedByLiveSink = [&](const std::string &root) -> bool {
    return failBorrowedBindingDiagnostic(
        root,
        borrowChecker_.activeBorrowSinkOf(params, locals, root, "", false, borrowReadContext()));
  };
  auto isMutableBinding = [&](const std::string &name) -> bool {
    if (const BindingInfo *paramBinding = findParamBinding(params, name)) {
      return paramBinding->isMutable;
    }
    auto it = locals.find(name);
    return it != locals.end() && it->second.isMutable;
  };
  const BuiltinCollectionDispatchResolverAdapters
      builtinCollectionDispatchResolverAdapters;
  const BuiltinCollectionDispatchResolvers builtinCollectionDispatchResolvers =
      makeBuiltinCollectionDispatchResolvers(
          params, locals, builtinCollectionDispatchResolverAdapters);
  auto isVectorOrArrayIndexedTarget = [&](const Expr &target) -> bool {
    auto bindingTargetsVectorOrArray = [&](const BindingInfo &binding,
                                           auto &&bindingTargetsVectorOrArrayRef)
        -> bool {
      const std::string normalizedTypeName =
          normalizeBindingTypeName(binding.typeName);
      if ((normalizedTypeName == "vector" || normalizedTypeName == "array") &&
          !binding.typeTemplateArg.empty()) {
        return true;
      }
      std::string experimentalVectorElemType;
      if (extractCollectionVectorElementType(binding,
                                               experimentalVectorElemType)) {
        return true;
      }
      if ((normalizedTypeName != "Reference" &&
           normalizedTypeName != "Pointer") ||
          binding.typeTemplateArg.empty()) {
        return false;
      }
      BindingInfo pointeeBinding;
      const std::string normalizedPointeeType =
          normalizeBindingTypeName(binding.typeTemplateArg);
      std::string pointeeBase;
      std::string pointeeArgs;
      if (splitTemplateTypeName(normalizedPointeeType, pointeeBase,
                                pointeeArgs)) {
        pointeeBinding.typeName = normalizeBindingTypeName(pointeeBase);
        pointeeBinding.typeTemplateArg = pointeeArgs;
      } else {
        pointeeBinding.typeName = normalizedPointeeType;
        pointeeBinding.typeTemplateArg.clear();
      }
      return bindingTargetsVectorOrArrayRef(
          pointeeBinding, bindingTargetsVectorOrArrayRef);
    };
    std::string elemType;
    if (builtinCollectionDispatchResolvers.resolveVectorTarget(target, elemType) ||
        builtinCollectionDispatchResolvers.resolveArrayTarget(target, elemType)) {
      return true;
    }
    if (target.kind == Expr::Kind::Call && target.isFieldAccess &&
        target.args.size() == 1) {
      BindingInfo fieldBinding;
      if (resolveStructFieldBinding(params, locals, target.args.front(),
                                    target.name, fieldBinding) &&
          bindingTargetsVectorOrArray(fieldBinding,
                                      bindingTargetsVectorOrArray)) {
        return true;
      }
    }
    std::string collectionTypePath;
    return resolveCallCollectionTypePath(target, params, locals,
                                         collectionTypePath) &&
           (collection_helpers::isCollectionFamilyRoot(collectionTypePath, collection_helpers::CollectionFamily::Vector) || collection_helpers::isCollectionFamilyRoot(collectionTypePath, collection_helpers::CollectionFamily::Array));
  };

  auto hasActiveBorrowForBinding =
      [&](const std::string &name, const std::string &ignoreBorrowName = std::string()) -> bool {
    return !borrowChecker_
                .activeBorrowSinkOf(
                    params, locals, name, ignoreBorrowName, false, borrowReadContext())
                .empty();
  };
  auto findNamedBinding = [&](const std::string &name) -> const BindingInfo * {
    if (const BindingInfo *paramBinding = findParamBinding(params, name)) {
      return paramBinding;
    }
    auto itBinding = locals.find(name);
    if (itBinding != locals.end()) {
      return &itBinding->second;
    }
    return nullptr;
  };
  std::function<bool(const Expr &, std::string &)>
      resolveLocationRootBindingName;
  resolveLocationRootBindingName =
      [&](const Expr &pointerExpr, std::string &rootNameOut) -> bool {
    if (pointerExpr.kind != Expr::Kind::Call) {
      return false;
    }
    std::string pointerBuiltinName;
    if (getBuiltinPointerName(pointerExpr, pointerBuiltinName) &&
        pointerBuiltinName == "location" && pointerExpr.args.size() == 1) {
      if (pointerExpr.args.front().kind != Expr::Kind::Name) {
        return false;
      }
      rootNameOut = pointerExpr.args.front().name;
      return true;
    }
    std::string opName;
    if (!getBuiltinOperatorName(pointerExpr, opName) ||
        (opName != "plus" && opName != "minus") ||
        pointerExpr.args.size() != 2) {
      const std::string nestedResolved = resolveCalleePath(pointerExpr);
      if (nestedResolved.empty()) {
        return false;
      }
      auto nestedIt = defMap_.find(nestedResolved);
      if (nestedIt == defMap_.end() || nestedIt->second == nullptr) {
        return false;
      }
      const Definition &nestedDef = *nestedIt->second;
      const Expr *returnedValueExpr = nullptr;
      for (const auto &stmt : nestedDef.statements) {
        if (isReturnCall(stmt) && stmt.args.size() == 1) {
          returnedValueExpr = &stmt.args.front();
        }
      }
      if (nestedDef.returnExpr.has_value()) {
        returnedValueExpr = &*nestedDef.returnExpr;
      }
      if (returnedValueExpr == nullptr || returnedValueExpr->kind != Expr::Kind::Name) {
        return false;
      }
      const auto paramsIt = paramsByDef_.find(nestedResolved);
      if (paramsIt == paramsByDef_.end()) {
        return false;
      }
      const auto &nestedParams = paramsIt->second;
      std::string nestedArgError;
      std::vector<const Expr *> nestedOrderedArgs;
      if (!buildOrderedArguments(nestedParams, pointerExpr.args, pointerExpr.argNames,
                                 nestedOrderedArgs, nestedArgError)) {
        return false;
      }
      for (size_t nestedIndex = 0;
           nestedIndex < nestedParams.size() && nestedIndex < nestedOrderedArgs.size();
           ++nestedIndex) {
        const auto &nestedParam = nestedParams[nestedIndex];
        const Expr *nestedArg = nestedOrderedArgs[nestedIndex];
        if (nestedArg == nullptr || nestedParam.name != returnedValueExpr->name) {
          continue;
        }
        const std::string normalizedParamType = normalizeBindingTypeName(nestedParam.binding.typeName);
        if (normalizedParamType != "Reference" && normalizedParamType != "Pointer") {
          return false;
        }
        return resolveLocationRootBindingName(*nestedArg, rootNameOut);
      }
      return false;
    }
    if (isPointerLikeExpr(pointerExpr.args[1], params, locals)) {
      return false;
    }
    return resolveLocationRootBindingName(pointerExpr.args.front(),
                                          rootNameOut);
  };
  std::function<bool(const Expr &, std::string &, std::string &)>
      resolveMutablePointerWriteTarget;
  std::function<bool(const Expr &, std::string &, std::string &)>
      resolveMutableExperimentalSoaReceiverTarget;
  resolveMutablePointerWriteTarget = [&](const Expr &pointerExpr,
                                         std::string &borrowRootOut,
                                         std::string &ignoreBorrowNameOut)
      -> bool {
    if (pointerExpr.kind == Expr::Kind::Name) {
      const BindingInfo *pointerBinding = findNamedBinding(pointerExpr.name);
      if (!pointerBinding || !isPointerLikeExpr(pointerExpr, params, locals)) {
        return false;
      }
      ignoreBorrowNameOut = pointerExpr.name;
      if (!pointerBinding->referenceRoot.empty()) {
        borrowRootOut = pointerBinding->referenceRoot;
        return isMutableBinding(pointerBinding->referenceRoot);
      }
      return isMutableBinding(pointerExpr.name);
    }
    if (pointerExpr.kind != Expr::Kind::Call) {
      return false;
    }
    std::string pointerBuiltinName;
    if (getBuiltinPointerName(pointerExpr, pointerBuiltinName) &&
        pointerBuiltinName == "location" && pointerExpr.args.size() == 1) {
      const Expr &locationTarget = pointerExpr.args.front();
      if (locationTarget.kind != Expr::Kind::Name ||
          !isMutableBinding(locationTarget.name)) {
        return false;
      }
      const BindingInfo *targetBinding = findNamedBinding(locationTarget.name);
      if (targetBinding == nullptr) {
        return false;
      }
      if (targetBinding->typeName == "Reference") {
        ignoreBorrowNameOut = locationTarget.name;
        if (!targetBinding->referenceRoot.empty()) {
          borrowRootOut = targetBinding->referenceRoot;
        } else {
          borrowRootOut = locationTarget.name;
        }
      } else {
        borrowRootOut = locationTarget.name;
      }
      return true;
    }
    const std::string resolvedPointerPath = resolveCalleePath(pointerExpr);
    if (isExperimentalSoaFieldViewRefHelperPath(resolvedPointerPath) &&
        pointerExpr.args.size() == 2) {
      const Expr &fieldViewExpr = pointerExpr.args.front();
      if (fieldViewExpr.kind != Expr::Kind::Call || fieldViewExpr.isBinding ||
          fieldViewExpr.args.size() != 2) {
        return false;
      }
      const std::string resolvedFieldViewPath = resolveCalleePath(fieldViewExpr);
      if (!isExperimentalSoaFieldViewHelperPath(resolvedFieldViewPath)) {
        return false;
      }
      return resolveMutableExperimentalSoaReceiverTarget(
          fieldViewExpr.args.front(), borrowRootOut, ignoreBorrowNameOut);
    }
    std::string opName;
    if (!getBuiltinOperatorName(pointerExpr, opName) ||
        (opName != "plus" && opName != "minus") ||
        pointerExpr.args.size() != 2) {
      const std::string nestedResolved = resolveCalleePath(pointerExpr);
      if (nestedResolved.empty()) {
        return false;
      }
      auto nestedIt = defMap_.find(nestedResolved);
      if (nestedIt == defMap_.end() || nestedIt->second == nullptr) {
        return false;
      }
      const Definition &nestedDef = *nestedIt->second;
      const Expr *returnedValueExpr = nullptr;
      for (const auto &stmt : nestedDef.statements) {
        if (isReturnCall(stmt) && stmt.args.size() == 1) {
          returnedValueExpr = &stmt.args.front();
        }
      }
      if (nestedDef.returnExpr.has_value()) {
        returnedValueExpr = &*nestedDef.returnExpr;
      }
      if (returnedValueExpr == nullptr || returnedValueExpr->kind != Expr::Kind::Name) {
        return false;
      }
      const auto paramsIt = paramsByDef_.find(nestedResolved);
      if (paramsIt == paramsByDef_.end()) {
        return false;
      }
      const auto &nestedParams = paramsIt->second;
      std::string nestedArgError;
      std::vector<const Expr *> nestedOrderedArgs;
      if (!buildOrderedArguments(nestedParams, pointerExpr.args, pointerExpr.argNames,
                                 nestedOrderedArgs, nestedArgError)) {
        return false;
      }
      for (size_t nestedIndex = 0;
           nestedIndex < nestedParams.size() && nestedIndex < nestedOrderedArgs.size();
           ++nestedIndex) {
        const auto &nestedParam = nestedParams[nestedIndex];
        const Expr *nestedArg = nestedOrderedArgs[nestedIndex];
        if (nestedArg == nullptr || nestedParam.name != returnedValueExpr->name) {
          continue;
        }
        const std::string normalizedParamType = normalizeBindingTypeName(nestedParam.binding.typeName);
        if (normalizedParamType != "Reference" && normalizedParamType != "Pointer") {
          return false;
        }
        if (resolveMutablePointerWriteTarget(*nestedArg, borrowRootOut, ignoreBorrowNameOut)) {
          return true;
        }
        std::string locationRootName;
        if (resolveLocationRootBindingName(*nestedArg, locationRootName) &&
            isMutableBinding(locationRootName)) {
          borrowRootOut = std::move(locationRootName);
          ignoreBorrowNameOut.clear();
          return true;
        }
        return false;
      }
      return false;
    }
    if (isPointerLikeExpr(pointerExpr.args[1], params, locals)) {
      return false;
    }
    return resolveMutablePointerWriteTarget(pointerExpr.args.front(),
                                            borrowRootOut,
                                            ignoreBorrowNameOut);
  };
  auto resolveExperimentalSoaRefReceiverTarget =
      [&](const Expr &refExpr, const Expr *&receiverTargetOut) -> bool {
    auto isBuiltinSoaRefPath = [&](std::string_view resolvedPath,
                                   bool methodForm) -> bool {
      if (resolvedPath.empty()) {
        return false;
      }
      const std::string canonicalResolvedPath =
          canonicalizeLegacySoaRefHelperPath(resolvedPath);
      if (isExperimentalSoaRefLikeHelperPath(canonicalResolvedPath)) {
        return true;
      }
      if (methodForm) {
        return isExperimentalSoaMethodRefLikeHelperPath(canonicalResolvedPath);
      }
      return isCanonicalSoaRefLikeHelperPath(canonicalResolvedPath);
    };

    receiverTargetOut = nullptr;
    if (refExpr.kind != Expr::Kind::Call || refExpr.args.empty()) {
      return false;
    }
    if (refExpr.isMethodCall) {
      const std::string resolvedMethodPath = resolveCalleePath(refExpr);
      if (!collection_helpers::isRefHelperName(refExpr.name) &&
          !isBuiltinSoaRefPath(resolvedMethodPath, true)) {
        return false;
      }
      if (refExpr.args.size() != 2) {
        return false;
      }
      receiverTargetOut = &refExpr.args.front();
      return true;
    }

    const bool isBareRefCall =
        isSimpleCallName(refExpr, "ref") ||
        isSimpleCallName(refExpr, collection_helpers::kRefRef);
    const bool isCanonicalRefCall =
        isExperimentalSoaRefLikeHelperPath(refExpr.name);
    const std::string resolvedCallPath = !refExpr.resolvedCallPath.empty()
                                              ? refExpr.resolvedCallPath
                                              : resolveCalleePath(refExpr);
    if ((!isBareRefCall && !isCanonicalRefCall &&
         !isBuiltinSoaRefPath(resolvedCallPath, false)) ||
        refExpr.args.size() != 2) {
      return false;
    }
    receiverTargetOut = &refExpr.args.front();
    return true;
  };
  resolveMutableExperimentalSoaReceiverTarget =
      [&](const Expr &receiverTarget,
          std::string &borrowRootOut,
          std::string &ignoreBorrowNameOut) -> bool {
    borrowRootOut.clear();
    ignoreBorrowNameOut.clear();

    if (receiverTarget.kind == Expr::Kind::Name) {
      const BindingInfo *receiverBinding = findNamedBinding(receiverTarget.name);
      if (receiverBinding == nullptr) {
        return false;
      }
      std::string elemType;
      if (!extractExperimentalSoaVectorElementType(*receiverBinding, elemType)) {
        return false;
      }
      const std::string normalizedType =
          normalizeBindingTypeName(receiverBinding->typeName);
      if (normalizedType == "Reference" || normalizedType == "Pointer") {
        return resolveMutablePointerWriteTarget(receiverTarget,
                                               borrowRootOut,
                                               ignoreBorrowNameOut);
      }
      borrowRootOut = receiverTarget.name;
      return isMutableBinding(receiverTarget.name);
    }

    if (receiverTarget.kind != Expr::Kind::Call || receiverTarget.isBinding) {
      return false;
    }

    if (isSimpleCallName(receiverTarget, "dereference") &&
        receiverTarget.args.size() == 1) {
      return resolveMutablePointerWriteTarget(receiverTarget.args.front(),
                                             borrowRootOut,
                                             ignoreBorrowNameOut);
    }

    std::string inferredTypeText;
    if (!inferQueryExprTypeText(receiverTarget, params, locals,
                                inferredTypeText) ||
        inferredTypeText.empty()) {
      return false;
    }
    BindingInfo inferredBinding;
    std::string base;
    std::string argText;
    const std::string normalizedTypeText =
        normalizeBindingTypeName(inferredTypeText);
    if (splitTemplateTypeName(normalizedTypeText, base, argText)) {
      inferredBinding.typeName = normalizeBindingTypeName(base);
      inferredBinding.typeTemplateArg = argText;
    } else {
      inferredBinding.typeName = normalizedTypeText;
    }

    std::string elemType;
    if (!extractExperimentalSoaVectorElementType(inferredBinding, elemType)) {
      return false;
    }

    if (normalizeBindingTypeName(inferredBinding.typeName) == "Reference" ||
        normalizeBindingTypeName(inferredBinding.typeName) == "Pointer") {
      if (resolveMutablePointerWriteTarget(receiverTarget,
                                           borrowRootOut,
                                           ignoreBorrowNameOut)) {
        return true;
      }
      if (isSimpleCallName(receiverTarget, "dereference") &&
          receiverTarget.args.size() == 1) {
        return resolveMutablePointerWriteTarget(receiverTarget.args.front(),
                                               borrowRootOut,
                                               ignoreBorrowNameOut);
      }
    }
    return false;
  };

  if (isSimpleCallName(expr, "move")) {
    handledOut = true;
    if (hasNamedArguments(expr.argNames)) {
      return failMutationBorrowDiagnostic(
          "named arguments not supported for builtin calls");
    }
    if (expr.isMethodCall) {
      return failMutationBorrowDiagnostic("move does not support method-call syntax");
    }
    if (!expr.templateArgs.empty()) {
      return failMutationBorrowDiagnostic(
          "move does not accept template arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments.empty()) {
      return failMutationBorrowDiagnostic(
          "move does not accept block arguments");
    }
    if (expr.args.size() != 1) {
      return failMutationBorrowDiagnostic("move requires exactly one argument");
    }
    const Expr &target = expr.args.front();
    if (target.kind != Expr::Kind::Name) {
      return failMutationBorrowDiagnostic("move requires a binding name");
    }
    const BindingInfo *binding = findNamedBinding(target.name);
    if (!binding) {
      return failMutationBorrowDiagnostic(
          "move requires a local binding or parameter: " + target.name);
    }
    if (binding->typeName == "Reference") {
      return failMutationBorrowDiagnostic(
          "move does not support Reference bindings: " + target.name);
    }
    if (hasActiveBorrowForBinding(target.name)) {
      return failBorrowedByLiveSink(target.name);
    }
    // A pointer to the binding that is used later would dangle once the value is moved away.
    if (const std::string pointerSink = borrowChecker_.activeBorrowSinkOf(
            params, locals, target.name, "", true, borrowReadContext());
        !pointerSink.empty()) {
      return failBorrowedBindingDiagnostic(target.name, pointerSink);
    }
    if (currentValidationState_.borrowState.lentPickPayloadBinders.count(target.name) > 0) {
      return failMutationBorrowDiagnostic("borrowed pick payload cannot be moved: " + target.name);
    }
    if (borrowChecker_.movedAtOtherSite(target.name, target, currentValidationState_.borrowState)) {
      return failMutationBorrowDiagnostic(
          borrowChecker_.useAfterMoveMessage(target.name, params, locals, borrowReadContext()));
    }
    return borrowChecker_.recordMovedBinding(
        target, target.name, currentValidationState_.borrowState);
  }

  if (isAssignCall(expr)) {
    handledOut = true;
    if (expr.args.size() != 2) {
      return failMutationBorrowDiagnostic("assign requires exactly two arguments");
    }
    const Expr &target = expr.args.front();
    auto pendingFieldViewNameFromRewrittenHelper =
        [&](const Expr &candidate) -> std::optional<std::string> {
          if (candidate.kind != Expr::Kind::Call || candidate.args.size() < 2 ||
              candidate.args[1].kind != Expr::Kind::Literal) {
            return std::nullopt;
          }
          const std::string resolvedPath = resolveCalleePath(candidate);
          if (!isExperimentalSoaFieldViewHelperPath(resolvedPath)) {
            return std::nullopt;
          }
          auto inferStructTypeText = [&]() -> std::optional<std::string> {
            if (!candidate.templateArgs.empty()) {
              return candidate.templateArgs.front();
            }
            if (candidate.args.empty()) {
              return std::nullopt;
            }
            const Expr &receiverExpr = candidate.args.front();
            auto extractReceiverStructType =
                [&](const BindingInfo &binding) -> std::optional<std::string> {
              std::string elemType;
              if (extractExperimentalSoaVectorElementType(binding, elemType)) {
                return elemType;
              }
              return std::nullopt;
            };
            if (receiverExpr.kind == Expr::Kind::Name) {
              if (const BindingInfo *paramBinding =
                      findParamBinding(params, receiverExpr.name)) {
                return extractReceiverStructType(*paramBinding);
              }
              auto localIt = locals.find(receiverExpr.name);
              if (localIt != locals.end()) {
                return extractReceiverStructType(localIt->second);
              }
            }
            BindingInfo receiverBinding;
            if (inferBindingTypeFromInitializer(receiverExpr, params, locals,
                                                receiverBinding)) {
              if (const auto elemType =
                      extractReceiverStructType(receiverBinding)) {
                return elemType;
              }
            }
            std::string inferredTypeText;
            if (inferQueryExprTypeText(receiverExpr, params, locals,
                                       inferredTypeText)) {
              BindingInfo inferredBinding;
              std::string base;
              std::string argText;
              const std::string normalizedType =
                  normalizeBindingTypeName(inferredTypeText);
              if (splitTemplateTypeName(normalizedType, base, argText)) {
                inferredBinding.typeName = normalizeBindingTypeName(base);
                inferredBinding.typeTemplateArg = argText;
              } else {
                inferredBinding.typeName = normalizedType;
                inferredBinding.typeTemplateArg.clear();
              }
              return extractReceiverStructType(inferredBinding);
            }
            return std::nullopt;
          };
          const auto structTypeText = inferStructTypeText();
          if (!structTypeText.has_value()) {
            return std::nullopt;
          }
          std::string currentNamespace;
          if (!currentValidationState_.context.definitionPath.empty()) {
            const size_t slash =
                currentValidationState_.context.definitionPath.find_last_of('/');
            if (slash != std::string::npos && slash > 0) {
              currentNamespace =
                  currentValidationState_.context.definitionPath.substr(0, slash);
            }
          }
          const std::string lookupNamespace =
              !candidate.namespacePrefix.empty() ? candidate.namespacePrefix
                                                : currentNamespace;
          const std::string structPath = resolveStructTypePath(
              normalizeBindingTypeName(*structTypeText),
              lookupNamespace,
              structNames_);
          auto defIt = defMap_.find(structPath);
          if (structPath.empty() || defIt == defMap_.end() ||
              defIt->second == nullptr) {
            return std::nullopt;
          }
          const size_t fieldIndex =
              static_cast<size_t>(candidate.args[1].literalValue);
          size_t currentFieldIndex = 0;
          for (const auto &fieldStmt : defIt->second->statements) {
            bool isStaticField = false;
            for (const auto &transform : fieldStmt.transforms) {
              if (transform.name == "static" || transform.name == "ctor_only") {
                isStaticField = true;
                break;
              }
            }
            if (!fieldStmt.isBinding || isCompileTimeTypeBinding(fieldStmt) ||
                isStaticField) {
              continue;
            }
            if (currentFieldIndex == fieldIndex) {
              return fieldStmt.name;
            }
            ++currentFieldIndex;
          }
          return std::nullopt;
        };
    auto resolveSoaFieldViewReceiverExpr =
        [&](const Expr &fieldViewExpr,
            std::string *fieldNameOut,
            const Expr *&receiverExprOut) -> bool {
          receiverExprOut = nullptr;
          std::string fieldName;
          if (isBuiltinSoaFieldViewExpr(fieldViewExpr, params, locals,
                                        &fieldName)) {
            if (fieldNameOut != nullptr) {
              *fieldNameOut = fieldName;
            }
            if (!fieldViewExpr.args.empty()) {
              receiverExprOut = &fieldViewExpr.args.front();
              return true;
            }
            return false;
          }
          if (const auto rewrittenFieldName =
                  pendingFieldViewNameFromRewrittenHelper(fieldViewExpr)) {
            if (fieldNameOut != nullptr) {
              *fieldNameOut = *rewrittenFieldName;
            }
            if (!fieldViewExpr.args.empty()) {
              receiverExprOut = &fieldViewExpr.args.front();
              return true;
            }
            return false;
          }
          return false;
        };
    std::string standaloneSoaFieldViewName;
    const bool targetIsBuiltinSoaFieldView =
        isBuiltinSoaFieldViewExpr(target, params, locals,
                                  &standaloneSoaFieldViewName);
    const Expr *standaloneSoaFieldViewReceiver = nullptr;
    if ((targetIsBuiltinSoaFieldView ||
         resolveSoaFieldViewReceiverExpr(target, &standaloneSoaFieldViewName,
                                         standaloneSoaFieldViewReceiver)) &&
        !hasNamedArguments(expr.argNames)) {
      std::string accessName;
      if (!(getBuiltinArrayAccessName(target, accessName) &&
            target.args.size() == 2)) {
        return failMutationBorrowDiagnostic(soaUnavailableMethodDiagnostic(
            soaFieldViewHelperPath(standaloneSoaFieldViewName)));
      }
    }
    const bool targetIsName = target.kind == Expr::Kind::Name;
    ReturnKind referenceFieldKind = ReturnKind::Unknown;
    auto resolveFieldTargetRootName = [&](const Expr &candidate, std::string &rootNameOut) -> bool {
      if (candidate.kind != Expr::Kind::Call || !candidate.isFieldAccess ||
          candidate.args.size() != 1) {
        return false;
      }
      const Expr *receiver = &candidate.args.front();
      while (receiver->kind == Expr::Kind::Call && receiver->isFieldAccess &&
             receiver->args.size() == 1) {
        receiver = &receiver->args.front();
      }
      if (receiver->kind != Expr::Kind::Name) {
        return false;
      }
      rootNameOut = receiver->name;
      return true;
    };
    auto isNamedFieldTarget = [&](const Expr &candidate, std::string_view rootName) -> bool {
      std::string root;
      return resolveFieldTargetRootName(candidate, root) && root == rootName;
    };
    std::string explicitTargetTypeText;
    const Expr *assignSoaFieldViewReceiver = nullptr;
    std::string assignSoaFieldViewName;
    auto validateMutableFieldAccessTarget = [&](const Expr &fieldTarget,
                                                std::string *fieldTypeTextOut = nullptr) -> bool {
      if (fieldTarget.kind != Expr::Kind::Call || !fieldTarget.isFieldAccess ||
          fieldTarget.args.size() != 1) {
        return failMutationBorrowDiagnostic("assign target must be a mutable binding");
      }
      std::string fieldViewName;
      if (isBuiltinSoaFieldViewExpr(fieldTarget, params, locals,
                                    &fieldViewName)) {
        std::string borrowRoot;
        std::string ignoreBorrowName;
        if (!resolveMutableExperimentalSoaReceiverTarget(
                fieldTarget.args.front(), borrowRoot, ignoreBorrowName)) {
          return failMutationBorrowDiagnostic(
              "assign target must be a mutable binding");
        }
        if (!borrowRoot.empty() &&
            hasActiveBorrowForBinding(borrowRoot, ignoreBorrowName)) {
          const std::string borrowSink =
              !ignoreBorrowName.empty() ? ignoreBorrowName : borrowRoot;
          return failBorrowedBindingDiagnostic(borrowRoot, borrowSink);
        }
        return true;
      }
      if (auto pendingPath =
              builtinSoaDirectPendingHelperPath(fieldTarget, params, locals);
          pendingPath.has_value()) {
        return failMutationBorrowDiagnostic(
            soaUnavailableMethodDiagnostic(*pendingPath));
      }
      if (!validateExpr(params, locals, fieldTarget)) {
        return false;
      }
      const Expr &fieldReceiver = fieldTarget.args.front();
      BindingInfo fieldBinding;
      if (!this->resolveStructFieldBinding(params, locals, fieldReceiver,
                                           fieldTarget.name, fieldBinding)) {
        if (error_.empty()) {
          return failMutationBorrowDiagnostic(
              "assign target must be a mutable binding");
        }
        return false;
      }
      if (const auto message = fieldAssignmentDiagnostic(fieldBinding, fieldTarget.name)) {
        return failMutationBorrowDiagnostic(*message);
      }
      if (fieldTypeTextOut != nullptr) {
        *fieldTypeTextOut = expectedBindingTypeText(fieldBinding);
      }
      // A field is written through its root; a read-only root (a non-`mut` local, a `[T]` parameter, the
      // `this` of a method that is not `[mut]`) cannot change, whatever the field says. A lifecycle helper
      // sets up its own `this`.
      ReadOnlyRootLookup rootLookup;
      rootLookup.bindingOf = [&](const std::string &name,
                                 bool &isParameter) -> const BindingInfo * {
        const BindingInfo *binding = findParamBinding(params, name);
        isParameter = binding != nullptr;
        const auto localIt = locals.find(name);
        return isParameter ? binding : (localIt == locals.end() ? nullptr : &localIt->second);
      };
      rootLookup.fieldOf = [&](const Expr &receiver, const std::string &name, BindingInfo &out) {
        return this->resolveStructFieldBinding(params, locals, receiver, name, out);
      };
      rootLookup.typeOf = [&](const Expr &typed, BindingInfo &out) {
        return this->inferBindingTypeFromInitializer(typed, params, locals, out);
      };
      rootLookup.inClosureBody = isClosureCallPath(currentValidationState_.context.definitionPath);
      if (const auto root = findReadOnlyRoot(fieldTarget, rootLookup, false);
          root.has_value() &&
          !(root->name == "this" &&
            isLifecycleHelperPath(currentValidationState_.context.definitionPath))) {
        return failMutationBorrowDiagnostic(readOnlyFieldWriteDiagnostic(fieldTarget, *root));
      }
      // The write goes through every element on the way; an element of a stdlib `Vector` is read by a call
      // that returns a copy, so those reads are noted and become places after validation.
      noteVectorElementPlaces(currentValidationState_.context.definitionPath,
                              fieldTarget,
                              false,
                              vectorElementPlaceSites_);
      std::string fieldTargetRootName;
      const bool allowMutableReceiverFieldWrite =
          resolveFieldTargetRootName(fieldTarget, fieldTargetRootName) &&
          isMutableBinding(fieldTargetRootName);
      std::string mutableBorrowRootName;
      std::string ignoreBorrowName;
      bool allowMutableBorrowedFieldWrite = false;
      const Expr *soaRefReceiverTarget = nullptr;
      if (resolveExperimentalSoaRefReceiverTarget(fieldReceiver,
                                                  soaRefReceiverTarget) &&
          soaRefReceiverTarget != nullptr) {
        allowMutableBorrowedFieldWrite =
            resolveMutableExperimentalSoaReceiverTarget(*soaRefReceiverTarget,
                                                       mutableBorrowRootName,
                                                       ignoreBorrowName);
      }
      const bool allowLifecycleFieldWrite =
          !fieldBinding.isMutable && isNamedFieldTarget(fieldTarget, "this") &&
          isLifecycleHelperPath(currentValidationState_.context.definitionPath);
      if (!fieldBinding.isMutable && !allowLifecycleFieldWrite &&
          !allowMutableReceiverFieldWrite && !allowMutableBorrowedFieldWrite) {
        return failMutationBorrowDiagnostic(
            "assign target must be a mutable binding");
      }
      if (!mutableBorrowRootName.empty() &&
          hasActiveBorrowForBinding(mutableBorrowRootName, ignoreBorrowName)) {
        const std::string borrowSink =
            !ignoreBorrowName.empty() ? ignoreBorrowName : mutableBorrowRootName;
        return failBorrowedBindingDiagnostic(mutableBorrowRootName, borrowSink);
      }
      if (fieldReceiver.kind == Expr::Kind::Name &&
          hasActiveBorrowForBinding(fieldReceiver.name)) {
        return failBorrowedByLiveSink(fieldReceiver.name);
      }
      return true;
    };
    if (target.kind == Expr::Kind::Name) {
      if (!isMutableBinding(target.name)) {
        return failMutationBorrowDiagnostic(
            "assign target must be a mutable binding: " + target.name);
      }
      if (hasActiveBorrowForBinding(target.name)) {
        return failBorrowedByLiveSink(target.name);
      }
    } else if (target.kind == Expr::Kind::Call && target.isFieldAccess) {
      if (!validateMutableFieldAccessTarget(target, &explicitTargetTypeText)) {
        return false;
      }
    } else if (target.kind == Expr::Kind::Call) {
      std::string accessName;
      if (getBuiltinArrayAccessName(target, accessName) &&
          target.args.size() == 2) {
        const Expr &collectionTarget = target.args.front();
        std::string fieldViewName;
        const Expr *fieldViewReceiver = nullptr;
        if (resolveSoaFieldViewReceiverExpr(collectionTarget, &fieldViewName,
                                            fieldViewReceiver)) {
          std::string borrowRoot;
          std::string ignoreBorrowName;
          if (fieldViewReceiver == nullptr ||
              !resolveMutableExperimentalSoaReceiverTarget(
                  *fieldViewReceiver, borrowRoot, ignoreBorrowName)) {
            return failMutationBorrowDiagnostic(
                "assign target must be a mutable binding");
          }
          if (!borrowRoot.empty() &&
              hasActiveBorrowForBinding(borrowRoot, ignoreBorrowName)) {
            const std::string borrowSink =
                !ignoreBorrowName.empty() ? ignoreBorrowName : borrowRoot;
            return failBorrowedBindingDiagnostic(borrowRoot, borrowSink);
          }
          if (!validateExpr(params, locals, target)) {
            return false;
          }
          assignSoaFieldViewReceiver = fieldViewReceiver;
          assignSoaFieldViewName = fieldViewName;
        } else
        if (!isVectorOrArrayIndexedTarget(collectionTarget)) {
          return failMutationBorrowDiagnostic(
              "assign target must be a mutable binding");
        } else {
          const bool dereferenced = collectionTarget.args.size() == 1 &&
                                    collectionTarget.args.front().kind == Expr::Kind::Name &&
                                    isSimpleCallName(collectionTarget, "dereference");
          const Expr &rootName = dereferenced ? collectionTarget.args.front() : collectionTarget;
          if (rootName.kind == Expr::Kind::Name) {
            if (!isMutableBinding(rootName.name)) {
              return failMutationBorrowDiagnostic("assign target must be a mutable binding: " +
                                                  rootName.name);
            }
            if (hasActiveBorrowForBinding(rootName.name)) {
              return failBorrowedByLiveSink(rootName.name);
            }
          } else if (collectionTarget.kind == Expr::Kind::Call && collectionTarget.isFieldAccess) {
            if (!validateMutableFieldAccessTarget(collectionTarget)) {
              return false;
            }
          } else {
            return failMutationBorrowDiagnostic(
                "assign target must be a mutable binding");
          }
          if (!validateExpr(params, locals, target)) {
            return false;
          }
          assignSoaFieldViewReceiver = fieldViewReceiver;
          assignSoaFieldViewName = fieldViewName;
          if (!checkIndexedAssignmentTarget(params, locals, expr)) {
            return false;
          }
        }
      } else {
        std::string pointerName;
        if (!getBuiltinPointerName(target, pointerName) ||
            pointerName != "dereference" || target.args.size() != 1) {
          return failMutationBorrowDiagnostic(
              "assign target must be a mutable binding");
        }
        const Expr &pointerExpr = target.args.front();
        if (pointerExpr.kind == Expr::Kind::Name &&
            !isMutableBinding(pointerExpr.name)) {
          return failMutationBorrowDiagnostic(
              "assign target must be a mutable binding");
        }
        std::string pointerBorrowRoot;
        std::string ignoreBorrowName;
        // `*this.kept = value` writes through a `Reference` field to its referent.
        bool throughReferenceField = false;
        if (pointerExpr.kind == Expr::Kind::Call && pointerExpr.isFieldAccess &&
            pointerExpr.args.size() == 1) {
          BindingInfo referenceField;
          if (this->resolveStructFieldBinding(
                  params, locals, pointerExpr.args.front(), pointerExpr.name, referenceField) &&
              referenceField.typeName == "Reference") {
            if (const auto message =
                    referenceFieldWriteDiagnostic(referenceField, pointerExpr.name)) {
              return failMutationBorrowDiagnostic(*message);
            }
            throughReferenceField = true;
            explicitTargetTypeText = referenceField.typeTemplateArg;
            referenceFieldKind =
                returnKindForTypeName(normalizeBindingTypeName(referenceField.typeTemplateArg));
          }
        }
        if (!throughReferenceField &&
            !resolveMutablePointerWriteTarget(pointerExpr, pointerBorrowRoot, ignoreBorrowName)) {
          if (pointerExpr.kind == Expr::Kind::Name &&
              !isMutableBinding(pointerExpr.name)) {
            return failMutationBorrowDiagnostic(
                "assign target must be a mutable binding");
          }
          std::string locationRootName;
          if (resolveLocationRootBindingName(pointerExpr, locationRootName) &&
              !isMutableBinding(locationRootName)) {
            return failMutationBorrowDiagnostic(
                "assign target must be a mutable binding: " + locationRootName);
          }
          return failMutationBorrowDiagnostic(
              "assign target must be a mutable pointer binding");
        }
        if (!pointerBorrowRoot.empty() &&
            hasActiveBorrowForBinding(pointerBorrowRoot, ignoreBorrowName) &&
            borrowChecker_.hasActiveBorrowAfterCurrentPointerWrite(
                params, locals, expr, pointerBorrowRoot, ignoreBorrowName, borrowReadContext())) {
          const std::string borrowSink =
              !ignoreBorrowName.empty() ? ignoreBorrowName : pointerBorrowRoot;
          return failBorrowedBindingDiagnostic(pointerBorrowRoot, borrowSink);
        }
        auto checkReferenceEscape = [&](const std::string &sinkName) {
          if (currentValidationState_.context.definitionIsUnsafe) {
            return borrowChecker_.isUnsafeReferenceExpr(params, locals, expr.args[1]) &&
                   borrowChecker_.reportReferenceAssignmentEscape(
                       params, locals, sinkName, expr.args[1], true);
          }
          return borrowChecker_.reportReferenceAssignmentEscape(
              params, locals, sinkName, expr.args[1], false);
        };
        std::string escapeSink;
        bool hasEscapeSink = false;
        if (pointerExpr.kind == Expr::Kind::Name) {
          hasEscapeSink = borrowChecker_.resolveReferenceEscapeSink(
              params, locals, pointerExpr.name, escapeSink);
        }
        if (!hasEscapeSink) {
          std::string locationRootName;
          if (resolveLocationRootBindingName(pointerExpr, locationRootName)) {
            hasEscapeSink = borrowChecker_.resolveReferenceEscapeSink(
                params, locals, locationRootName, escapeSink);
          }
        }
        if (!hasEscapeSink && !pointerBorrowRoot.empty()) {
          if (const BindingInfo *rootParam =
                  findParamBinding(params, pointerBorrowRoot);
              rootParam != nullptr && rootParam->typeName == "Reference") {
            hasEscapeSink = true;
            escapeSink = pointerBorrowRoot;
          }
        }
        if (hasEscapeSink && checkReferenceEscape(escapeSink)) {
          return false;
        }
        if (!validateExpr(params, locals, pointerExpr)) {
          return false;
        }
      }
    } else {
      return failMutationBorrowDiagnostic(
          "assign target must be a mutable binding");
    }
    if (targetIsName) {
      std::string escapeSink;
      if (borrowChecker_.resolveReferenceEscapeSink(params, locals, target.name, escapeSink)) {
        const bool isUnsafe = currentValidationState_.context.definitionIsUnsafe;
        if ((!isUnsafe || borrowChecker_.isUnsafeReferenceExpr(params, locals, expr.args[1])) &&
            borrowChecker_.reportReferenceAssignmentEscape(
                params, locals, escapeSink, expr.args[1], isUnsafe)) {
          return false;
        }
      }
    }
    if (borrowChecker_.reportAssignmentValueEscape(params, locals, expr, borrowReadContext())) {
      return false;
    }
    if (borrowChecker_.failIfMoveOnlyCopy(
            expr, expr.args[1], params, locals, borrowReadContext())) {
      return false;
    }
    auto validateAssignedMapConstructorValue = [&]() -> bool {
      if (!targetIsName || expr.args[1].kind != Expr::Kind::Call ||
          expr.args[1].args.empty() || expr.args[1].args.size() % 2 != 0) {
        return true;
      }
      const std::string rhsPath = resolveCalleePath(expr.args[1]);
      std::string constructorPath = rhsPath;
      if (constructorPath.empty() ||
          !isResolvedKeyValueConstructorPath(constructorPath)) {
        return true;
      }
      {
        // Entry-pack constructor arguments are whole entries, not
        // alternating key/value scalars; skip the pairwise check.
        const StdlibSurfaceMetadata *entryMetadata =
            keyValueHelperSurfaceMetadataLocal();
        const auto isEntryConstructorArg = [&](const Expr &argExpr) {
          return entryMetadata != nullptr &&
                 argExpr.kind == Expr::Kind::Call && !argExpr.isMethodCall &&
                 !argExpr.name.empty() &&
                 resolveStdlibSurfaceMemberName(*entryMetadata, argExpr.name) ==
                     "entry";
        };
        if (std::all_of(expr.args[1].args.begin(), expr.args[1].args.end(),
                        isEntryConstructorArg)) {
          return true;
        }
      }
      const BindingInfo *targetBinding = findNamedBinding(target.name);
      if (targetBinding == nullptr) {
        return true;
      }
      std::string keyType;
      std::string valueType;
      if (!extractKeyValueCollectionTypes(*targetBinding, keyType, valueType)) {
        return true;
      }
      const std::array<std::string, 2> expectedTypes = {keyType, valueType};
      auto argumentMatchesExpectedType =
          [&](const Expr &arg, const std::string &expectedType,
              std::string &actualTypeOut) {
            actualTypeOut.clear();
            const std::string normalizedExpected =
                normalizeBindingTypeName(expectedType);
            if (normalizedExpected.empty()) {
              return true;
            }
            const std::string primitiveType =
                inferPrimitiveBindingTypeFromInitializer(arg);
            if (!primitiveType.empty()) {
              actualTypeOut = primitiveType;
              return normalizeBindingTypeName(primitiveType) ==
                     normalizedExpected;
            }
            const ReturnKind expectedKind =
                returnKindForTypeName(normalizedExpected);
            if (expectedKind != ReturnKind::Unknown) {
              const ReturnKind actualKind =
                  inferExprReturnKind(arg, params, locals);
              if (actualKind != ReturnKind::Unknown) {
                actualTypeOut = typeNameForReturnKind(actualKind);
                return actualKind == expectedKind;
              }
            }
            std::string inferredTypeText;
            if (inferQueryExprTypeText(arg, params, locals,
                                       inferredTypeText) &&
                !inferredTypeText.empty()) {
              actualTypeOut = inferredTypeText;
              return normalizeBindingTypeName(inferredTypeText) ==
                     normalizedExpected;
            }
            const std::string actualStructPath =
                inferStructReturnPath(arg, params, locals);
            if (!actualStructPath.empty()) {
              actualTypeOut = actualStructPath;
              const std::string expectedStructPath = resolveStructTypePath(
                  expectedType, expr.namespacePrefix, structNames_);
              if (!expectedStructPath.empty()) {
                return actualStructPath == expectedStructPath;
              }
              return normalizeBindingTypeName(actualStructPath) ==
                     normalizedExpected;
            }
            return true;
          };
      for (size_t argIndex = 0; argIndex < expr.args[1].args.size();
           ++argIndex) {
        const std::string &expectedType = expectedTypes[argIndex % 2];
        std::string actualType;
        if (argumentMatchesExpectedType(expr.args[1].args[argIndex],
                                        expectedType, actualType)) {
          continue;
        }
        std::string message = "argument type mismatch for " + constructorPath +
                              " parameter " +
                              (argIndex % 2 == 0 ? "key" : "value") +
                              ": expected " + expectedType;
        if (!actualType.empty()) {
          message += " got " + actualType;
        }
        return failMutationBorrowDiagnostic(std::move(message));
      }
      return true;
    };
    if (!validateAssignedMapConstructorValue()) {
      return false;
    }
    if (!validateExpr(params, locals, expr.args[1])) {
      return false;
    }
    if (!validateAssignmentValueType(params,
                                     locals,
                                     expr,
                                     explicitTargetTypeText,
                                     referenceFieldKind,
                                     assignSoaFieldViewReceiver,
                                     assignSoaFieldViewName)) {
      return false;
    }
    if (targetIsName) {
      currentValidationState_.borrowState.movedBindings.erase(target.name);
    }
    return true;
  }

  std::string mutateName;
  if (getBuiltinMutationName(expr, mutateName)) {
    handledOut = true;
    if (expr.args.size() != 1) {
      return failMutationBorrowDiagnostic(mutateName +
                                          " requires exactly one argument");
    }
    const Expr &target = expr.args.front();
    if (target.kind == Expr::Kind::Name) {
      if (!isMutableBinding(target.name)) {
        return failMutationBorrowDiagnostic(
            mutateName + " target must be a mutable binding: " + target.name);
      }
      if (hasActiveBorrowForBinding(target.name)) {
        return failBorrowedByLiveSink(target.name);
      }
    } else if (target.kind == Expr::Kind::Call) {
      std::string pointerName;
      if (!getBuiltinPointerName(target, pointerName) ||
          pointerName != "dereference" || target.args.size() != 1) {
        return failMutationBorrowDiagnostic(mutateName +
                                            " target must be a mutable binding");
      }
      const Expr &pointerExpr = target.args.front();
      std::string pointerBorrowRoot;
      std::string ignoreBorrowName;
      if (!resolveMutablePointerWriteTarget(pointerExpr, pointerBorrowRoot,
                                           ignoreBorrowName)) {
        if (pointerExpr.kind == Expr::Kind::Name &&
            !isMutableBinding(pointerExpr.name)) {
          return failMutationBorrowDiagnostic(
              mutateName + " target must be a mutable binding");
        }
        std::string locationRootName;
        if (resolveLocationRootBindingName(pointerExpr, locationRootName) &&
            !isMutableBinding(locationRootName)) {
          return failMutationBorrowDiagnostic(
              mutateName + " target must be a mutable binding: " +
              locationRootName);
        }
        return failMutationBorrowDiagnostic(
            mutateName + " target must be a mutable pointer binding");
      }
      if (!pointerBorrowRoot.empty() &&
          hasActiveBorrowForBinding(pointerBorrowRoot, ignoreBorrowName) &&
          borrowChecker_.hasActiveBorrowAfterCurrentPointerWrite(
              params, locals, expr, pointerBorrowRoot, ignoreBorrowName, borrowReadContext())) {
        const std::string borrowSink =
            !ignoreBorrowName.empty() ? ignoreBorrowName : pointerBorrowRoot;
        return failBorrowedBindingDiagnostic(pointerBorrowRoot, borrowSink);
      }
      if (!validateExpr(params, locals, pointerExpr)) {
        return false;
      }
    } else {
      return failMutationBorrowDiagnostic(mutateName +
                                          " target must be a mutable binding");
    }
    if (!isNumericExpr(params, locals, target)) {
      return failMutationBorrowDiagnostic(mutateName +
                                          " requires numeric operand");
    }
    return true;
  }

  return true;
}

} // namespace primec::semantics
