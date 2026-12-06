#include "BorrowChecker.h"

#include "SemanticsHelpers.h"
#include "SemanticsValidateLambdaClosures.h"
#include "primec/support/BuiltinGenericTypes.h"

#include <algorithm>

namespace primec::semantics {
namespace {

std::string taskBindingTypeText(const BindingInfo &binding) {
  if (binding.typeName.empty()) {
    return {};
  }
  if (binding.typeTemplateArg.empty()) {
    return binding.typeName;
  }
  return binding.typeName + "<" + binding.typeTemplateArg + ">";
}

bool isTaskSpawnTransformName(const std::string &name) {
  std::string normalized = name;
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(normalized.begin());
  }
  return normalized == "spawn";
}

Expr withoutTaskSpawnTransform(Expr expr) {
  if (expr.transforms().empty()) {
    return expr;
  }
  auto &transforms = expr.mutableTransforms();
  transforms.erase(std::remove_if(transforms.begin(),
                                  transforms.end(),
                                  [](const Transform &transform) {
                                    return isTaskSpawnTransformName(transform.name);
                                  }),
                   transforms.end());
  return expr;
}

bool hasTaskSpawnTransform(const Expr &expr) {
  return std::any_of(
      expr.transforms().begin(), expr.transforms().end(), [](const Transform &transform) {
        return isTaskSpawnTransformName(transform.name);
      });
}

bool isStdlibTupleConstructorExpr(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
      expr.isFieldAccess) {
    return false;
  }
  const std::string normalized = normalizeBindingTypeName(expr.name());
  return normalized == "/std/tuple/tuple" || normalized.rfind("/std/tuple/tuple__t", 0) == 0;
}

bool isMultiWaitTupleMaterializationExpr(const Expr &expr) {
  std::string sourceName = expr.sourceName().empty() ? expr.name() : expr.sourceName();
  if (!sourceName.empty() && sourceName.front() == '/') {
    sourceName.erase(sourceName.begin());
  }
  return sourceName == "wait" && isStdlibTupleConstructorExpr(expr);
}

struct TaskCarrierInitializer {
  const Expr *expr = nullptr;
  bool hasSpawnMarker = false;
  bool malformed = false;
};

TaskCarrierInitializer taskCarrierInitializer(const Expr &expr) {
  bool hasNamedArg = false;
  bool hasSpawnLabel = false;
  for (const auto &argName : expr.argNames()) {
    if (!argName.has_value()) {
      continue;
    }
    hasNamedArg = true;
    if (isTaskSpawnTransformName(*argName) && !hasSpawnLabel) {
      hasSpawnLabel = true;
      continue;
    }
    return {.malformed = true};
  }
  if (hasNamedArg && (!hasSpawnLabel || expr.args().size() != 1 || expr.argNames().size() != 1 ||
                      expr.hasBodyArguments || !expr.bodyArguments().empty())) {
    return {.malformed = true};
  }

  const Expr *initializer = nullptr;
  if (expr.args().size() == 1 && !expr.hasBodyArguments && expr.bodyArguments().empty()) {
    initializer = &expr.args().front();
  } else if (expr.args().empty() && expr.hasBodyArguments && expr.bodyArguments().size() == 1) {
    initializer = &expr.bodyArguments().front();
  } else if (expr.args().empty() && !expr.hasBodyArguments && expr.bodyArguments().empty()) {
    return {};
  } else {
    return {.malformed = true};
  }

  return {.expr = initializer,
          .hasSpawnMarker = hasSpawnLabel || hasTaskSpawnTransform(*initializer),
          .malformed = false};
}

} // namespace

bool BorrowChecker::exprHasExecutionTransform(const Expr &expr, std::string_view name) const {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding) {
    return false;
  }
  return std::any_of(
      expr.transforms().begin(), expr.transforms().end(), [&](const Transform &transform) {
        return name == "spawn" ? isTaskSpawnTransformName(transform.name) : transform.name == name;
      });
}

bool BorrowChecker::isTaskSpawnExpr(const Expr &expr) const {
  return exprHasExecutionTransform(expr, "spawn");
}

bool BorrowChecker::isTaskWaitExpr(const Expr &expr) const {
  return expr.kind() == Expr::Kind::Call && !expr.isBinding && !expr.isMethodCall &&
         !expr.isFieldAccess && expr.transforms().empty() && isSimpleCallName(expr, "wait");
}

