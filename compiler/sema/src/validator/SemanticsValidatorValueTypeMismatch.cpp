#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"

#include "typecheck/AssignScalarTypeCheck.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <vector>

namespace primec::semantics {

// Type compatibility helpers for `assign(target, value)` and binding/element value checks.

namespace {

bool isPlainScalarKind(ReturnKind kind) {
  switch (kind) {
  case ReturnKind::Int:
  case ReturnKind::Int64:
  case ReturnKind::UInt64:
  case ReturnKind::UInt8:
  case ReturnKind::Int8:
  case ReturnKind::Int16:
  case ReturnKind::UInt16:
  case ReturnKind::UInt32:
  case ReturnKind::Float32:
  case ReturnKind::Float64:
  case ReturnKind::Bool:
  case ReturnKind::String:
    return true;
  default:
    return false;
  }
}

std::string trimAssignmentTypeText(std::string_view text) {
  size_t start = 0;
  while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
    ++start;
  }
  size_t end = text.size();
  while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
    --end;
  }
  return std::string(text.substr(start, end - start));
}

std::string unwrapReferenceTypeOnly(const std::string &typeText) {
  std::string current = normalizeBindingTypeName(trimAssignmentTypeText(typeText));
  while (!current.empty()) {
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(current, base, argText)) {
      break;
    }
    if (normalizeBindingTypeName(base) != "Reference") {
      break;
    }
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
      break;
    }
    current = normalizeBindingTypeName(trimAssignmentTypeText(args.front()));
  }
  return current;
}

bool isResultTypeNameBase(const std::string &base) {
  const std::string normalized = normalizeBindingTypeName(trimAssignmentTypeText(base));
  return normalized == "Result" || normalized == "/std/result/Result" ||
         normalized == "std/result/Result";
}

bool splitResultTypeArgs(const std::string &typeText,
                         bool &isBareResultOut,
                         std::vector<std::string> &argsOut) {
  isBareResultOut = false;
  argsOut.clear();
  const std::string normalized = normalizeBindingTypeName(trimAssignmentTypeText(typeText));
  if (isResultTypeNameBase(normalized)) {
    isBareResultOut = true;
    return true;
  }
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(normalized, base, argText) || !isResultTypeNameBase(base)) {
    return false;
  }
  return splitTopLevelTemplateArgs(argText, argsOut);
}

ReturnKind scalarOrVoidAssignKind(const std::string &typeText) {
  const std::string normalized = normalizeBindingTypeName(trimAssignmentTypeText(typeText));
  if (normalized.empty()) {
    return ReturnKind::Unknown;
  }
  if (normalized == "i32" || normalized == "int" || normalized == "FileError" ||
      normalized == "/FileError" || normalized == "/std/file/FileError") {
    return ReturnKind::Int;
  }
  if (normalized == "i64") {
    return ReturnKind::Int64;
  }
  if (normalized == "u64") {
    return ReturnKind::UInt64;
  }
  if (normalized == "u8") {
    return ReturnKind::UInt8;
  }
  if (normalized == "i8") {
    return ReturnKind::Int8;
  }
  if (normalized == "i16") {
    return ReturnKind::Int16;
  }
  if (normalized == "u16") {
    return ReturnKind::UInt16;
  }
  if (normalized == "u32") {
    return ReturnKind::UInt32;
  }
  if (normalized == "f32" || normalized == "float") {
    return ReturnKind::Float32;
  }
  if (normalized == "f64") {
    return ReturnKind::Float64;
  }
  if (normalized == "bool") {
    return ReturnKind::Bool;
  }
  if (normalized == "string") {
    return ReturnKind::String;
  }
  if (normalized == "integer") {
    return ReturnKind::Integer;
  }
  if (normalized == "decimal") {
    return ReturnKind::Decimal;
  }
  if (normalized == "complex") {
    return ReturnKind::Complex;
  }
  if (normalized == "void") {
    return ReturnKind::Void;
  }
  return ReturnKind::Unknown;
}

enum class AssignCollectionFamily { None, Vector, Map, Soa };

} // namespace

