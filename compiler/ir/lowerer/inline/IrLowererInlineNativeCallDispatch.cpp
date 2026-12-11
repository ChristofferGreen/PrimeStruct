#include "calls/IrLowererCallHelpers.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/IrLowererHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/ast/AstCallPathHelpers.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "inline/IrLowererInlineCallDispatcher.h"
#include "inline/IrLowererInlineNativeCallDispatchFileLocal.h"

namespace primec::ir_lowerer {
using namespace inline_native_call_dispatch_file_local;

bool isKeyValueContainsHelperName(const Expr &expr) {
  if (isSimpleCallName(expr, "contains")) {
    return true;
  }
  std::string aliasName;
  return resolveKeyValueHelperAliasName(expr, aliasName) && aliasName == "contains";
}

bool isKeyValueTryAtHelperName(const Expr &expr) {
  if (isSimpleCallName(expr, "tryAt")) {
    return true;
  }
  std::string aliasName;
  return resolveKeyValueHelperAliasName(expr, aliasName) && aliasName == "tryAt";
}

ResolvedInlineCallResult emitResolvedInlineDefinitionCall(
    const Expr &callExpr,
    const Definition *callee,
    const std::function<bool(const Expr &, const Definition &)> &emitInlineDefinitionCall,
    std::string &error) {
  if (!callee) {
    return ResolvedInlineCallResult::NoCallee;
  }
  if (isStructDefinition(*callee) && !isStructConstructorCallShape(callExpr)) {
    return ResolvedInlineCallResult::NoCallee;
  }
  if (callExpr.hasBodyArguments || !callExpr.bodyArguments().empty()) {
    error = "native backend does not support block arguments on calls";
    return ResolvedInlineCallResult::Error;
  }
  if (!emitInlineDefinitionCall(callExpr, *callee)) {
    if (error.empty()) {
      error = "inline definition call failed without diagnostic: " + callee->fullPath;
    }
    return ResolvedInlineCallResult::Error;
  }
  return ResolvedInlineCallResult::Emitted;
}

InlineCallDispatchResult tryEmitInlineCallWithCountFallbacksImpl(
    const Expr &expr,
    const std::function<bool(const Expr &)> &isArrayCountCall,
    const std::function<bool(const Expr &)> &isStringCountCall,
    const std::function<bool(const Expr &)> &isVectorCapacityCall,
    const std::function<bool(const Expr &)> &isSoaVectorReceiverExpr,
    const std::function<bool(const Expr &)> &isCollectionAccessReceiverExpr,
    const std::function<const Definition *(const Expr &)> &resolveMethodCallDefinition,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    const std::function<bool(const Expr &, const Definition &)> &emitInlineDefinitionCall,
    std::string &error);

// TODO-5304: test-only (declared only in
// IrLowererCallHelpers.h,
// not in the production IrLowererCallHelpers.h header, so no production
// translation unit can name it). No production caller reaches this overload
// - production always goes through tryEmitInlineCallDispatchWithLocals,
// which calls tryEmitInlineCallWithCountFallbacksImpl directly with a real
// classifier and a real LocalMap. Kept so
// tryEmitInlineCallWithCountFallbacksImpl's own internal fallback logic can
// be unit-tested in isolation with a real isCollectionAccessReceiverExpr
// classifier but no LocalMap plumbing.
InlineCallDispatchResult tryEmitInlineCallWithCountFallbacks(
    const Expr &expr,
    const std::function<bool(const Expr &)> &isArrayCountCall,
    const std::function<bool(const Expr &)> &isStringCountCall,
    const std::function<bool(const Expr &)> &isVectorCapacityCall,
    const std::function<bool(const Expr &)> &isCollectionAccessReceiverExpr,
    const std::function<const Definition *(const Expr &)> &resolveMethodCallDefinition,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    const std::function<bool(const Expr &, const Definition &)> &emitInlineDefinitionCall,
    std::string &error) {
  return tryEmitInlineCallWithCountFallbacksImpl(expr,
                                                 isArrayCountCall,
                                                 isStringCountCall,
                                                 isVectorCapacityCall,
                                                 {},
                                                 isCollectionAccessReceiverExpr,
                                                 resolveMethodCallDefinition,
                                                 resolveDefinitionCall,
                                                 emitInlineDefinitionCall,
                                                 error);
}

// TODO-5304: test-only (see the comment on this overload's declaration in
// IrLowererCallHelpers.h). No production caller reaches this overload -
// production always goes through tryEmitInlineCallDispatchWithLocals, which
// calls tryEmitInlineCallWithCountFallbacksImpl directly with a real
// classifier.
InlineCallDispatchResult tryEmitInlineCallWithCountFallbacks(
    const Expr &expr,
    const std::function<bool(const Expr &)> &isArrayCountCall,
    const std::function<bool(const Expr &)> &isStringCountCall,
    const std::function<bool(const Expr &)> &isVectorCapacityCall,
    const std::function<const Definition *(const Expr &)> &resolveMethodCallDefinition,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    const std::function<bool(const Expr &, const Definition &)> &emitInlineDefinitionCall,
    std::string &error) {
  return tryEmitInlineCallWithCountFallbacksImpl(expr,
                                                 isArrayCountCall,
                                                 isStringCountCall,
                                                 isVectorCapacityCall,
                                                 {},
                                                 {},
                                                 resolveMethodCallDefinition,
                                                 resolveDefinitionCall,
                                                 emitInlineDefinitionCall,
                                                 error);
}

InlineCallDispatchResult tryEmitInlineCallWithCountFallbacksImpl(
    const Expr &expr,
    const std::function<bool(const Expr &)> &isArrayCountCall,
    const std::function<bool(const Expr &)> &isStringCountCall,
    const std::function<bool(const Expr &)> &isVectorCapacityCall,
    const std::function<bool(const Expr &)> &isSoaVectorReceiverExpr,
    const std::function<bool(const Expr &)> &isCollectionAccessReceiverExpr,
    const std::function<const Definition *(const Expr &)> &resolveMethodCallDefinition,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    const std::function<bool(const Expr &, const Definition &)> &emitInlineDefinitionCall,
    std::string &error) {
  const Definition *directCallee = nullptr;
  if (!expr.isMethodCall) {
    directCallee = resolveDefinitionCall(expr);
    const std::string directCallPath = resolveInlineCallPathWithoutFallbackProbes(expr);
    const std::string normalizedDirectCallPath = stripGeneratedInlineHelperSuffix(directCallPath);
    std::string directCallLeaf = normalizedDirectCallPath;
    if (const size_t slash = directCallLeaf.find_last_of('/'); slash != std::string::npos) {
      directCallLeaf = directCallLeaf.substr(slash + 1);
    }
    if (directCallee != nullptr && expr.args().size() == 2 &&
        isCanonicalPublishedInlineKeyValueHelperPath(directCallPath) &&
        (collection_helpers::isAtHelperName(directCallLeaf) ||
         collection_helpers::isAtUnsafeHelperName(directCallLeaf))) {
      return InlineCallDispatchResult::NotHandled;
    }
    if (directCallee != nullptr && isSoaVectorReceiverExpr != nullptr && !expr.args().empty() &&
        (normalizedDirectCallPath ==
             collection_helpers::kCanonicalExperimentalSoaConversionsSoaVectorToAos ||
         normalizedDirectCallPath ==
             collection_helpers::kCanonicalExperimentalSoaConversionsSoaVectorToAosRef) &&
        isSoaVectorReceiverExpr(expr.args().front())) {
      error = "struct parameter type mismatch: direct experimental soa conversion "
              "helpers require SoaVector receiver";
      return InlineCallDispatchResult::Error;
    }
    if (directCallee != nullptr) {
      std::string directVectorHelperName;
      if (expr.args().size() == 2 && resolveVectorHelperAliasName(expr, directVectorHelperName) &&
          (directVectorHelperName == "at" || directVectorHelperName == "at_unsafe")) {
        return InlineCallDispatchResult::NotHandled;
        Expr methodExpr = expr;
        methodExpr.isMethodCall = true;
        methodExpr.isFieldAccess = false;
        methodExpr.semanticNodeId = 0;
        methodExpr.mutableNamespacePrefix().clear();
        methodExpr.setName(directVectorHelperName);
        if (const Definition *methodCallee = resolveMethodCallDefinition(methodExpr)) {
          const auto emitResult = emitResolvedInlineDefinitionCall(
              methodExpr, methodCallee, emitInlineDefinitionCall, error);
          if (emitResult == ResolvedInlineCallResult::Emitted) {
            return InlineCallDispatchResult::Emitted;
          }
          if (emitResult == ResolvedInlineCallResult::Error) {
            return InlineCallDispatchResult::Error;
          }
        }
      }
    }
    if (directCallee != nullptr && isCollectionAccessReceiverExpr && !expr.args().empty() &&
        isCollectionAccessReceiverExpr(expr.args().front()) &&
        (isExplicitDirectKeyValueAccessHelperCall(expr) ||
         isExplicitRemovedKeyValueAccessHelperCall(expr))) {
      return InlineCallDispatchResult::NotHandled;
    }
    if (directCallee != nullptr && prefersBuiltinCountFallbackOverRemovedShadow(
                                       expr, *directCallee, isArrayCountCall, isStringCountCall)) {
      return InlineCallDispatchResult::NotHandled;
    }
    std::string samePathKeyValueHelperName;
    const bool isSamePathKeyValueCountLikeCall =
        directCallee != nullptr && resolveExplicitSamePathKeyValueCountLikeDefinitionCall(
                                       expr, *directCallee, samePathKeyValueHelperName);
    // Only bare `count` defers to the builtin/statement-expression count
    // emitters. `count_ref` must not: neither the builtin count emitter
    // (IrLowererCountAccessHelpers.cpp) nor the statement-expression
    // key-value count path recognizes it, so deferring it left an explicit
    // `/std/collections/map/count_ref<K, V>(location(values))` call with no
    // emitter at all. It inline-emits its stdlib definition
    // below, like its `contains_ref`/`tryAt_ref` siblings.
    if (isSamePathKeyValueCountLikeCall && samePathKeyValueHelperName == "count") {
      return InlineCallDispatchResult::NotHandled;
    }
    if (directCallee != nullptr &&
        (isSemanticBarePreferredKeyValueHelperDefinitionCall(expr, *directCallee) ||
         isBareDirectWrapperKeyValueAccessDefinitionCall(expr) ||
         isSamePathKeyValueCountLikeCall)) {
      const auto emitResult =
          emitResolvedInlineDefinitionCall(expr, directCallee, emitInlineDefinitionCall, error);
      if (emitResult == ResolvedInlineCallResult::Emitted) {
        return InlineCallDispatchResult::Emitted;
      }
      if (emitResult == ResolvedInlineCallResult::NoCallee) {
        return InlineCallDispatchResult::NotHandled;
      }
      return InlineCallDispatchResult::Error;
    }
  }

  const auto firstCountFallbackResult =
      tryEmitNonMethodCountFallback(expr,
                                    isArrayCountCall,
                                    isStringCountCall,
                                    resolveMethodCallDefinition,
                                    emitInlineDefinitionCall,
                                    error,
                                    isCollectionAccessReceiverExpr);
  if (firstCountFallbackResult == CountMethodFallbackResult::Emitted) {
    return InlineCallDispatchResult::Emitted;
  }
  if (firstCountFallbackResult == CountMethodFallbackResult::Error) {
    if (error.empty()) {
      error = "first count/access fallback failed without diagnostic: " + expr.name();
    }
    return InlineCallDispatchResult::Error;
  }

  if (expr.isMethodCall) {
    std::string accessName;
    const bool isBuiltinAccessMethod =
        getBuiltinArrayAccessName(expr, accessName) && expr.args().size() == 2;
    const bool isBuiltinCountName = isSimpleCallName(expr, "count") && expr.args().size() == 1;
    const bool isBuiltinCapacityName =
        isSimpleCallName(expr, "capacity") && expr.args().size() == 1;
    const bool isBuiltinKeyValueContainsName =
        isKeyValueContainsHelperName(expr) && expr.args().size() == 2;
    const bool isBuiltinKeyValueTryAtName =
        isKeyValueTryAtHelperName(expr) && expr.args().size() == 2;
    const bool isBuiltinKeyValueInsertName =
        isSimpleCallName(expr, "insert") && expr.args().size() == 3;
    const bool isBuiltinCountLikeMethod =
        isBuiltinCountName || isBuiltinCapacityName || isArrayCountCall(expr) ||
        isStringCountCall(expr) || isVectorCapacityCall(expr) || isBuiltinAccessMethod ||
        isBuiltinKeyValueContainsName || isBuiltinKeyValueTryAtName || isBuiltinKeyValueInsertName;
    const Definition *callee = resolveMethodCallDefinition(expr);
    if (callee != nullptr) {
      if (expr.args().size() == 2 &&
          (isSimpleCallName(expr, "at") || isSimpleCallName(expr, "at_unsafe")) &&
          (callee->fullPath == rootCollectionMemberPath("vector", "at") ||
           callee->fullPath == rootCollectionMemberPath("vector", "at_unsafe") ||
           callee->fullPath == collection_helpers::kCanonicalVectorAt ||
           callee->fullPath == collection_helpers::kCanonicalVectorAtUnsafe) &&
          callee->statements.empty() && !callee->hasReturnStatement &&
          !callee->returnExpr.has_value()) {
        return InlineCallDispatchResult::NotHandled;
      }
      if (expr.args().size() == 1 && expr.args().front().kind() == Expr::Kind::Call &&
          callee->fullPath == canonicalKeyValueHelperPath("count")) {
        return InlineCallDispatchResult::NotHandled;
      }
      if (expr.args().size() == 1 && isInternalSoaMetadataHelperPath(callee->fullPath)) {
        return InlineCallDispatchResult::NotHandled;
      }
      const auto emitResult =
          emitResolvedInlineDefinitionCall(expr, callee, emitInlineDefinitionCall, error);
      if (emitResult == ResolvedInlineCallResult::Emitted) {
        return InlineCallDispatchResult::Emitted;
      }
      if (emitResult == ResolvedInlineCallResult::NoCallee) {
        return InlineCallDispatchResult::NotHandled;
      }
      return InlineCallDispatchResult::Error;
    }
    if (!isBuiltinCountLikeMethod) {
      return InlineCallDispatchResult::Error;
    }
    // TODO-5302 round 10: a builtin-access-shaped method call
    // (`isBuiltinAccessMethod`, e.g. `items.at(1)`) with no resolved
    // callee normally falls through past this point so a later stage that
    // has real `LocalMap`/`isCollectionAccessReceiverExpr` context (the
    // dispatch chain that calls the shared Impl directly, always with a
    // real classifier - see `tryEmitInlineCallDispatchWithLocals`) can
    // still resolve it. But this specific overload's own no-locals
    // `isCollectionAccessReceiverExpr` classifier is empty precisely
    // because every real caller uses a narrower overload/the shared Impl
    // directly with a real classifier instead (confirmed: no production
    // caller reaches this exact overload) - so when that classifier is
    // unset, no later stage this function could still hand off to exists
    // for the receiver-shape case, and continuing on would just clear a
    // real diagnostic before failing anyway. Fail fast and keep the
    // caller's existing diagnostic instead.
    if (isBuiltinAccessMethod && !isCollectionAccessReceiverExpr) {
      return InlineCallDispatchResult::Error;
    }
    error.clear();
  }

  {
    std::string builtinCollectionName;
    std::string rawName = expr.name();
    if (!rawName.empty() && rawName[0] == '/') {
      rawName = rawName.substr(rawName.rfind('/') + 1);
    }
    const bool isMonomorphized = rawName.find("__") != std::string::npos;
    if (!isMonomorphized && !expr.isMethodCall && directCallee == nullptr &&
        getBuiltinCollectionName(expr, builtinCollectionName)) {
      return InlineCallDispatchResult::NotHandled;
    }
  }
  if (const Definition *callee =
          directCallee != nullptr ? directCallee : resolveDefinitionCall(expr)) {
    if (expr.args().size() == 1 && isInternalSoaMetadataHelperPath(callee->fullPath)) {
      return InlineCallDispatchResult::NotHandled;
    }
    const auto emitResult =
        emitResolvedInlineDefinitionCall(expr, callee, emitInlineDefinitionCall, error);
    if (emitResult == ResolvedInlineCallResult::Emitted) {
      return InlineCallDispatchResult::Emitted;
    }
    if (emitResult == ResolvedInlineCallResult::NoCallee) {
      return InlineCallDispatchResult::NotHandled;
    }
    return InlineCallDispatchResult::Error;
  }

  const auto secondCountFallbackResult =
      tryEmitNonMethodCountFallback(expr,
                                    isArrayCountCall,
                                    isStringCountCall,
                                    resolveMethodCallDefinition,
                                    emitInlineDefinitionCall,
                                    error,
                                    isCollectionAccessReceiverExpr);
  if (secondCountFallbackResult == CountMethodFallbackResult::Emitted) {
    return InlineCallDispatchResult::Emitted;
  }
  if (secondCountFallbackResult == CountMethodFallbackResult::Error) {
    if (error.empty()) {
      error = "second count/access fallback failed without diagnostic: " + expr.name();
    }
    return InlineCallDispatchResult::Error;
  }

  return InlineCallDispatchResult::NotHandled;
}

// TODO-5304: the semanticProgram default of nullptr (see the declaration in
// IrLowererCallHelpers.h) exists only so unit tests can exercise this
// function's LocalMap-based dispatch logic in isolation from
// semantic-product plumbing - the sole production call site (in
// IrLowererLowerEmitExprTailDispatch.h) always supplies a real, non-null
// semantic product, since IrLowererLower.cpp hard-errors before lowering
// starts when one is absent.
InlineCallDispatchResult tryEmitInlineCallDispatchWithLocals(
    const Expr &expr,
    const LocalMap &localsIn,
    const std::function<bool(const Expr &, const LocalMap &)> &isArrayCountCallFn,
    const std::function<bool(const Expr &, const LocalMap &)> &isStringCountCallFn,
    const std::function<bool(const Expr &, const LocalMap &)> &isVectorCapacityCallFn,
    const std::function<const Definition *(const Expr &, const LocalMap &)>
        &resolveMethodCallDefinitionFn,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCallFnIn,
    const std::function<bool(const Expr &, const Definition &, const LocalMap &)>
        &emitInlineDefinitionCallFn,
    std::string &error,
    const SemanticProgram *semanticProgram,
    const std::function<LocalInfo::ValueKind(const Expr &, const LocalMap &)> &inferExprKind,
    const SemanticProductIndex *semanticIndex) {
  std::optional<SemanticProductIndex> ownedSemanticIndex;
  if (semanticProgram != nullptr && semanticIndex == nullptr) {
    ownedSemanticIndex = buildSemanticProductIndex(semanticProgram);
    semanticIndex = &*ownedSemanticIndex;
  }
  const SemanticProductIndex *const semanticIndexPtr =
      semanticProgram == nullptr ? nullptr : semanticIndex;
  const InlineDispatchServices services{isArrayCountCallFn,
                                        isStringCountCallFn,
                                        isVectorCapacityCallFn,
                                        resolveMethodCallDefinitionFn,
                                        resolveDefinitionCallFnIn,
                                        emitInlineDefinitionCallFn,
                                        inferExprKind};
  InlineCallDispatcher dispatcher(
      expr, localsIn, services, error, semanticProgram, semanticIndexPtr);
  return dispatcher.dispatch();
}

} // namespace primec::ir_lowerer
