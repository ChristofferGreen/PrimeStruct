#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"

#include <algorithm>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace primec::semantics {
namespace {

struct PickArm {
  const Expr *expr = nullptr;
  const SumVariant *variant = nullptr;
  std::string binderName;
  bool hasPayloadBinder = false;
};

BindingInfo payloadBindingForVariant(const SumVariant &variant, bool isMutable = false) {
  BindingInfo binding;
  binding.typeName = variant.payloadType;
  if (!variant.payloadTemplateArgs.empty()) {
    binding.typeTemplateArg = joinTemplateArgs(variant.payloadTemplateArgs);
  }
  binding.isMutable = isMutable;
  return binding;
}

// Marks a payload binding as lent by its sum for as long as its arm is validated.
struct LentPickPayloadScope {
  LentPickPayloadScope(std::unordered_set<std::string> &bindersIn,
                       const std::string &nameIn,
                       bool lent)
      : binders(bindersIn), name(nameIn), inserted(lent && binders.insert(nameIn).second) {
  }
  ~LentPickPayloadScope() {
    if (inserted) {
      binders.erase(name);
    }
  }
  LentPickPayloadScope(const LentPickPayloadScope &) = delete;
  LentPickPayloadScope &operator=(const LentPickPayloadScope &) = delete;

  std::unordered_set<std::string> &binders;
  std::string name;
  bool inserted;
};

std::string joinVariantNames(const std::vector<std::string> &names) {
  std::string out;
  for (const std::string &name : names) {
    if (!out.empty()) {
      out += ", ";
    }
    out += name;
  }
  return out;
}

std::string pickBindingTypeText(const BindingInfo &binding) {
  if (binding.typeTemplateArg.empty()) {
    return binding.typeName;
  }
  return binding.typeName + "<" + binding.typeTemplateArg + ">";
}

bool isStatusOnlyResultTypeText(const std::string &typeText) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(normalizeBindingTypeName(typeText),
                             base,
                             argText)) {
    return false;
  }
  base = normalizeBindingTypeName(base);
  if (base != "Result" && base != "std/result/Result" &&
      base != "/std/result/Result") {
    return false;
  }
  std::vector<std::string> args;
  return splitTopLevelTemplateArgs(argText, args) && args.size() == 1;
}

std::string statusOnlyResultPickDiagnostic(const std::string &typeText) {
  return "status-only " + typeText +
         " is not an imported stdlib Result sum; import /std/result/* to use "
         "the Result<E> sum with pick, or keep using Result compatibility helpers";
}

const SumVariant *findVariantByName(const Definition &sumDef,
                                    const std::string &name) {
  for (const auto &variant : sumDef.sumVariants) {
    if (variant.name == name) {
      return &variant;
    }
  }
  return nullptr;
}

bool isPickArmEnvelopeBase(const Expr &candidate) {
  return candidate.kind() == Expr::Kind::Call && !candidate.isBinding && !candidate.isMethodCall &&
         !candidate.isFieldAccess && candidate.hasBodyArguments && !candidate.name().empty() &&
         candidate.templateArgs().empty() && !hasNamedArguments(candidate.argNames());
}

bool isPayloadPickArmEnvelope(const Expr &candidate) {
  return isPickArmEnvelopeBase(candidate) && candidate.args().size() == 1 &&
         candidate.args().front().kind() == Expr::Kind::Name;
}

bool isUnitCallPickArmEnvelope(const Expr &candidate) {
  return isPickArmEnvelopeBase(candidate) && candidate.args().empty();
}

bool isUnitBindingPickArmEnvelope(const Expr &candidate) {
  return candidate.kind() == Expr::Kind::Call && candidate.isBinding && !candidate.isMethodCall &&
         !candidate.isFieldAccess && !candidate.name().empty() && candidate.transforms().empty() &&
         candidate.templateArgs().empty() && !candidate.hasBodyArguments &&
         candidate.bodyArguments().empty() && candidate.args().size() == 1 &&
         candidate.argNames().size() == 1 && !candidate.argNames().front().has_value();
}

std::vector<const Expr *> pickArmBodyExprs(const Expr &arm) {
  std::vector<const Expr *> out;
  if (isPayloadPickArmEnvelope(arm) || isUnitCallPickArmEnvelope(arm)) {
    out.reserve(arm.bodyArguments().size());
    for (const Expr &bodyExpr : arm.bodyArguments()) {
      out.push_back(&bodyExpr);
    }
    return out;
  }
  if (!isUnitBindingPickArmEnvelope(arm)) {
    return out;
  }
  const Expr &initializer = arm.args().front();
  if (initializer.kind() == Expr::Kind::Call && initializer.name() == "block" &&
      initializer.hasBodyArguments && initializer.args().empty()) {
    out.reserve(initializer.bodyArguments().size());
    for (const Expr &bodyExpr : initializer.bodyArguments()) {
      out.push_back(&bodyExpr);
    }
    return out;
  }
  out.push_back(&initializer);
  return out;
}

