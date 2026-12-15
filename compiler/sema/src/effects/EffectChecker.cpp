#include "effects/EffectChecker.h"

#include "helpers/SemanticsHelpers.h"
#include "rewrites/SemanticsValidateLambdaClosures.h"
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

bool isTypeDefinition(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name == "sum" || transform.name == "namespace") {
      return true;
    }
  }
  return isStructLikeDefinition(def);
}

std::string joinEffectList(const std::vector<std::string> &items) {
  if (items.empty()) {
    return "none";
  }
  std::string out;
  for (const auto &item : items) {
    if (!out.empty()) {
      out += ",";
    }
    out += item;
  }
  return out;
}

void formatCallerDescription(const EffectCallerContext &caller,
                             std::string &callerOut,
                             std::string &callerKindOut) {
  callerOut.assign(caller.definitionPath.data(), caller.definitionPath.size());
  callerKindOut.clear();
  if (callerOut.empty()) {
    callerOut = caller.currentExecution != nullptr ? caller.currentExecution->fullPath
                                                   : std::string("<execution>");
    callerKindOut = "execution ";
    return;
  }
  if (caller.currentDefinition != nullptr && caller.currentDefinition->isGeneratedLambdaClosure) {
    const size_t lambdaPos = callerOut.find(LambdaClosureStructPrefix);
    callerOut = stripSpecializationSuffix(
        lambdaPos != std::string::npos ? callerOut.substr(0, lambdaPos) : callerOut);
    callerKindOut = "a lambda in ";
    return;
  }
  callerOut = stripSpecializationSuffix(callerOut);
}

void checkCeilingDeclaration(const std::vector<std::string> &allowed,
                             std::vector<EffectCeilingViolation> &out,
                             std::string_view kind,
                             const std::string &path,
                             const std::vector<Transform> &transforms,
                             const std::vector<std::string> &defaults,
                             bool skipDefaults,
                             int line,
                             int column) {
  const std::vector<std::string> *effects = nullptr;
  for (const auto &transform : transforms) {
    if (transform.name == "effects") {
      effects = &transform.arguments;
    }
  }
  const bool declared = effects != nullptr;
  if (!declared) {
    if (skipDefaults) {
      return;
    }
    effects = &defaults;
  }
  std::vector<std::string> expandedEffects = *effects;
  EffectChecker::expandEffectImplications(expandedEffects);
  for (const auto &effect : expandedEffects) {
    if (std::find(allowed.begin(), allowed.end(), effect) != allowed.end()) {
      continue;
    }
    EffectCeilingViolation violation;
    violation.message = std::string(kind) + " " + path +
                        (declared ? " declares effect " : " receives default effect ") + effect +
                        ", outside the allowed effects: " + joinEffectList(allowed);
    violation.line = line;
    violation.column = column;
    out.push_back(std::move(violation));
  }
}

} // namespace

EffectChecker::EffectChecker(EffectCheckerHost host) : host_(std::move(host)) {
}

void EffectChecker::expandEffectImplications(std::unordered_set<std::string> &effects) {
  if (effects.count("file_write") != 0) {
    effects.insert("file_read");
  }
}

void EffectChecker::expandEffectImplications(std::vector<std::string> &effects) {
  auto contains = [&](std::string_view effectName) {
    return std::find(effects.begin(), effects.end(), effectName) != effects.end();
  };
  if (contains("file_write") && !contains("file_read")) {
    effects.push_back("file_read");
  }
}

std::unordered_set<std::string> EffectChecker::resolveEffectsWithDefaults(
    const std::vector<Transform> &transforms,
    const std::unordered_set<std::string> &defaultEffects,
    const std::unordered_set<std::string> &entryDefaultEffects,
    bool isEntry) {
  bool sawEffects = false;
  std::unordered_set<std::string> effects;
  for (const auto &transform : transforms) {
    // `[pure]` is `effects(none)` (compiler/sema/src/PurityAssertions.h).
    if (transform.name == "pure") {
      sawEffects = true;
    }
    if (transform.name != "effects" || !transform.templateArgs.empty()) {
      continue;
    }
    sawEffects = true;
    for (const auto &arg : transform.arguments) {
      effects.insert(arg);
    }
  }
  if (!sawEffects) {
    effects = isEntry ? entryDefaultEffects : defaultEffects;
  }
  expandEffectImplications(effects);
  return effects;
}

