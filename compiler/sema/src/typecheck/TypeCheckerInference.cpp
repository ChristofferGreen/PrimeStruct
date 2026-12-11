#include "typecheck/TypeCheckerInference.h"

#include "ownership/BorrowChecker.h"
#include "typecheck/NameResolver.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/BuiltinGenericTypes.h"
#include "primec/support/CollectionHelperNames.h"

#include <cstdint>
#include <functional>
#include <string_view>
#include <utility>

namespace primec::semantics {

bool TypeCheckerInference::inferQuerySnapshotData(
    const std::vector<ParameterInfo> &defParams,
    const std::unordered_map<std::string, BindingInfo> &activeLocals,
    const Expr &expr,
    QuerySnapshotData &out) {
  out = {};

  auto bindingTypeText = [](const BindingInfo &binding) {
    if (binding.typeName.empty()) {
      return std::string{};
    }
    if (binding.typeTemplateArg.empty()) {
      return binding.typeName;
    }
    return binding.typeName + "<" + binding.typeTemplateArg + ">";
  };

  auto withPreservedError = [&](const std::function<bool()> &fn) {
    return diagnostics_.runWithPreservedDiagnostic(fn);
  };

  CallSnapshotData callData;
  if (inferCallSnapshotData(defParams, activeLocals, expr, callData)) {
    out.resolvedPath = std::move(callData.resolvedPath);
    out.binding = std::move(callData.binding);
  }

  out.typeText = bindingTypeText(out.binding);
  if (out.typeText.empty()) {
    withPreservedError(
        [&]() { return inferQueryExprTypeText(expr, defParams, activeLocals, out.typeText); });
  }

  if (!out.binding.typeName.empty()) {
    if (!resolveResultTypeFromTypeName(out.typeText, out.resultInfo) || !out.resultInfo.isResult) {
      out.resultInfo = {};
    }
  } else if (!(withPreservedError([&]() {
                 return resolveResultTypeForExpr(expr, defParams, activeLocals, out.resultInfo);
               }) &&
               out.resultInfo.isResult)) {
    out.resultInfo = {};
  }

  const bool receiverQueryCandidate =
      expr.kind() == Expr::Kind::Call && !expr.args().empty() && !out.resolvedPath.empty() &&
      (expr.isMethodCall || out.resolvedPath.rfind("/std/collections/", 0) == 0 ||
       collection_helpers::isRootedArrayPath(out.resolvedPath));
  if (receiverQueryCandidate) {
    const Expr &receiverExpr = expr.args().front();
    if (receiverExpr.kind() == Expr::Kind::Name) {
      if (const BindingInfo *boundReceiver =
              findBinding(defParams, activeLocals, receiverExpr.name());
          boundReceiver != nullptr) {
        out.receiverBinding = *boundReceiver;
      }
    }
    if (out.receiverBinding.typeName.empty() && expr.isMethodCall &&
        !(withPreservedError([&]() {
            return inferBindingTypeFromInitializer(
                receiverExpr, defParams, activeLocals, out.receiverBinding);
          }) &&
          !out.receiverBinding.typeName.empty())) {
      out.receiverBinding = {};
    }
  }

  return !out.resolvedPath.empty() || !out.typeText.empty() || !out.binding.typeName.empty() ||
         out.resultInfo.isResult || !out.receiverBinding.typeName.empty();
}

namespace {

void mixHash(uint64_t &hash, uint64_t value) {
  hash ^= value + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
}

void mixHash(uint64_t &hash, std::string_view text) {
  mixHash(hash, static_cast<uint64_t>(std::hash<std::string_view>{}(text)));
}

uint64_t bindingFingerprint(const BindingInfo &binding) {
  uint64_t hash = 0;
  mixHash(hash, binding.typeName);
  mixHash(hash, binding.typeTemplateArg);
  mixHash(hash, binding.typeCapabilityArg);
  mixHash(hash, binding.referenceRoot);
  mixHash(hash,
          static_cast<uint64_t>(binding.isMutable) |
              (static_cast<uint64_t>(binding.isEntryArgString) << 1) |
              (static_cast<uint64_t>(binding.isUnsafeReference) << 2) |
              (static_cast<uint64_t>(binding.isInferredKeyValueConstructorResult) << 3));
  return hash;
}

} // namespace

uint64_t TypeCheckerInference::snapshotEnvironmentHash(
    const std::vector<ParameterInfo> &defParams,
    const std::unordered_map<std::string, BindingInfo> &activeLocals) const {
  uint64_t environment = defParams.size();
  for (const ParameterInfo &param : defParams) {
    mixHash(environment, param.name);
    mixHash(environment, bindingFingerprint(param.binding));
    mixHash(environment,
            static_cast<uint64_t>(reinterpret_cast<std::uintptr_t>(param.defaultExpr)));
  }
  // Order-independent combination: the local map's iteration order is not
  // part of its content.
  uint64_t localsHash = activeLocals.size();
  for (const auto &[name, binding] : activeLocals) {
    uint64_t entry = 0;
    mixHash(entry, name);
    mixHash(entry, bindingFingerprint(binding));
    localsHash += entry * 0x9e3779b97f4a7c15ULL;
  }
  mixHash(environment, localsHash);
  return environment;
}

// TODO-5382: inside a CallSnapshotMemoScope (semantic-product publication, AST
// stable) the answer is memoized per expression and environment fingerprint;
// the same call is otherwise re-inferred once per enclosing call and per
// snapshot pass.
bool TypeCheckerInference::inferCallSnapshotData(
    const std::vector<ParameterInfo> &defParams,
    const std::unordered_map<std::string, BindingInfo> &activeLocals,
    const Expr &expr,
    CallSnapshotData &out) {
  if (callSnapshotMemoDepth_ == 0) {
    return inferCallSnapshotDataUncached(defParams, activeLocals, expr, out);
  }
  CallSnapshotMemoKey key;
  key.expr = &expr;
  key.definitionOwner = diagnostics_.currentDefinition();
  key.executionOwner = diagnostics_.currentExecution();
  key.environmentHash = snapshotEnvironmentHash(defParams, activeLocals);
  if (const auto it = callSnapshotMemo_.find(key); it != callSnapshotMemo_.end()) {
    out = it->second.data;
    return it->second.ok;
  }
  const bool ok = inferCallSnapshotDataUncached(defParams, activeLocals, expr, out);
  callSnapshotMemo_.emplace(key, CallSnapshotMemoEntry{ok, out});
  return ok;
}

bool TypeCheckerInference::inferCallSnapshotDataUncached(
    const std::vector<ParameterInfo> &defParams,
    const std::unordered_map<std::string, BindingInfo> &activeLocals,
    const Expr &expr,
    CallSnapshotData &out) {
  out = {};

  auto withPreservedError = [&](const std::function<bool()> &fn) {
    return diagnostics_.runWithPreservedDiagnostic(fn);
  };

  if (borrowChecker_.isTaskWaitExpr(expr)) {
    BindingInfo waitBinding;
    if (borrowChecker_.inferTaskWaitBinding(expr, defParams, activeLocals, waitBinding)) {
      out.resolvedPath = "/task/wait";
      out.binding = std::move(waitBinding);
      return true;
    }
  }
  if (borrowChecker_.isTaskSpawnExpr(expr)) {
    BindingInfo taskBinding;
    if (borrowChecker_.inferTaskSpawnBinding(expr, defParams, activeLocals, taskBinding)) {
      out.resolvedPath = "/task/spawn";
      out.binding = std::move(taskBinding);
      return true;
    }
  }

  std::string userStructAccessPath;
  if (withPreservedError([&]() {
        return nameResolver_.resolveUserStructOwnAccessHelperCallPath(
            defParams, activeLocals, expr, userStructAccessPath);
      })) {
    out.resolvedPath = std::move(userStructAccessPath);
  } else {
    out.resolvedPath = nameResolver_.preferredCollectionHelperResolvedPath(expr);
  }
  if (out.resolvedPath.empty() && expr.kind() == Expr::Kind::Call && !expr.isMethodCall &&
      expr.args().size() == 1 &&
      (nameResolver_.isUnqualifiedCollectionBuiltinName(expr, "count") ||
       nameResolver_.isUnqualifiedCollectionBuiltinName(expr, "capacity"))) {
    std::string resolvedCollectionMethodPath;
    if (withPreservedError([&]() {
          return nameResolver_.resolveVectorHelperMethodTarget(defParams,
                                                               activeLocals,
                                                               expr.args().front(),
                                                               expr.name(),
                                                               resolvedCollectionMethodPath);
        }) &&
        !resolvedCollectionMethodPath.empty()) {
      out.resolvedPath = std::move(resolvedCollectionMethodPath);
    }
  }
  if (out.resolvedPath.empty() && !(expr.kind() == Expr::Kind::Call && expr.isMethodCall)) {
    out.resolvedPath = nameResolver_.resolveCalleePath(expr);
  }
  if (expr.kind() == Expr::Kind::Call && expr.isMethodCall && !expr.args().empty()) {
    std::string resolvedMethodPath;
    bool isBuiltinMethod = false;
    if (withPreservedError([&]() {
          return nameResolver_.resolveMethodTarget(defParams,
                                                   activeLocals,
                                                   expr.namespacePrefix(),
                                                   expr.args().front(),
                                                   expr.name(),
                                                   resolvedMethodPath,
                                                   isBuiltinMethod);
        }) &&
        !resolvedMethodPath.empty()) {
      out.resolvedPath = std::move(resolvedMethodPath);
    }
  }
  if (!out.resolvedPath.empty()) {
    const std::string concreteResolvedPath =
        nameResolver_.resolveExprConcreteCallPath(defParams, activeLocals, expr, out.resolvedPath);
    if (!concreteResolvedPath.empty()) {
      out.resolvedPath = concreteResolvedPath;
    }
    std::string canonicalResolvedPath = out.resolvedPath;
    if (const size_t suffix = canonicalResolvedPath.find("__t");
        suffix != std::string::npos &&
        canonicalResolvedPath.find('/', suffix) == std::string::npos) {
      canonicalResolvedPath.erase(suffix);
    }
    // Shadow precedence (docs/architecture/CompatPathResolutionConsolidation.md, D5): a
    // same-path helper that already resolved to a real definition must not
    // be redirected onto the retired columnar compatibility
    // family by the legacy SOA canonicalizers below. Only apply those
    // canonicalizers when the current answer has no backing definition.
    const bool canonicalResolvedPathHasRealDefinition =
        state_.defMap.count(canonicalResolvedPath) > 0 ||
        nameResolver_.hasDefinitionFamilyPath(canonicalResolvedPath);
    if (!canonicalResolvedPathHasRealDefinition) {
      canonicalResolvedPath = canonicalizeLegacySoaGetHelperPath(canonicalResolvedPath);
      canonicalResolvedPath = canonicalizeLegacySoaRefHelperPath(canonicalResolvedPath);
      canonicalResolvedPath = canonicalizeLegacySoaToAosHelperPath(canonicalResolvedPath);
    }
    if (!canonicalResolvedPath.empty()) {
      out.resolvedPath = std::move(canonicalResolvedPath);
    }
  }
  // A bare `at`/`at_unsafe` is published against the key/value helper family
  // by spelling alone; a vector receiver makes it a vector access instead.
  if (expr.kind() == Expr::Kind::Call && !expr.isMethodCall && expr.args().size() == 2 &&
      (expr.name() == "at" || expr.name() == "at_unsafe")) {
    std::string basePath = out.resolvedPath;
    if (const size_t suffix = basePath.find("__t"); suffix != std::string::npos) {
      basePath.erase(suffix);
    }
    if (basePath ==
        primec::collection_paths::memberPath(primec::collection_paths::kMapFolder, expr.name())) {
      std::string vectorAccessPath;
      if (withPreservedError([&]() {
            return nameResolver_.resolveVectorHelperMethodTarget(
                defParams, activeLocals, expr.args().front(), expr.name(), vectorAccessPath);
          }) &&
          !vectorAccessPath.empty()) {
        out.resolvedPath = std::move(vectorAccessPath);
      }
    }
  }
  // `File<Mode>(path)` opens a file even next to a user struct named `File`: the struct's type does not describe
  // it, so the call keeps no binding and its type comes from the open result.
  const bool builtinFileHandleCall =
      expr.kind() == Expr::Kind::Call && !expr.isMethodCall && isSimpleCallName(expr, "File") &&
      isBuiltinFileHandleCall(expr.templateArgs().size(), out.resolvedPath);
  if (!out.resolvedPath.empty() && !builtinFileHandleCall) {
    BindingInfo resolvedBinding;
    if (inferResolvedDirectCallBindingType(out.resolvedPath, resolvedBinding) &&
        !resolvedBinding.typeName.empty()) {
      out.binding = std::move(resolvedBinding);
    }
  }
  if (out.binding.typeName.empty() && !builtinFileHandleCall) {
    withPreservedError([&]() {
      return inferBindingTypeFromInitializer(expr, defParams, activeLocals, out.binding);
    });
  }

  return !out.resolvedPath.empty() || !out.binding.typeName.empty();
}

bool TypeCheckerInference::inferTrySnapshotData(
    const Definition &def,
    const std::vector<ParameterInfo> &defParams,
    const std::unordered_map<std::string, BindingInfo> &activeLocals,
    const Expr &expr,
    LocalAutoTrySnapshotData &out) {
  out = {};

  if (expr.isMethodCall || !isSimpleCallName(expr, "try") || expr.args().size() != 1 ||
      !expr.templateArgs().empty() || expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return false;
  }

  QuerySnapshotData operandQueryData;
  if (!inferQuerySnapshotData(defParams, activeLocals, expr.args().front(), operandQueryData) ||
      !operandQueryData.resultInfo.isResult || !operandQueryData.resultInfo.hasValue ||
      operandQueryData.resultInfo.valueType.empty()) {
    return false;
  }

  out.operandResolvedPath = std::move(operandQueryData.resolvedPath);
  out.operandBinding = std::move(operandQueryData.binding);
  out.operandReceiverBinding = std::move(operandQueryData.receiverBinding);
  out.operandQueryTypeText = std::move(operandQueryData.typeText);
  out.valueType = std::move(operandQueryData.resultInfo.valueType);
  out.errorType = std::move(operandQueryData.resultInfo.errorType);
  if (const auto returnKindIt = state_.returnKinds.find(def.fullPath);
      returnKindIt != state_.returnKinds.end()) {
    out.contextReturnKind = returnKindIt->second;
  }
  const auto state = buildDefinitionValidationState(def);
  if (state.context.onError.has_value()) {
    out.onErrorHandlerPath = state.context.onError->handlerPath;
    out.onErrorErrorType = state.context.onError->errorType;
    out.onErrorBoundArgCount = state.context.onError->boundArgs.size();
  }
  return true;
}

} // namespace primec::semantics