const std::vector<Expr> *pickArmBodyRange(const Expr &arm) {
  if (isPayloadPickArmEnvelope(arm) || isUnitCallPickArmEnvelope(arm)) {
    return &arm.bodyArguments();
  }
  if (!isUnitBindingPickArmEnvelope(arm)) {
    return nullptr;
  }
  const Expr &initializer = arm.args().front();
  if (initializer.kind() == Expr::Kind::Call && initializer.name() == "block" &&
      initializer.hasBodyArguments && initializer.args().empty()) {
    return &initializer.bodyArguments();
  }
  return nullptr;
}

ReturnKind combinePickNumericReturnKinds(ReturnKind left, ReturnKind right) {
  if (left == ReturnKind::Unknown || right == ReturnKind::Unknown) {
    return ReturnKind::Unknown;
  }
  if (left == ReturnKind::Bool || right == ReturnKind::Bool ||
      left == ReturnKind::String || right == ReturnKind::String ||
      left == ReturnKind::Void || right == ReturnKind::Void ||
      left == ReturnKind::Array || right == ReturnKind::Array) {
    return ReturnKind::Unknown;
  }
  if (left == ReturnKind::Float64 || right == ReturnKind::Float64) {
    return ReturnKind::Float64;
  }
  if (left == ReturnKind::Float32 || right == ReturnKind::Float32) {
    return ReturnKind::Float32;
  }
  if (isNarrowIntegerReturnKind(left) || isNarrowIntegerReturnKind(right)) {
    return left == right ? left : ReturnKind::Unknown;
  }
  if (left == ReturnKind::UInt8 || right == ReturnKind::UInt8) {
    return (left == ReturnKind::UInt8 && right == ReturnKind::UInt8) ? ReturnKind::UInt8 : ReturnKind::Unknown;
  }
  if (left == ReturnKind::UInt64 || right == ReturnKind::UInt64) {
    return (left == ReturnKind::UInt64 && right == ReturnKind::UInt64)
               ? ReturnKind::UInt64
               : ReturnKind::Unknown;
  }
  if (left == ReturnKind::Int64 || right == ReturnKind::Int64) {
    if ((left == ReturnKind::Int64 || left == ReturnKind::Int) &&
        (right == ReturnKind::Int64 || right == ReturnKind::Int)) {
      return ReturnKind::Int64;
    }
    return ReturnKind::Unknown;
  }
  if (left == ReturnKind::Int && right == ReturnKind::Int) {
    return ReturnKind::Int;
  }
  return ReturnKind::Unknown;
}

} // namespace

bool TypeCheckerExprs::resolveStatusOnlyResultTypeTextForPickTarget(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    std::string &typeTextOut) {
  auto checkBinding = [&](const BindingInfo &binding) {
    const std::string typeText = pickBindingTypeText(binding);
    if (!isStatusOnlyResultTypeText(typeText)) {
      return false;
    }
    typeTextOut = typeText;
    return true;
  };
  auto checkTypeText = [&](const std::string &typeText) {
    if (!isStatusOnlyResultTypeText(typeText)) {
      return false;
    }
    typeTextOut = typeText;
    return true;
  };

  if (expr.kind() == Expr::Kind::Name) {
    if (const BindingInfo *paramBinding = findParamBinding(params, expr.name())) {
      if (checkBinding(*paramBinding)) {
        return true;
      }
    }
    auto localIt = locals.find(expr.name());
    if (localIt != locals.end() && checkBinding(localIt->second)) {
      return true;
    }
  }

  BindingInfo inferredBinding;
  if ((inferExplicitSumConstructorBinding(expr, inferredBinding) ||
       inference_.inferBindingTypeFromInitializer(expr, params, locals, inferredBinding)) &&
      checkBinding(inferredBinding)) {
    return true;
  }

  std::string inferredTypeText;
  if (inference_.inferQueryExprTypeText(expr, params, locals, inferredTypeText) &&
      checkTypeText(inferredTypeText)) {
    return true;
  }
  return false;
}

bool TypeCheckerExprs::isMutableBindingExpr(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr) const {
  if (expr.kind() != Expr::Kind::Name) {
    return false;
  }
  if (const BindingInfo *paramBinding = findParamBinding(params, expr.name())) {
    return paramBinding->isMutable;
  }
  auto localIt = locals.find(expr.name());
  return localIt != locals.end() && localIt->second.isMutable;
}