std::string
TypeCheckerExprs::valueTypeMismatch(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &value,
                                    const std::string &expectedTypeText) {
  const std::string expectedType = normalizeBindingTypeName(expectedTypeText);
  if (expectedType.empty()) {
    return {};
  }
  const ReturnKind expectedKind = returnKindForTypeName(expectedType);
  const ReturnKind actualKind = inference_.inferExprReturnKind(value, params, locals);
  if (expectedKind != ReturnKind::Unknown && expectedKind != ReturnKind::Array) {
    // Only a scalar kind of the same family converts (an `f32` into an `f64` element), as a binding does.
    const bool bothFloat =
        (expectedKind == ReturnKind::Float32 || expectedKind == ReturnKind::Float64) &&
        (actualKind == ReturnKind::Float32 || actualKind == ReturnKind::Float64);
    if (actualKind != ReturnKind::Unknown && actualKind != expectedKind && !bothFloat &&
        isPlainScalarKind(actualKind)) {
      return typeNameForReturnKind(actualKind);
    }
    if (actualKind == ReturnKind::String && expectedKind != ReturnKind::String) {
      return "string";
    }
    return {};
  }
  const std::string expectedStruct =
      resolveStructTypePath(expectedType, value.namespacePrefix(), state_.structNames);
  if (expectedStruct.empty() || state_.structNames.count(expectedStruct) == 0) {
    return {};
  }
  const std::string actualStruct = inference_.inferStructReturnPath(value, params, locals);
  if (state_.structNames.count(actualStruct) > 0) {
    if (actualStruct != expectedStruct) {
      return actualStruct.front() == '/' ? actualStruct.substr(1) : actualStruct;
    }
    return {};
  }
  if (actualKind == ReturnKind::String) {
    return "string";
  }
  if (actualKind != ReturnKind::Unknown && isPlainScalarKind(actualKind)) {
    return typeNameForReturnKind(actualKind);
  }
  return {};
}

bool TypeCheckerExprs::checkIndexedAssignmentTarget(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr) {
  (void)params;
  (void)locals;
  const Expr &target = expr.args().front();
  const std::string &definitionPath = state_.currentValidationState.context.definitionPath;
  noteVectorElementPlaces(definitionPath, target, false, state_.vectorElementPlaceSites);
  if (!isStdlibVectorElementRead(target)) {
    return true;
  }
  state_.vectorElementPlaceSites.addAssignedElement(definitionPath, target);
  return true;
}