std::vector<EffectCeilingViolation>
EffectChecker::findCeilingViolations(const Program &program,
                                     const std::string &entryPath,
                                     const std::vector<std::string> &allowedEffects,
                                     const std::vector<std::string> &defaultEffects,
                                     const std::vector<std::string> &entryDefaultEffects,
                                     const std::function<bool(int, int)> &isTrustedLocation) {
  std::vector<EffectCeilingViolation> violations;
  for (const auto &def : program.definitions) {
    if (isTrustedLocation && isTrustedLocation(def.sourceLine, def.sourceColumn)) {
      continue;
    }
    const bool isEntry = def.fullPath == entryPath;
    checkCeilingDeclaration(allowedEffects,
                            violations,
                            "definition",
                            def.fullPath,
                            def.transforms,
                            isEntry ? entryDefaultEffects : defaultEffects,
                            !isEntry && isTypeDefinition(def),
                            def.sourceLine,
                            def.sourceColumn);
  }
  for (const auto &exec : program.executions) {
    if (isTrustedLocation && isTrustedLocation(exec.sourceLine, exec.sourceColumn)) {
      continue;
    }
    checkCeilingDeclaration(allowedEffects,
                            violations,
                            "execution",
                            exec.fullPath,
                            exec.transforms,
                            defaultEffects,
                            false,
                            exec.sourceLine,
                            exec.sourceColumn);
  }
  return violations;
}

std::string EffectChecker::recordingOwner(std::string_view definitionPath,
                                          const Definition *currentDefinition) {
  std::string owner(definitionPath);
  if (currentDefinition != nullptr && currentDefinition->isGeneratedLambdaClosure) {
    const size_t lambdaPos = owner.find(LambdaClosureStructPrefix);
    if (lambdaPos != std::string::npos) {
      owner.resize(lambdaPos);
    }
  }
  return owner;
}

bool EffectChecker::initializeDefaultEffects(const std::vector<std::string> &defaultEffects,
                                             const std::vector<std::string> &entryDefaultEffects) {
  defaultEffectSet_.clear();
  entryDefaultEffectSet_.clear();
  for (const auto &effect : defaultEffects) {
    if (!isEffectName(effect)) {
      return host_.failUncontextualizedDiagnostic("invalid default effect: " + effect);
    }
    defaultEffectSet_.insert(effect);
  }
  for (const auto &effect : entryDefaultEffects) {
    if (!isEffectName(effect)) {
      return host_.failUncontextualizedDiagnostic("invalid entry default effect: " + effect);
    }
    entryDefaultEffectSet_.insert(effect);
  }
  return true;
}

std::unordered_set<std::string>
EffectChecker::resolveEffects(const std::vector<Transform> &transforms, bool isEntry) const {
  return resolveEffectsWithDefaults(transforms, defaultEffectSet_, entryDefaultEffectSet_, isEntry);
}

bool EffectChecker::validateCapabilitiesSubset(const std::vector<Transform> &transforms,
                                               const std::string &context,
                                               const EffectCallerContext &caller) const {
  auto failCapabilityDiagnostic = [&](std::string message) -> bool {
    if (caller.currentExecution != nullptr) {
      return host_.failExecutionDiagnostic(*caller.currentExecution, std::move(message));
    }
    if (caller.currentDefinition != nullptr) {
      return host_.failDefinitionDiagnostic(*caller.currentDefinition, std::move(message));
    }
    return host_.failUncontextualizedDiagnostic(std::move(message));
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
    if (caller.activeEffects.count(capability) == 0) {
      return failCapabilityDiagnostic("capability requires matching effect on " + context + ": " +
                                      capability);
    }
  }
  return true;
}

