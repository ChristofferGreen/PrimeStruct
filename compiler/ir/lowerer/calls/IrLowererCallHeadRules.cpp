#include "core/IrLowererFunctionEmitter.h"
#include "calls/IrLowererCallHeadRules.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <utility>

#include "core/IrLowererSharedTypes.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

bool isAccessLeaf(const std::string &leaf) {
  return leaf == "at" || leaf == "at_unsafe" || leaf == primec::collection_helpers::kAtRef ||
         leaf == primec::collection_helpers::kAtUnsafeRef;
}

// Whether the last path segment of `path` (without the suffix of a generated specialization) is an access helper.
bool accessLeafMatches(std::string path) {
  path = normalizeCollectionHelperPath(std::move(path));
  const size_t leafStart = path.find_last_of('/');
  std::string leaf = leafStart == std::string::npos ? path : path.substr(leafStart + 1);
  if (const size_t generatedSuffix = leaf.find("__"); generatedSuffix != std::string::npos) {
    leaf.erase(generatedSuffix);
  }
  return isAccessLeaf(leaf);
}

bool isVectorAccessPath(std::string path) {
  path = normalizeCollectionHelperPath(std::move(path));
  return path.rfind("/" + std::string("vector") + "/", 0) == 0 ||
         path.rfind(collectionMemberRoot("vector"), 0) == 0;
}

// Vector access helpers forwarding a helper-returned vector are only a struct mismatch when the helper actually
// yields a struct; a declared scalar/string return is a valid `count(...)` operand.
bool vectorAccessHelperYieldsValue(const CallHeadServices &s, const HirExprView &candidate) {
  const auto &adapters = s.callResolutionAdapters;
  HirDefinitionPtr accessCallee = s.resolveDefinitionCall(candidate);
  if (accessCallee == nullptr) {
    // Slash-method receivers (`wrapValues()./<helper>(i)`) do not resolve through resolveDefinitionCall; look the
    // explicit helper path up directly.
    for (const std::string &accessPath : {adapters.resolveExprPath(candidate), candidate.name()}) {
      auto accessIt = s.setupStage.defMap.find(accessPath);
      if (accessIt != s.setupStage.defMap.end() && accessIt->second != nullptr) {
        accessCallee = accessIt->second;
        break;
      }
    }
  }
  const auto &getReturnInfo = s.setupStage.inferenceSetupBootstrap.getReturnInfo;
  if (accessCallee == nullptr || !getReturnInfo) {
    return false;
  }
  ReturnInfo accessReturnInfo;
  return getReturnInfo(accessCallee->fullPath, accessReturnInfo) && !accessReturnInfo.returnsVoid &&
         !accessReturnInfo.returnsArray && !accessReturnInfo.isResult &&
         accessReturnInfo.kind != LocalInfo::ValueKind::Unknown;
}

// Whether `candidate` is an element access call (`wrapValues().at(i)`) on a call result: a wrapper returned the
// collection, so the element is a struct the wrapper's caller cannot read as a place.
bool isWrapperReturnedKeyValueAccessCall(const CallHeadServices &s,
                                         const HirExprView &candidate,
                                         const LocalMap &localsIn) {
  const auto &adapters = s.callResolutionAdapters;
  if (candidate.kind() != HirExprKind::Call || candidate.args().size() < 2 ||
      candidate.args().front().kind() != HirExprKind::Call) {
    return false;
  }
  // `holder.items[i]`: a field of a builtin vector or map is a place, not a wrapper call that returns one.
  if (candidate.args().front().isFieldAccess) {
    const auto fieldInfo =
        resolveArrayVectorAccessTargetInfo(candidate.args().front(), localsIn, {});
    if ((fieldInfo.isVectorTarget && !fieldInfo.isSoaVector && !fieldInfo.isArgsPackTarget) ||
        fieldInfo.isKeyValueTarget) {
      return false;
    }
  }
  std::string helperName;
  if (resolveKeyValueHelperAliasName(candidate, helperName)) {
    return isAccessLeaf(helperName);
  }
  if (isVectorAccessPath(candidate.name()) ||
      isVectorAccessPath(adapters.resolveExprPath(candidate))) {
    if (vectorAccessHelperYieldsValue(s, candidate)) {
      return false;
    }
  }
  if (accessLeafMatches(candidate.name()) ||
      accessLeafMatches(adapters.resolveExprPath(candidate))) {
    return true;
  }
  if (!candidate.namespacePrefix().empty()) {
    std::string scoped = candidate.namespacePrefix();
    if (!scoped.empty() && scoped.back() != '/') {
      scoped.push_back('/');
    }
    scoped += candidate.name();
    return accessLeafMatches(scoped);
  }
  return false;
}

// `at(index, values = v)`: the named `values` argument goes first, and the access is lowered in its plain order.
RuleResult tryReorderNamedAtAccess(const CallHeadServices &s,
                                   const HirExprView &expr,
                                   const LocalMap &localsIn) {
  if (expr.isMethodCall || expr.args().size() != 2 || expr.argNames().size() != 2 ||
      !expr.argNames()[0].has_value() || !expr.argNames()[1].has_value() ||
      *expr.argNames()[0] == "values" || *expr.argNames()[1] != "values") {
    return std::nullopt;
  }
  const std::string namedAccessResolvedPath = s.callResolutionAdapters.resolveExprPath(expr);
  const bool isNamedAtAccess =
      namedAccessResolvedPath == primec::soa_paths::collectionPath("vector", "at") ||
      namedAccessResolvedPath == primec::soa_paths::collectionPath("vector", "at_unsafe");
  if (!isNamedAtAccess) {
    return std::nullopt;
  }
  HirBuiltExpr reorderedExpr = expr.toExpr();
  std::swap(reorderedExpr.mutableArgs()[0], reorderedExpr.mutableArgs()[1]);
  std::swap(reorderedExpr.mutableArgNames()[0], reorderedExpr.mutableArgNames()[1]);
  return s.emitExpr(reorderedExpr, localsIn);
}