bool BorrowChecker::isTaskTypeCarrierExpr(const Expr &expr) const {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
      expr.isFieldAccess || !expr.transforms().empty() || !isSimpleCallName(expr, "Task")) {
    return false;
  }
  // The handle carrier is always written `Task<T>`. A bare `Task` names the
  // program's own struct of that name when one is visible (type-system.md,
  // "User types named like builtin types").
  return spellingNamesBuiltinGenericType(
      "Task",
      expr.templateArgs().size(),
      !resolveStructTypePath("Task", expr.namespacePrefix(), host_.structNames).empty());
}

bool BorrowChecker::isTaskBinding(const BindingInfo &binding, std::string *resultTypeOut) const {
  std::string base = normalizeBindingTypeName(binding.typeName);
  std::string arg = binding.typeTemplateArg;
  if (arg.empty()) {
    std::string splitBase;
    std::string splitArg;
    if (splitTemplateTypeName(base, splitBase, splitArg)) {
      base = normalizeBindingTypeName(splitBase);
      arg = splitArg;
    }
  }
  if (base != "Task" || arg.empty()) {
    return false;
  }
  if (resultTypeOut != nullptr) {
    *resultTypeOut = arg;
  }
  return true;
}

ReturnKind BorrowChecker::taskResultReturnKind(std::string_view resultType,
                                               const std::string &namespacePrefix) const {
  const std::string normalized = normalizeBindingTypeName(std::string(resultType));
  ReturnKind kind = returnKindForTypeName(normalized);
  if (kind != ReturnKind::Unknown) {
    return kind;
  }
  if (!host_.normalizeCollectionTypePath(normalized).empty() ||
      !resolveStructTypePath(normalized, namespacePrefix, host_.structNames).empty()) {
    return ReturnKind::Array;
  }
  std::string base;
  std::string arg;
  if (splitTemplateTypeName(normalized, base, arg)) {
    base = normalizeBindingTypeName(base);
    if (base == "array" || base == "vector" || base == "soa" || base == "Buffer" ||
        base == "Result" || base == "Maybe" || base == "tuple" || base == "std/tuple/tuple" ||
        base == "/std/tuple/tuple" || isKeyValueSurfaceTypeName(base)) {
      return ReturnKind::Array;
    }
  }
  return ReturnKind::Unknown;
}

bool BorrowChecker::inferTaskSpawnCallBinding(
    const Expr &spawnedCall,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    BindingInfo &bindingOut) const {
  BindingInfo resultBinding;
  // A callee that declares return<void> or a scalar return is that type whatever its body holds: initializer
  // inference would answer with the struct of a lambda the body creates.
  auto declaredPlainReturn = [&]() -> std::string {
    const auto defIt = host_.defMap.find(host_.resolveCalleePath(spawnedCall));
    if (defIt == host_.defMap.end() || defIt->second == nullptr) {
      return {};
    }
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name == "return" && transform.templateArgs.size() == 1) {
        const std::string declared = normalizeBindingTypeName(transform.templateArgs.front());
        if (declared == "void") {
          return declared;
        }
        const ReturnKind kind = returnKindForTypeName(declared);
        if (kind == ReturnKind::Int || kind == ReturnKind::Int64 || kind == ReturnKind::UInt64 ||
            kind == ReturnKind::UInt8 || kind == ReturnKind::Float32 ||
            kind == ReturnKind::Float64 || kind == ReturnKind::Bool) {
          return declared;
        }
        return {};
      }
    }
    // A definition without a `return` transform is void when its body returns no value, as everywhere else.
    if (host_.inferExprReturnKind(spawnedCall, params, locals) == ReturnKind::Void) {
      return "void";
    }
    return {};
  };
  if (const std::string declared = declaredPlainReturn(); !declared.empty()) {
    resultBinding.typeName = declared;
  } else if (!host_.inferCallInitializerBinding(spawnedCall, params, locals, resultBinding)) {
    std::string resolvedPath = host_.resolveCalleePath(spawnedCall);
    const std::string concretePath =
        host_.resolveExprConcreteCallPath(params, locals, spawnedCall, resolvedPath);
    if (!concretePath.empty()) {
      resolvedPath = concretePath;
    }
    auto defIt = host_.defMap.find(resolvedPath);
    if (defIt != host_.defMap.end() && defIt->second != nullptr) {
      (void)host_.inferDefinitionReturnBinding(*defIt->second, resultBinding);
    }
  }
  std::string resultType = taskBindingTypeText(resultBinding);
  if (resultType.empty()) {
    ReturnKind kind = host_.inferExprReturnKind(spawnedCall, params, locals);
    if (kind != ReturnKind::Unknown && kind != ReturnKind::Void) {
      resultType = host_.typeNameForReturnKind(kind);
    }
  }
  if (resultType.empty()) {
    return false;
  }
  bindingOut.typeName = "Task";
  bindingOut.typeTemplateArg = resultType;
  return true;
}