bool EffectChecker::requireEffect(const std::string &effect, const EffectCallerContext &caller) {
  if (const std::string owner = recordingOwner(caller.definitionPath, caller.currentDefinition);
      !owner.empty()) {
    effectDemands_.addDemand(owner, effect);
  }
  return caller.activeEffects.count(effect) != 0;
}

bool EffectChecker::validateCalleeEffects(const Expr &expr,
                                          const Definition &callee,
                                          const EffectCallerContext &caller) {
  // docs/spec/language-core.md, Callee effects: every effect of the callee's active set must be active in the caller,
  // a callee without `[effects]` counting as declaring the default set.
  // Genuine compiler-generated closures and `Function` dispatch `.call()` are checked at creation/boxing time, and
  // are still rejected if invoked inside `[effects(none)]` when any effect is required; arbitrary user definitions
  // whose names contain `__lambda` or `__Function` are never exempted.
  // A lambda that states its own effects is called like any callee: its effects must be active in the caller.
  const bool isGeneratedClosure = callee.isGeneratedLambdaClosure && !callee.lambdaDeclaresEffects;
  const bool isGeneratedFnCall =
      callee.isGeneratedFunctionCall ||
      (callee.name == "call" && callee.fullPath.rfind("/__Function", 0) == 0 &&
       isImportedDefinition(callee));
  const bool isCallerEffectsNone = caller.activeEffects.empty();
  if (!isCallerEffectsNone && (isGeneratedClosure || isGeneratedFnCall)) {
    // The effects a lambda converted to this `Function` states are its contract with the code that calls it.
    for (const std::string &effect : callee.functionStatedEffects) {
      if (!requireEffect(effect, caller)) {
        std::string callerLabel;
        std::string callerKind;
        formatCallerDescription(caller, callerLabel, callerKind);
        return host_.failExprDiagnostic(expr,
                                        "Function/call requires " + effect + " effect in " +
                                            callerKind + callerLabel +
                                            " (a lambda converted to this Function states it)");
      }
    }
    return true;
  }
  if (const std::string owner = recordingOwner(caller.definitionPath, caller.currentDefinition);
      !owner.empty()) {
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
  for (const auto &effect : required) {
    if (caller.activeEffects.count(effect) != 0) {
      continue;
    }
    std::string callerLabel;
    std::string callerKind;
    formatCallerDescription(caller, callerLabel, callerKind);
    const std::string calleeLabel = isGeneratedFnCall ? std::string("Function/call")
                                                      : stripSpecializationSuffix(callee.fullPath);
    if (effect == "atomic") {
      // The operations of /std/sync/Atomic (docs/spec/stdlib-reference.md, std/sync).
      return host_.failExprDiagnostic(expr,
                                      "atomic operation requires atomic effect: " + calleeLabel +
                                          " in " + callerKind + callerLabel);
    }
    if (effect == "lock") {
      // `locked` of /std/sync/Mutex (docs/spec/stdlib-reference.md, std/sync).
      return host_.failExprDiagnostic(expr,
                                      "mutex operation requires lock effect: " + calleeLabel +
                                          " in " + callerKind + callerLabel);
    }
    if (effect == "channel") {
      // `send`, `receive` and `close` of /std/sync/Channel (docs/spec/stdlib-reference.md, std/sync).
      return host_.failExprDiagnostic(expr,
                                      "channel operation requires channel effect: " + calleeLabel +
                                          " in " + callerKind + callerLabel);
    }
    std::string message =
        calleeLabel + " requires " + effect + " effect in " + callerKind + callerLabel;
    if (inheritsDefaults) {
      message += " (the callee declares no [effects], so it has the default effects; write "
                 "[effects(none)] on it if it has none)";
    }
    return host_.failExprDiagnostic(expr, std::move(message));
  }
  return true;
}

bool EffectChecker::validateFunctionBoxEffects(const Expr &expr,
                                               const Expr *diagnosticSite,
                                               const EffectCallerContext &caller) {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
      expr.isFieldAccess || expr.args().size() != 1) {
    return true;
  }
  const size_t slash = expr.name().find_last_of('/');
  const std::string_view leaf = slash == std::string::npos
                                    ? std::string_view(expr.name())
                                    : std::string_view(expr.name()).substr(slash + 1);
  if (leaf.rfind("__fn_box", 0) != 0) {
    return true;
  }
  const std::string boxPath = host_.resolveCalleePath(expr);
  const auto boxDefIt = host_.defMap.find(boxPath);
  if (boxDefIt == host_.defMap.end() || boxDefIt->second == nullptr ||
      !boxDefIt->second->isGeneratedFunctionBox) {
    return true;
  }
  const auto paramsIt = host_.paramsByDef.find(boxPath);
  if (paramsIt == host_.paramsByDef.end() || paramsIt->second.empty()) {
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
  auto callIt = host_.defMap.find(closureCallPath);
  if (callIt == host_.defMap.end() && closureType.front() != '/') {
    const std::string resolvedStruct =
        resolveStructTypePath(closureType, boxDefIt->second->namespacePrefix, host_.structNames);
    if (!resolvedStruct.empty()) {
      closureType = resolvedStruct;
      closureCallPath = resolvedStruct + "/call";
      callIt = host_.defMap.find(closureCallPath);
    }
  }
  if (callIt == host_.defMap.end() || callIt->second == nullptr) {
    return true;
  }
  const Definition &closureCall = *callIt->second;
  // A lambda that states its own effects carries them: boxing it does not need them in the creator, which only builds
  // the value (docs/spec/language-core.md, lambda effects).
  if (closureCall.lambdaDeclaresEffects) {
    if (diagnosticSite != nullptr &&
        !validateCalleeEffects(*diagnosticSite, *boxDefIt->second, caller)) {
      return false;
    }
    return true;
  }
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
    for (const std::string &effect : required) {
      if (caller.activeEffects.count(effect) != 0) {
        continue;
      }
      std::string callerLabel;
      std::string callerKind;
      formatCallerDescription(caller, callerLabel, callerKind);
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
                            " effect in " + callerKind + callerLabel;
      if (!declaresEffects) {
        message += " (the callee declares no [effects], so it has the default effects; write "
                   "[effects(none)] on it if it has none)";
      }
      return host_.failExprDiagnostic(diagnosticSite != nullptr ? *diagnosticSite : expr,
                                      std::move(message));
    }
  }
  if (diagnosticSite != nullptr &&
      !validateCalleeEffects(*diagnosticSite, *boxDefIt->second, caller)) {
    return false;
  }
  return true;
}