// A count or field read of an element a wrapper returned as a struct is not supported. An element of a builtin
// `vector<vector<T>>` field is an inline vector record, not a struct a wrapper returned.
RuleResult tryRejectWrapperReturnedAccess(const CallHeadServices &s,
                                          const HirExprView &expr,
                                          const LocalMap &localsIn) {
  if (expr.args().size() == 1 && !expr.isFieldAccess &&
      isWrapperReturnedKeyValueAccessCall(s, expr.args().front(), localsIn) &&
      !s.readsStatementVectorTemporary(expr.args().front(), localsIn) &&
      !isNestedBuiltinVectorElementAccess(expr.args().front(), localsIn)) {
    s.error = "struct parameter type mismatch";
    return false;
  }
  return std::nullopt;
}

bool isPlainWaitCall(const HirExprView &expr) {
  return !expr.isMethodCall && !expr.isFieldAccess && expr.transforms().empty() &&
         isSimpleCallName(expr, "wait") && !expr.hasBodyArguments && expr.bodyArguments().empty() &&
         expr.templateArgs().empty();
}

// `wait(task)`: the task handle's own read waits.
RuleResult
tryEmitSingleWait(const CallHeadServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  if (!isPlainWaitCall(expr) || expr.args().size() != 1) {
    return std::nullopt;
  }
  return s.emitExpr(expr.args().front(), localsIn);
}

// A multi-wait that is still a call waits tasks without results (one with results is a tuple constructor by now):
// each handle in order, and the last wait's 0 is the call's value, which its statement pops.
RuleResult
tryEmitMultiWait(const CallHeadServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  if (!isPlainWaitCall(expr) || expr.args().size() <= 1) {
    return std::nullopt;
  }
  for (size_t argIndex = 0; argIndex < expr.args().size(); ++argIndex) {
    if (!s.emitExpr(expr.args()[argIndex], localsIn)) {
      return false;
    }
    if (argIndex + 1 < expr.args().size()) {
      IrLowererFunctionEmitter(s.setupStage.function.instructions).emit(IrOpcode::Pop, 0);
    }
  }
  return true;
}

RuleResult
tryEmitPick(const CallHeadServices &s, const HirExprView &expr, const LocalMap &localsIn) {
  const auto pickExprResult = s.sumHelpers.tryEmitPickExpr(expr, localsIn);
  if (pickExprResult == LoweredSumPickEmitResult::Error) {
    return false;
  }
  if (pickExprResult == LoweredSumPickEmitResult::Emitted) {
    return true;
  }
  return std::nullopt;
}

RuleResult tryEmitSumConstructor(const CallHeadServices &s,
                                 const HirExprView &expr,
                                 const LocalMap &localsIn) {
  if (expr.isMethodCall || expr.isFieldAccess) {
    return std::nullopt;
  }
  if (s.sumHelpers.resolveSumDefinitionForTypeText(expr.name(), expr.namespacePrefix()) ==
      nullptr) {
    return std::nullopt;
  }
  return s.sumHelpers.tryEmitLoweredSumConstructorExpr(expr, localsIn);
}

} // namespace

std::optional<bool> tryEmitCallHeadRule(const CallHeadServices &services,
                                        const HirExprView &expr,
                                        const LocalMap &localsIn) {
  using Rule = RuleResult (*)(const CallHeadServices &, const HirExprView &, const LocalMap &);
  static constexpr Rule Rules[] = {tryReorderNamedAtAccess,
                                   tryRejectWrapperReturnedAccess,
                                   tryEmitSingleWait,
                                   tryEmitMultiWait,
                                   tryEmitPick,
                                   tryEmitSumConstructor};
  for (const Rule rule : Rules) {
    if (const RuleResult result = rule(services, expr, localsIn); result.has_value()) {
      return result;
    }
  }
  return std::nullopt;
}

std::optional<bool> tryEmitKeyValueHelperAlias(const CallHeadServices &s,
                                               const HirExprView &expr,
                                               const LocalMap &localsIn) {
  if (expr.isMethodCall || expr.args().empty()) {
    return std::nullopt;
  }
  std::string canonicalKeyValueHelperName;
  if (!(resolveKeyValueHelperAliasName(expr, canonicalKeyValueHelperName) &&
        s.resolveDefinitionCall(expr) == nullptr &&
        (canonicalKeyValueHelperName == "count" || canonicalKeyValueHelperName == "contains" ||
         canonicalKeyValueHelperName == "tryAt" ||
         primec::collection_helpers::isInsertHelperName(canonicalKeyValueHelperName)) &&
        ((expr.name().find('/') != std::string::npos) || !expr.namespacePrefix().empty() ||
         !expr.templateArgs().empty()))) {
    return std::nullopt;
  }
  HirBuiltExpr rewrittenExpr = expr.toExpr();
  rewrittenExpr.setName(canonicalKeyValueHelperName);
  rewrittenExpr.mutableNamespacePrefix().clear();
  rewrittenExpr.mutableTemplateArgs().clear();
  return s.emitExpr(rewrittenExpr, localsIn);
}

} // namespace primec::ir_lowerer