std::vector<std::pair<std::string, BindingInfo>>
TypeCheckerExprs::pickArmPayloadBindings(const Expr &pickExpr,
                                         const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const std::string &namespacePrefix) {
  std::vector<std::pair<std::string, BindingInfo>> bindings(pickExpr.bodyArguments().size());
  if (pickExpr.args().size() != 1) {
    return bindings;
  }
  const Expr &target = pickExpr.args().front();
  const Definition *sumDef =
      resolvePickSumDefinitionForExpr(target, params, locals, namespacePrefix);
  if (sumDef == nullptr) {
    return bindings;
  }
  const bool targetIsMutable = isMutableBindingExpr(params, locals, target);
  for (size_t armIndex = 0; armIndex < pickExpr.bodyArguments().size(); ++armIndex) {
    const Expr &arm = pickExpr.bodyArguments()[armIndex];
    if (!isPayloadPickArmEnvelope(arm)) {
      continue;
    }
    const SumVariant *variant = findVariantByName(*sumDef, arm.name());
    if (variant == nullptr || !variant->hasPayload) {
      continue;
    }
    bindings[armIndex] = {arm.args().front().name(),
                          payloadBindingForVariant(*variant, targetIsMutable)};
  }
  return bindings;
}

bool TypeCheckerExprs::validatePickExpr(const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals,
                                        const Expr &expr) {
  auto failPickDiagnostic = [&](const Expr &diagnosticExpr, std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(diagnosticExpr, std::move(message));
  };
  if (hasNamedArguments(expr.argNames())) {
    return failPickDiagnostic(expr, "named arguments not supported for builtin calls");
  }
  if (!expr.templateArgs().empty()) {
    return failPickDiagnostic(expr, "pick does not accept template arguments");
  }
  if (expr.args().size() != 1) {
    return failPickDiagnostic(expr, "pick requires exactly one sum value");
  }
  if (!expr.hasBodyArguments || expr.bodyArguments().empty()) {
    return failPickDiagnostic(expr, "pick requires variant arms");
  }

  const Expr &target = expr.args().front();
  if (!validateExpr(params, locals, target)) {
    return false;
  }
  const Definition *sumDef =
      resolvePickSumDefinitionForExpr(target, params, locals, expr.namespacePrefix());
  if (sumDef == nullptr) {
    std::string statusOnlyResultTypeText;
    if (resolveStatusOnlyResultTypeTextForPickTarget(target,
                                                     params,
                                                     locals,
                                                     statusOnlyResultTypeText)) {
      return failPickDiagnostic(
          target,
          statusOnlyResultPickDiagnostic(statusOnlyResultTypeText));
    }
    return failPickDiagnostic(target, "pick target requires sum value");
  }
  const bool targetIsMutable = isMutableBindingExpr(params, locals, target);

  std::vector<PickArm> arms;
  arms.reserve(expr.bodyArguments().size());
  std::unordered_set<std::string> seenVariants;
  for (const Expr &arm : expr.bodyArguments()) {
    const bool payloadArm = isPayloadPickArmEnvelope(arm);
    const bool unitArm = isUnitCallPickArmEnvelope(arm) ||
                         isUnitBindingPickArmEnvelope(arm);
    if (!payloadArm && !unitArm) {
      return failPickDiagnostic(
          arm,
          "pick arms require variant(payload) block for " + sumDef->fullPath);
    }
    const SumVariant *variant = findVariantByName(*sumDef, arm.name());
    if (variant == nullptr) {
      return failPickDiagnostic(arm,
                                "unknown pick variant on " + sumDef->fullPath + ": " + arm.name());
    }
    if (!seenVariants.insert(arm.name()).second) {
      return failPickDiagnostic(
          arm, "duplicate pick variant on " + sumDef->fullPath + ": " + arm.name());
    }
    if (variant->hasPayload && !payloadArm) {
      return failPickDiagnostic(
          arm,
          "pick arms require variant(payload) block for " + sumDef->fullPath);
    }
    if (!variant->hasPayload && payloadArm) {
      return failPickDiagnostic(
          arm,
          "pick unit variant arm does not accept payload binder: " +
              sumDef->fullPath + "/" + variant->name);
    }
    arms.push_back(
        PickArm{&arm, variant, payloadArm ? arm.args().front().name() : std::string{}, payloadArm});
  }

  std::vector<std::string> missingVariants;
  for (const auto &variant : sumDef->sumVariants) {
    if (seenVariants.count(variant.name) == 0) {
      missingVariants.push_back(variant.name);
    }
  }
  if (!missingVariants.empty()) {
    return failPickDiagnostic(
        expr,
        "missing pick variants for " + sumDef->fullPath + ": " +
            joinVariantNames(missingVariants));
  }

  std::optional<ReturnKind> combinedKind;
  bool sawString = false;
  bool sawNonString = false;
  // Moves are tracked per arm: each arm starts from the state before the `pick`, a payload binding's move
  // state ends with its arm, and after the `pick` a binding is moved when an arm moved it.
  const std::unordered_set<std::string> movedBefore =
      state_.currentValidationState.borrowState.movedBindings;
  std::unordered_set<std::string> movedAfter;
  for (const PickArm &arm : arms) {
    state_.currentValidationState.borrowState.movedBindings = movedBefore;
    if (arm.hasPayloadBinder) {
      state_.currentValidationState.borrowState.movedBindings.erase(arm.binderName);
    }
    std::unordered_map<std::string, BindingInfo> branchLocals = locals;
    if (arm.hasPayloadBinder &&
        (isParam(params, arm.binderName) ||
         branchLocals.count(arm.binderName) > 0)) {
      return failPickDiagnostic(
          *arm.expr,
          "pick payload binder conflicts with existing binding: " +
              arm.binderName);
    }
    PickPayloadOwner payloadOwner = PickPayloadOwner::Untracked;
    if (arm.hasPayloadBinder) {
      const BindingInfo payloadBinding = payloadBindingForVariant(*arm.variant, targetIsMutable);
      payloadOwner = borrowChecker_.pickPayloadOwner(
          params, locals, target, payloadBinding, expr.namespacePrefix(), borrowReadContext());
      inference_.insertLocalBinding(branchLocals, arm.binderName, payloadBinding);
    }
    LentPickPayloadScope lentPayloadScope(
        state_.currentValidationState.borrowState.lentPickPayloadBinders,
        arm.binderName,
        payloadOwner == PickPayloadOwner::Lent);

    const Expr *valueExpr = nullptr;
    bool sawReturn = false;
    const std::vector<const Expr *> bodyExprs = pickArmBodyExprs(*arm.expr);
    for (const Expr *bodyExprPtr : bodyExprs) {
      const Expr &bodyExpr = *bodyExprPtr;
      if (isSyntheticBlockValueBinding(bodyExpr)) {
        if (!validateExpr(params, branchLocals, bodyExpr.args().front())) {
          return false;
        }
        if (!sawReturn) {
          valueExpr = &bodyExpr.args().front();
        }
        continue;
      }
      if (bodyExpr.isBinding) {
        bool handledBinding = false;
        if (!host_.validateBindingStatement(params,
                                            branchLocals,
                                            bodyExpr,
                                            true,
                                            bodyExpr.namespacePrefix(),
                                            false,
                                            handledBinding)) {
          return false;
        }
        if (!handledBinding) {
          return failPickDiagnostic(bodyExpr, "pick arm binding is invalid");
        }
        continue;
      }
      if (isReturnCall(bodyExpr)) {
        if (bodyExpr.args().size() != 1) {
          return failPickDiagnostic(bodyExpr,
                                    "return requires a value in pick arm");
        }
        if (!validateExpr(params, branchLocals, bodyExpr.args().front())) {
          return false;
        }
        valueExpr = &bodyExpr.args().front();
        sawReturn = true;
        continue;
      }
      if (!validateExpr(params, branchLocals, bodyExpr)) {
        return false;
      }
      if (!sawReturn) {
        valueExpr = &bodyExpr;
      }
    }
    if (valueExpr == nullptr) {
      return failPickDiagnostic(*arm.expr,
                                "pick arm must produce a value: " +
                                    arm.variant->name);
    }
    if (arm.hasPayloadBinder) {
      // Moving the payload out leaves the sum that owned it without a value.
      if (payloadOwner == PickPayloadOwner::Binding &&
          state_.currentValidationState.borrowState.movedBindings.count(arm.binderName) > 0) {
        borrowChecker_.recordMovedBinding(
            target, target.name(), state_.currentValidationState.borrowState);
      }
      state_.currentValidationState.borrowState.movedBindings.erase(arm.binderName);
    }
    movedAfter.insert(state_.currentValidationState.borrowState.movedBindings.begin(),
                      state_.currentValidationState.borrowState.movedBindings.end());
    ReturnKind armKind = inference_.inferExprReturnKind(*valueExpr, params, branchLocals);
    // A field or an element that holds a vector or a struct is an aggregate like the constructor, call or
    // local of another arm.
    if (BindingInfo placeBinding; armKind == ReturnKind::Unknown &&
                                  valueExpr->kind() == Expr::Kind::Call &&
                                  inference_.inferBindingTypeFromInitializer(
                                      *valueExpr, params, branchLocals, placeBinding)) {
      const std::string placeType = normalizeBindingTypeName(placeBinding.typeName);
      const auto importIt = nameResolver_.importAliases().find(placeType);
      if (placeType == "vector" ||
          !resolveStructTypePath(placeType, expr.namespacePrefix(), state_.structNames).empty() ||
          (importIt != nameResolver_.importAliases().end() &&
           state_.structNames.count(importIt->second) > 0)) {
        armKind = ReturnKind::Array;
      }
    }
    if (armKind == ReturnKind::Void) {
      if (isStructConstructorValueExpr(*valueExpr)) {
        armKind = ReturnKind::Unknown;
      } else {
        return failPickDiagnostic(*valueExpr,
                                  "pick arms must produce a value");
      }
    }
    sawString = sawString || armKind == ReturnKind::String;
    sawNonString = sawNonString || (armKind != ReturnKind::String &&
                                   armKind != ReturnKind::Unknown);
    if (!combinedKind.has_value()) {
      combinedKind = armKind;
    } else if (*combinedKind != armKind) {
      combinedKind = combinePickNumericReturnKinds(*combinedKind, armKind);
    }
  }
  if (sawString && sawNonString) {
    return failPickDiagnostic(expr, "pick branches must return compatible types");
  }
  if (combinedKind.has_value() && *combinedKind == ReturnKind::Unknown &&
      (sawString || sawNonString)) {
    return failPickDiagnostic(expr, "pick branches must return compatible types");
  }
  return true;
}

