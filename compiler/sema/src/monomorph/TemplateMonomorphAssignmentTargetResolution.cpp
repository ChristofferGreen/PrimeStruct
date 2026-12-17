#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "monomorph/TemplateMonomorphBindingBlockInference.h"
#include "monomorph/TemplateMonomorphBindingCallInference.h"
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


namespace primec {

bool inferCallTargetBinding(const Expr &bindingExpr,
                            bool allowMathBare,
                            Context &ctx,
                            semantics::BindingInfo &bindingOut) {
  const bool hasExplicitBinding = extractExplicitBindingType(bindingExpr, bindingOut);
  if (hasExplicitBinding && bindingOut.typeName != "auto") {
    return true;
  }
  if (bindingExpr.args().size() != 1) {
    return hasExplicitBinding;
  }
  semantics::BindingInfo inferredBinding;
  if (!inferBindingTypeForMonomorph(
          bindingExpr.args().front(), {}, {}, allowMathBare, ctx, inferredBinding)) {
    Expr rewrittenInitializer = bindingExpr.args().front();
    std::string rewriteError;
    LocalTypeMap emptyLocals;
    std::vector<semantics::ParameterInfo> emptyParams;
    if (!rewriteExpr(rewrittenInitializer,
                     SubstMap{},
                     {},
                     bindingExpr.namespacePrefix(),
                     ctx,
                     rewriteError,
                     emptyLocals,
                     emptyParams,
                     allowMathBare) ||
        !inferBindingTypeForMonomorph(
            rewrittenInitializer, {}, {}, allowMathBare, ctx, inferredBinding)) {
      return hasExplicitBinding;
    }
  }
  bindingOut = inferredBinding;
  return true;
}

bool resolveIndexedElementBinding(const Expr &target,
                                  const std::vector<semantics::ParameterInfo> &params,
                                  const LocalTypeMap &locals,
                                  bool allowMathBare,
                                  const std::string &namespacePrefix,
                                  Context &ctx,
                                  semantics::BindingInfo &bindingOut) {
  std::string accessName;
  if (target.kind() != Expr::Kind::Call || target.isMethodCall || target.isFieldAccess ||
      target.args().size() != 2 || !semantics::getBuiltinArrayAccessName(target, accessName)) {
    return false;
  }
  semantics::BindingInfo containerInfo;
  if (!resolveAssignmentTargetBinding(target.args().front(),
                                      params,
                                      locals,
                                      allowMathBare,
                                      namespacePrefix,
                                      ctx,
                                      containerInfo)) {
    return false;
  }
  std::string container = semantics::normalizeBindingTypeName(containerInfo.typeName);
  std::string elementType = containerInfo.typeTemplateArg;
  if (container == "Reference" || container == "Pointer") {
    std::string base;
    std::string argText;
    if (!semantics::splitTemplateTypeName(elementType, base, argText) || base.empty()) {
      return false;
    }
    container = semantics::normalizeBindingTypeName(base);
    elementType = argText;
  }
  if (container == "map") {
    std::vector<std::string> args;
    if (!semantics::splitTopLevelTemplateArgs(elementType, args) || args.size() != 2) {
      return false;
    }
    elementType = args.back();
  } else if (container != "array" && container != "vector" && container != "args") {
    return false;
  }
  if (elementType.empty()) {
    return false;
  }
  std::string base;
  std::string argText;
  if (semantics::splitTemplateTypeName(elementType, base, argText) && !base.empty()) {
    bindingOut.typeName = base;
    bindingOut.typeTemplateArg = argText;
  } else {
    bindingOut.typeName = elementType;
    bindingOut.typeTemplateArg.clear();
  }
  return true;
}

bool resolveFieldBindingTarget(const Expr &target,
                               const std::vector<semantics::ParameterInfo> &params,
                               const LocalTypeMap &locals,
                               bool allowMathBare,
                               const std::string &namespacePrefix,
                               Context &ctx,
                               semantics::BindingInfo &bindingOut) {
  if (!(target.kind() == Expr::Kind::Call && target.isFieldAccess && target.args().size() == 1)) {
    return false;
  }
  const Expr &receiver = target.args().front();
  std::string receiverTypeText;
  semantics::BindingInfo receiverInfo;
  if (resolveAssignmentTargetBinding(receiver, params, locals, allowMathBare, namespacePrefix, ctx, receiverInfo)) {
    receiverTypeText = bindingTypeToString(receiverInfo);
  } else if (inferBindingTypeForMonomorph(
                 receiver, params, locals, allowMathBare, ctx, receiverInfo) ||
             resolveIndexedElementBinding(
                 receiver, params, locals, allowMathBare, namespacePrefix, ctx, receiverInfo)) {
    receiverTypeText = bindingTypeToString(receiverInfo);
  }
  if (receiverTypeText.empty()) {
    receiverTypeText =
        inferExprTypeTextForTemplatedVectorFallback(receiver, locals, namespacePrefix, ctx, allowMathBare);
  }
  if (receiverTypeText.empty()) {
    return false;
  }
  receiverTypeText = semantics::normalizeBindingTypeName(receiverTypeText);
  while (true) {
    std::string base;
    std::string argText;
    if (!semantics::splitTemplateTypeName(receiverTypeText, base, argText) || base.empty()) {
      break;
    }
    base = semantics::normalizeBindingTypeName(base);
    if (base != "Reference" && base != "Pointer") {
      receiverTypeText = base;
      break;
    }
    std::vector<std::string> args;
    if (!semantics::splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
      return false;
    }
    receiverTypeText = semantics::normalizeBindingTypeName(args.front());
  }
  std::string receiverStructPath = receiverTypeText;
  std::string receiverBase;
  std::string receiverArgText;
  if (semantics::splitTemplateTypeName(receiverStructPath, receiverBase, receiverArgText) && !receiverBase.empty()) {
    receiverStructPath = semantics::normalizeBindingTypeName(receiverBase);
  }
  if (!receiverStructPath.empty() && receiverStructPath.front() != '/') {
    const std::string bareName = receiverStructPath;
    receiverStructPath = semantics::resolveTypePath(bareName, receiver.namespacePrefix());
    // A struct the program imports (`[ClientResponse] response` with `import /std/http/client/*`) is named by its
    // import alias, not under the receiver's namespace.
    if (ctx.sourceDefs.count(receiverStructPath) == 0) {
      if (const std::string imported = resolveStructLikeTypePathForTemplatedVectorFallback(
              bareName, receiver.namespacePrefix(), ctx);
          !imported.empty()) {
        receiverStructPath = imported;
      }
    }
  }
  auto structIt = ctx.sourceDefs.find(receiverStructPath);
  if (structIt == ctx.sourceDefs.end() || !isStructDefinition(structIt->second)) {
    return false;
  }
  for (const auto &fieldStmt : structIt->second.statements) {
    if (!fieldStmt.isBinding || fieldStmt.name() != target.name()) {
      continue;
    }
    if (!inferCallTargetBinding(fieldStmt, allowMathBare, ctx, bindingOut)) {
      return false;
    }
    // A struct type the field names relative to the declaring struct's namespace (`[Inner] inner` in `ns`) is
    // `/ns/Inner` to whoever reads the field, wherever that is.
    if (!bindingOut.typeName.empty() && bindingOut.typeName.front() != '/') {
      const std::string declared =
          semantics::resolveTypePath(bindingOut.typeName, structIt->second.namespacePrefix);
      if (ctx.sourceDefs.count(declared) != 0 && isStructDefinition(ctx.sourceDefs.at(declared))) {
        bindingOut.typeName = declared;
      }
    }
    // A field of a struct that is not rewritten yet still names its generic type as written (`Mutex<Tally>`); a
    // method call on it must find the instance a parameter of that type would, not the generic definition.
    if (!bindingOut.typeTemplateArg.empty() && structIt->second.templateArgs.empty()) {
      std::string resolveError;
      const ResolvedType resolved = resolveTypeString(bindingTypeToString(bindingOut),
                                                      {},
                                                      {},
                                                      structIt->second.namespacePrefix,
                                                      ctx,
                                                      resolveError);
      if (resolveError.empty() && resolved.concrete &&
          isGeneratedTemplateSpecializationPath(resolved.text)) {
        bindingOut.typeName = resolved.text;
        bindingOut.typeTemplateArg.clear();
      }
    }
    return true;
  }
  return false;
}

bool resolveDereferenceBindingTarget(const Expr &target,
                                     const std::vector<semantics::ParameterInfo> &params,
                                     const LocalTypeMap &locals,
                                     bool allowMathBare,
                                     const std::string &namespacePrefix,
                                     Context &ctx,
                                     semantics::BindingInfo &bindingOut) {
  if (target.kind() != Expr::Kind::Call || target.args().size() != 1) {
    return false;
  }
  std::string pointerBuiltin;
  if (!semantics::getBuiltinPointerName(target, pointerBuiltin) || pointerBuiltin != "dereference") {
    return false;
  }
  auto inferPointerBinding = [&](const Expr &pointerExpr, semantics::BindingInfo &pointerOut) -> bool {
    if (inferBindingTypeForMonomorph(pointerExpr, params, locals, allowMathBare, ctx, pointerOut)) {
      return true;
    }
    if (pointerExpr.kind() != Expr::Kind::Call || pointerExpr.args().size() != 1) {
      return false;
    }
    std::string nestedPointerBuiltin;
    if (!semantics::getBuiltinPointerName(pointerExpr, nestedPointerBuiltin) || nestedPointerBuiltin != "location") {
      return false;
    }
    semantics::BindingInfo pointeeInfo;
    if (!resolveAssignmentTargetBinding(pointerExpr.args().front(),
                                        params,
                                        locals,
                                        allowMathBare,
                                        namespacePrefix,
                                        ctx,
                                        pointeeInfo)) {
      return false;
    }
    const std::string pointeeTypeText = bindingTypeToString(pointeeInfo);
    if (pointeeTypeText.empty()) {
      return false;
    }
    pointerOut.typeName = "Reference";
    pointerOut.typeTemplateArg = pointeeTypeText;
    return true;
  };
  semantics::BindingInfo pointerInfo;
  if (!inferPointerBinding(target.args().front(), pointerInfo)) {
    return false;
  }
  const std::string normalizedPointerType = semantics::normalizeBindingTypeName(pointerInfo.typeName);
  if ((normalizedPointerType != "Reference" && normalizedPointerType != "Pointer") ||
      pointerInfo.typeTemplateArg.empty()) {
    return false;
  }
  std::string pointeeBase;
  std::string pointeeArgText;
  if (semantics::splitTemplateTypeName(pointerInfo.typeTemplateArg, pointeeBase, pointeeArgText) && !pointeeBase.empty()) {
    bindingOut.typeName = pointeeBase;
    bindingOut.typeTemplateArg = pointeeArgText;
  } else {
    bindingOut.typeName = pointerInfo.typeTemplateArg;
    bindingOut.typeTemplateArg.clear();
  }
  return true;
}

bool resolveAssignmentTargetBinding(const Expr &target,
                                    const std::vector<semantics::ParameterInfo> &params,
                                    const LocalTypeMap &locals,
                                    bool allowMathBare,
                                    const std::string &namespacePrefix,
                                    Context &ctx,
                                    semantics::BindingInfo &bindingOut) {
  return inferBindingTypeForMonomorph(target, params, locals, allowMathBare, ctx, bindingOut) ||
         resolveFieldBindingTarget(
             target, params, locals, allowMathBare, namespacePrefix, ctx, bindingOut) ||
         resolveDereferenceBindingTarget(
             target, params, locals, allowMathBare, namespacePrefix, ctx, bindingOut) ||
         resolveIndexedElementBinding(
             target, params, locals, allowMathBare, namespacePrefix, ctx, bindingOut);
}

} // namespace primec
