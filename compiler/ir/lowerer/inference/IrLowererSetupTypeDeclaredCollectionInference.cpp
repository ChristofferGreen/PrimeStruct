#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <functional>

#include "core/IrLowererHelpers.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

namespace {

const StdlibSurfaceMetadata *keyValueConstructorSurfaceMetadataForDeclaredInference() {
  return keyValueConstructorSurfaceMetadata();
}

} // namespace

std::string normalizeDeclaredCollectionTypeBase(const std::string &base) {
  if (isExperimentalCollectionTypeName(base, "vector", "Vector")) {
    return "vector";
  }
  if (base == collection_paths::kSoaVectorTypeName ||
      base == collection_paths::memberPathBare(collection_paths::kSoaFolder,
                                               collection_paths::kSoaVectorTypeName) ||
      base == collection_paths::memberPath(collection_paths::kSoaFolder,
                                           collection_paths::kSoaVectorTypeName) ||
      base.rfind(collection_paths::specializedTypePrefixBare(collection_paths::kSoaFolder,
                                                             collection_paths::kSoaVectorTypeName),
                 0) == 0 ||
      base.rfind(collection_paths::specializedTypePrefix(collection_paths::kSoaFolder,
                                                         collection_paths::kSoaVectorTypeName),
                 0) == 0) {
    return "soa";
  }
  if (isBuiltinCollectionTypeName(base, "map") ||
      isExperimentalCollectionTypeName(base, "map", "Map")) {
    return "map";
  }
  return base;
}