bool TypeCheckerExprs::validateAssignmentValueType(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::string &explicitTargetTypeText,
    ReturnKind referenceFieldKind,
    const Expr *soaFieldViewReceiver,
    const std::string &soaFieldViewName) {
  const Expr &target = expr.args()[0];
  const Expr &rhs = expr.args()[1];
  const std::string &namespacePrefix = expr.namespacePrefix();

  auto findNamedBinding = [&](const std::string &name) -> const BindingInfo * {
    if (const BindingInfo *paramBinding = findParamBinding(params, name)) {
      return paramBinding;
    }
    const auto it = locals.find(name);
    return it != locals.end() ? &it->second : nullptr;
  };

  auto formatBindingType = [&](const BindingInfo &binding) -> std::string {
    return expectedBindingTypeText(binding);
  };

  auto resolveStructPathWithAliases = [&](const std::string &typeText,
                                          const std::string &scope) -> std::string {
    const std::string normalized = normalizeBindingTypeName(trimAssignmentTypeText(typeText));
    if (normalized.empty()) {
      return {};
    }
    std::string resolved = resolveStructTypePath(normalized, scope, state_.structNames);
    if (!resolved.empty()) {
      return resolved;
    }
    if (!namespacePrefix.empty() && scope != namespacePrefix) {
      resolved = resolveStructTypePath(normalized, namespacePrefix, state_.structNames);
      if (!resolved.empty()) {
        return resolved;
      }
    }
    if (normalized.find('/') == std::string::npos) {
      auto checkAliasMap =
          [&](const std::unordered_map<std::string, std::string> &aliases) -> std::string {
        const auto it = aliases.find(normalized);
        if (it != aliases.end() && state_.structNames.count(it->second) > 0) {
          return it->second;
        }
        return {};
      };
      if (std::string aliasPath = checkAliasMap(nameResolver_.directImportAliases());
          !aliasPath.empty()) {
        return aliasPath;
      }
      if (std::string aliasPath = checkAliasMap(nameResolver_.transitiveImportAliases());
          !aliasPath.empty()) {
        return aliasPath;
      }
      if (std::string aliasPath = checkAliasMap(nameResolver_.importAliases());
          !aliasPath.empty()) {
        return aliasPath;
      }
    }
    return {};
  };

  auto resolveCollectionFamilyAndArgs = [&](const std::string &typeText,
                                            AssignCollectionFamily &familyOut,
                                            std::vector<std::string> &argsOut) -> bool {
    familyOut = AssignCollectionFamily::None;
    argsOut.clear();
    const std::string normalized = normalizeBindingTypeName(trimAssignmentTypeText(typeText));
    if (normalized.empty()) {
      return false;
    }
    std::string base;
    std::string argText;
    if (splitTemplateTypeName(normalized, base, argText)) {
      const std::string normBase = normalizeBindingTypeName(base);
      if (normBase == "Pointer" || normBase == "Reference") {
        return false;
      }
      if (normBase == collection_paths::kVectorFolder) {
        if (splitTopLevelTemplateArgs(argText, argsOut) && argsOut.size() == 1) {
          familyOut = AssignCollectionFamily::Vector;
          return true;
        }
      } else if (normBase == collection_paths::kSoaFolder) {
        if (splitTopLevelTemplateArgs(argText, argsOut) && argsOut.size() == 1) {
          familyOut = AssignCollectionFamily::Soa;
          return true;
        }
      } else if (normBase == collection_paths::kVectorTypeName ||
                 isLegacyExperimentalVectorCompatibilityPath("/" + normBase) ||
                 isLegacyExperimentalVectorCompatibilityPath(normBase)) {
        if (splitTopLevelTemplateArgs(argText, argsOut) && argsOut.size() == 1) {
          familyOut = AssignCollectionFamily::Vector;
          return true;
        }
      } else if (soa_paths::isExperimentalColumnarVectorTypePath(normBase)) {
        if (splitTopLevelTemplateArgs(argText, argsOut) && argsOut.size() == 1) {
          familyOut = AssignCollectionFamily::Soa;
          return true;
        }
      } else {
        std::string keyType;
        std::string valueType;
        if (extractKeyValueCollectionTypesFromTypeText(normalized, keyType, valueType)) {
          familyOut = AssignCollectionFamily::Map;
          argsOut = {keyType, valueType};
          return true;
        }
      }
    }
    const std::string structPath = resolveStructPathWithAliases(normalized, namespacePrefix);
    if (structPath.empty()) {
      return false;
    }
    if (const auto defIt = state_.defMap.find(structPath);
        defIt != state_.defMap.end() && defIt->second != nullptr &&
        !defIt->second->instanceOfTemplate.empty()) {
      const std::string &tmpl = defIt->second->instanceOfTemplate;
      const auto &tArgs = defIt->second->instanceTemplateArgs;
      if ((tmpl == collection_paths::memberPath(collection_paths::kVectorFolder,
                                                collection_paths::kVectorTypeName) ||
           isLegacyExperimentalVectorCompatibilityPath(tmpl)) &&
          tArgs.size() == 1) {
        familyOut = AssignCollectionFamily::Vector;
        argsOut = tArgs;
        return true;
      }
      if ((tmpl == collection_helpers::kCanonicalMapMapType ||
           isKeyValueCollectionTypeName(tmpl)) &&
          tArgs.size() == 2) {
        familyOut = AssignCollectionFamily::Map;
        argsOut = tArgs;
        return true;
      }
      if ((soa_paths::isExperimentalColumnarVectorTypePath(tmpl) ||
           isExperimentalSoaVectorSpecializedTypePath(structPath)) &&
          tArgs.size() == 1) {
        familyOut = AssignCollectionFamily::Soa;
        argsOut = tArgs;
        return true;
      }
    }
    std::string elemType;
    if (nameResolver_.extractCollectionVectorElementTypeFromStructPath(structPath, elemType)) {
      familyOut = AssignCollectionFamily::Vector;
      argsOut = {elemType};
      return true;
    }
    std::string keyType;
    std::string valueType;
    if (nameResolver_.extractExperimentalKeyValueFieldTypesFromStructPath(
            structPath, keyType, valueType, false)) {
      familyOut = AssignCollectionFamily::Map;
      argsOut = {keyType, valueType};
      return true;
    }
    if (nameResolver_.extractExperimentalSoaVectorElementTypeFromStructPath(structPath, elemType)) {
      familyOut = AssignCollectionFamily::Soa;
      argsOut = {elemType};
      return true;
    }
    return false;
  };

  auto decomposeParameterizedType = [&](const std::string &typeText,
                                        std::string &concreteStructOut,
                                        std::string &templateBaseOut,
                                        std::vector<std::string> &templateArgsOut) {
    concreteStructOut.clear();
    templateBaseOut.clear();
    templateArgsOut.clear();
    const std::string normalized = normalizeBindingTypeName(trimAssignmentTypeText(typeText));
    if (normalized.empty()) {
      return;
    }
    concreteStructOut = resolveStructPathWithAliases(normalized, namespacePrefix);
    if (!concreteStructOut.empty()) {
      if (const auto defIt = state_.defMap.find(concreteStructOut);
          defIt != state_.defMap.end() && defIt->second != nullptr &&
          !defIt->second->instanceOfTemplate.empty() &&
          !defIt->second->instanceTemplateArgs.empty()) {
        templateBaseOut = defIt->second->instanceOfTemplate;
        templateArgsOut = defIt->second->instanceTemplateArgs;
      }
      return;
    }
    std::string base;
    std::string argText;
    if (splitTemplateTypeName(normalized, base, argText) &&
        splitTopLevelTemplateArgs(argText, templateArgsOut) && !templateArgsOut.empty()) {
      const std::string normBase = normalizeBindingTypeName(base);
      if (normBase == "array" || normBase == "Pointer" || normBase == "Reference" ||
          normBase == "Buffer" || normBase == "uninitialized" || normBase == "Task" ||
          normBase == "File" || normBase == "args") {
        templateBaseOut = normBase;
      } else {
        std::string resolvedBase = resolveTypePath(normBase, namespacePrefix);
        if (normBase.find('/') == std::string::npos) {
          if (auto aliasIt = nameResolver_.importAliases().find(normBase);
              aliasIt != nameResolver_.importAliases().end()) {
            resolvedBase = aliasIt->second;
          }
        }
        templateBaseOut = !resolvedBase.empty() ? resolvedBase : normBase;
      }
    }
  };

  std::function<bool(const std::string &, const std::string &)> canonicalTypesCompatible;
  canonicalTypesCompatible = [&](const std::string &rawExpected,
                                 const std::string &rawActual) -> bool {
    const std::string expected = normalizeBindingTypeName(trimAssignmentTypeText(rawExpected));
    const std::string actual = unwrapReferenceTypeOnly(rawActual);
    if (expected.empty() || actual.empty()) {
      return true;
    }
    if (expected == actual) {
      return true;
    }

    // 1. Collection family compatibility (vector, map, and soa shims and backing structs).
    AssignCollectionFamily expectedColl = AssignCollectionFamily::None;
    AssignCollectionFamily actualColl = AssignCollectionFamily::None;
    std::vector<std::string> expectedCollArgs;
    std::vector<std::string> actualCollArgs;
    const bool expectedIsColl =
        resolveCollectionFamilyAndArgs(expected, expectedColl, expectedCollArgs);
    const bool actualIsColl = resolveCollectionFamilyAndArgs(actual, actualColl, actualCollArgs);
    if (expectedIsColl || actualIsColl) {
      if (!expectedIsColl || !actualIsColl || expectedColl != actualColl ||
          expectedCollArgs.size() != actualCollArgs.size()) {
        return false;
      }
      for (size_t i = 0; i < expectedCollArgs.size(); ++i) {
        if (!canonicalTypesCompatible(expectedCollArgs[i], actualCollArgs[i])) {
          return false;
        }
      }
      return true;
    }

    // 2. Result<E> / Result<T, E> compatibility.
    bool expectedBareResult = false;
    bool actualBareResult = false;
    std::vector<std::string> expectedResultArgs;
    std::vector<std::string> actualResultArgs;
    const bool expectedIsResult =
        splitResultTypeArgs(expected, expectedBareResult, expectedResultArgs);
    const bool actualIsResult = splitResultTypeArgs(actual, actualBareResult, actualResultArgs);
    if (expectedIsResult || actualIsResult) {
      if (!expectedIsResult || !actualIsResult) {
        return false;
      }
      if (expectedBareResult || actualBareResult) {
        return true;
      }
      if (expectedResultArgs.size() != actualResultArgs.size()) {
        return false;
      }
      if (expectedResultArgs.size() == 1) {
        const std::string e1 = trimAssignmentTypeText(expectedResultArgs[0]);
        const std::string e2 = trimAssignmentTypeText(actualResultArgs[0]);
        return e1 == "_" || e2 == "_" || canonicalTypesCompatible(e1, e2);
      }
      if (expectedResultArgs.size() == 2) {
        const std::string e1 = trimAssignmentTypeText(expectedResultArgs[1]);
        const std::string e2 = trimAssignmentTypeText(actualResultArgs[1]);
        return canonicalTypesCompatible(expectedResultArgs[0], actualResultArgs[0]) &&
               (e1 == "_" || e2 == "_" || canonicalTypesCompatible(e1, e2));
      }
      return false;
    }

    // 3. Scalar / string / void / software numeric compatibility.
    const ReturnKind expectedScalar = scalarOrVoidAssignKind(expected);
    const ReturnKind actualScalar = scalarOrVoidAssignKind(actual);
    if (expectedScalar != ReturnKind::Unknown || actualScalar != ReturnKind::Unknown) {
      if (expectedScalar == ReturnKind::Unknown || actualScalar == ReturnKind::Unknown) {
        return false;
      }
      return expectedScalar == actualScalar ||
             isSoftwareNumericAssignCompatible(expectedScalar, actualScalar);
    }

    // 4. Concrete structs and generic/builtin parameterized templates (`array<T>`, `Pointer<T>`, `Box<T>`, etc.).
    std::string expectedStruct;
    std::string expectedBase;
    std::vector<std::string> expectedTemplateArgs;
    decomposeParameterizedType(expected, expectedStruct, expectedBase, expectedTemplateArgs);

    std::string actualStruct;
    std::string actualBase;
    std::vector<std::string> actualTemplateArgs;
    decomposeParameterizedType(actual, actualStruct, actualBase, actualTemplateArgs);

    if (!expectedStruct.empty() && !actualStruct.empty()) {
      return expectedStruct == actualStruct;
    }
    if (!expectedBase.empty() || !actualBase.empty()) {
      if (expectedBase.empty() || actualBase.empty() ||
          expectedTemplateArgs.size() != actualTemplateArgs.size()) {
        return false;
      }
      if (expectedBase != actualBase) {
        const std::string resolvedExpectedBase =
            resolveStructPathWithAliases(expectedBase, namespacePrefix);
        const std::string resolvedActualBase =
            resolveStructPathWithAliases(actualBase, namespacePrefix);
        if (resolvedExpectedBase.empty() || resolvedExpectedBase != resolvedActualBase) {
          return false;
        }
      }
      for (size_t i = 0; i < expectedTemplateArgs.size(); ++i) {
        if (!canonicalTypesCompatible(expectedTemplateArgs[i], actualTemplateArgs[i])) {
          return false;
        }
      }
      return true;
    }
    if (!expectedStruct.empty() || !actualStruct.empty()) {
      return false;
    }

    const std::string resolvedExpected = resolveTypePath(expected, namespacePrefix);
    const std::string resolvedActual = resolveTypePath(actual, namespacePrefix);
    if (!resolvedExpected.empty() && !resolvedActual.empty() &&
        resolvedExpected == resolvedActual) {
      return true;
    }
    return expected == actual;
  };

  auto resolveDereferenceTargetTypeText = [&](const Expr &pointerExpr) -> std::string {
    BindingInfo ptrBinding;
    if (inference_.inferBuiltinPointerBinding(pointerExpr, params, locals, ptrBinding) &&
        (ptrBinding.typeName == "Pointer" || ptrBinding.typeName == "Reference") &&
        !ptrBinding.typeTemplateArg.empty()) {
      return ptrBinding.typeTemplateArg;
    }
    if (pointerExpr.kind() == Expr::Kind::Name) {
      if (const BindingInfo *b = findNamedBinding(pointerExpr.name())) {
        const std::string norm = normalizeBindingTypeName(b->typeName);
        if ((norm == "Pointer" || norm == "Reference") && !b->typeTemplateArg.empty()) {
          return b->typeTemplateArg;
        }
      }
    }
    if (pointerExpr.kind() == Expr::Kind::Call && pointerExpr.isFieldAccess &&
        pointerExpr.args().size() == 1) {
      BindingInfo fieldBinding;
      if (nameResolver_.resolveStructFieldBinding(
              params, locals, pointerExpr.args().front(), pointerExpr.name(), fieldBinding)) {
        const std::string norm = normalizeBindingTypeName(fieldBinding.typeName);
        if ((norm == "Pointer" || norm == "Reference") && !fieldBinding.typeTemplateArg.empty()) {
          return fieldBinding.typeTemplateArg;
        }
      }
    }
    std::string ptrQueryText;
    if (inference_.inferQueryExprTypeText(pointerExpr, params, locals, ptrQueryText) &&
        !ptrQueryText.empty()) {
      const std::string unwrapped = unwrapReferencePointerTypeText(ptrQueryText);
      if (unwrapped != ptrQueryText && !unwrapped.empty()) {
        return unwrapped;
      }
    }
    return inference_.inferStructReturnPointerTargetTypeText(pointerExpr, params, locals);
  };

  auto resolveIndexedElementTypeText = [&](const Expr &indexedExpr) -> std::string {
    std::string queried;
    if (inference_.inferQueryExprTypeText(indexedExpr, params, locals, queried) &&
        !queried.empty() && queried != "array") {
      return queried;
    }
    BindingInfo elemInfo;
    if (inference_.inferBindingTypeFromInitializer(indexedExpr, params, locals, elemInfo) &&
        !elemInfo.typeName.empty() &&
        !(elemInfo.typeName == "array" && elemInfo.typeTemplateArg.empty())) {
      return formatBindingType(elemInfo);
    }
    if (indexedExpr.args().empty()) {
      return {};
    }
    const Expr &receiver = indexedExpr.args().front();
    const BuiltinCollectionDispatchResolverAdapters adapters;
    const BuiltinCollectionDispatchResolvers resolvers =
        nameResolver_.makeBuiltinCollectionDispatchResolvers(params, locals, adapters);
    std::string elemType;
    if (resolvers.resolveVectorTarget(receiver, elemType) ||
        resolvers.resolveCollectionVectorTarget(receiver, elemType) ||
        resolvers.resolveArrayTarget(receiver, elemType) ||
        resolvers.resolveArgsPackAccessTarget(receiver, elemType) ||
        resolvers.resolveSoaVectorTarget(receiver, elemType)) {
      return elemType;
    }
    auto extractFromContainerTypeText = [&](const std::string &containerText) -> std::string {
      std::string unwrapped = unwrapReferencePointerTypeText(containerText);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(normalizeBindingTypeName(unwrapped), base, argText)) {
        const std::string normBase = normalizeBindingTypeName(base);
        std::vector<std::string> args;
        if ((normBase == "array" || normBase == collection_paths::kVectorFolder ||
             normBase == collection_paths::kVectorTypeName ||
             normBase == collection_paths::kSoaFolder ||
             soa_paths::isExperimentalColumnarVectorTypePath(normBase)) &&
            splitTopLevelTemplateArgs(argText, args) && args.size() == 1) {
          return args.front();
        }
      }
      return {};
    };
    if (receiver.kind() == Expr::Kind::Name) {
      if (const BindingInfo *b = findNamedBinding(receiver.name())) {
        if (std::string elem = extractFromContainerTypeText(formatBindingType(*b)); !elem.empty()) {
          return elem;
        }
      }
    } else if (receiver.kind() == Expr::Kind::Call && receiver.isFieldAccess &&
               receiver.args().size() == 1) {
      BindingInfo fieldBinding;
      if (nameResolver_.resolveStructFieldBinding(
              params, locals, receiver.args().front(), receiver.name(), fieldBinding)) {
        if (std::string elem = extractFromContainerTypeText(formatBindingType(fieldBinding));
            !elem.empty()) {
          return elem;
        }
      }
    }
    return {};
  };

  std::string expectedTypeText = explicitTargetTypeText;
  if (expectedTypeText.empty() && soaFieldViewReceiver != nullptr && !soaFieldViewName.empty()) {
    const BuiltinCollectionDispatchResolverAdapters adapters;
    const BuiltinCollectionDispatchResolvers resolvers =
        nameResolver_.makeBuiltinCollectionDispatchResolvers(params, locals, adapters);
    std::string soaElemType;
    if (resolvers.resolveSoaVectorTarget(*soaFieldViewReceiver, soaElemType)) {
      const std::string soaStruct = resolveStructTypePath(
          normalizeBindingTypeName(soaElemType), expr.namespacePrefix(), state_.structNames);
      if (auto it = state_.defMap.find(soaStruct);
          !soaStruct.empty() && it != state_.defMap.end() && it->second != nullptr) {
        for (const auto &stmt : it->second->statements) {
          if (stmt.isBinding && stmt.name() == soaFieldViewName) {
            BindingInfo fieldInfo;
            if (inference_.resolveStructFieldBinding(*it->second, stmt, fieldInfo)) {
              expectedTypeText = formatBindingType(fieldInfo);
            }
            break;
          }
        }
      }
    }
  }
  if (expectedTypeText.empty()) {
    if (target.kind() == Expr::Kind::Name) {
      if (const BindingInfo *b = findNamedBinding(target.name())) {
        if (normalizeBindingTypeName(b->typeName) == "Reference" && !b->typeTemplateArg.empty()) {
          expectedTypeText = b->typeTemplateArg;
        } else {
          expectedTypeText = formatBindingType(*b);
        }
      }
    } else if (target.kind() == Expr::Kind::Call) {
      std::string accessName;
      std::string pointerName;
      if (getBuiltinArrayAccessName(target, accessName) && target.args().size() == 2) {
        expectedTypeText = resolveIndexedElementTypeText(target);
      } else if (getBuiltinPointerName(target, pointerName) && pointerName == "dereference" &&
                 target.args().size() == 1) {
        expectedTypeText = resolveDereferenceTargetTypeText(target.args().front());
      }
    }
  }

  const ReturnKind actualKind = inference_.inferExprReturnKind(rhs, params, locals);
  ResultTypeInfo actualResultInfo;
  const bool actualIsResult =
      inference_.resolveResultTypeForExpr(rhs, params, locals, actualResultInfo) &&
      actualResultInfo.isResult;
  const std::string actualStruct = inference_.inferStructReturnPath(rhs, params, locals);
  BindingInfo actualBinding;
  const bool hasActualBinding =
      inference_.inferBindingTypeFromInitializer(rhs, params, locals, actualBinding);
  std::string actualQueryText;
  const bool hasActualQueryText =
      inference_.inferQueryExprTypeText(rhs, params, locals, actualQueryText);

  std::string actualTypeText;
  if (actualIsResult) {
    actualTypeText =
        actualResultInfo.hasValue
            ? ("Result<" + actualResultInfo.valueType + ", " + actualResultInfo.errorType + ">")
            : ("Result<" + actualResultInfo.errorType + ">");
  } else if (!actualStruct.empty() && state_.structNames.count(actualStruct) > 0) {
    actualTypeText = actualStruct;
  } else if (hasActualBinding && !actualBinding.typeName.empty() &&
             !(actualBinding.typeName == "array" && actualBinding.typeTemplateArg.empty())) {
    actualTypeText = unwrapReferenceTypeOnly(formatBindingType(actualBinding));
  } else if (hasActualQueryText && !actualQueryText.empty() && actualQueryText != "array") {
    actualTypeText = unwrapReferenceTypeOnly(actualQueryText);
  } else if (actualKind != ReturnKind::Unknown && actualKind != ReturnKind::Array) {
    if (const char *name = assignKindDisplayName(actualKind)) {
      actualTypeText = name;
    }
  } else if (!actualStruct.empty()) {
    actualTypeText = actualStruct;
  }

  auto formatDisplayType = [&](const std::string &rawText) -> std::string {
    const std::string resolved = resolveStructPathWithAliases(rawText, namespacePrefix);
    if (!resolved.empty()) {
      return resolved;
    }
    return trimAssignmentTypeText(rawText);
  };

  if (!expectedTypeText.empty() && !actualTypeText.empty()) {
    if (!canonicalTypesCompatible(expectedTypeText, actualTypeText)) {
      return diagnostics_.failExprDiagnostic(expr,
                                             "assign value type mismatch: expected " +
                                                 formatDisplayType(expectedTypeText) + ", got " +
                                                 formatDisplayType(actualTypeText));
    }
    return true;
  }

  ReturnKind fallbackTargetKind = inference_.inferExprReturnKind(target, params, locals);
  if (!expectedTypeText.empty()) {
    bool isBareResult = false;
    std::vector<std::string> resultArgs;
    if (!splitResultTypeArgs(expectedTypeText, isBareResult, resultArgs)) {
      const ReturnKind parsedExpected = scalarOrVoidAssignKind(expectedTypeText);
      if (parsedExpected != ReturnKind::Unknown) {
        fallbackTargetKind = parsedExpected;
      } else if (fallbackTargetKind == ReturnKind::Unknown) {
        AssignCollectionFamily collFamily = AssignCollectionFamily::None;
        std::vector<std::string> collArgs;
        if (resolveCollectionFamilyAndArgs(expectedTypeText, collFamily, collArgs) ||
            !resolveStructPathWithAliases(expectedTypeText, namespacePrefix).empty()) {
          fallbackTargetKind = ReturnKind::Array;
        }
      }
    }
  }

  if (actualIsResult && fallbackTargetKind != ReturnKind::Unknown && expectedTypeText.empty()) {
    return diagnostics_.failExprDiagnostic(
        expr,
        "assign value type mismatch: expected " +
            std::string(assignKindDisplayName(fallbackTargetKind) != nullptr
                            ? assignKindDisplayName(fallbackTargetKind)
                            : "value") +
            ", got " + actualTypeText);
  }

  if (const auto message =
          assignScalarTypeMismatchMessage(fallbackTargetKind, referenceFieldKind, actualKind)) {
    return diagnostics_.failExprDiagnostic(expr, *message);
  }
  return true;
}

