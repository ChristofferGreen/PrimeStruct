#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "primec/frontend/StringLiteral.h"
#include "monomorph/TemplateMonomorphBindingBlockInference.h"
#include "monomorph/TemplateMonomorphBindingCallInference.h"
#include "monomorph/rewrites/TemplateMonomorphCallableRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphIntegerLiteralConversion.h"
#include "monomorph/rewrites/TemplateMonomorphTextViewConversions.h"
#include "monomorph/rewrites/TemplateMonomorphPrintTextRewrite.h"
#include "monomorph/TemplateMonomorphDefinitionBindingSetup.h"
#include "monomorph/collections/TemplateMonomorphDefinitionExperimentalCollectionRewrites.h"
#include "monomorph/TemplateMonomorphDefinitionReturnOrchestration.h"
#include "monomorph/rewrites/TemplateMonomorphDefinitionRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExecutionRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionArgumentRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReceiverResolution.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTargetValueRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionValueRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExpressionRewrite.h"
#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphFinalOrchestration.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"
#include "monomorph/TemplateMonomorphMethodTargets.h"
#include "monomorph/TemplateMonomorphTemplateSpecialization.h"
#include "monomorph/TemplateMonomorphTypeResolution.h"
#include "helpers/SemanticsHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "monomorph/TemplateMonomorphCoreUtilities.h"
#include "monomorph/TemplateMonomorphSetupUtilities.h"
#include "monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTypeHelpers.h"
#include "monomorph/TemplateMonomorphSourceDefinitionSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorPaths.h"
#include "primec/support/CollectionSpellingClassifier.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include <sstream>
#include "primec/support/CollectionHelperNames.h"
#include "monomorph/rewrites/TemplateMonomorphExpressionReferenceRules.h"
#include "monomorph/rewrites/TemplateMonomorphExpressionRewriteContext.h"
#include "monomorph/TemplateMonomorphAutoResultBindings.h"