bool BorrowChecker::inferTaskSpawnBinding(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    BindingInfo &bindingOut) const {
  if (isTaskTypeCarrierExpr(expr)) {
    TaskCarrierInitializer initializer = taskCarrierInitializer(expr);
    if (initializer.malformed || initializer.expr == nullptr || !initializer.hasSpawnMarker ||
        initializer.expr->kind() != Expr::Kind::Call || initializer.expr->isBinding ||
        expr.templateArgs().size() != 1) {
      return false;
    }
    Expr spawnedCall = withoutTaskSpawnTransform(*initializer.expr);
    BindingInfo inferredTaskBinding;
    if (!inferTaskSpawnCallBinding(spawnedCall, params, locals, inferredTaskBinding) ||
        !host_.errorTypesMatch(expr.templateArgs().front(),
                               inferredTaskBinding.typeTemplateArg,
                               expr.namespacePrefix())) {
      return false;
    }
    bindingOut = std::move(inferredTaskBinding);
    return true;
  }
  if (!isTaskSpawnExpr(expr)) {
    return false;
  }
  Expr spawnedCall = withoutTaskSpawnTransform(expr);
  return inferTaskSpawnCallBinding(spawnedCall, params, locals, bindingOut);
}

bool BorrowChecker::inferTaskWaitBinding(const Expr &expr,
                                         const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         BindingInfo &bindingOut) const {
  if (!isTaskWaitExpr(expr) || expr.args().empty()) {
    return false;
  }
  std::vector<std::string> resultTypes;
  resultTypes.reserve(expr.args().size());
  for (const Expr &arg : expr.args()) {
    if (arg.kind() != Expr::Kind::Name) {
      return false;
    }
    const BindingInfo *taskBinding = findBinding(params, locals, arg.name());
    std::string resultType;
    if (taskBinding == nullptr || !isTaskBinding(*taskBinding, &resultType)) {
      return false;
    }
    resultTypes.push_back(std::move(resultType));
  }
  if (resultTypes.size() > 1 &&
      std::all_of(resultTypes.begin(), resultTypes.end(), [](const std::string &resultType) {
        return normalizeBindingTypeName(resultType) == "void";
      })) {
    // A multi-wait of tasks without results has no value (docs/MultithreadingPrototype.md, Multi-Wait).
    bindingOut.typeName = "void";
    bindingOut.typeTemplateArg.clear();
    return true;
  }
  if (resultTypes.size() > 1) {
    bindingOut.typeName = "/std/tuple/tuple";
    bindingOut.typeTemplateArg = joinTemplateArgs(resultTypes);
    return true;
  }
  std::string resultType = std::move(resultTypes.front());
  std::string base;
  std::string arg;
  if (splitTemplateTypeName(normalizeBindingTypeName(resultType), base, arg) && !base.empty()) {
    bindingOut.typeName = normalizeBindingTypeName(base);
    bindingOut.typeTemplateArg = arg;
    return true;
  }
  bindingOut.typeName = normalizeBindingTypeName(resultType);
  bindingOut.typeTemplateArg.clear();
  return true;
}

bool BorrowChecker::validateTaskSpawnExpr(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::vector<Expr> *enclosingStatements,
    size_t statementIndex) const {
  for (const Transform &transform : expr.transforms()) {
    if (!isTaskSpawnTransformName(transform.name)) {
      continue;
    }
    if (!transform.templateArgs.empty() || !transform.arguments.empty()) {
      return host_.failExprDiagnostic(expr, "spawn transform does not accept arguments");
    }
  }
  if (!host_.requireEffect("task")) {
    return host_.failExprDiagnostic(expr, "spawn requires task effect");
  }
  Expr spawnedCall = withoutTaskSpawnTransform(expr);
  return validateTaskSpawnCall(
      params, locals, expr, spawnedCall, enclosingStatements, statementIndex);
}