ReturnKind TypeCheckerExprs::inferPickExprReturnKind(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals) {
  if (!isPickCall(expr) || expr.args().size() != 1 || expr.bodyArguments().empty()) {
    return ReturnKind::Unknown;
  }
  const Definition *sumDef =
      resolvePickSumDefinitionForExpr(expr.args().front(), params, locals, expr.namespacePrefix());
  if (sumDef == nullptr) {
    return ReturnKind::Unknown;
  }
  const bool targetIsMutable = isMutableBindingExpr(params, locals, expr.args().front());

  std::optional<ReturnKind> combinedKind;
  for (const Expr &arm : expr.bodyArguments()) {
    const bool payloadArm = isPayloadPickArmEnvelope(arm);
    const bool unitArm = isUnitCallPickArmEnvelope(arm) ||
                         isUnitBindingPickArmEnvelope(arm);
    if (!payloadArm && !unitArm) {
      return ReturnKind::Unknown;
    }
    const SumVariant *variant = findVariantByName(*sumDef, arm.name());
    if (variant == nullptr) {
      return ReturnKind::Unknown;
    }
    if (variant->hasPayload != payloadArm) {
      return ReturnKind::Unknown;
    }
    std::unordered_map<std::string, BindingInfo> branchLocals = locals;
    if (payloadArm) {
      inference_.insertLocalBinding(branchLocals,
                                    arm.args().front().name(),
                                    payloadBindingForVariant(*variant, targetIsMutable));
    }

    const Expr *valueExpr = nullptr;
    bool sawReturn = false;
    const std::vector<const Expr *> bodyExprs = pickArmBodyExprs(arm);
    for (const Expr *bodyExprPtr : bodyExprs) {
      const Expr &bodyExpr = *bodyExprPtr;
      if (isSyntheticBlockValueBinding(bodyExpr)) {
        if (!sawReturn) {
          valueExpr = &bodyExpr.args().front();
        }
        continue;
      }
      if (bodyExpr.isBinding) {
        BindingInfo binding;
        std::optional<std::string> restrictType;
        if (!parseBindingInfo(bodyExpr,
                              bodyExpr.namespacePrefix(),
                              state_.structNames,
                              nameResolver_.importAliases(),
                              binding,
                              restrictType,
                              diagnostics_.error(),
                              &state_.sumNames)) {
          return ReturnKind::Unknown;
        }
        const bool hasExplicitType = hasExplicitBindingTypeTransform(bodyExpr);
        const bool explicitAutoType =
            hasExplicitType && normalizeBindingTypeName(binding.typeName) == "auto";
        if (bodyExpr.args().size() == 1 && (!hasExplicitType || explicitAutoType)) {
          (void)inference_.inferBindingTypeFromInitializer(
              bodyExpr.args().front(), params, branchLocals, binding, &bodyExpr);
        }
        inference_.insertLocalBinding(branchLocals, bodyExpr.name(), std::move(binding));
        continue;
      }
      if (isReturnCall(bodyExpr)) {
        if (bodyExpr.args().size() != 1) {
          return ReturnKind::Unknown;
        }
        valueExpr = &bodyExpr.args().front();
        sawReturn = true;
        continue;
      }
      if (!sawReturn) {
        valueExpr = &bodyExpr;
      }
    }
    if (valueExpr == nullptr) {
      return ReturnKind::Unknown;
    }
    const ReturnKind armKind = inference_.inferExprReturnKind(*valueExpr, params, branchLocals);
    if (!combinedKind.has_value()) {
      combinedKind = armKind;
    } else if (*combinedKind != armKind) {
      combinedKind = combinePickNumericReturnKinds(*combinedKind, armKind);
    }
  }
  return combinedKind.value_or(ReturnKind::Unknown);
}

