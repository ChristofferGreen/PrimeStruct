#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "primec/frontend/StringLiteral.h"
#include "monomorph/TemplateMonomorphBindingBlockInference.h"
#include "monomorph/TemplateMonomorphBindingCallInference.h"
#include "monomorph/rewrites/TemplateMonomorphCallableRewrites.h"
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
#include "monomorph/rewrites/TemplateMonomorphExpressionRewriteContext.h"

// Bare collection helper calls on a borrowed vector (`Reference<vector<T>>`) route to the borrowed-vector helpers.
namespace primec {

// TODO-5381: `count(dereference(r))` / `dereference(r).count()` where `r` is a
// `Reference<vector<T>>` means the borrowed helper applied to `r` itself;
// unwrap the dereference so the borrowed-vector routing below applies.
void unwrapDereferencedBorrowedVectorReceiver(Expr &expr,
                                              const std::vector<semantics::ParameterInfo> &params,
                                              const LocalTypeMap &locals,
                                              bool allowMathBare,
                                              Context &ctx) {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isFieldAccess ||
      expr.args().empty() || hasNamedCallArguments(expr) || !expr.templateArgs().empty()) {
    return;
  }
  std::string helperName = expr.name();
  if (!helperName.empty() && helperName.front() == '/') {
    helperName.erase(helperName.begin());
  }
  if (collection_helpers::borrowedVectorHelperLeaf(helperName).empty()) {
    return;
  }
  const Expr &receiver = expr.args().front();
  if (receiver.kind() != Expr::Kind::Call || receiver.isMethodCall || receiver.isBinding ||
      receiver.args().size() != 1 || !semantics::isSimpleCallName(receiver, "dereference")) {
    return;
  }
  semantics::BindingInfo pointerInfo;
  if (!inferBindingTypeForMonomorph(
          receiver.args().front(), params, locals, allowMathBare, ctx, pointerInfo) ||
      semantics::normalizeBindingTypeName(pointerInfo.typeName) != "Reference") {
    return;
  }
  std::string vectorBase;
  std::string elementType;
  if (!semantics::splitTemplateTypeName(semantics::normalizeBindingTypeName(pointerInfo.typeTemplateArg), vectorBase,
                             elementType) ||
      semantics::normalizeBindingTypeName(vectorBase) != "vector") {
    return;
  }
  Expr unwrapped = receiver.args().front();
  expr.mutableArgs().front() = std::move(unwrapped);
}

// TODO-5375: bare `count(r)` / `push(r, x)` / ... where `r` is a
// `Reference<vector<T>>` routes to the canonical borrowed-vector helper with
// the element type as its template argument (method sugar does the same via
// resolveMethodCallTemplateTarget).
bool rewriteBorrowedVectorBareHelperCall(Expr &expr,
                                         const std::vector<semantics::ParameterInfo> &params,
                                         const LocalTypeMap &locals,
                                         bool allowMathBare,
                                         Context &ctx) {
  if (expr.kind() != Expr::Kind::Call || expr.isMethodCall || expr.isBinding ||
      expr.isFieldAccess || expr.args().empty() || !expr.templateArgs().empty() ||
      expr.hasBodyArguments || !expr.bodyArguments().empty() || hasNamedCallArguments(expr)) {
    return false;
  }
  const std::string_view leaf = collection_helpers::borrowedVectorHelperLeaf(expr.name());
  if (leaf.empty() || ctx.sourceDefs.count("/" + expr.name()) > 0 ||
      ctx.helperOverloads.count("/" + expr.name()) > 0) {
    return false;
  }
  // A bare call inside a namespace or a struct method (`vs[i]` in `/Holder/get`) carries that scope as
  // its prefix; it is still the builtin helper unless the scope defines its own.
  if (!expr.namespacePrefix().empty()) {
    const std::string scoped = expr.namespacePrefix() + "/" + expr.name();
    if (ctx.sourceDefs.count(scoped) > 0 || ctx.helperOverloads.count(scoped) > 0) {
      return false;
    }
  }
  const std::string borrowedPath =
      std::string(collection_helpers::kCanonicalVectorPrefix) + std::string(leaf);
  if (ctx.sourceDefs.count(borrowedPath) == 0 && ctx.helperOverloads.count(borrowedPath) == 0) {
    return false;
  }
  semantics::BindingInfo receiverInfo;
  if (!inferBindingTypeForMonomorph(
          expr.args().front(), params, locals, allowMathBare, ctx, receiverInfo) ||
      semantics::normalizeBindingTypeName(receiverInfo.typeName) != "Reference") {
    return false;
  }
  std::string vectorBase;
  std::string elementType;
  if (!semantics::splitTemplateTypeName(semantics::normalizeBindingTypeName(receiverInfo.typeTemplateArg), vectorBase,
                             elementType) ||
      semantics::normalizeBindingTypeName(vectorBase) != "vector" || elementType.empty()) {
    return false;
  }
  if (expr.sourceName().empty()) {
    expr.setSourceName(expr.name());
  }
  expr.setName(borrowedPath);
  expr.mutableTemplateArgs() = {elementType};
  return true;
}

// `r[i]`, `at(r, i)` and `r.at(i)` where `r` is a reference to the stdlib vector record: the element is a place, as
// the element of a local of that type is (docs/spec/value-lifecycle.md, Read-only roots), so the read is the
// library's `at` of the record the reference holds, `at(dereference(r), i)`. A write through it changes the
// element, and a read stays a copy that is destroyed.
bool rewriteReferencedStdlibVectorElementRead(Expr &expr,
                                              const std::vector<semantics::ParameterInfo> &params,
                                              const LocalTypeMap &locals,
                                              bool allowMathBare,
                                              Context &ctx) {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isFieldAccess ||
      expr.args().size() != 2 || !expr.templateArgs().empty() || expr.hasBodyArguments ||
      !expr.bodyArguments().empty() || hasNamedCallArguments(expr) ||
      (expr.name() != "at" && expr.name() != "at_unsafe")) {
    return false;
  }
  if (ctx.sourceDefs.count("/" + expr.name()) > 0 ||
      ctx.helperOverloads.count("/" + expr.name()) > 0) {
    return false;
  }
  if (!expr.namespacePrefix().empty()) {
    const std::string scoped = expr.namespacePrefix() + "/" + expr.name();
    if (ctx.sourceDefs.count(scoped) > 0 || ctx.helperOverloads.count(scoped) > 0) {
      return false;
    }
  }
  semantics::BindingInfo receiverInfo;
  if (!inferBindingTypeForMonomorph(
          expr.args().front(), params, locals, allowMathBare, ctx, receiverInfo) ||
      semantics::normalizeBindingTypeName(receiverInfo.typeName) != "Reference") {
    return false;
  }
  std::string elementType;
  if (!extractCollectionVectorElementTypeFromTypeText(
          bindingTypeToString(receiverInfo), ctx, elementType)) {
    return false;
  }
  Expr dereference;
  dereference.setKind(Expr::Kind::Call);
  dereference.setName("dereference");
  dereference.setNamespacePrefix(expr.namespacePrefix());
  dereference.sourceLine = expr.args().front().sourceLine;
  dereference.sourceColumn = expr.args().front().sourceColumn;
  dereference.mutableArgs().push_back(std::move(expr.mutableArgs().front()));
  dereference.mutableArgNames().assign(1, std::nullopt);
  expr.mutableArgs().front() = std::move(dereference);
  // The method form `r.at(i)` is the same read.
  expr.isMethodCall = false;
  return true;
}

} // namespace primec