bool inferDeclaredReturnCollection(const HirDefinitionView &definition,
                                   std::string &collectionNameOut,
                                   std::vector<std::string> &collectionArgsOut) {
  collectionNameOut.clear();
  collectionArgsOut.clear();
  auto inferCollectionFromType = [&](const std::string &typeName,
                                     auto &&inferCollectionFromTypeRef) -> bool {
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(typeName, base, argText)) {
      return false;
    }
    base = normalizeDeclaredCollectionTypeBase(base);
    std::vector<std::string> args;
    if (!splitTemplateArgs(argText, args)) {
      return false;
    }
    if ((base == "array" || base == "vector" || base == "soa") && args.size() == 1) {
      collectionNameOut = base;
      collectionArgsOut = std::move(args);
      return true;
    }
    if (base == "map" && args.size() == 2) {
      collectionNameOut = base;
      collectionArgsOut = std::move(args);
      return true;
    }
    if ((base == "Reference" || base == "Pointer") && args.size() == 1) {
      return inferCollectionFromTypeRef(trimTemplateTypeText(args.front()),
                                        inferCollectionFromTypeRef);
    }
    return false;
  };
  for (const auto &transform : definition.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    const std::string declaredType = trimTemplateTypeText(transform.templateArgs.front());
    if (declaredType == "auto") {
      break;
    }
    return inferCollectionFromType(declaredType, inferCollectionFromType);
  }
  auto extractDeclaredExprTypeName = [&](const HirExprView &expr) {
    std::string typeName;
    std::vector<std::string> templateArgs;
    if (extractFirstBindingTypeTransform(expr, typeName, templateArgs)) {
      if (!templateArgs.empty()) {
        typeName += "<";
        for (size_t index = 0; index < templateArgs.size(); ++index) {
          if (index != 0) {
            typeName += ", ";
          }
          typeName += trimTemplateTypeText(templateArgs[index]);
        }
        typeName += ">";
      }
      return typeName;
    }
    return std::string{};
  };
  auto inferLiteralTypeName = [&](const HirExprView &value, std::string &typeOut) {
    typeOut.clear();
    if (value.kind() == HirExprKind::Literal) {
      typeOut = value.integerTypeName();
      return true;
    }
    if (value.kind() == HirExprKind::BoolLiteral) {
      typeOut = "bool";
      return true;
    }
    if (value.kind() == HirExprKind::FloatLiteral) {
      typeOut = value.floatWidth == 64 ? "f64" : "f32";
      return true;
    }
    if (value.kind() == HirExprKind::StringLiteral) {
      typeOut = "string";
      return true;
    }
    return false;
  };
  auto isEnvelopeValueExpr = [&](const HirExprView &candidate, bool allowAnyName) -> bool {
    if (candidate.kind() != HirExprKind::Call || candidate.isBinding || candidate.isMethodCall) {
      return false;
    }
    if (!candidate.args().empty() || !candidate.templateArgs().empty() ||
        hasNamedArguments(candidate.argNames())) {
      return false;
    }
    if (!candidate.hasBodyArguments && candidate.bodyArguments().empty()) {
      return false;
    }
    return allowAnyName || isBlockCall(candidate);
  };
  auto getEnvelopeValueExpr = [&](const HirExprView &candidate, bool allowAnyName) -> HirExprPtr {
    if (!isEnvelopeValueExpr(candidate, allowAnyName)) {
      return nullptr;
    }
    HirExprPtr valueExpr = nullptr;
    for (const auto &bodyExpr : candidate.bodyArguments()) {
      if (bodyExpr.isBinding) {
        continue;
      }
      valueExpr = HirExprPtr(bodyExpr);
    }
    return valueExpr;
  };
  auto inferDirectCollectionCall = [&](const HirExprView &candidate,
                                       std::string &nameOut,
                                       std::vector<std::string> &argsOut) -> bool {
    nameOut.clear();
    argsOut.clear();
    if (candidate.kind() != HirExprKind::Call || candidate.isBinding || candidate.isMethodCall) {
      return false;
    }
    std::string collection;
    if (getBuiltinCollectionName(candidate, collection)) {
      if ((collection == "array" || collection == "vector" || collection == "soa") &&
          candidate.templateArgs().size() == 1) {
        nameOut = collection;
        argsOut = candidate.templateArgs().toVector();
        return true;
      }
      if (collection == "map" && candidate.templateArgs().size() == 2) {
        nameOut = "map";
        argsOut = candidate.templateArgs().toVector();
        return true;
      }
    }
    auto normalizedName = candidate.name();
    if (!normalizedName.empty() && normalizedName.front() == '/') {
      normalizedName.erase(normalizedName.begin());
    }
    auto isDirectKeyValueConstructor = [&]() {
      const StdlibSurfaceMetadata *metadata =
          keyValueConstructorSurfaceMetadataForDeclaredInference();
      if (metadata == nullptr) {
        return false;
      }
      return isPublishedStdlibSurfaceConstructorExpr(candidate, metadata->id);
    };
    auto isDirectVectorConstructor = [&]() {
      const StdlibSurfaceMetadata *metadata =
          findStdlibSurfaceMetadata(StdlibSurfaceId::CollectionsManifestSurface1);
      if (metadata == nullptr) {
        return false;
      }
      std::string constructorPath(metadata->canonicalPath);
      if (!constructorPath.empty() && constructorPath.front() == '/') {
        constructorPath.erase(constructorPath.begin());
      }
      return normalizedName == constructorPath ||
             normalizedName.rfind(constructorPath + "__", 0) == 0 ||
             isPublishedStdlibSurfaceConstructorExpr(candidate, metadata->id);
    };
    if (isDirectKeyValueConstructor() && candidate.templateArgs().size() == 2) {
      nameOut = "map";
      argsOut = candidate.templateArgs().toVector();
      return true;
    }
    if (isDirectKeyValueConstructor() && candidate.args().size() % 2 == 0 &&
        !candidate.args().empty()) {
      std::string keyType;
      std::string valueType;
      for (size_t i = 0; i < candidate.args().size(); i += 2) {
        std::string currentKeyType;
        std::string currentValueType;
        if (!inferLiteralTypeName(candidate.args()[i], currentKeyType) ||
            !inferLiteralTypeName(candidate.args()[i + 1], currentValueType)) {
          return false;
        }
        if (keyType.empty()) {
          keyType = currentKeyType;
        } else if (keyType != currentKeyType) {
          return false;
        }
        if (valueType.empty()) {
          valueType = currentValueType;
        } else if (valueType != currentValueType) {
          return false;
        }
      }
      nameOut = "map";
      argsOut = {keyType, valueType};
      return true;
    }
    if (isDirectVectorConstructor() && candidate.templateArgs().size() == 1) {
      nameOut = "vector";
      argsOut = candidate.templateArgs().toVector();
      return true;
    }
    if (isDirectVectorConstructor() && !candidate.args().empty()) {
      std::string elementType;
      for (const auto &arg : candidate.args()) {
        std::string currentElementType;
        if (!inferLiteralTypeName(arg, currentElementType)) {
          return false;
        }
        if (elementType.empty()) {
          elementType = currentElementType;
          continue;
        }
        if (elementType != currentElementType) {
          return false;
        }
      }
      nameOut = "vector";
      argsOut = {elementType};
      return true;
    }
    return false;
  };
  std::function<bool(const HirExprView &)> inferCollectionFromExpr;
  std::function<bool(const std::string &)> inferCollectionFromNamedValue;
  inferCollectionFromNamedValue = [&](const std::string &name) {
    for (const auto &parameter : definition.parameters) {
      if (parameter.name() != name) {
        continue;
      }
      const std::string declaredType = extractDeclaredExprTypeName(parameter);
      if (declaredType.empty()) {
        return false;
      }
      return inferCollectionFromType(trimTemplateTypeText(declaredType), inferCollectionFromType);
    }
    for (const auto &stmt : definition.statements) {
      if (!stmt.isBinding || stmt.name() != name) {
        continue;
      }
      const std::string declaredType = extractDeclaredExprTypeName(stmt);
      if (!declaredType.empty()) {
        return inferCollectionFromType(trimTemplateTypeText(declaredType), inferCollectionFromType);
      }
      if (stmt.args().size() == 1) {
        return inferCollectionFromExpr(stmt.args().front());
      }
      return false;
    }
    return false;
  };
  inferCollectionFromExpr = [&](const HirExprView &candidate) -> bool {
    if (candidate.kind() == HirExprKind::Name && inferCollectionFromNamedValue(candidate.name())) {
      return true;
    }
    if (isIfCall(candidate) && candidate.args().size() == 3) {
      const HirExprView thenArg = candidate.args()[1];
      const HirExprView elseArg = candidate.args()[2];
      HirExprPtr thenValue = getEnvelopeValueExpr(thenArg, true);
      HirExprPtr elseValue = getEnvelopeValueExpr(elseArg, true);
      std::string thenName;
      std::vector<std::string> thenArgs;
      std::string elseName;
      std::vector<std::string> elseArgs;
      if (!inferCollectionFromExpr(thenValue ? *thenValue : thenArg)) {
        return false;
      }
      thenName = collectionNameOut;
      thenArgs = collectionArgsOut;
      if (!inferCollectionFromExpr(elseValue ? *elseValue : elseArg)) {
        return false;
      }
      elseName = collectionNameOut;
      elseArgs = collectionArgsOut;
      if (thenName != elseName || thenArgs != elseArgs) {
        return false;
      }
      collectionNameOut = std::move(thenName);
      collectionArgsOut = std::move(thenArgs);
      return true;
    }
    if (HirExprPtr valueExpr = getEnvelopeValueExpr(candidate, false)) {
      if (isReturnCall(*valueExpr) && !valueExpr->args().empty()) {
        return inferCollectionFromExpr(valueExpr->args().front());
      }
      return inferCollectionFromExpr(*valueExpr);
    }
    return inferDirectCollectionCall(candidate, collectionNameOut, collectionArgsOut);
  };
  HirExprPtr valueExpr = nullptr;
  bool sawReturn = false;
  for (const auto &stmt : definition.statements) {
    if (stmt.isBinding) {
      continue;
    }
    if (isReturnCall(stmt)) {
      if (stmt.args().size() != 1) {
        return false;
      }
      valueExpr = HirExprPtr(stmt.args().front());
      sawReturn = true;
      continue;
    }
    if (!sawReturn) {
      valueExpr = HirExprPtr(stmt);
    }
  }
  if (definition.returnExpr.has_value()) {
    valueExpr = definition.returnExpr;
  }
  if (valueExpr != nullptr && inferCollectionFromExpr(*valueExpr)) {
    return true;
  }
  return false;
}