bool TypeCheckerExprs::inferPickExprTypeText(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    std::string &typeTextOut) {
  typeTextOut.clear();
  if (!isPickCall(expr) || expr.args().size() != 1 || expr.bodyArguments().empty()) {
    return false;
  }
  const Definition *sumDef =
      resolvePickSumDefinitionForExpr(expr.args().front(), params, locals, expr.namespacePrefix());
  if (sumDef == nullptr) {
    return false;
  }
  const bool targetIsMutable = isMutableBindingExpr(params, locals, expr.args().front());

  auto resolveStructPathForTypeText = [&](const std::string &typeText) {
    const std::string normalizedType = normalizeBindingTypeName(typeText);
    if (normalizedType.empty()) {
      return std::string{};
    }
    if (normalizedType.front() == '/') {
      return state_.structNames.count(normalizedType) > 0 ? normalizedType : std::string{};
    }
    std::string resolved =
        resolveStructTypePath(normalizedType, expr.namespacePrefix(), state_.structNames);
    if (!resolved.empty()) {
      return resolved;
    }
    auto importIt = nameResolver_.importAliases().find(normalizedType);
    if (importIt != nameResolver_.importAliases().end() &&
        state_.structNames.count(importIt->second) > 0) {
      return importIt->second;
    }
    return std::string{};
  };

  auto typeTextsMatch = [&](const std::string &left, const std::string &right) {
    if (normalizeBindingTypeName(left) == normalizeBindingTypeName(right)) {
      return true;
    }
    const std::string leftStruct = resolveStructPathForTypeText(left);
    const std::string rightStruct = resolveStructPathForTypeText(right);
    return !leftStruct.empty() && leftStruct == rightStruct;
  };

  auto inferValueTypeText =
      [&](const Expr &valueExpr,
          const std::unordered_map<std::string, BindingInfo> &branchLocals,
          std::string &valueTypeTextOut) {
        valueTypeTextOut.clear();
        if (inference_.inferQueryExprTypeText(valueExpr, params, branchLocals, valueTypeTextOut) &&
            !valueTypeTextOut.empty()) {
          return true;
        }
        const std::string structPath =
            inference_.inferStructReturnPath(valueExpr, params, branchLocals);
        if (!structPath.empty()) {
          valueTypeTextOut = structPath;
          return true;
        }
        const ReturnKind kind = inference_.inferExprReturnKind(valueExpr, params, branchLocals);
        if (kind == ReturnKind::Unknown || kind == ReturnKind::Void ||
            kind == ReturnKind::Array) {
          return false;
        }
        valueTypeTextOut = typeNameForReturnKind(kind);
        return !valueTypeTextOut.empty();
      };

  std::optional<std::string> combinedTypeText;
  for (const Expr &arm : expr.bodyArguments()) {
    const bool payloadArm = isPayloadPickArmEnvelope(arm);
    const bool unitArm = isUnitCallPickArmEnvelope(arm) ||
                         isUnitBindingPickArmEnvelope(arm);
    if (!payloadArm && !unitArm) {
      return false;
    }
    const SumVariant *variant = findVariantByName(*sumDef, arm.name());
    if (variant == nullptr || variant->hasPayload != payloadArm) {
      return false;
    }

    std::unordered_map<std::string, BindingInfo> branchLocals = locals;
    if (payloadArm) {
      inference_.insertLocalBinding(branchLocals,
                                    arm.args().front().name(),
                                    payloadBindingForVariant(*variant, targetIsMutable));
    }

    const Expr *valueExpr = nullptr;
    bool sawReturn = false;
    const std::vector<const Expr *> bodyExprs = pickArmBodyExprs(arm);
    for (const Expr *bodyExprPtr : bodyExprs) {
      const Expr &bodyExpr = *bodyExprPtr;
      if (isSyntheticBlockValueBinding(bodyExpr)) {
        if (!sawReturn) {
          valueExpr = &bodyExpr.args().front();
        }
        continue;
      }
      if (bodyExpr.isBinding) {
        BindingInfo binding;
        std::optional<std::string> restrictType;
        if (!parseBindingInfo(bodyExpr,
                              bodyExpr.namespacePrefix(),
                              state_.structNames,
                              nameResolver_.importAliases(),
                              binding,
                              restrictType,
                              diagnostics_.error(),
                              &state_.sumNames)) {
          return false;
        }
        const bool hasExplicitType = hasExplicitBindingTypeTransform(bodyExpr);
        const bool explicitAutoType =
            hasExplicitType && normalizeBindingTypeName(binding.typeName) == "auto";
        if (bodyExpr.args().size() == 1 && (!hasExplicitType || explicitAutoType)) {
          (void)inference_.inferBindingTypeFromInitializer(
              bodyExpr.args().front(), params, branchLocals, binding, &bodyExpr);
        }
        inference_.insertLocalBinding(branchLocals, bodyExpr.name(), std::move(binding));
        continue;
      }
      if (isReturnCall(bodyExpr)) {
        if (bodyExpr.args().size() != 1) {
          return false;
        }
        valueExpr = &bodyExpr.args().front();
        sawReturn = true;
        continue;
      }
      if (!sawReturn) {
        valueExpr = &bodyExpr;
      }
    }
    if (valueExpr == nullptr) {
      return false;
    }

    std::string armTypeText;
    if (!inferValueTypeText(*valueExpr, branchLocals, armTypeText)) {
      return false;
    }
    if (!combinedTypeText.has_value()) {
      combinedTypeText = armTypeText;
      continue;
    }
    if (typeTextsMatch(*combinedTypeText, armTypeText)) {
      continue;
    }
    const ReturnKind combinedKind =
        combinePickNumericReturnKinds(returnKindForTypeName(*combinedTypeText),
                                      returnKindForTypeName(armTypeText));
    if (combinedKind == ReturnKind::Unknown || combinedKind == ReturnKind::Array ||
        combinedKind == ReturnKind::Void) {
      return false;
    }
    combinedTypeText = typeNameForReturnKind(combinedKind);
  }
  if (!combinedTypeText.has_value() || combinedTypeText->empty()) {
    return false;
  }
  typeTextOut = *combinedTypeText;
  return true;
}

