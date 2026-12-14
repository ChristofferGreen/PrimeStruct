#include "inline/IrLowererInlineCallDispatcher.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineNativeCallDispatchFileLocal.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererHirReturnFacts.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/ast/AstCallPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/StdlibSurfaceRegistry.h"

namespace primec::ir_lowerer {
using namespace inline_native_call_dispatch_file_local;

bool InlineCallDispatcher::isVectorReturningCallTarget(const Expr &receiverExpr) {
  if (receiverExpr.kind() != Expr::Kind::Call || receiverExpr.isBinding) {
    return false;
  }
  const InlineVectorTargetFact semanticFact =
      targets.classifyInlineVectorTargetFromSemanticFacts(receiverExpr);
  if (semanticFact == InlineVectorTargetFact::Vector) {
    return true;
  }
  const auto receiverTargetInfo = resolveArrayVectorAccessTargetInfo(
      receiverExpr, localsIn, {}, semanticProgram, semanticIndexPtr);
  if (receiverTargetInfo.isArrayOrVectorTarget && receiverTargetInfo.isVectorTarget &&
      !receiverTargetInfo.isArgsPackTarget) {
    return true;
  }
  if (semanticFact == InlineVectorTargetFact::NonVector) {
    return false;
  }
  const Definition *receiverDef = resolveDefinitionCallFn(receiverExpr);
  if (receiverDef == nullptr) {
    return false;
  }
  std::string collectionName;
  std::vector<std::string> collectionArgs;
  return inferDeclaredReturnCollection(*receiverDef, collectionName, collectionArgs) &&
         collectionName == "vector" && collectionArgs.size() == 1;
}

bool InlineCallDispatcher::isVectorMutatorCallName(const Expr &callExpr) {
  if (isUnqualifiedCollectionBuiltinName(callExpr, "push") ||
      isUnqualifiedCollectionBuiltinName(callExpr, "pop") ||
      isUnqualifiedCollectionBuiltinName(callExpr, "reserve") ||
      isUnqualifiedCollectionBuiltinName(callExpr, "clear") ||
      isUnqualifiedCollectionBuiltinName(callExpr, "remove_at") ||
      isUnqualifiedCollectionBuiltinName(callExpr, "remove_swap")) {
    return true;
  }
  // Qualified canonical vector mutator calls (e.g. /std/collections/vector/push)
  // emitted by inlined stdlib functions like to_aos.
  std::string resolvedName;
  if (resolveVectorHelperAliasName(callExpr, resolvedName)) {
    return resolvedName == "push" || resolvedName == "pop" || resolvedName == "reserve" ||
           resolvedName == "clear" || resolvedName == "remove_at" || resolvedName == "remove_swap";
  }
  return false;
}

InlineCallDispatchResult InlineCallDispatcher::tryEmitVectorMutatorCallFormExpr() {
  const bool isVectorMutatorCall = isVectorMutatorCallName(expr);
  if (expr.isMethodCall || !isVectorMutatorCall || expr.args().empty()) {
    return InlineCallDispatchResult::NotHandled;
  }
  // A call of a function of the program that shares a mutator's name is that function, not a vector mutation.
  if (callsProgramFunctionInHir(expr)) {
    return InlineCallDispatchResult::NotHandled;
  }

  std::vector<size_t> receiverIndices;
  auto appendReceiverIndex = [&](size_t index) {
    if (index >= expr.args().size()) {
      return;
    }
    for (size_t existing : receiverIndices) {
      if (existing == index) {
        return;
      }
    }
    receiverIndices.push_back(index);
  };

  const bool hasNamedArgs = hasNamedArguments(expr.argNames());
  if (hasNamedArgs) {
    bool hasValuesNamedReceiver = false;
    for (size_t i = 0; i < expr.args().size(); ++i) {
      if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
          *expr.argNames()[i] == "values") {
        appendReceiverIndex(i);
        hasValuesNamedReceiver = true;
      }
    }
    if (!hasValuesNamedReceiver) {
      appendReceiverIndex(0);
      for (size_t i = 1; i < expr.args().size(); ++i) {
        appendReceiverIndex(i);
      }
    }
  } else {
    appendReceiverIndex(0);
  }

  const bool probePositionalReorderedReceiver =
      !hasNamedArgs && expr.args().size() > 1 &&
      (expr.args().front().kind() == Expr::Kind::Literal ||
       expr.args().front().kind() == Expr::Kind::BoolLiteral ||
       expr.args().front().kind() == Expr::Kind::FloatLiteral ||
       expr.args().front().kind() == Expr::Kind::StringLiteral ||
       expr.args().front().kind() == Expr::Kind::Name);
  if (probePositionalReorderedReceiver) {
    for (size_t i = 1; i < expr.args().size(); ++i) {
      appendReceiverIndex(i);
    }
  }