bool BorrowChecker::validateTaskSpawnCall(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &diagnosticExpr,
    const Expr &spawnedCall,
    const std::vector<Expr> *enclosingStatements,
    size_t statementIndex) const {
  if (!host_.requireEffect("task")) {
    return host_.failExprDiagnostic(diagnosticExpr, "spawn requires task effect");
  }
  // A spawn argument is copied into the task, as in any call, so a `mut` binding is an ordinary argument; what may
  // cross is decided by type below. A task handle is rejected by name first: its state is tracked per spawning frame.
  for (const Expr &arg : spawnedCall.args()) {
    if (arg.kind() != Expr::Kind::Name) {
      continue;
    }
    const BindingInfo *binding = findBinding(params, locals, arg.name());
    if (binding != nullptr && isTaskBinding(*binding)) {
      return host_.failExprDiagnostic(
          arg, "task handles cannot be captured by spawned task: " + arg.name());
    }
  }

  if (!host_.validateExpr(params, locals, spawnedCall, enclosingStatements, statementIndex)) {
    return false;
  }
  if (!validateTaskSpawnArgumentsSendable(params, locals, spawnedCall)) {
    return false;
  }
  BindingInfo taskBinding;
  if (!inferTaskSpawnCallBinding(spawnedCall, params, locals, taskBinding)) {
    return host_.failExprDiagnostic(diagnosticExpr,
                                    "spawn requires call target with inferred return type");
  }
  return true;
}

std::string BorrowChecker::diagnosticTypeText(const std::string &typeText) const {
  const std::string normalized = normalizeBindingTypeName(typeText);
  auto joinArgs = [&](const std::vector<std::string> &args) {
    std::string text;
    for (size_t i = 0; i < args.size(); ++i) {
      text += (i == 0 ? "" : ", ") + diagnosticTypeText(args[i]);
    }
    return text;
  };
  std::string base;
  std::string argText;
  if (splitTemplateTypeName(normalized, base, argText)) {
    std::vector<std::string> args;
    if (splitTopLevelTemplateArgs(argText, args)) {
      return diagnosticTypeText(base) + "<" + joinArgs(args) + ">";
    }
    return normalized;
  }
  std::string path = normalized;
  if (host_.defMap.count(path) == 0) {
    path = resolveStructTypePath(normalized, "", host_.structNames);
  }
  if (path.find(LambdaClosureStructPrefix) != std::string::npos) {
    return "closure";
  }
  // Generated types read as written: `/__Function1__t...` and `__Function1` are `Function`.
  if (const auto defIt = host_.defMap.find(path); defIt != host_.defMap.end() &&
                                                  defIt->second != nullptr &&
                                                  !defIt->second->instanceOfTemplate.empty()) {
    const Definition &def = *defIt->second;
    const size_t slash = def.instanceOfTemplate.find_last_of('/');
    return userFacingLoweredTypeLeaf(
               def.instanceOfTemplate.substr(slash == std::string::npos ? 0 : slash + 1)) +
           "<" + joinArgs(def.instanceTemplateArgs) + ">";
  }
  if (!normalized.empty() && normalized.front() == '/') {
    return userFacingLoweredTypeLeaf(normalized.substr(normalized.find_last_of('/') + 1));
  }
  return userFacingLoweredTypeLeaf(normalized);
}

std::string BorrowChecker::diagnosticDefinitionText(const std::string &path) const {
  const auto defIt = host_.defMap.find(path);
  if (defIt == host_.defMap.end() || defIt->second == nullptr ||
      defIt->second->instanceOfTemplate.empty()) {
    return path;
  }
  const Definition &def = *defIt->second;
  std::string text = def.instanceOfTemplate + "<";
  for (size_t i = 0; i < def.instanceTemplateArgs.size(); ++i) {
    text += (i == 0 ? "" : ", ") + diagnosticTypeText(def.instanceTemplateArgs[i]);
  }
  return text + ">";
}

std::string BorrowChecker::diagnosticInstantiationChain(const std::string &path) const {
  std::string chain;
  std::unordered_set<std::string> seen;
  std::string current = path;
  while (seen.insert(current).second) {
    const auto defIt = host_.defMap.find(current);
    if (defIt == host_.defMap.end() || defIt->second == nullptr ||
        defIt->second->instanceRequestedBy.empty()) {
      break;
    }
    current = defIt->second->instanceRequestedBy;
    chain += (chain.empty() ? "" : ", ") + std::string("instantiated from ") +
             diagnosticDefinitionText(current);
  }
  return chain.empty() ? chain : " (" + chain + ")";
}

