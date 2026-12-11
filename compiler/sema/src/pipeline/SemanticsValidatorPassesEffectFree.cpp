#include "typecheck/TypeCheckerInference.h"
#include "typecheck/NameResolver.h"

#include <cctype>
#include <functional>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec::semantics {
namespace {

BindingInfo effectFreePickPayloadBinding(const SumVariant &variant) {
  BindingInfo binding;
  binding.typeName = variant.payloadType;
  if (!variant.payloadTemplateArgs.empty()) {
    binding.typeTemplateArg = joinTemplateArgs(variant.payloadTemplateArgs);
  }
  return binding;
}

const SumVariant *findEffectFreePickVariant(const Definition &sumDef,
                                            const std::string &name) {
  for (const auto &variant : sumDef.sumVariants) {
    if (variant.name == name) {
      return &variant;
    }
  }
  return nullptr;
}

bool seedEffectFreePickBranchContext(const Expr &arm,
                                     const Definition &sumDef,
                                     std::unordered_map<std::string, BindingInfo> &locals,
                                     const std::unordered_set<std::string> &paramNames) {
  if (arm.kind() != Expr::Kind::Call || arm.isBinding || arm.isMethodCall || arm.isFieldAccess ||
      !arm.hasBodyArguments || arm.args().size() != 1 ||
      arm.args().front().kind() != Expr::Kind::Name || !arm.templateArgs().empty() ||
      hasNamedArguments(arm.argNames())) {
    return false;
  }
  if (locals.count(arm.args().front().name()) > 0 ||
      paramNames.count(arm.args().front().name()) > 0) {
    return false;
  }
  const SumVariant *variant = findEffectFreePickVariant(sumDef, arm.name());
  if (variant == nullptr) {
    return false;
  }
  locals.emplace(arm.args().front().name(), effectFreePickPayloadBinding(*variant));
  return true;
}

} // namespace

EffectFreeSummary TypeCheckerInference::effectFreeSummaryForDefinition(const Definition &def) {
  auto cached = effectFreeDefCache_.find(def.fullPath);
  if (cached != effectFreeDefCache_.end()) {
    return cached->second;
  }
  if (!effectFreeDefStack_.insert(def.fullPath).second) {
    return {};
  }

  EffectFreeSummary summary;
  bool hasCapabilities = false;
  for (const auto &transform : def.transforms) {
    if (transform.name == "capabilities" && !transform.arguments.empty()) {
      hasCapabilities = true;
      break;
    }
  }
  if (hasCapabilities) {
    effectFreeDefCache_.emplace(def.fullPath, summary);
    effectFreeDefStack_.erase(def.fullPath);
    return summary;
  }
  bool hasExplicitEffects = false;
  std::unordered_set<std::string> explicitEffects;
  for (const auto &transform : def.transforms) {
    if (transform.name != "effects") {
      continue;
    }
    hasExplicitEffects = true;
    for (const auto &arg : transform.arguments) {
      explicitEffects.insert(arg);
    }
  }
  if (hasExplicitEffects && !explicitEffects.empty()) {
    effectFreeDefCache_.emplace(def.fullPath, summary);
    effectFreeDefStack_.erase(def.fullPath);
    return summary;
  }

  EffectFreeContext ctx;
  const auto &params = state_.paramsByDef[def.fullPath];
  ctx.params = &params;
  ctx.locals.reserve(params.size());
  ctx.paramNames.reserve(params.size());
  for (const auto &param : params) {
    ctx.locals.emplace(param.name, param.binding);
    ctx.paramNames.insert(param.name);
  }
  if (!params.empty() && params.front().name == "this") {
    ctx.thisName = params.front().name;
  }

  bool writesThis = false;
  for (const auto &stmt : def.statements) {
    if (!isOutsideEffectFreeStatement(stmt, ctx, writesThis)) {
      effectFreeDefCache_.emplace(def.fullPath, summary);
      effectFreeDefStack_.erase(def.fullPath);
      return summary;
    }
  }
  if (def.returnExpr.has_value()) {
    if (!isOutsideEffectFreeExpr(*def.returnExpr, ctx, writesThis)) {
      effectFreeDefCache_.emplace(def.fullPath, summary);
      effectFreeDefStack_.erase(def.fullPath);
      return summary;
    }
  }

  summary.effectFree = true;
  summary.writesThis = writesThis;
  effectFreeDefCache_.emplace(def.fullPath, summary);
  effectFreeDefStack_.erase(def.fullPath);
  return summary;
}