  for (size_t receiverIndex : receiverIndices) {
    Expr methodExpr = expr;
    methodExpr.isMethodCall = true;
    methodExpr.markRewritten();
    std::string normalizedHelperName;
    if (resolveVectorHelperAliasName(methodExpr, normalizedHelperName)) {
      methodExpr.setName(normalizedHelperName);
    }
    if (receiverIndex != 0) {
      std::swap(methodExpr.mutableArgs()[0], methodExpr.mutableArgs()[receiverIndex]);
      if (methodExpr.argNames().size() < methodExpr.args().size()) {
        methodExpr.mutableArgNames().resize(methodExpr.args().size());
      }
      std::swap(methodExpr.mutableArgNames()[0], methodExpr.mutableArgNames()[receiverIndex]);
    }
    if (isVectorReturningCallTarget(methodExpr.args().front())) {
      deferVectorReturningMutatorCall = true;
      return InlineCallDispatchResult::NotHandled;
    }
    const std::string priorError = error;
    const Definition *callee = resolveMethodCallDefinitionFn(methodExpr, localsIn);
    if (callee == nullptr) {
      error = priorError;
      if (semanticProgram != nullptr) {
        const std::string semanticTarget =
            findSemanticProductMethodCallTarget(semanticProgram, methodExpr);
        if (!semanticTarget.empty()) {
          if (semanticTarget == collection_helpers::kRootedStringCount &&
              methodExpr.args().size() == 1 && isSimpleCallName(methodExpr, "count")) {
            Expr directCall = methodExpr;
            directCall.isMethodCall = false;
            directCall.isFieldAccess = false;
            directCall.mutableNamespacePrefix().clear();
            directCall.setName(semanticTarget);
            directCall.markRewritten();
            callee = resolveDefinitionCallFn(directCall);
          }
          if (callee == nullptr &&
              isBuiltinClassifiedMethodCallTarget(semanticTarget, methodExpr)) {
            continue;
          }
          if (callee != nullptr) {
            error = priorError;
          } else {
            error =
                "semantic-product method-call target missing lowered definition: " + semanticTarget;
            return InlineCallDispatchResult::Error;
          }
        }
      }
      if (callee == nullptr) {
        continue;
      }
    }
    if (methodExpr.args().size() == 1 && isInternalSoaMetadataHelperPath(callee->fullPath)) {
      error = priorError;
      return InlineCallDispatchResult::NotHandled;
    }
    if (methodExpr.hasBodyArguments || !methodExpr.bodyArguments().empty()) {
      error = "native backend does not support block arguments on calls";
      return InlineCallDispatchResult::Error;
    }
    if (!emitCanonicalInlineDefinitionCall(methodExpr, *callee)) {
      return InlineCallDispatchResult::Error;
    }
    error = priorError;
    return InlineCallDispatchResult::Emitted;
  }

