#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>

#include "calls/IrLowererCallHelpers.h"
#include "inline/IrLowererInlineTargetClassifier.h"

namespace primec::ir_lowerer {

// The count and method fallbacks that finish an inline call dispatch (IrLowererInlineNativeCallDispatch.cpp).
InlineCallDispatchResult tryEmitInlineCallWithCountFallbacksImpl(
    const HirExprView &expr,
    const std::function<bool(const HirExprView &)> &isArrayCountCall,
    const std::function<bool(const HirExprView &)> &isStringCountCall,
    const std::function<bool(const HirExprView &)> &isVectorCapacityCall,
    const std::function<bool(const HirExprView &)> &isSoaVectorReceiverExpr,
    const std::function<bool(const HirExprView &)> &isCollectionAccessReceiverExpr,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveMethodCallDefinition,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const HirExprView &, const HirDefinitionView &)>
        &emitInlineDefinitionCall,
    std::string &error);

// The queries and emitters an inline call dispatch calls back into.
struct InlineDispatchServices {
  const std::function<bool(const HirExprView &, const LocalMap &)> &isArrayCountCallFn;
  const std::function<bool(const HirExprView &, const LocalMap &)> &isStringCountCallFn;
  const std::function<bool(const HirExprView &, const LocalMap &)> &isVectorCapacityCallFn;
  const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      &resolveMethodCallDefinitionFn;
  const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCallFnIn;
  const std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &)>
      &emitInlineDefinitionCallFn;
  const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind;
};

// Decides how one call is emitted inline: an ordered list of rules, each of which either settles the call
// (emitted, builtin, or an error) or passes it on; the count fallbacks end the list. The rules live in
// IrLowererInlineCallDispatcher.cpp (counts and the entry), IrLowererInlineDispatchKeyValueRules.cpp (key-value
// helpers) and IrLowererInlineDispatchVectorRules.cpp (vector helpers and mutators).
class InlineCallDispatcher {
public:
  InlineCallDispatcher(const HirExprView &exprIn,
                       const LocalMap &localsInIn,
                       const InlineDispatchServices &services,
                       std::string &errorIn);

  InlineCallDispatchResult dispatch();

private:
  using RuleResult = std::optional<InlineCallDispatchResult>;
  using Rule = RuleResult (InlineCallDispatcher::*)();
  static const Rule Rules[];

  const HirExprView expr;
  const LocalMap &localsIn;
  const std::function<bool(const HirExprView &, const LocalMap &)> &isArrayCountCallFn;
  const std::function<bool(const HirExprView &, const LocalMap &)> &isStringCountCallFn;
  const std::function<bool(const HirExprView &, const LocalMap &)> &isVectorCapacityCallFn;
  const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      &resolveMethodCallDefinitionFn;
  const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCallFnIn;
  const std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &)>
      &emitInlineDefinitionCallFn;
  const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind;
  std::string &error;
  InlineTargetClassifier targets;
  // Set by the call form of a vector mutator whose receiver is a call returning a vector.
  bool deferVectorReturningMutatorCall = false;

  // Helpers.
  bool isStringReceiverBareAccessCall(const HirExprView &callExpr);
  HirDefinitionPtr resolveDefinitionCallFn(const HirExprView &callExpr);
  bool emitCanonicalInlineDefinitionCall(const HirExprView &callExpr,
                                         const HirDefinitionView &callee);
  bool isCollectionAccessReceiverExpr(const HirExprView &receiverExpr);
  HirDefinitionPtr resolveInlineMethodCallee(const HirExprView &callExpr);
  InlineCallDispatchResult emitWithCountFallbacks();
  InlineCallDispatchResult requireLoweredMethodTarget(InlineCallDispatchResult inlineResult);
  bool inferCallKeyValueTargetInfo(const HirExprView &targetExpr,
                                   CollectionPairTypeInfo &targetInfoOut);
  bool isPublishedKeyValueLocalName(const HirExprView &receiverExpr);
  bool isRewrittenSlashMethodKeyValueAccess();
  CollectionPairTypeInfo resolveKeyValueTargetInfo(const HirExprView &targetExpr);
  bool isVectorReturningCallTarget(const HirExprView &receiverExpr);
  bool isVectorMutatorCallName(const HirExprView &callExpr);
  InlineCallDispatchResult tryEmitVectorMutatorCallFormExpr();

  // The rules, in the order they run.
  // A count method on a string resolves to the rooted string count helper.
  std::optional<InlineCallDispatchResult> ruleStringCountMethod();
  // Array and string counts and vector capacity are builtin.
  std::optional<InlineCallDispatchResult> ruleBuiltinCountCall();
  // An access into an args pack is builtin.
  std::optional<InlineCallDispatchResult> ruleArgsPackAccess();
  // A bare key-value helper whose canonical definition the semantic product prefers.
  std::optional<InlineCallDispatchResult> ruleBarePreferredKeyValueHelper();
  // A canonical std key-value helper call is emitted, or left builtin, by the kind of its receiver.
  std::optional<InlineCallDispatchResult> ruleCanonicalKeyValueHelperCall();
  // A key-value `at`/`at_unsafe` through an alias or a method form is the canonical helper.
  std::optional<InlineCallDispatchResult> ruleKeyValueAccessAlias();
  // An at or at_unsafe on a published key-value local stays builtin.
  std::optional<InlineCallDispatchResult> rulePublishedKeyValueLocalAccess();
  // A key-value access helper call stays builtin.
  std::optional<InlineCallDispatchResult> ruleKeyValueAccessHelper();
  // A count or capacity call of a vector stays builtin.
  std::optional<InlineCallDispatchResult> ruleVectorCountCapacityCall();
  // An at or at_unsafe call of a vector: a concrete user override wins, the stdlib helper stays builtin.
  std::optional<InlineCallDispatchResult> ruleVectorElementAccessCall();
  // The experimental vector constructor alias is the canonical vector constructor.
  std::optional<InlineCallDispatchResult> ruleExperimentalVectorConstructor();
  // A mutator called in call form is emitted as the method of its receiver.
  std::optional<InlineCallDispatchResult> ruleVectorMutatorCallForm();
  // The field_count and field_capacity of a vector or soa metadata view stay builtin.
  std::optional<InlineCallDispatchResult> ruleSoaMetadataMethod();
  // A mutator whose receiver is a call returning a vector was deferred by the call form rule.
  std::optional<InlineCallDispatchResult> ruleDeferredVectorMutator();
  // count, capacity, at and at_unsafe of a call returning a vector stay builtin.
  std::optional<InlineCallDispatchResult> ruleVectorReturningCallHelper();
  // The at and at_unsafe methods of a call returning a vector stay builtin.
  std::optional<InlineCallDispatchResult> ruleVectorReturningMethodAccess();
  // The at and at_unsafe methods of a vector: an override definition is emitted, else the access is builtin.
  std::optional<InlineCallDispatchResult> ruleVectorMethodAccessOverride();
  // A mutator method on a call returning a vector stays builtin.
  std::optional<InlineCallDispatchResult> ruleVectorReturningMutatorMethod();
  // The count and capacity methods of a vector stay builtin unless the capacity definition is wrong for them.
  std::optional<InlineCallDispatchResult> ruleVectorMethodCountCapacity();
};

} // namespace primec::ir_lowerer