bool inferReceiverTypeFromDeclaredReturn(const HirDefinitionView &definition,
                                         std::string &typeNameOut) {
  typeNameOut.clear();

  std::string collectionName;
  std::vector<std::string> collectionArgs;
  if (inferDeclaredReturnCollection(definition, collectionName, collectionArgs)) {
    typeNameOut = collectionName;
    return true;
  }

  auto unwrapDeclaredReturnType = [](std::string typeText) {
    while (!typeText.empty()) {
      std::string base;
      std::string argText;
      if (!splitTemplateTypeName(typeText, base, argText)) {
        break;
      }
      base = normalizeDeclaredCollectionTypeBase(trimTemplateTypeText(base));
      std::vector<std::string> args;
      if ((base != "Reference" && base != "Pointer") || !splitTemplateArgs(argText, args) ||
          args.size() != 1) {
        break;
      }
      typeText = trimTemplateTypeText(args.front());
    }
    return typeText;
  };

  for (const auto &transform : definition.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    std::string declaredType = trimTemplateTypeText(transform.templateArgs.front());
    if (declaredType == "auto") {
      break;
    }
    declaredType = unwrapDeclaredReturnType(std::move(declaredType));

    std::string base;
    std::string argText;
    if (splitTemplateTypeName(declaredType, base, argText)) {
      base = normalizeDeclaredCollectionTypeBase(trimTemplateTypeText(base));
      if (!base.empty() && base.front() == '/') {
        typeNameOut = base;
        return true;
      }
      typeNameOut = base;
      return !typeNameOut.empty();
    }

    declaredType = normalizeDeclaredCollectionTypeBase(trimTemplateTypeText(declaredType));
    if (declaredType.empty()) {
      return false;
    }
    if (declaredType.front() == '/') {
      typeNameOut = declaredType;
      return true;
    }
    typeNameOut = declaredType;
    return true;
  }

  return false;
}

} // namespace primec::ir_lowerer