bool TypeCheckerExprs::validateAssignedMapConstructorValue(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const BindingInfo *targetBinding) {
  if (expr.args()[1].kind() != Expr::Kind::Call || expr.args()[1].args().empty() ||
      expr.args()[1].args().size() % 2 != 0) {
    return true;
  }
  const std::string rhsPath = nameResolver_.resolveCalleePath(expr.args()[1]);
  std::string constructorPath = rhsPath;
  if (constructorPath.empty() || !isResolvedKeyValueConstructorPath(constructorPath)) {
    return true;
  }
  {
    // Entry-pack constructor arguments are whole entries, not
    // alternating key/value scalars; skip the pairwise check.
    const StdlibSurfaceMetadata *entryMetadata = keyValueHelperSurfaceMetadataLocal();
    const auto isEntryConstructorArg = [&](const Expr &argExpr) {
      return entryMetadata != nullptr && argExpr.kind() == Expr::Kind::Call &&
             !argExpr.isMethodCall && !argExpr.name().empty() &&
             resolveStdlibSurfaceMemberName(*entryMetadata, argExpr.name()) == "entry";
    };
    if (std::all_of(
            expr.args()[1].args().begin(), expr.args()[1].args().end(), isEntryConstructorArg)) {
      return true;
    }
  }
  if (targetBinding == nullptr) {
    return true;
  }
  std::string keyType;
  std::string valueType;
  if (!extractKeyValueCollectionTypes(*targetBinding, keyType, valueType)) {
    return true;
  }
  const std::array<std::string, 2> expectedTypes = {keyType, valueType};
  auto argumentMatchesExpectedType =
      [&](const Expr &arg, const std::string &expectedType, std::string &actualTypeOut) {
        actualTypeOut.clear();
        const std::string normalizedExpected = normalizeBindingTypeName(expectedType);
        if (normalizedExpected.empty()) {
          return true;
        }
        const std::string primitiveType = inferPrimitiveBindingTypeFromInitializer(arg);
        if (!primitiveType.empty()) {
          actualTypeOut = primitiveType;
          return normalizeBindingTypeName(primitiveType) == normalizedExpected;
        }
        const ReturnKind expectedKind = returnKindForTypeName(normalizedExpected);
        if (expectedKind != ReturnKind::Unknown) {
          const ReturnKind actualKind = inference_.inferExprReturnKind(arg, params, locals);
          if (actualKind != ReturnKind::Unknown) {
            actualTypeOut = typeNameForReturnKind(actualKind);
            return actualKind == expectedKind;
          }
        }
        std::string inferredTypeText;
        if (inference_.inferQueryExprTypeText(arg, params, locals, inferredTypeText) &&
            !inferredTypeText.empty()) {
          actualTypeOut = inferredTypeText;
          return normalizeBindingTypeName(inferredTypeText) == normalizedExpected;
        }
        const std::string actualStructPath = inference_.inferStructReturnPath(arg, params, locals);
        if (!actualStructPath.empty()) {
          actualTypeOut = actualStructPath;
          const std::string expectedStructPath =
              resolveStructTypePath(expectedType, expr.namespacePrefix(), state_.structNames);
          if (!expectedStructPath.empty()) {
            return actualStructPath == expectedStructPath;
          }
          return normalizeBindingTypeName(actualStructPath) == normalizedExpected;
        }
        return true;
      };
  for (size_t argIndex = 0; argIndex < expr.args()[1].args().size(); ++argIndex) {
    const std::string &expectedType = expectedTypes[argIndex % 2];
    std::string actualType;
    if (argumentMatchesExpectedType(expr.args()[1].args()[argIndex], expectedType, actualType)) {
      continue;
    }
    std::string message = "argument type mismatch for " + constructorPath + " parameter " +
                          (argIndex % 2 == 0 ? "key" : "value") + ": expected " + expectedType;
    if (!actualType.empty()) {
      message += " got " + actualType;
    }
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  }
  return true;
}

} // namespace primec::semantics
