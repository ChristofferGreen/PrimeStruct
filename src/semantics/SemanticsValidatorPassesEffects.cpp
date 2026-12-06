#include "SemanticsValidator.h"
#include "SemanticsValidateLambdaClosures.h"
#include "primec/semantics/ImportedDefinitions.h"

#include <algorithm>
#include <cctype>

namespace primec::semantics {

namespace {

// `/keep__tead9077f04525e0f` -> `/keep`: the template a monomorphized definition was specialized from.
std::string stripSpecializationSuffix(const std::string &path) {
  const size_t lastSlash = path.find_last_of('/');
  const size_t nameStart = lastSlash == std::string::npos ? 0 : lastSlash + 1;
  const size_t suffix = path.find("__t", nameStart);
  if (suffix == std::string::npos || suffix + 3 == path.size()) {
    return path;
  }
  for (size_t i = suffix + 3; i < path.size(); ++i) {
    if (std::isxdigit(static_cast<unsigned char>(path[i])) == 0) {
      return path;
    }
  }
  return path.substr(0, suffix);
}

bool isHostFunction(const Definition &def) {
  for (const Transform &transform : def.transforms) {
    if (transform.name == "host") {
      return true;
    }
  }
  return false;
}

void expandEffectImplications(std::unordered_set<std::string> &effects) {
  if (effects.count("file_write") != 0) {
    effects.insert("file_read");
  }
}

} // namespace

std::unordered_set<std::string> SemanticsValidator::resolveEffects(const std::vector<Transform> &transforms,
                                                                   bool isEntry) const {
  bool sawEffects = false;
  std::unordered_set<std::string> effects;
  for (const auto &transform : transforms) {
    if (transform.name != "effects" || !transform.templateArgs.empty()) {
      continue;
    }
    sawEffects = true;
    for (const auto &arg : transform.arguments) {
      effects.insert(arg);
    }
  }
  if (!sawEffects) {
    effects = isEntry ? entryDefaultEffectSet_ : defaultEffectSet_;
  }
  expandEffectImplications(effects);
  return effects;
}

bool SemanticsValidator::validateCapabilitiesSubset(const std::vector<Transform> &transforms,
                                                    const std::string &context) {
  auto failPassesEffectsDiagnostic = [&](std::string message) -> bool {
    if (currentExecutionContext_ != nullptr) {
      return failExecutionDiagnostic(*currentExecutionContext_, std::move(message));
    }
    if (currentDefinitionContext_ != nullptr) {
      return failDefinitionDiagnostic(*currentDefinitionContext_, std::move(message));
    }
    return failUncontextualizedDiagnostic(std::move(message));
  };
  bool sawCapabilities = false;
  std::unordered_set<std::string> capabilities;
  for (const auto &transform : transforms) {
    if (transform.name != "capabilities") {
      continue;
    }
    sawCapabilities = true;
    capabilities.clear();
    for (const auto &arg : transform.arguments) {
      capabilities.insert(arg);
    }
  }
  if (!sawCapabilities) {
    return true;
  }
  for (const auto &capability : capabilities) {
    if (currentValidationState_.context.activeEffects.count(capability) == 0) {
      return failPassesEffectsDiagnostic("capability requires matching effect on " + context + ": " + capability);
    }
  }
  return true;
}

std::string SemanticsValidator::effectRecordingOwner() const {
  std::string owner = currentValidationState_.context.definitionPath;
  if (currentDefinitionContext_ != nullptr && currentDefinitionContext_->isGeneratedLambdaClosure) {
    const size_t lambdaPos = owner.find(LambdaClosureStructPrefix);
    if (lambdaPos != std::string::npos) {
      owner.resize(lambdaPos);
    }
  }
  return owner;
}

bool SemanticsValidator::requireEffect(const std::string &effect) {
  if (const std::string owner = effectRecordingOwner(); !owner.empty()) {
    effectDemands_.addDemand(owner, effect);
  }
  return currentValidationState_.context.activeEffects.count(effect) != 0;
}

InferredEffects SemanticsValidator::inferredEffects() const {
  EffectDemandGraph graph = effectDemands_;
  for (const Definition &def : program_.definitions) {
    graph.addDefinition(def.fullPath);
    bool declares = false;
    for (const Transform &transform : def.transforms) {
      declares = declares || (transform.name == "effects" && transform.templateArgs.empty());
    }
    if (declares) {
      const auto declared = resolveEffects(def.transforms, false);
      graph.setDeclared(def.fullPath, std::set<std::string>(declared.begin(), declared.end()));
    }
  }
  return inferEffects(graph);
}

bool SemanticsValidator::validateCalleeEffects(const Expr &expr, const Definition &callee) {
  // docs/spec/language-core.md, Callee effects: every effect of the callee's active set must be active in the caller,
  // a callee without `[effects]` counting as declaring the default set.
  // Genuine compiler-generated closures and `Function` dispatch `.call()` are checked at creation/boxing time, and
  // are still rejected if invoked inside `[effects(none)]` when any effect is required; arbitrary user definitions
  // whose names contain `__lambda` or `__Function` are never exempted.
  const bool isGeneratedClosure = callee.isGeneratedLambdaClosure;
  const bool isGeneratedFnCall =
      callee.isGeneratedFunctionCall ||
      (callee.name == "call" && callee.fullPath.rfind("/__Function", 0) == 0 &&
       isImportedDefinition(callee));
  const bool isCallerEffectsNone = currentValidationState_.context.activeEffects.empty();
  if (!isCallerEffectsNone && (isGeneratedClosure || isGeneratedFnCall)) {
    return true;
  }
  if (const std::string owner = effectRecordingOwner(); !owner.empty()) {
    effectDemands_.addCall(owner, callee.fullPath);
  }
  std::vector<std::string> required;
  bool declaresEffects = false;
  for (const auto &transform : callee.transforms) {
    if (transform.name == "effects" && transform.templateArgs.empty()) {
      declaresEffects = true;
      required.insert(required.end(), transform.arguments.begin(), transform.arguments.end());
    }
  }
  // A callee without `[effects]` declares the default set; `[host]` functions carry no effects and building a struct
  // value is not a call.
  const bool inheritsDefaults =
      !declaresEffects && !isHostFunction(callee) && !isStructLikeDefinition(callee);
  if (inheritsDefaults) {
    const auto defaults = resolveEffects(callee.transforms, false);
    required.assign(defaults.begin(), defaults.end());
  }
  if (required.empty()) {
    return true;
  }
  std::sort(required.begin(), required.end());
  const auto &active = currentValidationState_.context.activeEffects;
  for (const auto &effect : required) {
    if (active.count(effect) != 0) {
      continue;
    }
    std::string caller = currentValidationState_.context.definitionPath;
    std::string callerKind;
    if (caller.empty()) {
      caller = currentExecutionContext_ != nullptr ? currentExecutionContext_->fullPath : std::string("<execution>");
      callerKind = "execution ";
    } else if (currentDefinitionContext_ != nullptr &&
               currentDefinitionContext_->isGeneratedLambdaClosure) {
      const size_t lambdaPos = caller.find(LambdaClosureStructPrefix);
      caller = stripSpecializationSuffix(
          lambdaPos != std::string::npos ? caller.substr(0, lambdaPos) : caller);
      callerKind = "a lambda in ";
    } else {
      caller = stripSpecializationSuffix(caller);
    }
    const std::string calleeLabel = isGeneratedFnCall ? std::string("Function/call")
                                                      : stripSpecializationSuffix(callee.fullPath);
    if (effect == "atomic") {
      // The operations of /std/sync/Atomic (docs/spec/stdlib-reference.md, std/sync).
      return failExprDiagnostic(expr,
                                "atomic operation requires atomic effect: " + calleeLabel + " in " +
                                    callerKind + caller);
    }
    if (effect == "lock") {
      // `locked` of /std/sync/Mutex (docs/spec/stdlib-reference.md, std/sync).
      return failExprDiagnostic(expr,
                                "mutex operation requires lock effect: " + calleeLabel + " in " +
                                    callerKind + caller);
    }
    if (effect == "channel") {
      // `send`, `receive` and `close` of /std/sync/Channel (docs/spec/stdlib-reference.md, std/sync).
      return failExprDiagnostic(expr,
                                "channel operation requires channel effect: " + calleeLabel +
                                    " in " + callerKind + caller);
    }
    std::string message = calleeLabel + " requires " + effect + " effect in " + callerKind + caller;
    if (inheritsDefaults) {
      message += " (the callee declares no [effects], so it has the default effects; write "
                 "[effects(none)] on it if it has none)";
    }
    return failExprDiagnostic(expr, std::move(message));
  }
  return true;
}

bool SemanticsValidator::validateFunctionBoxEffects(const Expr &expr, const Expr *diagnosticSite) {
  if (expr.kind != Expr::Kind::Call || expr.isBinding || expr.isMethodCall || expr.isFieldAccess ||
      expr.args.size() != 1) {
    return true;
  }
  const size_t slash = expr.name.find_last_of('/');
  const std::string_view leaf = slash == std::string::npos
                                    ? std::string_view(expr.name)
                                    : std::string_view(expr.name).substr(slash + 1);
  if (leaf.rfind("__fn_box", 0) != 0) {
    return true;
  }
  const std::string boxPath = resolveCalleePath(expr);
  const auto boxDefIt = defMap_.find(boxPath);
  if (boxDefIt == defMap_.end() || boxDefIt->second == nullptr ||
      !boxDefIt->second->isGeneratedFunctionBox) {
    return true;
  }
  const auto paramsIt = paramsByDef_.find(boxPath);
  if (paramsIt == paramsByDef_.end() || paramsIt->second.empty()) {
    return true;
  }
  const BindingInfo &argBinding = paramsIt->second.front().binding;
  if (argBinding.typeName.empty()) {
    return true;
  }
  std::string closureType = argBinding.typeName;
  if (!argBinding.typeTemplateArg.empty()) {
    closureType += "<" + argBinding.typeTemplateArg + ">";
  }
  std::string closureCallPath = closureType + "/call";
  auto callIt = defMap_.find(closureCallPath);
  if (callIt == defMap_.end() && closureType.front() != '/') {
    const std::string resolvedStruct =
        resolveStructTypePath(closureType, boxDefIt->second->namespacePrefix, structNames_);
    if (!resolvedStruct.empty()) {
      closureType = resolvedStruct;
      closureCallPath = resolvedStruct + "/call";
      callIt = defMap_.find(closureCallPath);
    }
  }
  if (callIt == defMap_.end() || callIt->second == nullptr) {
    return true;
  }
  const Definition &closureCall = *callIt->second;
  bool declaresEffects = false;
  for (const auto &transform : closureCall.transforms) {
    if (transform.name == "effects" && transform.templateArgs.empty()) {
      declaresEffects = true;
      break;
    }
  }
  const std::unordered_set<std::string> requiredSet = resolveEffects(closureCall.transforms, false);
  if (!requiredSet.empty()) {
    std::vector<std::string> required(requiredSet.begin(), requiredSet.end());
    std::sort(required.begin(), required.end());
    const auto &active = currentValidationState_.context.activeEffects;
    for (const std::string &effect : required) {
      if (active.count(effect) != 0) {
        continue;
      }
      std::string caller = currentValidationState_.context.definitionPath;
      std::string callerKind;
      if (caller.empty()) {
        caller = currentExecutionContext_ != nullptr ? currentExecutionContext_->fullPath
                                                     : std::string("<execution>");
        callerKind = "execution ";
      } else if (currentDefinitionContext_ != nullptr &&
                 currentDefinitionContext_->isGeneratedLambdaClosure) {
        const size_t lambdaPos = caller.find(LambdaClosureStructPrefix);
        caller = stripSpecializationSuffix(
            lambdaPos != std::string::npos ? caller.substr(0, lambdaPos) : caller);
        callerKind = "a lambda in ";
      } else {
        caller = stripSpecializationSuffix(caller);
      }
      std::string targetDisplay;
      if (closureCall.isGeneratedLambdaClosure) {
        targetDisplay = "a closure";
      } else if (closureCall.isGeneratedFunctionForwarder) {
        const std::string stripped = stripSpecializationSuffix(closureType);
        const size_t fwdLen = std::string_view(FunctionForwarderSuffix).size();
        if (stripped.size() > fwdLen &&
            stripped.compare(stripped.size() - fwdLen, fwdLen, FunctionForwarderSuffix) == 0) {
          targetDisplay = stripped.substr(0, stripped.size() - fwdLen);
        } else {
          targetDisplay = stripped;
        }
      } else {
        targetDisplay = stripSpecializationSuffix(closureType) + "/call";
      }
      std::string message = "boxing " + targetDisplay + " into Function requires " + effect +
                            " effect in " + callerKind + caller;
      if (!declaresEffects) {
        message += " (the callee declares no [effects], so it has the default effects; write "
                   "[effects(none)] on it if it has none)";
      }
      return failExprDiagnostic(diagnosticSite != nullptr ? *diagnosticSite : expr,
                                std::move(message));
    }
  }
  if (diagnosticSite != nullptr && !validateCalleeEffects(*diagnosticSite, *boxDefIt->second)) {
    return false;
  }
  return true;
}

bool SemanticsValidator::validateExprTreeFunctionBoxEffects(const Expr &expr,
                                                            const Expr &diagnosticSite) {
  if (!validateFunctionBoxEffects(expr, &diagnosticSite)) {
    return false;
  }
  for (const Expr &arg : expr.args) {
    if (!validateExprTreeFunctionBoxEffects(arg, diagnosticSite)) {
      return false;
    }
  }
  for (const Expr &arg : expr.bodyArguments) {
    if (!validateExprTreeFunctionBoxEffects(arg, diagnosticSite)) {
      return false;
    }
  }
  return true;
}

const std::unordered_set<std::string> &SemanticsValidator::everyEffectName() {
  if (everyEffectName_.empty()) {
    everyEffectName_ = {"heap_alloc",
                        "io_out",
                        "io_err",
                        "file_read",
                        "file_write",
                        "gpu_dispatch",
                        "task",
                        "net_io",
                        "atomic",
                        "lock",
                        "channel",
                        "build_run",
                        "pathspace_notify",
                        "pathspace_insert",
                        "pathspace_take",
                        "pathspace_bind",
                        "pathspace_schedule"};
    for (const Definition &def : program_.definitions) {
      for (const Transform &transform : def.transforms) {
        if (transform.name == "effects" || transform.name == "capabilities") {
          everyEffectName_.insert(transform.arguments.begin(), transform.arguments.end());
        }
      }
    }
  }
  return everyEffectName_;
}

bool SemanticsValidator::resolveExecutionEffects(const Expr &expr, std::unordered_set<std::string> &effectsOut) {
  auto failPassesEffectsDiagnostic = [&](std::string message) -> bool {
    return failExprDiagnostic(expr, std::move(message));
  };
  effectsOut = currentValidationState_.context.activeEffects;
  bool sawEffects = false;
  bool sawCapabilities = false;
  std::unordered_set<std::string> capabilities;
  std::string context = resolveCalleePath(expr);
  if (context.empty()) {
    context = expr.name.empty() ? "<execution>" : expr.name;
  }
  for (const auto &transform : expr.transforms) {
    if (transform.name == "effects") {
      if (sawEffects) {
        return failPassesEffectsDiagnostic("duplicate effects transform on " + context);
      }
      sawEffects = true;
      if (!validateEffectsTransform(transform, context, error_)) {
        return failExprDiagnostic(expr, error_);
      }
      effectsOut.clear();
      for (const auto &arg : transform.arguments) {
        effectsOut.insert(arg);
      }
      expandEffectImplications(effectsOut);
    } else if (transform.name == "capabilities") {
      if (sawCapabilities) {
        return failPassesEffectsDiagnostic("duplicate capabilities transform on " + context);
      }
      sawCapabilities = true;
      if (!validateCapabilitiesTransform(transform, context, error_)) {
        return failExprDiagnostic(expr, error_);
      }
      capabilities.clear();
      for (const auto &arg : transform.arguments) {
        capabilities.insert(arg);
      }
    } else if (transform.name == "return") {
      return failPassesEffectsDiagnostic("return transform not allowed on executions: " + context);
    } else if (transform.name == "on_error") {
      return failPassesEffectsDiagnostic("on_error transform is not allowed on executions: " + context);
    } else if (transform.name == "mut") {
      return failPassesEffectsDiagnostic("mut transform is not allowed on executions: " + context);
    } else if (transform.name == "unsafe" || transform.name == "unsafe_api") {
      return failPassesEffectsDiagnostic(transform.name +
                                         " transform is not allowed on executions: " + context);
    } else if (transform.name == "copy") {
      return failPassesEffectsDiagnostic("copy transform is not allowed on executions: " + context);
    } else if (transform.name == "move") {
      return failPassesEffectsDiagnostic("move transform is not allowed on executions: " + context);
    } else if (transform.name == "restrict") {
      return failPassesEffectsDiagnostic("restrict transform is not allowed on executions: " + context);
    } else if (transform.name == "stack" || transform.name == "heap" ||
               transform.name == "buffer") {
      return failPassesEffectsDiagnostic("placement transforms are not supported: " + context);
    } else if (transform.name == "align_bytes" || transform.name == "align_kbytes") {
      return failPassesEffectsDiagnostic("alignment transforms are not supported on executions: " + context);
    } else if (transform.name == "no_padding" || transform.name == "platform_independent_padding") {
      return failPassesEffectsDiagnostic("layout transforms are not supported on executions: " + context);
    } else if (isBindingQualifierName(transform.name)) {
      return failPassesEffectsDiagnostic("binding visibility/static transforms are only valid on bindings: " + context);
    } else if (isReflectionTransformName(transform.name)) {
      return failPassesEffectsDiagnostic("reflection transforms are only valid on struct definitions: " + context);
    } else if (isStructTransformName(transform.name)) {
      return failPassesEffectsDiagnostic("struct transforms are not allowed on executions: " + context);
    }
  }
  if (sawEffects) {
    for (const auto &effect : effectsOut) {
      if (currentValidationState_.context.activeEffects.count(effect) == 0) {
        return failPassesEffectsDiagnostic("execution effects must be a subset of enclosing effects on " + context +
                                           ": " + effect);
      }
    }
  }
  if (sawCapabilities) {
    for (const auto &capability : capabilities) {
      if (effectsOut.count(capability) == 0) {
        return failPassesEffectsDiagnostic("capability requires matching effect on " + context + ": " + capability);
      }
    }
  }
  return true;
}

} // namespace primec::semantics