SendableTypeLookup BorrowChecker::sendableTypeLookup() const {
  SendableTypeLookup lookup;
  lookup.resolveDefinition = [this](const std::string &typeText,
                                    const std::string &namespacePrefix) -> const Definition * {
    std::string path = resolveStructTypePath(typeText, namespacePrefix, host_.structNames);
    if (path.empty()) {
      path = resolveStructTypePath(typeText, namespacePrefix, host_.sumNames);
    }
    if (path.empty()) {
      return nullptr;
    }
    const auto defIt = host_.defMap.find(path);
    return defIt == host_.defMap.end() ? nullptr : defIt->second;
  };
  lookup.fieldType =
      [this](const Definition &structDef, const Expr &fieldStmt, std::string &typeTextOut) {
        if (isCompileTimeTypeBinding(fieldStmt) || isUnstoredConstructionField(fieldStmt)) {
          return false;
        }
        BindingInfo fieldBinding;
        if (!host_.resolveStructFieldBinding(structDef, fieldStmt, fieldBinding)) {
          return false;
        }
        typeTextOut = taskBindingTypeText(fieldBinding);
        return true;
      };
  lookup.display = [this](const std::string &typeText) { return diagnosticTypeText(typeText); };
  return lookup;
}

bool BorrowChecker::validateFunctionBoxSendable(const Expr &expr) const {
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
  const auto defIt = host_.defMap.find(boxPath);
  if (defIt == host_.defMap.end() || defIt->second == nullptr ||
      !defIt->second->isGeneratedFunctionBox) {
    return true;
  }
  const auto paramsIt = host_.paramsByDef.find(boxPath);
  if (paramsIt == host_.paramsByDef.end() || paramsIt->second.empty()) {
    return true;
  }
  const std::string closureType = taskBindingTypeText(paramsIt->second.front().binding);
  if (closureType.empty()) {
    return true;
  }
  const std::string boxNamespace = defIt->second->namespacePrefix;
  const std::string violation = sendableViolation(closureType, boxNamespace, sendableTypeLookup());
  if (violation.empty()) {
    return true;
  }
  return host_.failExprDiagnostic(expr, "closure cannot be a Function: " + violation);
}

bool BorrowChecker::validateTaskSpawnArgumentsSendable(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &spawnedCall) const {
  std::string calleePath = host_.resolveCalleePath(spawnedCall);
  if (const std::string concretePath =
          host_.resolveExprConcreteCallPath(params, locals, spawnedCall, calleePath);
      !concretePath.empty()) {
    calleePath = concretePath;
  }
  if (spawnedCall.isMethodCall && !spawnedCall.args().empty()) {
    std::string methodPath;
    bool isBuiltin = false;
    if (host_.resolveMethodTarget(params,
                                  locals,
                                  spawnedCall.namespacePrefix(),
                                  spawnedCall.args().front(),
                                  spawnedCall.name(),
                                  methodPath,
                                  isBuiltin) &&
        !isBuiltin) {
      calleePath = methodPath;
    }
  }
  const auto paramsIt = host_.paramsByDef.find(calleePath);
  if (paramsIt == host_.paramsByDef.end()) {
    return true;
  }
  const std::vector<ParameterInfo> &calleeParams = paramsIt->second;

  const SendableTypeLookup lookup = sendableTypeLookup();

  const std::string calleeNamespace = [&]() -> std::string {
    const auto defIt = host_.defMap.find(calleePath);
    return defIt == host_.defMap.end() || defIt->second == nullptr ? std::string()
                                                                   : defIt->second->namespacePrefix;
  }();
  size_t positional = 0;
  for (size_t argIndex = 0; argIndex < spawnedCall.args().size(); ++argIndex) {
    const Expr &arg = spawnedCall.args()[argIndex];
    const ParameterInfo *param = nullptr;
    if (argIndex < spawnedCall.argNames().size() && spawnedCall.argNames()[argIndex].has_value()) {
      for (const ParameterInfo &candidate : calleeParams) {
        if (candidate.name == *spawnedCall.argNames()[argIndex]) {
          param = &candidate;
          break;
        }
      }
    } else if (positional < calleeParams.size()) {
      param = &calleeParams[positional++];
    } else if (!calleeParams.empty()) {
      param = &calleeParams.back(); // further elements of a variadic pack
    }
    if (param == nullptr) {
      continue;
    }
    const bool isPlace =
        arg.kind() == Expr::Kind::Name || (arg.kind() == Expr::Kind::Call && arg.isFieldAccess);
    // A method's receiver is the struct itself: its `Reference<Self>` is how the method sees it, not a value the
    // spawner hands over.
    const bool isReceiver = param == &calleeParams.front() && param->name == "this";
    // A borrowed `mut` parameter would write the spawner's place; a task works on copies (`[T copy mut]`).
    if (param->binding.isMutable && !param->binding.isCopy && !param->binding.isMove && isPlace) {
      if (isReceiver) {
        return host_.failExprDiagnostic(
            arg,
            "spawn receiver of " + diagnosticDefinitionText(calleePath) +
                " is a mutable borrow of the spawner's value: a task works on copies");
      }
      return host_.failExprDiagnostic(
          arg,
          "spawn argument `" + param->name + "` of " + diagnosticDefinitionText(calleePath) +
              " is a mutable borrow of the spawner's value: a task works on copies, take it as `[" +
              diagnosticTypeText(taskBindingTypeText(param->binding)) + " copy mut]`");
    }
    std::string typeText =
        isReceiver ? param->binding.typeTemplateArg : taskBindingTypeText(param->binding);
    std::string packBase;
    std::string packArg;
    if (splitTemplateTypeName(normalizeBindingTypeName(typeText), packBase, packArg) &&
        normalizeBindingTypeName(packBase) == "args") {
      typeText = packArg;
    }
    if (typeText.empty()) {
      continue;
    }
    const std::string violation = sendableViolation(typeText, calleeNamespace, lookup);
    if (violation.empty()) {
      continue;
    }
    const std::string subject =
        isReceiver ? std::string("spawn receiver of ") : "spawn argument `" + param->name + "` of ";
    return host_.failExprDiagnostic(
        arg,
        subject + diagnosticDefinitionText(calleePath) + " is not sendable: " + violation +
            diagnosticInstantiationChain(calleePath) + "; " + SendableSharingNote);
  }
  return true;
}

