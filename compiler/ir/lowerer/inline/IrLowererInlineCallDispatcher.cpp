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
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/ast/AstCallPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/StdlibSurfaceRegistry.h"

namespace primec::ir_lowerer {
using namespace inline_native_call_dispatch_file_local;

const InlineCallDispatcher::Rule InlineCallDispatcher::Rules[] = {
    &InlineCallDispatcher::ruleStringCountMethod,
    &InlineCallDispatcher::ruleBuiltinCountCall,
    &InlineCallDispatcher::ruleBarePreferredKeyValueHelper,
    &InlineCallDispatcher::ruleVectorCountCapacityCall,
    &InlineCallDispatcher::ruleVectorElementAccessCall,
    &InlineCallDispatcher::ruleExperimentalVectorConstructor,
    &InlineCallDispatcher::ruleCanonicalKeyValueHelperCall,
    &InlineCallDispatcher::ruleKeyValueAccessAlias,
    &InlineCallDispatcher::ruleArgsPackAccess,
    &InlineCallDispatcher::ruleVectorMutatorCallForm,
    &InlineCallDispatcher::ruleSoaMetadataMethod,
    &InlineCallDispatcher::ruleDeferredVectorMutator,
    &InlineCallDispatcher::ruleVectorReturningCallHelper,
    &InlineCallDispatcher::ruleVectorReturningMethodAccess,
    &InlineCallDispatcher::ruleVectorMethodAccessOverride,
    &InlineCallDispatcher::ruleVectorReturningMutatorMethod,
    &InlineCallDispatcher::ruleVectorMethodCountCapacity,
    &InlineCallDispatcher::rulePublishedKeyValueLocalAccess,
    &InlineCallDispatcher::ruleKeyValueAccessHelper,
};

InlineCallDispatcher::InlineCallDispatcher(const Expr &exprIn,
                                           const LocalMap &localsInIn,
                                           const InlineDispatchServices &services,
                                           std::string &errorIn,
                                           const SemanticProgram *semanticProgramIn,
                                           const SemanticProductIndex *semanticIndexPtrIn)
    : expr(exprIn), localsIn(localsInIn), isArrayCountCallFn(services.isArrayCountCallFn),
      isStringCountCallFn(services.isStringCountCallFn),
      isVectorCapacityCallFn(services.isVectorCapacityCallFn),
      resolveMethodCallDefinitionFn(services.resolveMethodCallDefinitionFn),
      resolveDefinitionCallFnIn(services.resolveDefinitionCallFnIn),
      emitInlineDefinitionCallFn(services.emitInlineDefinitionCallFn),
      inferExprKind(services.inferExprKind), error(errorIn), semanticProgram(semanticProgramIn),
      semanticIndexPtr(semanticIndexPtrIn),
      targets(localsInIn, semanticProgramIn, semanticIndexPtrIn) {
}

InlineCallDispatchResult InlineCallDispatcher::dispatch() {
  for (const Rule rule : Rules) {
    if (const RuleResult result = (this->*rule)(); result.has_value()) {
      return *result;
    }
  }
  return requireLoweredMethodTarget(emitWithCountFallbacks());
}

// TODO-5311: a bare `at(text, index)` / `at_unsafe(text, index)` on a
// string receiver is builtin string indexing, never a key/value helper
// call. The semantic product still labels every bare `at` with the
// canonical /std/collections/map/at helper family, and the direct-helper
// resolver falls back to *any* generated specialization of that family
// in defMap. Once a program instantiates a string-keyed map (e.g.
// /std/collections/map/at<string, V>), the bare `at(self, index)` calls
// inside /string/equal were routed onto that specialization and failed
// with "struct parameter type mismatch". Drop key/value helper callees
// for string receivers so the builtin string-access path handles them,
// exactly as it already does when no such specialization exists.
bool InlineCallDispatcher::isStringReceiverBareAccessCall(const Expr &callExpr) {
  if (callExpr.kind() != Expr::Kind::Call || callExpr.isMethodCall || callExpr.args().size() != 2 ||
      !callExpr.namespacePrefix().empty() ||
      !(isSimpleCallName(callExpr, "at") || isSimpleCallName(callExpr, "at_unsafe"))) {
    return false;
  }
  const Expr &receiver = callExpr.args().front();
  if (receiver.kind() == Expr::Kind::StringLiteral) {
    return true;
  }
  const SemanticStringAccessTargetKind semanticKind =
      classifyAccessTargetSemanticStringKind(receiver, semanticProgram, semanticIndexPtr);
  if (semanticKind != SemanticStringAccessTargetKind::Unknown) {
    return semanticKind == SemanticStringAccessTargetKind::String;
  }
  if (receiver.kind() != Expr::Kind::Name) {
    return false;
  }
  const auto localIt = localsIn.find(receiver.name());
  return localIt != localsIn.end() && localIt->second.kind == LocalInfo::Kind::Value &&
         localIt->second.valueKind == LocalInfo::ValueKind::String &&
         localIt->second.structTypeName.empty();
}

const Definition *InlineCallDispatcher::resolveDefinitionCallFn(const Expr &callExpr) {
  const Definition *callee =
      resolveDefinitionCallFnIn ? resolveDefinitionCallFnIn(callExpr) : nullptr;
  std::string keyValueHelperName;
  if (callee != nullptr &&
      resolvePublishedInlineKeyValueHelperName(callee->fullPath, keyValueHelperName) &&
      isStringReceiverBareAccessCall(callExpr)) {
    return nullptr;
  }
  return callee;
}

bool InlineCallDispatcher::emitCanonicalInlineDefinitionCall(const Expr &callExpr,
                                                             const Definition &callee) {
  bool emitted = false;
  if (isTypeNamespaceMethodCallForInlineEmit(callExpr, callee, localsIn)) {
    const Expr directCallExpr = makeInlineEmitDirectTypeNamespaceCall(callExpr, callee);
    emitted = emitInlineDefinitionCallFn(directCallExpr, callee, localsIn);
  } else {
    emitted = emitInlineDefinitionCallFn(callExpr, callee, localsIn);
  }
  if (!emitted && error.empty()) {
    error = "canonical inline definition call failed without diagnostic: " + callee.fullPath;
  }
  return emitted;
}

bool InlineCallDispatcher::isCollectionAccessReceiverExpr(const Expr &receiverExpr) {
  if (receiverExpr.kind() == Expr::Kind::StringLiteral) {
    return true;
  }
  if (receiverExpr.kind() == Expr::Kind::Name) {
    if (resolveKeyValueTargetInfo(receiverExpr).isKeyValueTarget) {
      return true;
    }
    const InlineCollectionAccessTargetFact semanticFact =
        targets.classifyInlineCollectionAccessTargetFromSemanticFacts(receiverExpr);
    if (semanticFact == InlineCollectionAccessTargetFact::CollectionAccess) {
      return true;
    }
    if (semanticFact == InlineCollectionAccessTargetFact::NonCollectionAccess) {
      return false;
    }
    const LocalInfo::ValueKind inferredReceiverKind =
        inferExprKind ? inferExprKind(receiverExpr, localsIn) : LocalInfo::ValueKind::Unknown;
    if (inferredReceiverKind == LocalInfo::ValueKind::String) {
      return true;
    }
    auto it = localsIn.find(receiverExpr.name());
    if (it == localsIn.end()) {
      return false;
    }
    const LocalInfo &info = it->second;
    if (info.isArgsPack) {
      return false;
    }
    if (info.kind == LocalInfo::Kind::Array || info.kind == LocalInfo::Kind::Vector ||
        (info.kind == LocalInfo::Kind::Value &&
         (isCollectionVectorRecordPath(info.structTypeName) || !info.structTypeName.empty()))) {
      return true;
    }
    if (info.kind == LocalInfo::Kind::Reference &&
        (info.referenceToArray || info.referenceToVector || !info.structTypeName.empty())) {
      return true;
    }
    if (info.kind == LocalInfo::Kind::Pointer &&
        (info.pointerToArray || info.pointerToVector || !info.structTypeName.empty() ||
         info.pointerToBuffer)) {
      return true;
    }
    if (inferredReceiverKind != LocalInfo::ValueKind::Unknown) {
      return false;
    }
    return info.valueKind == LocalInfo::ValueKind::String;
  }
  if (receiverExpr.kind() != Expr::Kind::Call || receiverExpr.isBinding) {
    return false;
  }
  std::string keyValueHelperName;
  if (resolveKeyValueHelperAliasName(receiverExpr, keyValueHelperName) &&
      (keyValueHelperName == "at" || keyValueHelperName == "at_unsafe" ||
       keyValueHelperName == "tryAt" || keyValueHelperName == "contains") &&
      receiverExpr.args().size() == 2) {
    return false;
  }
  if (resolveKeyValueTargetInfo(receiverExpr).isKeyValueTarget) {
    return true;
  }
  const InlineCollectionAccessTargetFact semanticFact =
      targets.classifyInlineCollectionAccessTargetFromSemanticFacts(receiverExpr);
  if (semanticFact == InlineCollectionAccessTargetFact::CollectionAccess) {
    return true;
  }
  if (semanticFact == InlineCollectionAccessTargetFact::NonCollectionAccess) {
    return false;
  }
  const auto arrayVectorTargetInfo = resolveArrayVectorAccessTargetInfo(
      receiverExpr, localsIn, {}, semanticProgram, semanticIndexPtr);
  if (arrayVectorTargetInfo.isArrayOrVectorTarget) {
    return true;
  }
  std::string collectionName;
  if (getBuiltinCollectionName(receiverExpr, collectionName)) {
    return collectionName == "array" || collectionName == "vector" || collectionName == "map" ||
           collectionName == "string";
  }
  const Definition *receiverDef = resolveDefinitionCallFn(receiverExpr);
  if (receiverDef == nullptr) {
    return false;
  }
  std::vector<std::string> collectionArgs;
  if (inferDeclaredReturnCollection(*receiverDef, collectionName, collectionArgs)) {
    return collectionName == "array" || collectionName == "vector" || collectionName == "map" ||
           collectionName == "string";
  }
  return false;
}

const Definition *InlineCallDispatcher::resolveInlineMethodCallee(const Expr &callExpr) {
  const Definition *callee = resolveMethodCallDefinitionFn(callExpr, localsIn);
  if (callee != nullptr && callExpr.isMethodCall && callExpr.args().size() == 1 &&
      isInternalSoaMetadataHelperPath(callee->fullPath)) {
    return static_cast<const Definition *>(nullptr);
  }
  if (callee == nullptr && callExpr.isMethodCall && semanticProgram != nullptr) {
    const std::string semanticTarget =
        findSemanticProductMethodCallTarget(semanticProgram, callExpr);
    if (semanticTarget == collection_helpers::kRootedStringCount) {
      Expr directCall = callExpr;
      directCall.isMethodCall = false;
      directCall.isFieldAccess = false;
      directCall.mutableNamespacePrefix().clear();
      directCall.setName(semanticTarget);
      directCall.semanticNodeId = 0;
      callee = resolveDefinitionCallFn(directCall);
    }
  }
  return callee;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleStringCountMethod() {
  const bool isSemanticStringCountMethod =
      expr.isMethodCall && expr.args().size() == 1 && semanticProgram != nullptr &&
      findSemanticProductMethodCallTarget(semanticProgram, expr) ==
          collection_helpers::kRootedStringCount;
  if (expr.isMethodCall && expr.args().size() == 1 &&
      (isStringCountCallFn(expr, localsIn) || isSemanticStringCountMethod)) {
    const Definition *stringCountCallee = resolveMethodCallDefinitionFn(expr, localsIn);
    if (stringCountCallee == nullptr) {
      Expr directStringCountExpr = expr;
      directStringCountExpr.isMethodCall = false;
      directStringCountExpr.isFieldAccess = false;
      directStringCountExpr.mutableNamespacePrefix().clear();
      directStringCountExpr.setName(collection_helpers::kRootedStringCount);
      directStringCountExpr.semanticNodeId = 0;
      stringCountCallee = resolveDefinitionCallFn(directStringCountExpr);
    }
    if (stringCountCallee != nullptr &&
        stringCountCallee->fullPath == collection_helpers::kRootedStringCount) {
      Expr directStringCountExpr = expr;
      directStringCountExpr.isMethodCall = false;
      directStringCountExpr.isFieldAccess = false;
      directStringCountExpr.mutableNamespacePrefix().clear();
      directStringCountExpr.setName(collection_helpers::kRootedStringCount);
      directStringCountExpr.semanticNodeId = 0;
      return emitCanonicalInlineDefinitionCall(directStringCountExpr, *stringCountCallee)
                 ? InlineCallDispatchResult::Emitted
                 : InlineCallDispatchResult::Error;
    }
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleBuiltinCountCall() {
  if (isArrayCountCallFn(expr, localsIn) || isStringCountCallFn(expr, localsIn) ||
      isVectorCapacityCallFn(expr, localsIn)) {
    return InlineCallDispatchResult::NotHandled;
  }
  return std::nullopt;
}

std::optional<InlineCallDispatchResult> InlineCallDispatcher::ruleArgsPackAccess() {
  if (expr.isMethodCall) {
    return std::nullopt;
  }
  std::string accessName;
  if (getBuiltinArrayAccessName(expr, accessName) && expr.args().size() == 2) {
    const auto targetInfo = resolveArrayVectorAccessTargetInfo(
        expr.args().front(), localsIn, {}, semanticProgram, semanticIndexPtr);
    if (targetInfo.isArgsPackTarget) {
      return InlineCallDispatchResult::NotHandled;
    }
  }
  return std::nullopt;
}

InlineCallDispatchResult InlineCallDispatcher::emitWithCountFallbacks() {
  return tryEmitInlineCallWithCountFallbacksImpl(
      expr,
      [&](const Expr &callExpr) { return isArrayCountCallFn(callExpr, localsIn); },
      [&](const Expr &callExpr) { return isStringCountCallFn(callExpr, localsIn); },
      [&](const Expr &callExpr) { return isVectorCapacityCallFn(callExpr, localsIn); },
      [&](const Expr &receiverExpr) { return targets.isRawBuiltinSoaVectorTarget(receiverExpr); },
      [&](const Expr &receiverExpr) { return isCollectionAccessReceiverExpr(receiverExpr); },
      [&](const Expr &callExpr) { return resolveInlineMethodCallee(callExpr); },
      [&](const Expr &callExpr) { return resolveDefinitionCallFn(callExpr); },
      [&](const Expr &callExpr, const Definition &callee) {
        return emitCanonicalInlineDefinitionCall(callExpr, callee);
      },
      error);
}

InlineCallDispatchResult
InlineCallDispatcher::requireLoweredMethodTarget(InlineCallDispatchResult inlineResult) {
  if (inlineResult == InlineCallDispatchResult::NotHandled && expr.isMethodCall &&
      semanticProgram != nullptr) {
    const std::string semanticTarget = findSemanticProductMethodCallTarget(semanticProgram, expr);
    if (!semanticTarget.empty()) {
      if (isBuiltinClassifiedMethodCallTarget(semanticTarget, expr)) {
        return inlineResult;
      }
      error = "semantic-product method-call target missing lowered definition: " + semanticTarget;
      return InlineCallDispatchResult::Error;
    }
  }
  return inlineResult;
}

} // namespace primec::ir_lowerer