bool EffectChecker::validateExprTreeFunctionBoxEffects(const Expr &expr,
                                                       const Expr &diagnosticSite,
                                                       const EffectCallerContext &caller) {
  if (!validateFunctionBoxEffects(expr, &diagnosticSite, caller)) {
    return false;
  }
  for (const Expr &arg : expr.args()) {
    if (!validateExprTreeFunctionBoxEffects(arg, diagnosticSite, caller)) {
      return false;
    }
  }
  for (const Expr &arg : expr.bodyArguments()) {
    if (!validateExprTreeFunctionBoxEffects(arg, diagnosticSite, caller)) {
      return false;
    }
  }
  return true;
}

bool EffectChecker::resolveExecutionEffects(
    const Expr &expr,
    const std::unordered_set<std::string> &enclosingActiveEffects,
    std::unordered_set<std::string> &effectsOut) const {
  auto failExecutionEffectDiagnostic = [&](std::string message) -> bool {
    return host_.failExprDiagnostic(expr, std::move(message));
  };
  effectsOut = enclosingActiveEffects;
  bool sawEffects = false;
  bool sawCapabilities = false;
  std::unordered_set<std::string> capabilities;
  std::string context = host_.resolveCalleePath(expr);
  if (context.empty()) {
    context = expr.name().empty() ? "<execution>" : expr.name();
  }
  std::string transformError;
  for (const auto &transform : expr.transforms()) {
    if (transform.name == "effects") {
      if (sawEffects) {
        return failExecutionEffectDiagnostic("duplicate effects transform on " + context);
      }
      sawEffects = true;
      if (!validateEffectsTransform(transform, context, transformError)) {
        return failExecutionEffectDiagnostic(std::move(transformError));
      }
      effectsOut.clear();
      for (const auto &arg : transform.arguments) {
        effectsOut.insert(arg);
      }
      expandEffectImplications(effectsOut);
    } else if (transform.name == "capabilities") {
      if (sawCapabilities) {
        return failExecutionEffectDiagnostic("duplicate capabilities transform on " + context);
      }
      sawCapabilities = true;
      if (!validateCapabilitiesTransform(transform, context, transformError)) {
        return failExecutionEffectDiagnostic(std::move(transformError));
      }
      capabilities.clear();
      for (const auto &arg : transform.arguments) {
        capabilities.insert(arg);
      }
    } else if (transform.name == "return") {
      return failExecutionEffectDiagnostic("return transform not allowed on executions: " +
                                           context);
    } else if (transform.name == "on_error") {
      return failExecutionEffectDiagnostic("on_error transform is not allowed on executions: " +
                                           context);
    } else if (transform.name == "mut") {
      return failExecutionEffectDiagnostic("mut transform is not allowed on executions: " +
                                           context);
    } else if (transform.name == "unsafe" || transform.name == "unsafe_api") {
      return failExecutionEffectDiagnostic(transform.name +
                                           " transform is not allowed on executions: " + context);
    } else if (transform.name == "copy") {
      return failExecutionEffectDiagnostic("copy transform is not allowed on executions: " +
                                           context);
    } else if (transform.name == "move") {
      return failExecutionEffectDiagnostic("move transform is not allowed on executions: " +
                                           context);
    } else if (transform.name == "restrict") {
      return failExecutionEffectDiagnostic("restrict transform is not allowed on executions: " +
                                           context);
    } else if (transform.name == "stack" || transform.name == "heap" ||
               transform.name == "buffer") {
      return failExecutionEffectDiagnostic("placement transforms are not supported: " + context);
    } else if (transform.name == "align_bytes" || transform.name == "align_kbytes") {
      return failExecutionEffectDiagnostic(
          "alignment transforms are not supported on executions: " + context);
    } else if (transform.name == "no_padding" || transform.name == "platform_independent_padding") {
      return failExecutionEffectDiagnostic("layout transforms are not supported on executions: " +
                                           context);
    } else if (isBindingQualifierName(transform.name)) {
      return failExecutionEffectDiagnostic(
          "binding visibility/static transforms are only valid on bindings: " + context);
    } else if (isReflectionTransformName(transform.name)) {
      return failExecutionEffectDiagnostic(
          "reflection transforms are only valid on struct definitions: " + context);
    } else if (isStructTransformName(transform.name)) {
      return failExecutionEffectDiagnostic("struct transforms are not allowed on executions: " +
                                           context);
    }
  }
  if (sawEffects) {
    for (const auto &effect : effectsOut) {
      if (enclosingActiveEffects.count(effect) == 0) {
        return failExecutionEffectDiagnostic(
            "execution effects must be a subset of enclosing effects on " + context + ": " +
            effect);
      }
    }
  }
  if (sawCapabilities) {
    for (const auto &capability : capabilities) {
      if (effectsOut.count(capability) == 0) {
        return failExecutionEffectDiagnostic("capability requires matching effect on " + context +
                                             ": " + capability);
      }
    }
  }
  return true;
}

const std::unordered_set<std::string> &EffectChecker::everyEffectName() {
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
                        "ffi",
                        "pathspace_notify",
                        "pathspace_insert",
                        "pathspace_take",
                        "pathspace_bind",
                        "pathspace_schedule"};
    for (const Definition &def : host_.program.definitions) {
      for (const Transform &transform : def.transforms) {
        if (transform.name == "effects" || transform.name == "capabilities") {
          everyEffectName_.insert(transform.arguments.begin(), transform.arguments.end());
        }
      }
    }
  }
  return everyEffectName_;
}

InferredEffects EffectChecker::inferredEffects() const {
  EffectDemandGraph graph = effectDemands_;
  for (const Definition &def : host_.program.definitions) {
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

void EffectChecker::mergeDemands(const EffectDemandGraph &other) {
  effectDemands_.merge(other);
}

} // namespace primec::semantics