bool BorrowChecker::validateTaskWaitExpr(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &expr,
                                         BorrowCheckerState &state) const {
  if (!host_.requireEffect("task")) {
    return host_.failExprDiagnostic(expr, "wait requires task effect");
  }
  if (expr.args().empty() || hasNamedArguments(expr.argNames()) || expr.hasBodyArguments ||
      !expr.bodyArguments().empty() || !expr.templateArgs().empty()) {
    return host_.failExprDiagnostic(expr, "wait requires at least one task handle");
  }
  for (const Expr &arg : expr.args()) {
    if (arg.kind() != Expr::Kind::Name) {
      return host_.failExprDiagnostic(arg, "wait requires a task handle binding");
    }
    const BindingInfo *binding = findBinding(params, locals, arg.name());
    std::string resultType;
    if (binding == nullptr || !isTaskBinding(*binding, &resultType)) {
      return host_.failExprDiagnostic(arg, "wait requires a task handle binding");
    }
    auto stateIt = state.taskHandles.find(arg.name());
    if (stateIt == state.taskHandles.end()) {
      stateIt =
          state.taskHandles.emplace(arg.name(), TaskHandleState{resultType, true, false}).first;
    }
    // A method call validates its receiver once to resolve the target and again as the call's first
    // argument: the same `wait` expression seen again is that second look, not a second wait.
    if (stateIt->second.waited && expr.sourceLine > 0 &&
        stateIt->second.waitLine == expr.sourceLine &&
        stateIt->second.waitColumn == expr.sourceColumn) {
      continue;
    }
    if (stateIt->second.waited || !stateIt->second.live) {
      return host_.failExprDiagnostic(arg, "task handle already waited: " + arg.name());
    }
    stateIt->second.live = false;
    stateIt->second.waited = true;
    stateIt->second.waitLine = expr.sourceLine;
    stateIt->second.waitColumn = expr.sourceColumn;
  }
  return true;
}