  return InlineCallDispatchResult::NotHandled;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleVectorCountCapacityCall() {
  if (expr.isMethodCall) {
    return std::nullopt;
  }
  const std::string rawPath = resolveInlineCallPathWithoutFallbackProbes(expr);
  if (expr.args().size() == 1 && targets.isSemanticOrLegacyVectorTarget(expr.args().front())) {
    std::string vectorHelperName;
    if (resolveVectorHelperAliasName(expr, vectorHelperName) &&
        (vectorHelperName == "count" || vectorHelperName == "capacity")) {
      return InlineCallDispatchResult::NotHandled;
    }
    const size_t rawLeafStart = rawPath.find_last_of('/');
    std::string rawLeaf =
        rawLeafStart == std::string::npos ? rawPath : rawPath.substr(rawLeafStart + 1);
    rawLeaf = stripGeneratedInlineHelperSuffix(std::move(rawLeaf));
    if (rawLeaf == collectionWrapperAlias("vector", "Count") ||
        rawLeaf == collectionWrapperAlias("vector", "Capacity")) {
      return InlineCallDispatchResult::NotHandled;
    }
    if (const Definition *callee = resolveDefinitionCallFn(expr); callee != nullptr) {
      const size_t leafStart = callee->fullPath.find_last_of('/');
      std::string leaf = leafStart == std::string::npos ? callee->fullPath
                                                        : callee->fullPath.substr(leafStart + 1);
      leaf = stripGeneratedInlineHelperSuffix(std::move(leaf));
      if (leaf == collectionWrapperAlias("vector", "Count") ||
          leaf == collectionWrapperAlias("vector", "Capacity")) {
        return InlineCallDispatchResult::NotHandled;
      }
    }
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleVectorElementAccessCall() {
  if (expr.isMethodCall) {
    return std::nullopt;
  }
  const std::string rawPath = resolveInlineCallPathWithoutFallbackProbes(expr);
  if (expr.args().size() == 2 && targets.isSemanticOrLegacyVectorTarget(expr.args().front())) {
    // A same-path user definition overriding the canonical
    // /std/collections/vector/at(_unsafe) direct-call helper must win
    // over the native builtin access path below. The compiler's own
    // generic stdlib at<T> always resolves (once specialized for a
    // concrete element type) to a generated path carrying a "__t"/"__ov"
    // suffix (see stripGeneratedInlineHelperSuffix); a real user
    // override keeps its own literal, unsuffixed declared path. Resolve
    // the callee once up front and use that identity - not just the
    // call's textual "at"/"at_unsafe" shape - to decide whether to
    // defer to the native path.
    const Definition *atCallee = resolveDefinitionCallFn(expr);
    const bool isConcreteAtOverride =
        atCallee != nullptr &&
        stripGeneratedInlineHelperSuffix(std::string(atCallee->fullPath)) == atCallee->fullPath;
    if (isConcreteAtOverride) {
      return emitCanonicalInlineDefinitionCall(expr, *atCallee) ? InlineCallDispatchResult::Emitted
                                                                : InlineCallDispatchResult::Error;
    }
    std::string vectorHelperName;
    if (resolveVectorHelperAliasName(expr, vectorHelperName) &&
        (vectorHelperName == "at" || vectorHelperName == "at_unsafe")) {
      return InlineCallDispatchResult::NotHandled;
    }
    const size_t rawLeafStart = rawPath.find_last_of('/');
    std::string rawLeaf =
        rawLeafStart == std::string::npos ? rawPath : rawPath.substr(rawLeafStart + 1);
    rawLeaf = stripGeneratedInlineHelperSuffix(std::move(rawLeaf));
    if (rawLeaf == collectionWrapperAlias("vector", "At") ||
        rawLeaf == collectionWrapperAlias("vector", "AtUnsafe") || rawLeaf == "at" ||
        rawLeaf == "at_unsafe") {
      return InlineCallDispatchResult::NotHandled;
    }
    if (const Definition *callee = atCallee; callee != nullptr) {
      const size_t leafStart = callee->fullPath.find_last_of('/');
      std::string leaf = leafStart == std::string::npos ? callee->fullPath
                                                        : callee->fullPath.substr(leafStart + 1);
      leaf = stripGeneratedInlineHelperSuffix(std::move(leaf));
      if (leaf == collectionWrapperAlias("vector", "At") ||
          leaf == collectionWrapperAlias("vector", "AtUnsafe") || leaf == "at" ||
          leaf == "at_unsafe") {
        return InlineCallDispatchResult::NotHandled;
      }
    }
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleExperimentalVectorConstructor() {
  if (expr.isMethodCall) {
    return std::nullopt;
  }
  std::string experimentalVectorElementType;
  if (getExperimentalVectorConstructorElementTypeAlias(expr, experimentalVectorElementType)) {
    Expr rewrittenVectorCtor = expr;
    rewrittenVectorCtor.setName(experimentalCollectionMemberPath("vector", "vector"));
    rewrittenVectorCtor.mutableNamespacePrefix().clear();
    rewrittenVectorCtor.mutableTemplateArgs() = {experimentalVectorElementType};
    const Definition *vectorCtor = resolveDefinitionCallFn(rewrittenVectorCtor);
    if (vectorCtor != nullptr) {
      return emitCanonicalInlineDefinitionCall(rewrittenVectorCtor, *vectorCtor)
                 ? InlineCallDispatchResult::Emitted
                 : InlineCallDispatchResult::Error;
    }
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleVectorMutatorCallForm() {
  const auto result = tryEmitVectorMutatorCallFormExpr();
  if (result != InlineCallDispatchResult::NotHandled) {
    return result;
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleSoaMetadataMethod() {
  if (expr.isMethodCall && expr.args().size() == 1 &&
      (isSimpleCallName(expr, "field_count") || isSimpleCallName(expr, "field_capacity")) &&
      (targets.isSemanticOrLegacyVectorTarget(expr.args().front()) ||
       isInternalSoaMetadataTarget(expr.args().front(), localsIn))) {
    return InlineCallDispatchResult::NotHandled;
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleDeferredVectorMutator() {
  if (deferVectorReturningMutatorCall) {
    return InlineCallDispatchResult::NotHandled;
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleVectorReturningCallHelper() {
  if (!expr.isMethodCall && !expr.args().empty() &&
      isVectorReturningCallTarget(expr.args().front())) {
    std::string helperName;
    if (resolveVectorHelperAliasName(expr, helperName) &&
        (helperName == "count" || helperName == "capacity" || helperName == "at" ||
         helperName == "at_unsafe")) {
      return InlineCallDispatchResult::NotHandled;
    }
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleVectorReturningMethodAccess() {
  if (expr.isMethodCall && !expr.args().empty() &&
      isVectorReturningCallTarget(expr.args().front()) &&
      (isSimpleCallName(expr, "at") || isSimpleCallName(expr, "at_unsafe"))) {
    return InlineCallDispatchResult::NotHandled;
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleVectorMethodAccessOverride() {
  if (expr.isMethodCall && expr.args().size() == 2) {
    std::string accessName;
    if (getBuiltinArrayAccessName(expr, accessName) &&
        (accessName == "at" || accessName == "at_unsafe") &&
        targets.isSemanticOrLegacyVectorTarget(expr.args().front())) {
      if (const Definition *overrideCallee = resolveMethodCallDefinitionFn(expr, localsIn);
          overrideCallee != nullptr && !overrideCallee->statements.empty()) {
        return emitCanonicalInlineDefinitionCall(expr, *overrideCallee)
                   ? InlineCallDispatchResult::Emitted
                   : InlineCallDispatchResult::Error;
      }
      // TODO-5302 round 10: an unresolved override callee here normally
      // still defers (NotHandled) so the builtin array-access path below
      // can emit it - real compiled programs legitimately reach this with
      // no override definition at all (the canonical builtin passthrough
      // case). But when there is no semantic product AND the receiver is
      // only classified as a vector target via the raw structural
      // `LocalInfo` fallback in `isSemanticOrLegacyVectorTarget` (not a
      // semantic fact), there is no corroboration this is really a safe
      // builtin passthrough rather than a genuine unresolved method call -
      // every real compiled program has a semantic product
      // (`IrLowererLower.cpp` hard-errors before lowering without one), so
      // this combination only occurs through this function's own unit
      // tests. Surface it as the real "unknown method" diagnostic in that
      // case instead of silently deferring.
      if (semanticProgram == nullptr && expr.args().front().kind() == Expr::Kind::Name) {
        const auto receiverIt = localsIn.find(expr.args().front().name());
        if (receiverIt != localsIn.end() && (receiverIt->second.kind == LocalInfo::Kind::Array ||
                                             receiverIt->second.kind == LocalInfo::Kind::Vector)) {
          return InlineCallDispatchResult::Error;
        }
      }
      return InlineCallDispatchResult::NotHandled;
    }
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleVectorReturningMutatorMethod() {
  if (expr.isMethodCall && !expr.args().empty() &&
      isVectorReturningCallTarget(expr.args().front()) && isVectorMutatorCallName(expr)) {
    return InlineCallDispatchResult::NotHandled;
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleVectorMethodCountCapacity() {
  if (expr.isMethodCall && expr.args().size() == 1 &&
      (isSimpleCallName(expr, "count") || isSimpleCallName(expr, "capacity")) &&
      (targets.isSemanticOrLegacyVectorTarget(expr.args().front()) ||
       isVectorReturningCallTarget(expr.args().front()))) {
    const Definition *callee = resolveMethodCallDefinitionFn(expr, localsIn);
    if (callee != nullptr && callee->fullPath == rootCollectionMemberPath("vector", "count")) {
      return InlineCallDispatchResult::NotHandled;
    }
    if (callee != nullptr && callee->fullPath == rootCollectionMemberPath("vector", "capacity")) {
      if (targets.isSemanticOrLegacyExperimentalVectorTarget(expr.args().front()) ||
          isVectorReturningCallTarget(expr.args().front())) {
        return InlineCallDispatchResult::NotHandled;
      }
      error = "native backend only supports "
              "arithmetic/comparison/clamp/min/max/abs/sign/saturate/convert/pointer/assign/"
              "increment/decrement calls in expressions (call=" +
              expr.name() + ", name=" + expr.name() +
              ", args=" + std::to_string(expr.args().size()) + ", method=true)";
      return InlineCallDispatchResult::Error;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