bool TypeCheckerInference::isOutsideEffectFreeStructConstructor(const std::string &structPath) {
  auto cached = effectFreeStructCache_.find(structPath);
  if (cached != effectFreeStructCache_.end()) {
    return cached->second;
  }
  if (!effectFreeStructStack_.insert(structPath).second) {
    return false;
  }
  if (!hasStructZeroArgConstructor(structPath)) {
    effectFreeStructCache_.emplace(structPath, false);
    effectFreeStructStack_.erase(structPath);
    return false;
  }
  auto defIt = state_.defMap.find(structPath);
  if (defIt == state_.defMap.end() || !defIt->second) {
    effectFreeStructCache_.emplace(structPath, false);
    effectFreeStructStack_.erase(structPath);
    return false;
  }

  auto isStaticField = [](const Expr &stmt) -> bool {
    for (const auto &transform : stmt.transforms()) {
      if (transform.name == "static") {
        return true;
      }
    }
    return false;
  };

  EffectFreeContext ctx;
  const std::vector<ParameterInfo> emptyParams;
  ctx.params = &emptyParams;
  bool writesThis = false;
  for (const auto &field : defIt->second->statements) {
    if (!field.isBinding || isCompileTimeTypeBinding(field) ||
        isStaticField(field)) {
      continue;
    }
    if (field.args().empty()) {
      continue;
    }
    if (!isOutsideEffectFreeExpr(field.args().front(), ctx, writesThis)) {
      effectFreeStructCache_.emplace(structPath, false);
      effectFreeStructStack_.erase(structPath);
      return false;
    }
  }

  const std::string createPath = structPath + "/Create";
  auto createIt = state_.defMap.find(createPath);
  if (createIt != state_.defMap.end() && createIt->second) {
    const EffectFreeSummary summary = effectFreeSummaryForDefinition(*createIt->second);
    if (!summary.effectFree) {
      effectFreeStructCache_.emplace(structPath, false);
      effectFreeStructStack_.erase(structPath);
      return false;
    }
  }

  effectFreeStructCache_.emplace(structPath, true);
  effectFreeStructStack_.erase(structPath);
  return true;
}