std::string TypeCheckerExprs::inferPickExprStructReturnPath(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals) {
  std::string typeText;
  if (!inferPickExprTypeText(expr, params, locals, typeText) || typeText.empty()) {
    return {};
  }
  const std::string normalizedType = normalizeBindingTypeName(typeText);
  if (normalizedType.empty()) {
    return {};
  }
  if (normalizedType.front() == '/') {
    return state_.structNames.count(normalizedType) > 0 ? normalizedType : std::string{};
  }
  std::string resolved =
      resolveStructTypePath(normalizedType, expr.namespacePrefix(), state_.structNames);
  if (!resolved.empty()) {
    return resolved;
  }
  auto importIt = nameResolver_.importAliases().find(normalizedType);
  if (importIt != nameResolver_.importAliases().end() &&
      state_.structNames.count(importIt->second) > 0) {
    return importIt->second;
  }
  return {};
}

bool TypeCheckerExprs::validatePickStatement(const std::vector<ParameterInfo> &params,
                                             std::unordered_map<std::string, BindingInfo> &locals,
                                             const Expr &stmt,
                                             ReturnKind returnKind,
                                             bool allowReturn,
                                             bool allowBindings,
                                             bool *sawReturn,
                                             const std::string &namespacePrefix,
                                             const std::vector<Expr> *enclosingStatements,
                                             size_t statementIndex,
                                             bool &handled) {
  handled = false;
  if (!isPickCall(stmt)) {
    return true;
  }
  handled = true;

  auto failPickStatementDiagnostic = [&](const Expr &diagnosticExpr, std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(diagnosticExpr, std::move(message));
  };
  if (hasNamedArguments(stmt.argNames())) {
    return failPickStatementDiagnostic(stmt, "named arguments not supported for builtin calls");
  }
  if (!stmt.templateArgs().empty()) {
    return failPickStatementDiagnostic(stmt, "pick does not accept template arguments");
  }
  if (stmt.args().size() != 1) {
    return failPickStatementDiagnostic(stmt, "pick requires exactly one sum value");
  }
  if (!stmt.hasBodyArguments || stmt.bodyArguments().empty()) {
    return failPickStatementDiagnostic(stmt, "pick requires variant arms");
  }
  if (!validateExpr(params, locals, stmt.args().front())) {
    return false;
  }
  const Definition *sumDef =
      resolvePickSumDefinitionForExpr(stmt.args().front(), params, locals, namespacePrefix);
  if (sumDef == nullptr) {
    std::string statusOnlyResultTypeText;
    if (resolveStatusOnlyResultTypeTextForPickTarget(
            stmt.args().front(), params, locals, statusOnlyResultTypeText)) {
      return failPickStatementDiagnostic(stmt.args().front(),
                                         statusOnlyResultPickDiagnostic(statusOnlyResultTypeText));
    }
    return failPickStatementDiagnostic(stmt.args().front(), "pick target requires sum value");
  }
  const bool targetIsMutable = isMutableBindingExpr(params, locals, stmt.args().front());

  std::unordered_set<std::string> seenVariants;
  for (const Expr &arm : stmt.bodyArguments()) {
    const bool payloadArm = isPayloadPickArmEnvelope(arm);
    const bool unitArm = isUnitCallPickArmEnvelope(arm) ||
                         isUnitBindingPickArmEnvelope(arm);
    if (!payloadArm && !unitArm) {
      return failPickStatementDiagnostic(
          arm,
          "pick arms require variant(payload) block for " + sumDef->fullPath);
    }
    const SumVariant *variant = findVariantByName(*sumDef, arm.name());
    if (variant == nullptr) {
      return failPickStatementDiagnostic(
          arm, "unknown pick variant on " + sumDef->fullPath + ": " + arm.name());
    }
    if (!seenVariants.insert(arm.name()).second) {
      return failPickStatementDiagnostic(
          arm, "duplicate pick variant on " + sumDef->fullPath + ": " + arm.name());
    }
    if (variant->hasPayload && !payloadArm) {
      return failPickStatementDiagnostic(
          arm,
          "pick arms require variant(payload) block for " + sumDef->fullPath);
    }
    if (!variant->hasPayload && payloadArm) {
      return failPickStatementDiagnostic(
          arm,
          "pick unit variant arm does not accept payload binder: " +
              sumDef->fullPath + "/" + variant->name);
    }
    if (payloadArm && (isParam(params, arm.args().front().name()) ||
                       locals.count(arm.args().front().name()) > 0)) {
      return failPickStatementDiagnostic(
          arm, "pick payload binder conflicts with existing binding: " + arm.args().front().name());
    }
  }
  std::vector<std::string> missingVariants;
  for (const auto &variant : sumDef->sumVariants) {
    if (seenVariants.count(variant.name) == 0) {
      missingVariants.push_back(variant.name);
    }
  }
  if (!missingVariants.empty()) {
    return failPickStatementDiagnostic(
        stmt,
        "missing pick variants for " + sumDef->fullPath + ": " +
            joinVariantNames(missingVariants));
  }

  const std::vector<Expr> *postMergeStatements = enclosingStatements;
  const size_t postMergeStartIndex =
      enclosingStatements == nullptr
          ? 0
          : std::min(statementIndex + 1, enclosingStatements->size());
  // Moves are tracked per arm: each arm starts from the state before the `pick`, a payload binding's move
  // state ends with its arm, and after the `pick` a binding is moved when an arm that falls through moved it.
  const std::unordered_set<std::string> movedBefore =
      state_.currentValidationState.borrowState.movedBindings;
  std::unordered_set<std::string> movedAfter;
  bool anyArmFallsThrough = false;
  for (const Expr &arm : stmt.bodyArguments()) {
    const SumVariant *variant = findVariantByName(*sumDef, arm.name());
    const bool payloadArm = isPayloadPickArmEnvelope(arm);
    if (variant == nullptr || (variant->hasPayload && !payloadArm)) {
      continue;
    }
    state_.currentValidationState.borrowState.movedBindings = movedBefore;
    if (payloadArm) {
      state_.currentValidationState.borrowState.movedBindings.erase(arm.args().front().name());
    }
    std::unordered_map<std::string, BindingInfo> branchLocals = locals;
    PickPayloadOwner payloadOwner = PickPayloadOwner::Untracked;
    if (payloadArm) {
      const BindingInfo payloadBinding = payloadBindingForVariant(*variant, targetIsMutable);
      payloadOwner = borrowChecker_.pickPayloadOwner(params,
                                                     locals,
                                                     stmt.args().front(),
                                                     payloadBinding,
                                                     namespacePrefix,
                                                     borrowReadContext());
      inference_.insertLocalBinding(branchLocals, arm.args().front().name(), payloadBinding);
    }
    LentPickPayloadScope lentPayloadScope(
        state_.currentValidationState.borrowState.lentPickPayloadBinders,
        payloadArm ? arm.args().front().name() : std::string(),
        payloadOwner == PickPayloadOwner::Lent);

    BorrowEndScope borrowScope(state_.currentValidationState.borrowState,
                               state_.currentValidationState.borrowState.endedReferenceBorrows);
    const std::vector<const Expr *> bodyExprs = pickArmBodyExprs(arm);
    const std::vector<Expr> *bodyRange = pickArmBodyRange(arm);
    for (size_t bodyIndex = 0; bodyIndex < bodyExprs.size(); ++bodyIndex) {
      const Expr &bodyExpr = *bodyExprs[bodyIndex];
      BorrowContinuationScope continuationScope(state_.currentValidationState.borrowState,
                                                &bodyExpr);
      if (bodyRange != nullptr) {
        continuationScope.push(bodyRange, bodyIndex + 1);
      }
      continuationScope.push(postMergeStatements, postMergeStartIndex);
      if (!host_.validateStatement(params,
                                   branchLocals,
                                   bodyExpr,
                                   returnKind,
                                   allowReturn,
                                   allowBindings,
                                   sawReturn,
                                   namespacePrefix,
                                   nullptr,
                                   bodyIndex,
                                   false)) {
        return false;
      }
      borrowChecker_.expireReferenceBorrowsForRanges(
          params,
          branchLocals,
          state_.currentValidationState.borrowState.tailLivenessRanges,
          state_.currentValidationState.borrowState);
    }
    if (payloadArm) {
      // Moving the payload out leaves the sum that owned it without a value.
      if (payloadOwner == PickPayloadOwner::Binding &&
          state_.currentValidationState.borrowState.movedBindings.count(arm.args().front().name()) >
              0) {
        borrowChecker_.recordMovedBinding(stmt.args().front(),
                                          stmt.args().front().name(),
                                          state_.currentValidationState.borrowState);
      }
      state_.currentValidationState.borrowState.movedBindings.erase(arm.args().front().name());
    }
    const bool endsWithReturn =
        !bodyExprs.empty() && bodyExprs.back()->kind() == Expr::Kind::Call &&
        !bodyExprs.back()->isBinding && bodyExprs.back()->name() == "return";
    if (!endsWithReturn) {
      anyArmFallsThrough = true;
      movedAfter.insert(state_.currentValidationState.borrowState.movedBindings.begin(),
                        state_.currentValidationState.borrowState.movedBindings.end());
    }
  }
  state_.currentValidationState.borrowState.movedBindings =
      anyArmFallsThrough ? std::move(movedAfter) : movedBefore;
  return true;
}

} // namespace primec::semantics