bool BorrowChecker::validateTaskTypeCarrierExpr(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::vector<Expr> *enclosingStatements,
    size_t statementIndex) const {
  if (expr.templateArgs().size() != 1) {
    return host_.failExprDiagnostic(expr, "Task requires exactly one template argument");
  }
  TaskCarrierInitializer initializer = taskCarrierInitializer(expr);
  if (!initializer.malformed && initializer.expr == nullptr) {
    return true;
  }
  if (initializer.malformed || initializer.expr == nullptr || !initializer.hasSpawnMarker ||
      initializer.expr->kind() != Expr::Kind::Call || initializer.expr->isBinding) {
    return host_.failExprDiagnostic(expr, "Task<T> carrier only accepts a spawn initializer");
  }
  Expr spawnedCall = withoutTaskSpawnTransform(*initializer.expr);
  if (!validateTaskSpawnCall(
          params, locals, expr, spawnedCall, enclosingStatements, statementIndex)) {
    return false;
  }
  BindingInfo inferredTaskBinding;
  if (!inferTaskSpawnCallBinding(spawnedCall, params, locals, inferredTaskBinding) ||
      !host_.errorTypesMatch(expr.templateArgs().front(),
                             inferredTaskBinding.typeTemplateArg,
                             expr.namespacePrefix())) {
    return host_.failExprDiagnostic(expr, "Task<T> initializer type mismatch");
  }
  return true;
}

void BorrowChecker::recordTaskHandleBinding(const std::string &name,
                                            const BindingInfo &binding,
                                            BorrowCheckerState &state) const {
  std::string resultType;
  if (!isTaskBinding(binding, &resultType)) {
    state.taskHandles.erase(name);
    return;
  }
  state.taskHandles[name] = TaskHandleState{std::move(resultType), true, false};
}

bool BorrowChecker::validateTaskHandleEscapeExpr(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const Expr &diagnosticExpr) const {
  if (isTaskWaitExpr(expr) || isMultiWaitTupleMaterializationExpr(expr)) {
    return true;
  }
  if (expr.kind() == Expr::Kind::Name) {
    const BindingInfo *binding = findBinding(params, locals, expr.name());
    if (binding != nullptr && isTaskBinding(*binding)) {
      return host_.failExprDiagnostic(
          expr, "task handles cannot escape their spawning function: " + expr.name());
    }
    return true;
  }
  if (expr.kind() != Expr::Kind::Call) {
    return true;
  }
  if (isTaskTypeCarrierExpr(expr) || isTaskSpawnExpr(expr)) {
    return host_.failExprDiagnostic(diagnosticExpr.sourceLine > 0 ? diagnosticExpr : expr,
                                    "task handles cannot escape their spawning function");
  }
  if (isIfCall(expr) && expr.args().size() == 3) {
    const Expr *thenValue = host_.getIfBlockEnvelopeValueExpr(expr.args()[1]);
    const Expr *elseValue = host_.getIfBlockEnvelopeValueExpr(expr.args()[2]);
    return validateTaskHandleEscapeExpr(params,
                                        locals,
                                        thenValue != nullptr ? *thenValue : expr.args()[1],
                                        diagnosticExpr) &&
           validateTaskHandleEscapeExpr(
               params, locals, elseValue != nullptr ? *elseValue : expr.args()[2], diagnosticExpr);
  }
  if (isMatchCall(expr)) {
    Expr expanded;
    std::string matchError;
    if (lowerMatchToIf(expr, expanded, matchError)) {
      return validateTaskHandleEscapeExpr(params, locals, expanded, diagnosticExpr);
    }
  }
  if (const Expr *valueExpr = host_.getEnvelopeValueExpr(expr, true)) {
    return validateTaskHandleEscapeExpr(params, locals, *valueExpr, diagnosticExpr);
  }
  if (expr.isFieldAccess && expr.args().size() == 1) {
    BindingInfo fieldBinding;
    const bool resolved = host_.runWithPreservedDiagnostic([&]() {
      return host_.resolveExprStructFieldBinding(
          params, locals, expr.args().front(), expr.name(), fieldBinding);
    });
    if (resolved && isTaskBinding(fieldBinding)) {
      return host_.failExprDiagnostic(diagnosticExpr.sourceLine > 0 ? diagnosticExpr : expr,
                                      "task handles cannot escape their spawning function");
    }
    return validateTaskHandleEscapeExpr(params, locals, expr.args().front(), diagnosticExpr);
  }
  if (isSimpleCallName(expr, "assign") && expr.args().size() == 2) {
    return validateTaskHandleEscapeExpr(params, locals, expr.args()[1], diagnosticExpr);
  }
  for (const Expr &arg : expr.args()) {
    if (!validateTaskHandleEscapeExpr(params, locals, arg, diagnosticExpr)) {
      return false;
    }
  }
  return true;
}