bool TypeCheckerInference::isOutsideEffectFreeStatement(const Expr &stmt,
                                                        EffectFreeContext &ctx,
                                                        bool &writesThis) {
  if (stmt.isBinding) {
    if (isCompileTimeTypeBinding(stmt)) {
      return true;
    }
    if (ctx.locals.count(stmt.name()) > 0) {
      return false;
    }
    BindingInfo info;
    std::optional<std::string> restrictType;
    std::string parseError;
    if (!parseBindingInfo(stmt,
                          stmt.namespacePrefix(),
                          state_.structNames,
                          nameResolver_.importAliases(),
                          info,
                          restrictType,
                          parseError,
                          &state_.sumNames,
                          nullptr,
                          /*allowCapabilityArg=*/true)) {
      return false;
    }
    if (!stmt.args().empty()) {
      if (!isOutsideEffectFreeExpr(stmt.args().front(), ctx, writesThis)) {
        return false;
      }
    } else {
      if (!hasExplicitBindingTypeTransform(stmt)) {
        return false;
      }
      if (!info.typeTemplateArg.empty()) {
        return false;
      }
      std::string structPath =
          resolveStructTypePath(info.typeName, stmt.namespacePrefix(), state_.structNames);
      if (structPath.empty()) {
        auto importIt = nameResolver_.importAliases().find(info.typeName);
        if (importIt != nameResolver_.importAliases().end() &&
            state_.structNames.count(importIt->second) > 0) {
          structPath = importIt->second;
        }
      }
      if (structPath.empty()) {
        return false;
      }
      if (!hasStructZeroArgConstructor(structPath)) {
        return false;
      }
      if (!isOutsideEffectFreeStructConstructor(structPath)) {
        return false;
      }
    }
    ctx.locals.emplace(stmt.name(), std::move(info));
    return true;
  }

  if (stmt.kind() == Expr::Kind::Call) {
    if (isReturnCall(stmt)) {
      if (!stmt.args().empty() && !isOutsideEffectFreeExpr(stmt.args().front(), ctx, writesThis)) {
        return false;
      }
      return true;
    }
    if (isMatchCall(stmt)) {
      Expr expanded;
      std::string error;
      if (!lowerMatchToIf(stmt, expanded, error)) {
        return false;
      }
      return isOutsideEffectFreeStatement(expanded, ctx, writesThis);
    }
    if (isPickCall(stmt)) {
      if (stmt.args().size() != 1 ||
          !isOutsideEffectFreeExpr(stmt.args().front(), ctx, writesThis)) {
        return false;
      }
      if (ctx.params == nullptr) {
        return false;
      }
      const Definition *sumDef = host_.resolvePickSumDefinitionForExpr(
          stmt.args().front(), *ctx.params, ctx.locals, stmt.namespacePrefix());
      if (sumDef == nullptr) {
        return false;
      }
      for (const Expr &arm : stmt.bodyArguments()) {
        EffectFreeContext branchCtx = ctx;
        if (!seedEffectFreePickBranchContext(
                arm, *sumDef, branchCtx.locals, branchCtx.paramNames)) {
          return false;
        }
        for (const auto &bodyExpr : arm.bodyArguments()) {
          if (!isOutsideEffectFreeStatement(bodyExpr, branchCtx, writesThis)) {
            return false;
          }
        }
      }
      return true;
    }
    if (isIfCall(stmt) && stmt.args().size() == 3) {
      if (!isOutsideEffectFreeExpr(stmt.args()[0], ctx, writesThis)) {
        return false;
      }
      auto checkBranch = [&](const Expr &branch) -> bool {
        EffectFreeContext branchCtx = ctx;
        if (branch.kind() == Expr::Kind::Call && nameResolver_.isBuiltinBlockCall(branch) &&
            (branch.hasBodyArguments || !branch.bodyArguments().empty())) {
          for (const auto &bodyExpr : branch.bodyArguments()) {
            if (!isOutsideEffectFreeStatement(bodyExpr, branchCtx, writesThis)) {
              return false;
            }
          }
          return true;
        }
        return isOutsideEffectFreeExpr(branch, branchCtx, writesThis);
      };
      if (!checkBranch(stmt.args()[1]) || !checkBranch(stmt.args()[2])) {
        return false;
      }
      return true;
    }
    if (isLoopCall(stmt) && stmt.args().size() == 2) {
      if (!isOutsideEffectFreeExpr(stmt.args()[0], ctx, writesThis)) {
        return false;
      }
      EffectFreeContext bodyCtx = ctx;
      const Expr &body = stmt.args()[1];
      if (body.kind() == Expr::Kind::Call && nameResolver_.isBuiltinBlockCall(body) &&
          (body.hasBodyArguments || !body.bodyArguments().empty())) {
        for (const auto &bodyStmt : body.bodyArguments()) {
          if (!isOutsideEffectFreeStatement(bodyStmt, bodyCtx, writesThis)) {
            return false;
          }
        }
        return true;
      }
      return isOutsideEffectFreeExpr(body, bodyCtx, writesThis);
    }
    if (isWhileCall(stmt) && stmt.args().size() == 2) {
      if (!isOutsideEffectFreeExpr(stmt.args()[0], ctx, writesThis)) {
        return false;
      }
      EffectFreeContext bodyCtx = ctx;
      const Expr &body = stmt.args()[1];
      if (body.kind() == Expr::Kind::Call && nameResolver_.isBuiltinBlockCall(body) &&
          (body.hasBodyArguments || !body.bodyArguments().empty())) {
        for (const auto &bodyStmt : body.bodyArguments()) {
          if (!isOutsideEffectFreeStatement(bodyStmt, bodyCtx, writesThis)) {
            return false;
          }
        }
        return true;
      }
      return isOutsideEffectFreeExpr(body, bodyCtx, writesThis);
    }
    if (isForCall(stmt) && stmt.args().size() == 4) {
      EffectFreeContext loopCtx = ctx;
      if (!isOutsideEffectFreeStatement(stmt.args()[0], loopCtx, writesThis)) {
        return false;
      }
      if (!isOutsideEffectFreeExpr(stmt.args()[1], loopCtx, writesThis)) {
        return false;
      }
      if (!isOutsideEffectFreeStatement(stmt.args()[2], loopCtx, writesThis)) {
        return false;
      }
      EffectFreeContext bodyCtx = loopCtx;
      const Expr &body = stmt.args()[3];
      if (body.kind() == Expr::Kind::Call && nameResolver_.isBuiltinBlockCall(body) &&
          (body.hasBodyArguments || !body.bodyArguments().empty())) {
        for (const auto &bodyStmt : body.bodyArguments()) {
          if (!isOutsideEffectFreeStatement(bodyStmt, bodyCtx, writesThis)) {
            return false;
          }
        }
        return true;
      }
      return isOutsideEffectFreeExpr(body, bodyCtx, writesThis);
    }
  }

  return isOutsideEffectFreeExpr(stmt, ctx, writesThis);
}