namespace primec {

// The first rules of rewriteExpr: names, transforms and expected types, then literal folding and task calls.
// Each returns Done when it has decided the expression.

PhaseStatus rewriteNameAndTransforms(ExprRewriteContext &rc) {
  Expr &expr = rc.expr;
  const SubstMap &mapping = rc.mapping;
  const std::unordered_set<std::string> &allowedParams = rc.allowedParams;
  const std::string &namespacePrefix = rc.namespacePrefix;
  Context &ctx = rc.ctx;
  std::string &error = rc.error;
  const LocalTypeMap &locals = rc.locals;
  const std::vector<semantics::ParameterInfo> &params = rc.params;
  auto &allowMathBare = rc.allowMathBare;
  if (expr.isName() || expr.isCall()) {
    expr.setNamespacePrefix(namespacePrefix);
    // A templated `File<Mode>(path)` names the builtin file handle, not a `File` of the instance's namespace (a
    // `/File` helper's instance sits in `/File`): it keeps the root spelling a non-template body has.
    if (expr.isCall() && !expr.isMethodCall && expr.name() == "File" &&
        !expr.templateArgs().empty() && !namespacePrefix.empty() &&
        ctx.sourceDefs.count(namespacePrefix + "/File") == 0) {
      expr.setNamespacePrefix("");
    }
  }
  rewriteCallableShapes(
      expr, mapping, allowedParams, namespacePrefix, ctx, locals, params, allowMathBare);
  rc.hadExplicitTemplateArgsOnEntry = !expr.templateArgs().empty();
  materializeAutoResultBindingType(expr, params, locals, namespacePrefix, allowMathBare, ctx);
  if (!expr.transforms().empty() &&
      !rewriteTransforms(
          expr.mutableTransforms(), mapping, allowedParams, namespacePrefix, ctx, error)) {
    return rc.done(false);
  }
  {
    const FunctionValueConversion functionValues;
    const TextViewConversion textViews;
    const CStringConversion cStrings;
    const CFunctionConversion cFunctions;
    const ShaderConversion shaders;
    const OwnedTextConversion ownedTexts;
    const IntegerLiteralConversion integerLiterals;
    const FloatLiteralConversion floatLiterals;
    const ExpectedTypeScope scope{
        mapping, allowedParams, namespacePrefix, ctx, locals, params, allowMathBare};
    if (!rewriteExpectedTypeSites(expr,
                                  {&functionValues,
                                   &textViews,
                                   &cStrings,
                                   &cFunctions,
                                   &shaders,
                                   &ownedTexts,
                                   &integerLiterals,
                                   &floatLiterals},
                                  scope,
                                  error) ||
        !rewriteOperandLiterals(expr, scope, error)) {
      return rc.done(false);
    }
    rewritePrintOfText(expr, scope);
  }
  if (expr.kind() == Expr::Kind::Call && expr.name() == "ct_if" && expr.args().size() == 3) {
    if (!rewriteCompileTimePredicateExpr(
            expr.mutableArgs()[0], mapping, allowedParams, namespacePrefix, ctx, error)) {
      return rc.done(false);
    }
    for (std::size_t branchIndex = 1; branchIndex < expr.args().size(); ++branchIndex) {
      LocalTypeMap branchLocals = locals;
      for (Expr &bodyArg : expr.mutableArgs()[branchIndex].mutableBodyArgumentsSpan()) {
        if (!rewriteExpr(bodyArg,
                         mapping,
                         allowedParams,
                         namespacePrefix,
                         ctx,
                         error,
                         branchLocals,
                         params,
                         allowMathBare)) {
          return rc.done(false);
        }
      }
    }
    return rc.done(true);
  }
  if (expr.kind() == Expr::Kind::Name) {
    auto isRuntimeParameter = [&]() {
      for (const semantics::ParameterInfo &param : params) {
        if (param.name == expr.name()) {
          return true;
        }
      }
      return false;
    };
    auto appendUniquePath = [](std::vector<std::string> &paths, const std::string &path) {
      if (!path.empty() && std::find(paths.begin(), paths.end(), path) == paths.end()) {
        paths.push_back(path);
      }
    };
    auto appendZeroArgCallablePathsForTarget = [&](const std::string &targetPath,
                                                   std::vector<std::string> &paths) {
      auto sourceIt = ctx.sourceDefs.find(targetPath);
      if (sourceIt != ctx.sourceDefs.end()) {
        if (sourceIt->second.parameters.empty() && sourceIt->second.templateArgs.empty() &&
            !isStructDefinition(sourceIt->second)) {
          appendUniquePath(paths, targetPath);
        }
        return;
      }
      auto overloadIt = ctx.helperOverloads.find(targetPath);
      if (overloadIt == ctx.helperOverloads.end()) {
        return;
      }
      for (const HelperOverloadEntry &entry : overloadIt->second) {
        if (entry.parameterCount != 0 || entry.isVariadic) {
          continue;
        }
        auto overloadDefIt = ctx.sourceDefs.find(entry.internalPath);
        if (overloadDefIt == ctx.sourceDefs.end() || !overloadDefIt->second.templateArgs.empty() ||
            isStructDefinition(overloadDefIt->second)) {
          continue;
        }
        appendUniquePath(paths, entry.internalPath);
      }
    };
    auto visibleZeroArgDefinitionPaths = [&]() -> std::vector<std::string> {
      std::vector<std::string> paths;
      if (expr.name().empty() || expr.name().find('/') != std::string::npos) {
        return paths;
      }
      const std::string resolvedPath =
          resolveNameToPath(expr.name(),
                            namespacePrefix,
                            scopedImportAliasesForNamespace(namespacePrefix, ctx),
                            ctx.sourceDefs);
      appendZeroArgCallablePathsForTarget(resolvedPath, paths);
      const auto &aliasTargets = scopedImportAliasTargetsForNamespace(namespacePrefix, ctx);
      auto aliasIt = aliasTargets.find(expr.name());
      if (aliasIt != aliasTargets.end()) {
        for (const std::string &targetPath : aliasIt->second) {
          appendZeroArgCallablePathsForTarget(targetPath, paths);
        }
      }
      std::sort(paths.begin(), paths.end());
      paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
      return paths;
    };
    auto appendPathList = [](std::string &message, const std::vector<std::string> &paths) {
      for (size_t index = 0; index < paths.size(); ++index) {
        if (index == 0) {
          message += paths[index];
        } else if (index + 1 == paths.size()) {
          message += " and " + paths[index];
        } else {
          message += ", " + paths[index];
        }
      }
    };
    std::vector<std::string> zeroArgPaths = visibleZeroArgDefinitionPaths();
    const bool hasLocalValue = isRuntimeParameter() || locals.count(expr.name()) > 0;
    if (hasLocalValue) {
      // Lexical scope: a local value or parameter shadows definitions of the same name.
      zeroArgPaths.clear();
    }
    if (zeroArgPaths.size() > 1) {
      error = "ambiguous bare name: " + expr.name() + " could refer to ";
      appendPathList(error, zeroArgPaths);
      return rc.done(false);
    }
    if (zeroArgPaths.size() == 1) {
      Expr callExpr;
      callExpr.setKind(Expr::Kind::Call);
      callExpr.setName(expr.name());
      callExpr.setSourceName(expr.sourceName().empty() ? expr.name() : expr.sourceName());
      callExpr.setNamespacePrefix(expr.namespacePrefix());
      callExpr.sourceLine = expr.sourceLine;
      callExpr.sourceColumn = expr.sourceColumn;
      callExpr.semanticNodeId = expr.semanticNodeId;
      expr = std::move(callExpr);
    }
  }
  if (expr.kind() != Expr::Kind::Call) {
    return rc.done(true);
  }
  if (expr.isLambda) {
    std::unordered_set<std::string> lambdaAllowed = allowedParams;
    for (const auto &param : expr.templateArgs()) {
      lambdaAllowed.insert(param);
    }
    SubstMap lambdaMapping = mapping;
    for (const auto &param : expr.templateArgs()) {
      lambdaMapping.erase(param);
    }
    LocalTypeMap lambdaLocals = locals;
    lambdaLocals.reserve(lambdaLocals.size() + expr.args().size() + expr.bodyArguments().size());
    for (auto &param : expr.mutableArgsSpan()) {
      if (!rewriteExpr(param,
                       lambdaMapping,
                       lambdaAllowed,
                       namespacePrefix,
                       ctx,
                       error,
                       lambdaLocals,
                       params,
                       allowMathBare)) {
        return rc.done(false);
      }
      semantics::BindingInfo info;
      if (extractExplicitBindingType(param, info)) {
        if (info.typeName == "auto" && param.args().size() == 1 &&
            inferBindingTypeForMonomorph(param.args().front(), {}, {}, allowMathBare, ctx, info)) {
          lambdaLocals[param.name()] = info;
        } else {
          lambdaLocals[param.name()] = info;
        }
      } else if (param.isBinding && param.args().size() == 1) {
        if (inferBindingTypeForMonomorph(param.args().front(), {}, {}, allowMathBare, ctx, info)) {
          lambdaLocals[param.name()] = info;
        }
      }
    }
    for (size_t bodyIndex = 0; bodyIndex < expr.bodyArguments().size(); ++bodyIndex) {
      bool expandedDestructuring = false;
      if (!expandDestructuringStatementAt(expr.mutableBodyArguments(),
                                          bodyIndex,
                                          params,
                                          lambdaLocals,
                                          namespacePrefix,
                                          ctx,
                                          error,
                                          expandedDestructuring)) {
        return rc.done(false);
      }
      if (expandedDestructuring) {
        --bodyIndex;
        continue;
      }
      auto &bodyArg = expr.mutableBodyArguments()[bodyIndex];
      if (!rewriteExpr(bodyArg,
                       lambdaMapping,
                       lambdaAllowed,
                       namespacePrefix,
                       ctx,
                       error,
                       lambdaLocals,
                       params,
                       allowMathBare)) {
        return rc.done(false);
      }
      semantics::BindingInfo info;
      if (extractExplicitBindingType(bodyArg, info)) {
        if (info.typeName == "auto" && bodyArg.args().size() == 1 &&
            inferBindingTypeForMonomorph(
                bodyArg.args().front(), params, lambdaLocals, allowMathBare, ctx, info)) {
          lambdaLocals[bodyArg.name()] = info;
        } else {
          lambdaLocals[bodyArg.name()] = info;
        }
      } else if (bodyArg.isBinding && bodyArg.args().size() == 1) {
        if (inferBindingTypeForMonomorph(
                bodyArg.args().front(), params, lambdaLocals, allowMathBare, ctx, info)) {
          lambdaLocals[bodyArg.name()] = info;
        }
      }
    }
    return rc.done(true);
  }
  if (expr.templateArgs().empty()) {
    std::string explicitBase;
    std::string explicitArgText;
    if (semantics::splitTemplateTypeName(expr.name(), explicitBase, explicitArgText)) {
      std::vector<std::string> explicitArgs;
      if (!semantics::splitTopLevelTemplateArgs(explicitArgText, explicitArgs)) {
        error = "invalid template arguments for " + expr.name();
        return rc.done(false);
      }
      expr.setName(explicitBase);
      expr.mutableTemplateArgs() = std::move(explicitArgs);
    }
  }
  {
    auto isStdlibTuplePathEarly = [](const std::string &path) {
      return path == "/std/tuple/tuple" || path.rfind("/std/tuple/tuple__t", 0) == 0;
    };
    auto resolveTupleBasePathEarly = [&](const std::string &base) -> std::string {
      std::string normalizedBase = semantics::normalizeBindingTypeName(base);
      if (normalizedBase.empty()) {
        return {};
      }
      if (isStdlibTuplePathEarly(normalizedBase)) {
        return normalizedBase;
      }
      if (!normalizedBase.empty() && normalizedBase.front() == '/') {
        return {};
      }
      return resolveNameToPath(normalizedBase,
                               namespacePrefix,
                               scopedImportAliasesForNamespace(namespacePrefix, ctx),
                               ctx.sourceDefs);
    };
    auto extractTupleReceiverTemplateArgsEarly =
        [&](std::string typeText,
            bool &borrowedOut,
            std::vector<std::string> &tupleArgsOut) -> bool {
      borrowedOut = false;
      tupleArgsOut.clear();
      typeText = semantics::normalizeBindingTypeName(std::move(typeText));
      while (true) {
        std::string wrapperBase;
        std::string wrapperArgText;
        if (!semantics::splitTemplateTypeName(typeText, wrapperBase, wrapperArgText)) {
          break;
        }
        wrapperBase = semantics::normalizeBindingTypeName(wrapperBase);
        if (wrapperBase != "Reference" && wrapperBase != "Pointer") {
          break;
        }
        if (wrapperBase == "Pointer") {
          return false;
        }
        std::vector<std::string> wrapperArgs;
        if (!semantics::splitTopLevelTemplateArgs(wrapperArgText, wrapperArgs) ||
            wrapperArgs.size() != 1) {
          return false;
        }
        borrowedOut = true;
        typeText = semantics::normalizeBindingTypeName(wrapperArgs.front());
      }

      std::string tupleBase;
      std::string tupleArgText;
      if (semantics::splitTemplateTypeName(typeText, tupleBase, tupleArgText)) {
        if (!isStdlibTuplePathEarly(resolveTupleBasePathEarly(tupleBase))) {
          return false;
        }
        if (tupleArgText.empty()) {
          return true;
        }
        return semantics::splitTopLevelTemplateArgs(tupleArgText, tupleArgsOut);
      }

      const std::string tuplePath = resolveTupleBasePathEarly(typeText);
      if (!isStdlibTuplePathEarly(tuplePath)) {
        return false;
      }
      auto defIt = ctx.sourceDefs.find(tuplePath);
      if (defIt == ctx.sourceDefs.end()) {
        return false;
      }
      for (const TemplatePackBinding &packBinding : defIt->second.templatePackBindings) {
        if (packBinding.parameterName == "Ts") {
          tupleArgsOut = packBinding.arguments;
          return true;
        }
      }
      return false;
    };
    auto rewriteTupleIndexCandidate =
        [&](Expr &candidate, const auto &self, bool &handledOut) -> bool {
      handledOut = false;
      std::string builtinAccessName;
      if (candidate.kind() != Expr::Kind::Call) {
        return true;
      }
      if (semantics::getBuiltinArrayAccessName(candidate, builtinAccessName) &&
          candidate.args().size() == 2 && !hasNamedCallArguments(candidate) &&
          !candidate.hasBodyArguments && candidate.bodyArguments().empty() &&
          candidate.templateArgs().empty()) {
        semantics::BindingInfo receiverInfo;
        if (inferBindingTypeForMonomorph(
                candidate.args().front(), params, locals, allowMathBare, ctx, receiverInfo)) {
          bool borrowedReceiver = false;
          std::vector<std::string> tupleArgs;
          if (extractTupleReceiverTemplateArgsEarly(
                  bindingTypeToString(receiverInfo), borrowedReceiver, tupleArgs)) {
            const Expr &indexExpr = candidate.args()[1];
            if (indexExpr.kind() != Expr::Kind::Literal || indexExpr.isUnsigned ||
                (indexExpr.intWidth != 32 && indexExpr.intWidth != 64)) {
              error = "tuple index must be a compile-time integer";
              return false;
            }

            std::vector<std::string> templateArgs;
            templateArgs.reserve(tupleArgs.size() + 1);
            templateArgs.push_back(std::to_string(indexExpr.literalValue()));
            templateArgs.insert(templateArgs.end(), tupleArgs.begin(), tupleArgs.end());

            std::vector<TemplateArgument> templateArgDetails;
            templateArgDetails.reserve(templateArgs.size());
            templateArgDetails.push_back(
                TemplateArgument::integer(templateArgs.front(), indexExpr.literalValue()));
            for (size_t i = 1; i < templateArgs.size(); ++i) {
              templateArgDetails.push_back(TemplateArgument::type(templateArgs[i]));
            }

            Expr receiver = candidate.args().front();
            candidate.setName(borrowedReceiver ? "/std/tuple/get_ref" : "/std/tuple/get");
            candidate.setSourceName(candidate.name());
            candidate.sourceIsMethodCall = false;
            candidate.mutableNamespacePrefix().clear();
            candidate.mutableArgs().clear();
            candidate.mutableArgs().push_back(std::move(receiver));
            candidate.mutableArgNames().assign(1, std::nullopt);
            candidate.mutableTemplateArgs() = std::move(templateArgs);
            candidate.mutableTemplateArgDetails() = std::move(templateArgDetails);
            candidate.isMethodCall = false;
            candidate.isFieldAccess = false;
            handledOut = true;
            return rewriteExpr(candidate,
                               mapping,
                               allowedParams,
                               namespacePrefix,
                               ctx,
                               error,
                               locals,
                               params,
                               allowMathBare);
          }
        }
      }
      for (Expr &arg : candidate.mutableArgsSpan()) {
        bool childHandled = false;
        if (!self(arg, self, childHandled)) {
          return false;
        }
      }
      for (Expr &arg : candidate.mutableBodyArgumentsSpan()) {
        bool childHandled = false;
        if (!self(arg, self, childHandled)) {
          return false;
        }
      }
      return true;
    };
    bool handledTupleIndexAccess = false;
    if (!rewriteTupleIndexCandidate(expr, rewriteTupleIndexCandidate, handledTupleIndexAccess)) {
      return rc.done(false);
    }
    if (handledTupleIndexAccess) {
      return rc.done(true);
    }
  }
  return PhaseStatus::Continue;
}

// `Result<i32, i32>{[error] 7i32}` names a generic sum with overloads by arity as a brace constructor head. A typed
// binding or a return type instantiates the specialization through the type text; a head written where no type text
// names it (a `return` argument, a `pick` subject) has to ask for it itself, or the validator finds no definition.
PhaseStatus instantiateGenericSumConstructorHead(ExprRewriteContext &rc) {
  Expr &expr = rc.expr;
  Context &ctx = rc.ctx;
  if (expr.kind() != Expr::Kind::Call || expr.isMethodCall || expr.isBinding ||
      !expr.isBraceConstructor || expr.templateArgs().empty() || expr.name().empty()) {
    return PhaseStatus::Continue;
  }
  const std::string headPath =
      resolveNameToPath(expr.name(),
                        rc.namespacePrefix,
                        scopedImportAliasesForNamespace(rc.namespacePrefix, ctx),
                        ctx.sourceDefs);
  if (ctx.genericTypeOverloads.count(headPath) == 0) {
    return PhaseStatus::Continue;
  }
  const ResolvedType specialized =
      resolveTypeString(expr.name() + "<" + semantics::joinTemplateArgs(expr.templateArgs()) + ">",
                        rc.mapping,
                        rc.allowedParams,
                        rc.namespacePrefix,
                        ctx,
                        rc.error);
  if (!rc.error.empty()) {
    return rc.done(false);
  }
  if (specialized.concrete && !specialized.text.empty() && specialized.text.front() == '/') {
    if (expr.sourceName().empty()) {
      expr.setSourceName(expr.name());
    }
    expr.setName(specialized.text);
    expr.mutableNamespacePrefix().clear();
    expr.mutableTemplateArgs().clear();
    expr.mutableTemplateArgDetails().clear();
  }
  return PhaseStatus::Continue;
}

// `T{}` in a generic body constructs the default of whatever `T` is instantiated with: the head is the type parameter,
// and the specialization names the type it stands for (`Visits{}`, `Box<i32>{}`). Only an empty brace constructor is
// rewritten; `T{value}` and `T(...)` keep their meaning, and a head that is not a parameter of this definition is left
// to the validator.
PhaseStatus instantiateTypeParameterDefaultConstruction(ExprRewriteContext &rc) {
  Expr &expr = rc.expr;
  // The parser spells an empty brace list as one empty `block` argument.
  const bool emptyBraces =
      expr.args().empty() ||
      (expr.args().size() == 1 && expr.args().front().kind() == Expr::Kind::Call &&
       expr.args().front().name() == "block" && expr.args().front().hasBodyArguments &&
       expr.args().front().bodyArguments().empty() && expr.args().front().args().empty());
  if (expr.kind() != Expr::Kind::Call || expr.isMethodCall || expr.isBinding ||
      !expr.isBraceConstructor || !emptyBraces || !expr.templateArgs().empty() ||
      expr.name().empty() || rc.mapping.find(expr.name()) == rc.mapping.end()) {
    return PhaseStatus::Continue;
  }
  const ResolvedType resolved = resolveTypeString(
      expr.name(), rc.mapping, rc.allowedParams, rc.namespacePrefix, rc.ctx, rc.error);
  if (!rc.error.empty()) {
    return rc.done(false);
  }
  if (!resolved.concrete || resolved.text.empty() || resolved.text == expr.name()) {
    return PhaseStatus::Continue;
  }
  if (semantics::isPrimitiveBindingTypeName(resolved.text) || resolved.text == "string") {
    rc.error = "default construction " + expr.name() + "{} requires a struct type, but " +
               expr.name() + " is " + resolved.text + ": write the value of " + resolved.text +
               " instead";
    return rc.done(false);
  }
  std::string base;
  std::string argText;
  std::vector<std::string> args;
  if (semantics::splitTemplateTypeName(resolved.text, base, argText)) {
    if (!semantics::splitTopLevelTemplateArgs(argText, args)) {
      rc.error = "invalid template arguments for " + resolved.text;
      return rc.done(false);
    }
  } else {
    base = resolved.text;
  }
  if (expr.sourceName().empty()) {
    expr.setSourceName(expr.name());
  }
  expr.setName(base);
  expr.mutableTemplateArgs() = std::move(args);
  expr.mutableTemplateArgDetails().clear();
  expr.mutableArgs().clear();
  expr.mutableArgNames().clear();
  if (!expr.name().empty() && expr.name().front() == '/') {
    expr.mutableNamespacePrefix().clear();
  }
  return PhaseStatus::Continue;
}

PhaseStatus rewriteLiteralAndTaskCalls(ExprRewriteContext &rc) {
  Expr &expr = rc.expr;
  const SubstMap &mapping = rc.mapping;
  const std::unordered_set<std::string> &allowedParams = rc.allowedParams;
  const std::string &namespacePrefix = rc.namespacePrefix;
  Context &ctx = rc.ctx;
  std::string &error = rc.error;
  const LocalTypeMap &locals = rc.locals;
  const std::vector<semantics::ParameterInfo> &params = rc.params;
  auto &allowMathBare = rc.allowMathBare;
  auto expandCurrentTypePackSpreadArguments =
      [&](std::vector<Expr> &arguments, std::vector<std::optional<std::string>> &argumentNames) {
        if (ctx.currentRewriteDefinition == nullptr ||
            ctx.currentRewriteDefinition->templatePackBindings.empty() || arguments.empty()) {
          return;
        }
        const TemplatePackBinding &packBinding =
            ctx.currentRewriteDefinition->templatePackBindings.front();
        std::vector<Expr> expanded;
        std::vector<std::optional<std::string>> expandedNames;
        expanded.reserve(arguments.size());
        if (!argumentNames.empty()) {
          expandedNames.reserve(argumentNames.size() + packBinding.arguments.size());
        }
        auto spreadSourceName = [](const Expr &arg) -> std::string {
          if (arg.kind() == Expr::Kind::Name) {
            return arg.name();
          }
          if (arg.kind() == Expr::Kind::Call && !arg.isBinding && !arg.isMethodCall &&
              !arg.isFieldAccess && arg.args().empty() && arg.argNames().empty() &&
              arg.bodyArguments().empty() && !arg.hasBodyArguments && arg.templateArgs().empty()) {
            return arg.name();
          }
          return {};
        };
        bool changed = false;
        for (size_t argIndex = 0; argIndex < arguments.size(); ++argIndex) {
          Expr &arg = arguments[argIndex];
          const bool hasArgName = !argumentNames.empty() && argIndex < argumentNames.size();
          const std::string spreadName = arg.isSpread ? spreadSourceName(arg) : std::string{};
          if (!arg.isSpread || spreadName.empty()) {
            expanded.push_back(std::move(arg));
            if (!argumentNames.empty()) {
              expandedNames.push_back(hasArgName ? argumentNames[argIndex] : std::nullopt);
            }
            continue;
          }

          bool allGeneratedBindingsVisible = true;
          for (size_t packIndex = 0; packIndex < packBinding.arguments.size(); ++packIndex) {
            if (findBinding(params, locals, generatedPackFieldName(spreadName, packIndex)) ==
                nullptr) {
              allGeneratedBindingsVisible = false;
              break;
            }
          }
          if (!allGeneratedBindingsVisible) {
            expanded.push_back(std::move(arg));
            if (!argumentNames.empty()) {
              expandedNames.push_back(hasArgName ? argumentNames[argIndex] : std::nullopt);
            }
            continue;
          }

          changed = true;
          for (size_t packIndex = 0; packIndex < packBinding.arguments.size(); ++packIndex) {
            Expr expandedArg;
            expandedArg.setKind(Expr::Kind::Name);
            expandedArg.setName(generatedPackFieldName(spreadName, packIndex));
            expandedArg.setSourceName(expandedArg.name());
            expandedArg.setNamespacePrefix(namespacePrefix);
            expandedArg.sourceLine = arg.sourceLine;
            expandedArg.sourceColumn = arg.sourceColumn;
            expanded.push_back(std::move(expandedArg));
            if (!argumentNames.empty()) {
              expandedNames.push_back(std::nullopt);
            }
          }
        }
        (void)changed;
        arguments = std::move(expanded);
        if (!argumentNames.empty()) {
          argumentNames = std::move(expandedNames);
        }
      };
  if (!expr.args().empty()) {
    expandCurrentTypePackSpreadArguments(expr.mutableArgs(), expr.mutableArgNames());
  }
  if (!expr.bodyArguments().empty()) {
    std::vector<std::optional<std::string>> bodyArgumentNames;
    expandCurrentTypePackSpreadArguments(expr.mutableBodyArguments(), bodyArgumentNames);
  }
  (void)rewriteKeyValueWrapperHelperCallToMethod(
      expr, namespacePrefix, ctx, locals, params, allowMathBare);
  if (!foldLiteralTextCall(expr, error)) {
    return rc.done(false);
  }
  if (expr.kind() != Expr::Kind::Call) {
    return rc.done(true);
  }
  (void)rewriteVectorViewMethod(expr, ctx, locals, params, allowMathBare);
  (void)rewriteStructIndexAssign(expr, namespacePrefix, ctx, locals, params, allowMathBare);
  (void)rewriteStructOperatorCallToMethod(
      expr, namespacePrefix, ctx, locals, params, allowMathBare);
  if (!expr.isMethodCall && !expr.isBinding && !expr.isFieldAccess &&
      expr.kind() == Expr::Kind::Call && expr.transforms().empty() &&
      semantics::isSimpleCallName(expr, "wait") && expr.args().size() > 1 &&
      !expr.hasBodyArguments && expr.bodyArguments().empty() && expr.templateArgs().empty()) {
    if (hasNamedCallArguments(expr)) {
      error = "wait does not accept named task handles";
      return rc.done(false);
    }
    std::vector<std::string> tupleArgs;
    tupleArgs.reserve(expr.args().size());
    size_t voidTaskCount = 0;
    for (Expr &arg : expr.mutableArgsSpan()) {
      if (!rewriteExpr(arg,
                       mapping,
                       allowedParams,
                       namespacePrefix,
                       ctx,
                       error,
                       locals,
                       params,
                       allowMathBare)) {
        return rc.done(false);
      }
      if (arg.kind() != Expr::Kind::Name) {
        error = "wait requires a task handle binding";
        return rc.done(false);
      }
      semantics::BindingInfo taskBinding;
      if (!inferBindingTypeForMonomorph(arg, params, locals, allowMathBare, ctx, taskBinding)) {
        error = "wait requires a task handle binding";
        return rc.done(false);
      }
      std::string taskBase = semantics::normalizeBindingTypeName(taskBinding.typeName);
      std::string taskResultType = taskBinding.typeTemplateArg;
      if (taskResultType.empty()) {
        std::string splitBase;
        std::string splitArg;
        if (semantics::splitTemplateTypeName(taskBase, splitBase, splitArg)) {
          taskBase = semantics::normalizeBindingTypeName(splitBase);
          taskResultType = splitArg;
        }
      }
      if (taskBase != "Task" || taskResultType.empty()) {
        error = "wait requires a task handle binding";
        return rc.done(false);
      }
      ResolvedType resolvedArg =
          resolveTypeString(taskResultType, mapping, allowedParams, namespacePrefix, ctx, error);
      if (!error.empty()) {
        return rc.done(false);
      }
      if (!resolvedArg.concrete) {
        error = "multi-wait task result types must be concrete";
        return rc.done(false);
      }
      if (semantics::normalizeBindingTypeName(resolvedArg.text) == "void") {
        ++voidTaskCount;
      }
      tupleArgs.push_back(std::move(resolvedArg.text));
    }
    if (voidTaskCount == expr.args().size()) {
      // Tasks without results: the wait stays a call that waits each handle in order and has no value
      // (docs/architecture/MultithreadingPrototype.md, Multi-Wait).
      return rc.done(true);
    }
    if (voidTaskCount > 0) {
      // A tuple has no void element, and dropping the void tasks would shift the positions of the others.
      error = "wait of several tasks cannot mix Task<void> with tasks that have a result: wait "
              "them separately";
      ctx.errorSourceLine = expr.sourceLine;
      ctx.errorSourceColumn = expr.sourceColumn;
      return rc.done(false);
    }
    if (ctx.sourceDefs.find("/std/tuple/tuple") == ctx.sourceDefs.end()) {
      // The result of a multi-wait is a stdlib tuple, which only a program that imports it has.
      error = "wait of several tasks returns a tuple: import /std/tuple/*";
      ctx.errorSourceLine = expr.sourceLine;
      ctx.errorSourceColumn = expr.sourceColumn;
      return rc.done(false);
    }
    std::string tuplePath;
    if (!instantiateTemplate("/std/tuple/tuple", tupleArgs, nullptr, ctx, error, tuplePath)) {
      return rc.done(false);
    }
    const std::string sourceName = expr.sourceName().empty() ? expr.name() : expr.sourceName();
    expr.setName(std::move(tuplePath));
    expr.setSourceName(sourceName);
    expr.sourceIsMethodCall = false;
    expr.mutableNamespacePrefix().clear();
    expr.mutableTemplateArgs().clear();
    expr.mutableTemplateArgDetails().clear();
    expr.isMethodCall = false;
    expr.isFieldAccess = false;
    expr.isBraceConstructor = true;
    return rc.done(true);
  }
  if (!expr.isMethodCall && !expr.isBinding && expr.kind() == Expr::Kind::Call &&
      !expr.hasBodyArguments && expr.bodyArguments().empty() &&
      resolveCalleePath(expr, namespacePrefix, ctx) == "/std/tuple/make_tuple") {
    if (hasNamedCallArguments(expr)) {
      error = "named arguments cannot bind heterogeneous value-pack parameter: values";
      return rc.done(false);
    }
    for (Expr &arg : expr.mutableArgsSpan()) {
      if (arg.isSpread) {
        error = "heterogeneous value-pack inference does not support spread forwarding on "
                "/std/tuple/make_tuple";
        return rc.done(false);
      }
      if (!rewriteExpr(arg,
                       mapping,
                       allowedParams,
                       namespacePrefix,
                       ctx,
                       error,
                       locals,
                       params,
                       allowMathBare)) {
        return rc.done(false);
      }
    }
    std::vector<std::string> tupleArgs = expr.templateArgs();
    if (tupleArgs.empty()) {
      tupleArgs.reserve(expr.args().size());
      for (const Expr &arg : expr.args()) {
        semantics::BindingInfo argInfo;
        if (!inferBindingTypeForMonomorph(arg, params, locals, allowMathBare, ctx, argInfo)) {
          error = "unable to infer implicit template arguments for /std/tuple/make_tuple";
          return rc.done(false);
        }
        const std::string argType = bindingTypeToString(argInfo);
        if (argType.empty()) {
          error = "unable to infer implicit template arguments for /std/tuple/make_tuple";
          return rc.done(false);
        }
        ResolvedType resolvedArg =
            resolveTypeString(argType, mapping, allowedParams, namespacePrefix, ctx, error);
        if (!error.empty()) {
          return rc.done(false);
        }
        if (!resolvedArg.concrete) {
          error = "implicit template arguments must be concrete on /std/tuple/make_tuple";
          return rc.done(false);
        }
        tupleArgs.push_back(resolvedArg.text);
      }
    } else {
      bool tupleArgsConcrete = true;
      if (!resolveTemplateArgumentList(
              tupleArgs, mapping, allowedParams, namespacePrefix, ctx, error, tupleArgsConcrete)) {
        return rc.done(false);
      }
      if (!tupleArgsConcrete) {
        error = "implicit template arguments must be concrete on /std/tuple/make_tuple";
        return rc.done(false);
      }
    }
    std::string tuplePath;
    if (!instantiateTemplate("/std/tuple/tuple", tupleArgs, nullptr, ctx, error, tuplePath)) {
      return rc.done(false);
    }
    expr.setName(std::move(tuplePath));
    expr.setSourceName(expr.name());
    expr.mutableNamespacePrefix().clear();
    expr.mutableTemplateArgs().clear();
    expr.mutableTemplateArgDetails().clear();
    expr.isBraceConstructor = true;
    return rc.done(true);
  }
  if (semantics::isPickCall(expr)) {
    for (auto &arg : expr.mutableArgsSpan()) {
      if (!rewriteExpr(arg,
                       mapping,
                       allowedParams,
                       namespacePrefix,
                       ctx,
                       error,
                       locals,
                       params,
                       allowMathBare)) {
        return rc.done(false);
      }
    }

    Definition *sumDef =
        expr.args().empty() ? nullptr : resolvePickSumDefinition(rc, expr.args().front());
    for (auto &arm : expr.mutableBodyArgumentsSpan()) {
      arm.setNamespacePrefix(namespacePrefix);
      if (!arm.transforms().empty() &&
          !rewriteTransforms(
              arm.mutableTransforms(), mapping, allowedParams, namespacePrefix, ctx, error)) {
        return rc.done(false);
      }
      for (auto &armArg : arm.mutableArgsSpan()) {
        armArg.setNamespacePrefix(namespacePrefix);
        if (!armArg.transforms().empty() &&
            !rewriteTransforms(
                armArg.mutableTransforms(), mapping, allowedParams, namespacePrefix, ctx, error)) {
          return rc.done(false);
        }
      }
      LocalTypeMap armLocals = locals;
      if (sumDef != nullptr) {
        for (const auto &variant : sumDef->sumVariants) {
          if (variant.name == arm.name()) {
            appendPickPayloadLocal(rc, variant, arm, armLocals);
            break;
          }
        }
      }
      for (auto &bodyExpr : arm.mutableBodyArgumentsSpan()) {
        if (!rewriteExpr(bodyExpr,
                         mapping,
                         allowedParams,
                         namespacePrefix,
                         ctx,
                         error,
                         armLocals,
                         params,
                         allowMathBare)) {
          return rc.done(false);
        }
        recordBodyBindingLocal(rc, bodyExpr, armLocals);
      }
    }
    return rc.done(true);
  }
  return PhaseStatus::Continue;
}

} // namespace primec