bool BorrowChecker::validateTaskHandleArgumentEscapes(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    BorrowCheckerState &state) const {
  if (isTaskWaitExpr(expr)) {
    return true;
  }
  if (isMultiWaitTupleMaterializationExpr(expr)) {
    return validateTaskWaitExpr(params, locals, expr, state);
  }
  for (const Expr &arg : expr.args()) {
    if (!validateTaskHandleEscapeExpr(params, locals, arg, arg)) {
      return false;
    }
  }
  return true;
}

bool BorrowChecker::validateTaskHandleReturnEscape(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &returnExpr,
    const Expr &returnStmt) const {
  return validateTaskHandleEscapeExpr(params, locals, returnExpr, returnStmt);
}

bool BorrowChecker::checkBranchLocalTaskHandles(
    const std::unordered_map<std::string, TaskHandleState> &taskHandlesBefore,
    const std::unordered_map<std::string, TaskHandleState> &branchTaskHandles,
    const Expr &branchExpr) const {
  std::vector<std::string> liveNames;
  for (const auto &[name, state] : branchTaskHandles) {
    if (taskHandlesBefore.find(name) == taskHandlesBefore.end() && state.live) {
      liveNames.push_back(name);
    }
  }
  std::sort(liveNames.begin(), liveNames.end());
  if (!liveNames.empty()) {
    return host_.failExprDiagnostic(
        branchExpr, "task handle must be waited before scope end: " + liveNames.front());
  }
  return true;
}

void BorrowChecker::mergeIfTaskHandles(
    const std::unordered_map<std::string, TaskHandleState> &taskHandlesBefore,
    const std::unordered_map<std::string, TaskHandleState> &thenTaskHandles,
    bool thenReturns,
    const std::unordered_map<std::string, TaskHandleState> &elseTaskHandles,
    bool elseReturns,
    BorrowCheckerState &state) const {
  std::unordered_map<std::string, TaskHandleState> merged;
  for (const auto &[name, beforeState] : taskHandlesBefore) {
    if (thenReturns && elseReturns) {
      TaskHandleState deadState = beforeState;
      deadState.live = false;
      deadState.waited = true;
      merged.emplace(name, std::move(deadState));
      continue;
    }
    const auto thenIt = thenTaskHandles.find(name);
    const auto elseIt = elseTaskHandles.find(name);
    const TaskHandleState &thenState =
        thenIt != thenTaskHandles.end() ? thenIt->second : beforeState;
    const TaskHandleState &elseState =
        elseIt != elseTaskHandles.end() ? elseIt->second : beforeState;
    if (thenReturns) {
      merged.emplace(name, elseState);
      continue;
    }
    if (elseReturns) {
      merged.emplace(name, thenState);
      continue;
    }
    TaskHandleState nextState = beforeState;
    nextState.live = thenState.live || elseState.live;
    nextState.waited = thenState.waited || elseState.waited;
    if (thenState.waited) {
      nextState.waitLine = thenState.waitLine;
      nextState.waitColumn = thenState.waitColumn;
    } else if (elseState.waited) {
      nextState.waitLine = elseState.waitLine;
      nextState.waitColumn = elseState.waitColumn;
    }
    merged.emplace(name, std::move(nextState));
  }
  state.taskHandles = std::move(merged);
}

bool BorrowChecker::validateNoLiveTaskHandlesAtReturn(const Expr &returnStmt,
                                                      const BorrowCheckerState &state) const {
  std::vector<std::string> liveNames;
  for (const auto &[name, handleState] : state.taskHandles) {
    if (handleState.live) {
      liveNames.push_back(name);
    }
  }
  std::sort(liveNames.begin(), liveNames.end());
  if (liveNames.empty()) {
    return true;
  }
  return host_.failExprDiagnostic(returnStmt,
                                  "task handle must be waited before return: " + liveNames.front());
}

bool BorrowChecker::validateNoLiveTaskHandlesAtDefinitionEnd(const BorrowReadContext &ctx) const {
  std::vector<std::string> liveNames;
  for (const auto &[name, handleState] : ctx.state.taskHandles) {
    if (handleState.live) {
      liveNames.push_back(name);
    }
  }
  std::sort(liveNames.begin(), liveNames.end());
  if (liveNames.empty()) {
    return true;
  }
  if (ctx.currentDefinition != nullptr) {
    return host_.failDefinitionDiagnostic(*ctx.currentDefinition,
                                          "task handle must be waited before definition end: " +
                                              liveNames.front());
  }
  return host_.failUncontextualizedDiagnostic("task handle must be waited before definition end: " +
                                              liveNames.front());
}

} // namespace primec::semantics