bool TypeCheckerInference::isOutsideEffectFreeExpr(const Expr &expr,
                                                   EffectFreeContext &ctx,
                                                   bool &writesThis) {
  if (expr.kind() == Expr::Kind::Literal || expr.kind() == Expr::Kind::BoolLiteral ||
      expr.kind() == Expr::Kind::FloatLiteral || expr.kind() == Expr::Kind::StringLiteral) {
    return true;
  }
  if (expr.kind() == Expr::Kind::Name) {
    return true;
  }
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  if (expr.isBinding) {
    return false;
  }

  for (const auto &transform : expr.transforms()) {
    if (transform.name == "capabilities" && !transform.arguments.empty()) {
      return false;
    }
    if (transform.name == "effects" && !transform.arguments.empty()) {
      return false;
    }
  }

  if (expr.isFieldAccess) {
    if (expr.args().size() != 1) {
      return false;
    }
    return isOutsideEffectFreeExpr(expr.args().front(), ctx, writesThis);
  }

  if (expr.isMethodCall) {
    if (expr.args().empty()) {
      return false;
    }
    const Expr &receiver = expr.args().front();
    if (!isOutsideEffectFreeExpr(receiver, ctx, writesThis)) {
      return false;
    }
    std::string receiverStruct;
    if (receiver.kind() == Expr::Kind::Name) {
      auto it = ctx.locals.find(receiver.name());
      if (it != ctx.locals.end()) {
        receiverStruct = effectFreeCollectionPathFromBinding(it->second);
        if (receiverStruct.empty() &&
            (it->second.typeName == "Reference" || it->second.typeName == "Pointer")) {
          receiverStruct = resolveStructTypePath(
              it->second.typeTemplateArg, receiver.namespacePrefix(), state_.structNames);
          if (receiverStruct.empty()) {
            auto importIt = nameResolver_.importAliases().find(it->second.typeTemplateArg);
            if (importIt != nameResolver_.importAliases().end() &&
                state_.structNames.count(importIt->second) > 0) {
              receiverStruct = importIt->second;
            }
          }
        } else if (receiverStruct.empty()) {
          receiverStruct = resolveStructTypePath(
              it->second.typeName, receiver.namespacePrefix(), state_.structNames);
          if (receiverStruct.empty()) {
            auto importIt = nameResolver_.importAliases().find(it->second.typeName);
            if (importIt != nameResolver_.importAliases().end() &&
                state_.structNames.count(importIt->second) > 0) {
              receiverStruct = importIt->second;
            }
          }
        }
      }
    }
    if (receiverStruct.empty() && receiver.kind() == Expr::Kind::Call) {
      receiverStruct = effectFreeCollectionPathFromCallExpr(receiver);
    }
    if (receiverStruct.empty()) {
      return false;
    }
    if (isExplicitRemovedCollectionMethodAlias(receiverStruct, expr.name())) {
      return false;
    }
    auto isTemplateCompatibleDefinition = [&](const Definition &def) -> bool {
      if (expr.templateArgs().empty()) {
        return true;
      }
      return !def.templateArgs.empty() && def.templateArgs.size() == expr.templateArgs().size();
    };
    const std::string normalizedMethodName =
        normalizeEffectFreeCollectionMethodName(receiverStruct, expr.name());
    const std::vector<std::string> methodCandidates =
        effectFreeMethodPathCandidatesForReceiver(receiverStruct, normalizedMethodName);
    std::string methodPath;
    bool hasMethodDefinitionCandidate = false;
    for (const auto &candidate : methodCandidates) {
      auto candidateIt = state_.defMap.find(candidate);
      if (candidateIt == state_.defMap.end() || !candidateIt->second) {
        continue;
      }
      if (isTemplateCompatibleDefinition(*candidateIt->second)) {
        methodPath = candidate;
        hasMethodDefinitionCandidate = true;
        break;
      }
    }
    if (!hasMethodDefinitionCandidate) {
      return false;
    }
    auto defIt = state_.defMap.find(methodPath);
    if (defIt == state_.defMap.end() || !defIt->second) {
      return false;
    }
    const EffectFreeSummary summary = effectFreeSummaryForDefinition(*defIt->second);
    if (!summary.effectFree) {
      return false;
    }
    if (summary.writesThis) {
      if (receiver.kind() != Expr::Kind::Name) {
        return false;
      }
      auto bindingIt = ctx.locals.find(receiver.name());
      if (bindingIt == ctx.locals.end()) {
        return false;
      }
      if (bindingIt->second.typeName == "Reference" || bindingIt->second.typeName == "Pointer") {
        if (receiver.name() != ctx.thisName) {
          return false;
        }
      }
      if (!bindingIt->second.isMutable) {
        return false;
      }
      if (ctx.paramNames.count(receiver.name()) > 0 && receiver.name() != ctx.thisName) {
        return false;
      }
    }
    for (size_t i = 1; i < expr.args().size(); ++i) {
      if (!isOutsideEffectFreeExpr(expr.args()[i], ctx, writesThis)) {
        return false;
      }
    }
    return true;
  }

  if (isReturnCall(expr)) {
    if (!expr.args().empty()) {
      return isOutsideEffectFreeExpr(expr.args().front(), ctx, writesThis);
    }
    return true;
  }

  if (isMatchCall(expr)) {
    Expr expanded;
    std::string error;
    if (!lowerMatchToIf(expr, expanded, error)) {
      return false;
    }
    return isOutsideEffectFreeExpr(expanded, ctx, writesThis);
  }
  if (isPickCall(expr)) {
    if (expr.args().size() != 1 || !isOutsideEffectFreeExpr(expr.args().front(), ctx, writesThis)) {
      return false;
    }
    if (ctx.params == nullptr) {
      return false;
    }
    const Definition *sumDef = host_.resolvePickSumDefinitionForExpr(
        expr.args().front(), *ctx.params, ctx.locals, expr.namespacePrefix());
    if (sumDef == nullptr) {
      return false;
    }
    for (const Expr &arm : expr.bodyArguments()) {
      EffectFreeContext branchCtx = ctx;
      if (!seedEffectFreePickBranchContext(
              arm, *sumDef, branchCtx.locals, branchCtx.paramNames)) {
        return false;
      }
      for (const auto &bodyExpr : arm.bodyArguments()) {
        if (!isOutsideEffectFreeStatement(bodyExpr, branchCtx, writesThis)) {
          return false;
        }
      }
    }
    return true;
  }
  if (isIfCall(expr) && expr.args().size() == 3) {
    if (!isOutsideEffectFreeExpr(expr.args()[0], ctx, writesThis)) {
      return false;
    }
    auto checkBranch = [&](const Expr &branch) -> bool {
      EffectFreeContext branchCtx = ctx;
      if (branch.kind() == Expr::Kind::Call && nameResolver_.isBuiltinBlockCall(branch) &&
          (branch.hasBodyArguments || !branch.bodyArguments().empty())) {
        for (const auto &bodyExpr : branch.bodyArguments()) {
          if (!isOutsideEffectFreeStatement(bodyExpr, branchCtx, writesThis)) {
            return false;
          }
        }
        return true;
      }
      return isOutsideEffectFreeExpr(branch, branchCtx, writesThis);
    };
    return checkBranch(expr.args()[1]) && checkBranch(expr.args()[2]);
  }

  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    EffectFreeContext blockCtx = ctx;
    for (const auto &bodyExpr : expr.bodyArguments()) {
      if (!isOutsideEffectFreeStatement(bodyExpr, blockCtx, writesThis)) {
        return false;
      }
    }
    if (nameResolver_.isBuiltinBlockCall(expr) && expr.args().empty() &&
        expr.templateArgs().empty() && !hasNamedArguments(expr.argNames())) {
      return true;
    }
  }

  if (isAssignCall(expr) && expr.args().size() == 2) {
    const Expr &target = expr.args().front();
    if (target.kind() == Expr::Kind::Name) {
      auto bindingIt = ctx.locals.find(target.name());
      if (bindingIt == ctx.locals.end()) {
        return false;
      }
      if (bindingIt->second.typeName == "Reference" || bindingIt->second.typeName == "Pointer") {
        if (target.name() != ctx.thisName) {
          return false;
        }
      }
      if (!bindingIt->second.isMutable) {
        return false;
      }
      if (ctx.paramNames.count(target.name()) > 0 && target.name() != ctx.thisName) {
        return false;
      }
      if (target.name() == ctx.thisName) {
        writesThis = true;
      }
      return isOutsideEffectFreeExpr(expr.args()[1], ctx, writesThis);
    }
    auto isThisFieldTarget = [&](const Expr &candidate) -> bool {
      if (ctx.thisName.empty()) {
        return false;
      }
      const Expr *current = &candidate;
      while (current->isFieldAccess && current->args().size() == 1) {
        const Expr &receiver = current->args().front();
        if (receiver.kind() == Expr::Kind::Name) {
          return receiver.name() == ctx.thisName;
        }
        if (!receiver.isFieldAccess) {
          return false;
        }
        current = &receiver;
      }
      return false;
    };
    if (isThisFieldTarget(target)) {
      auto bindingIt = ctx.locals.find(ctx.thisName);
      if (bindingIt == ctx.locals.end()) {
        return false;
      }
      if (!bindingIt->second.isMutable) {
        return false;
      }
      writesThis = true;
      return isOutsideEffectFreeExpr(expr.args()[1], ctx, writesThis);
    }
    return false;
  }

  std::string mutateName;
  if (getBuiltinMutationName(expr, mutateName) && expr.args().size() == 1) {
    const Expr &target = expr.args().front();
    if (target.kind() != Expr::Kind::Name) {
      return false;
    }
    auto bindingIt = ctx.locals.find(target.name());
    if (bindingIt == ctx.locals.end()) {
      return false;
    }
    if (bindingIt->second.typeName == "Reference" || bindingIt->second.typeName == "Pointer") {
      if (target.name() != ctx.thisName) {
        return false;
      }
    }
    if (!bindingIt->second.isMutable) {
      return false;
    }
    if (ctx.paramNames.count(target.name()) > 0 && target.name() != ctx.thisName) {
      return false;
    }
    if (target.name() == ctx.thisName) {
      writesThis = true;
    }
    return true;
  }

  auto isTemplateCompatibleDefinition = [&](const Definition &def) -> bool {
    if (expr.templateArgs().empty()) {
      return true;
    }
    return !def.templateArgs.empty() && def.templateArgs.size() == expr.templateArgs().size();
  };
  std::string resolvedPath = nameResolver_.resolveCalleePath(expr);
  const std::string bareKeyValueCallPath = resolveEffectFreeBareMapCallPath(expr, ctx);
  if (!bareKeyValueCallPath.empty()) {
    resolvedPath = bareKeyValueCallPath;
  }
  if (isExplicitRemovedCollectionCallAlias(resolvedPath)) {
    return false;
  }
  const auto resolvedCandidates = effectFreeCollectionHelperPathCandidates(resolvedPath);
  const std::string resolved =
      resolvedCandidates.empty() ? preferEffectFreeCollectionHelperPath(resolvedPath) : resolvedCandidates.front();
  bool hasDefinitionCandidate = false;
  std::string selectedDefinitionPath;
  for (const auto &candidate : resolvedCandidates) {
    auto candidateIt = state_.defMap.find(candidate);
    if (candidateIt == state_.defMap.end() || !candidateIt->second) {
      continue;
    }
    if (!isTemplateCompatibleDefinition(*candidateIt->second)) {
      continue;
    }
    hasDefinitionCandidate = true;
    selectedDefinitionPath = candidate;
    break;
  }
  if (!hasDefinitionCandidate && resolvedCandidates.empty()) {
    auto preferredIt = state_.defMap.find(resolved);
    if (preferredIt != state_.defMap.end() && preferredIt->second &&
        isTemplateCompatibleDefinition(*preferredIt->second)) {
      hasDefinitionCandidate = true;
      selectedDefinitionPath = resolved;
    }
  }
  std::string builtinName;
  if (getBuiltinOperatorName(expr, builtinName) || getBuiltinComparisonName(expr, builtinName) ||
      getBuiltinClampName(expr, builtinName, true) || getBuiltinMinMaxName(expr, builtinName, true) ||
      getBuiltinAbsSignName(expr, builtinName, true) || getBuiltinSaturateName(expr, builtinName, true) ||
      getBuiltinMathName(expr, builtinName, true) || getBuiltinConvertName(expr, builtinName) ||
      getBuiltinArrayAccessName(expr, builtinName) || getBuiltinPointerName(expr, builtinName) ||
      (!expr.isMethodCall && isSimpleCallName(expr, "contains"))) {
    for (const auto &arg : expr.args()) {
      if (!isOutsideEffectFreeExpr(arg, ctx, writesThis)) {
        return false;
      }
    }
    return true;
  }
  if (!hasDefinitionCandidate && getBuiltinCollectionName(expr, builtinName)) {
    if (builtinName != "array") {
      return false;
    }
    for (const auto &arg : expr.args()) {
      if (!isOutsideEffectFreeExpr(arg, ctx, writesThis)) {
        return false;
      }
    }
    return true;
  }

  auto defIt = state_.defMap.end();
  if (!selectedDefinitionPath.empty()) {
    defIt = state_.defMap.find(selectedDefinitionPath);
  } else if (resolvedCandidates.empty()) {
    defIt = state_.defMap.find(resolved);
  }
  if (defIt == state_.defMap.end() || !defIt->second) {
    return false;
  }
  const std::string resolvedDefinitionPath = selectedDefinitionPath.empty() ? resolved : selectedDefinitionPath;
  if (state_.structNames.count(resolvedDefinitionPath) > 0) {
    if (!isOutsideEffectFreeStructConstructor(resolvedDefinitionPath)) {
      return false;
    }
  } else {
    const EffectFreeSummary summary = effectFreeSummaryForDefinition(*defIt->second);
    if (!summary.effectFree) {
      return false;
    }
  }
  for (const auto &arg : expr.args()) {
    if (!isOutsideEffectFreeExpr(arg, ctx, writesThis)) {
      return false;
    }
  }
  return true;
}

}  // namespace primec::semantics
