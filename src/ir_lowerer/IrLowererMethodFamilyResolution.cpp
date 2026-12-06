#include "IrLowererMethodFamilyResolution.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <utility>

#include "IrLowererSetupTypeMethodCallResolutionFileLocal.h"
#include "primec/ir/StdlibCollectionPaths.h"
#include "primec/ir_lowerer/IrLowererBindingTransformHelpers.h"
#include "primec/ir_lowerer/IrLowererBindingTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererCallHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererStructTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {
namespace {

using namespace ir_lowerer_setup_type_method_call_resolution_file_local;

enum class TypeMatchResult {
  Mismatch,
  Unknown,
  Match,
};

struct TypeDescriptor {
  bool isKnown = false;
  bool isTemplateParam = false;
  bool isReferenceOrPointer = false;
  bool isReference = false;
  bool isPointer = false;
  LocalInfo::ValueKind scalarKind = LocalInfo::ValueKind::Unknown;
  std::string structPath;
  bool isKeyValue = false;
  LocalInfo::ValueKind keyKind = LocalInfo::ValueKind::Unknown;
  LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
  std::string keyStructPath;
  std::string valueStructPath;
  bool isVector = false;
  bool isArray = false;
  bool isBuffer = false;
  LocalInfo::ValueKind elemKind = LocalInfo::ValueKind::Unknown;
  std::string elemStructPath;
};

std::string normalizeRootedStructPath(std::string path) {
  path = trimTemplateTypeText(std::move(path));
  if (!path.empty() && path.front() != '/') {
    path.insert(path.begin(), '/');
  }
  return path;
}

std::string resolveConcreteStructPath(
    const std::string &rawType,
    const std::string &namespacePrefix,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases,
    const std::unordered_map<std::string, const Definition *> &defMap) {
  std::string resolved;
  if (resolveStructTypePathFromScope(
          rawType, namespacePrefix, structNames, importAliases, resolved)) {
    return resolved;
  }
  const std::string trimmed = trimTemplateTypeText(rawType);
  if (trimmed.empty()) {
    return "";
  }
  const std::string rooted = normalizeRootedStructPath(trimmed);
  if (auto it = defMap.find(rooted);
      it != defMap.end() && it->second != nullptr && isStructDefinition(*it->second)) {
    return rooted;
  }
  if (!namespacePrefix.empty() && trimmed.front() != '/') {
    const std::string scoped = normalizeRootedStructPath(namespacePrefix) + "/" + trimmed;
    if (auto it = defMap.find(scoped);
        it != defMap.end() && it->second != nullptr && isStructDefinition(*it->second)) {
      return scoped;
    }
  }
  return "";
}

bool unwrapTypeWrappers(std::string typeText,
                        bool &isRefOut,
                        bool &isPtrOut,
                        std::string &unwrappedOut) {
  typeText = trimTemplateTypeText(std::move(typeText));
  isRefOut = false;
  isPtrOut = false;
  while (true) {
    std::string base;
    std::string argList;
    if (!splitTemplateTypeName(typeText, base, argList)) {
      unwrappedOut = typeText;
      return !unwrappedOut.empty();
    }
    const std::string normalizedBase =
        normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
    if ((normalizedBase == "Reference" || normalizedBase == "Pointer") &&
        !argList.empty()) {
      std::vector<std::string> args;
      if (!splitTemplateArgs(argList, args) || args.size() != 1) {
        unwrappedOut = typeText;
        return !unwrappedOut.empty();
      }
      if (normalizedBase == "Reference") {
        isRefOut = true;
      } else {
        isPtrOut = true;
      }
      typeText = trimTemplateTypeText(args.front());
      continue;
    }
    unwrappedOut = typeText;
    return !unwrappedOut.empty();
  }
}

bool isTemplateParameterName(const Definition &def, const std::string &typeName) {
  const std::string trimmed = trimTemplateTypeText(typeName);
  for (const std::string &tpl : def.templateArgs) {
    if (trimTemplateTypeText(tpl) == trimmed) {
      return true;
    }
  }
  return false;
}

void resolveElementTypeDescriptor(
    const std::string &rawElementType,
    const std::string &namespacePrefix,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases,
    const std::unordered_map<std::string, const Definition *> &defMap,
    LocalInfo::ValueKind &kindOut,
    std::string &structPathOut) {
  const std::string trimmed = trimTemplateTypeText(rawElementType);
  if (trimmed.empty()) {
    return;
  }
  kindOut = valueKindFromTypeName(trimmed);
  if (kindOut == LocalInfo::ValueKind::Unknown) {
    structPathOut =
        resolveConcreteStructPath(trimmed, namespacePrefix, structNames, importAliases, defMap);
  }
}

void populateVectorElementFromStructDef(
    const Definition &vectorDef,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases,
    const std::unordered_map<std::string, const Definition *> &defMap,
    LocalInfo::ValueKind &elemKindOut,
    std::string &elemStructPathOut) {
  for (const Expr &fieldExpr : vectorDef.statements) {
    if (!fieldExpr.isBinding || fieldExpr.name() != "data") {
      continue;
    }
    std::string typeName;
    std::vector<std::string> templateArgs;
    if (!extractFirstBindingTypeTransform(fieldExpr, typeName, templateArgs) ||
        normalizeCollectionBindingTypeName(typeName) != "Pointer" ||
        templateArgs.size() != 1) {
      continue;
    }
    std::string elementType;
    if (!extractTopLevelUninitializedTypeText(trimTemplateTypeText(templateArgs.front()),
                                              elementType)) {
      continue;
    }
    resolveElementTypeDescriptor(elementType,
                                 vectorDef.namespacePrefix,
                                 structNames,
                                 importAliases,
                                 defMap,
                                 elemKindOut,
                                 elemStructPathOut);
    return;
  }
}

bool extractKeyValueTypesFromStructDef(
    const Definition &structDef,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases,
    const std::unordered_map<std::string, const Definition *> &defMap,
    LocalInfo::ValueKind &keyKindOut,
    std::string &keyStructOut,
    LocalInfo::ValueKind &valKindOut,
    std::string &valStructOut) {
  bool foundKey = false;
  bool foundVal = false;
  for (const Expr &fieldExpr : structDef.statements) {
    if (!fieldExpr.isBinding || (fieldExpr.name() != "keys" && fieldExpr.name() != "payloads")) {
      continue;
    }
    std::string typeName;
    std::vector<std::string> templateArgs;
    if (!extractFirstBindingTypeTransform(fieldExpr, typeName, templateArgs)) {
      continue;
    }
    LocalInfo::ValueKind elemKind = LocalInfo::ValueKind::Unknown;
    std::string elemStruct;
    const std::string normalizedBase = normalizeCollectionBindingTypeName(typeName);
    if (normalizedBase == "vector" && templateArgs.size() == 1) {
      resolveElementTypeDescriptor(templateArgs.front(),
                                   structDef.namespacePrefix,
                                   structNames,
                                   importAliases,
                                   defMap,
                                   elemKind,
                                   elemStruct);
    } else if (templateArgs.empty()) {
      const std::string fieldStructPath = resolveConcreteStructPath(
          typeName, structDef.namespacePrefix, structNames, importAliases, defMap);
      if (auto vecIt = defMap.find(fieldStructPath);
          vecIt != defMap.end() && vecIt->second != nullptr) {
        populateVectorElementFromStructDef(
            *vecIt->second, structNames, importAliases, defMap, elemKind, elemStruct);
      }
    }
    if (elemKind == LocalInfo::ValueKind::Unknown && elemStruct.empty()) {
      continue;
    }
    if (fieldExpr.name() == "keys") {
      keyKindOut = elemKind;
      keyStructOut = std::move(elemStruct);
      foundKey = true;
    } else {
      valKindOut = elemKind;
      valStructOut = std::move(elemStruct);
      foundVal = true;
    }
  }
  if (!foundKey || !foundVal) {
    const std::string mapAtMember = std::string(collection_paths::kMapFolder) + "At";
    const std::string mapAtUnsafeMember = std::string(collection_paths::kMapFolder) + "AtUnsafe";
    for (std::string_view memberName : {std::string_view(mapAtMember),
                                        std::string_view("at"),
                                        std::string_view(mapAtUnsafeMember),
                                        std::string_view("at_unsafe")}) {
      auto atIt = defMap.find(structDef.fullPath + "/" + std::string(memberName));
      if (atIt == defMap.end() || atIt->second == nullptr) {
        continue;
      }
      const Definition &atDef = *atIt->second;
      if (!foundKey && atDef.parameters.size() == 1) {
        std::string keyType;
        std::vector<std::string> keyTplArgs;
        if (extractFirstBindingTypeTransform(atDef.parameters.front(), keyType, keyTplArgs) &&
            !isTemplateParameterName(atDef, keyType)) {
          const std::string fullKeyType =
              keyTplArgs.empty() ? keyType : buildTemplatedTypeName(keyType, joinTemplateArgsText(keyTplArgs));
          resolveElementTypeDescriptor(fullKeyType,
                                       atDef.namespacePrefix,
                                       structNames,
                                       importAliases,
                                       defMap,
                                       keyKindOut,
                                       keyStructOut);
          foundKey = (keyKindOut != LocalInfo::ValueKind::Unknown || !keyStructOut.empty());
        }
      }
      if (!foundVal) {
        for (const Transform &transform : atDef.transforms) {
          if (transform.name == "return" && transform.templateArgs.size() == 1 &&
              !isTemplateParameterName(atDef, transform.templateArgs.front())) {
            resolveElementTypeDescriptor(transform.templateArgs.front(),
                                         atDef.namespacePrefix,
                                         structNames,
                                         importAliases,
                                         defMap,
                                         valKindOut,
                                         valStructOut);
            foundVal = (valKindOut != LocalInfo::ValueKind::Unknown || !valStructOut.empty());
            break;
          }
        }
      }
      if (foundKey && foundVal) {
        break;
      }
    }
  }
  return foundKey && foundVal;
}

TypeDescriptor describeTypeString(
    const std::string &rawTypeText,
    const std::string &namespacePrefix,
    const Definition *templateScopeDef,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::string> &importAliases,
    const std::unordered_map<std::string, const Definition *> &defMap) {
  TypeDescriptor desc;
  std::string unwrapped;
  if (!unwrapTypeWrappers(rawTypeText, desc.isReference, desc.isPointer, unwrapped)) {
    return desc;
  }
  desc.isReferenceOrPointer = desc.isReference || desc.isPointer;
  if (templateScopeDef != nullptr && isTemplateParameterName(*templateScopeDef, unwrapped)) {
    desc.isTemplateParam = true;
    return desc;
  }

  std::string base;
  std::string argList;
  if (splitTemplateTypeName(unwrapped, base, argList)) {
    const std::string trimmedBase = trimTemplateTypeText(base);
    const std::string normalizedBase = normalizeCollectionBindingTypeName(trimmedBase);
    std::vector<std::string> args;
    splitTemplateArgs(argList, args);
    if ((normalizedBase == collection_paths::kMapFolder ||
         isExperimentalCollectionTypeName(
             trimmedBase, collection_paths::kMapFolder, collection_paths::kMapTypeName) ||
         trimmedBase == collection_paths::kMapValueTypeName ||
         trimmedBase == collection_helpers::kCanonicalMapMapValueType) &&
        args.size() == 2) {
      desc.isKnown = true;
      desc.isKeyValue = true;
      const bool genericKey =
          templateScopeDef != nullptr && isTemplateParameterName(*templateScopeDef, args[0]);
      const bool genericVal =
          templateScopeDef != nullptr && isTemplateParameterName(*templateScopeDef, args[1]);
      if (!genericKey) {
        resolveElementTypeDescriptor(args[0],
                                     namespacePrefix,
                                     structNames,
                                     importAliases,
                                     defMap,
                                     desc.keyKind,
                                     desc.keyStructPath);
      }
      if (!genericVal) {
        resolveElementTypeDescriptor(args[1],
                                     namespacePrefix,
                                     structNames,
                                     importAliases,
                                     defMap,
                                     desc.valueKind,
                                     desc.valueStructPath);
      }
      if (genericKey || genericVal) {
        desc.isTemplateParam = true;
      }
      return desc;
    }
    if ((normalizedBase == "vector" || normalizedBase == "array" || normalizedBase == "Buffer") &&
        args.size() == 1) {
      desc.isKnown = true;
      if (normalizedBase == "vector") {
        desc.isVector = true;
      } else if (normalizedBase == "array") {
        desc.isArray = true;
      } else {
        desc.isBuffer = true;
        desc.scalarKind = valueKindFromTypeName(args.front());
      }
      if (templateScopeDef != nullptr && isTemplateParameterName(*templateScopeDef, args.front())) {
        desc.isTemplateParam = true;
      } else {
        resolveElementTypeDescriptor(args.front(),
                                     namespacePrefix,
                                     structNames,
                                     importAliases,
                                     defMap,
                                     desc.elemKind,
                                     desc.elemStructPath);
      }
      return desc;
    }
    return desc;
  }

  const LocalInfo::ValueKind scalarKind = valueKindFromTypeName(unwrapped);
  if (scalarKind != LocalInfo::ValueKind::Unknown) {
    desc.isKnown = true;
    desc.scalarKind = scalarKind;
    return desc;
  }

  const std::string resolvedStruct =
      resolveConcreteStructPath(unwrapped, namespacePrefix, structNames, importAliases, defMap);
  if (!resolvedStruct.empty()) {
    desc.isKnown = true;
    desc.structPath = resolvedStruct;
    if (auto structIt = defMap.find(resolvedStruct);
        structIt != defMap.end() && structIt->second != nullptr) {
      if (isKeyValueStorageStructPath(resolvedStruct) ||
          isExperimentalCollectionTypeName(resolvedStruct, "map", "Map")) {
        desc.isKeyValue = true;
        extractKeyValueTypesFromStructDef(*structIt->second,
                                          structNames,
                                          importAliases,
                                          defMap,
                                          desc.keyKind,
                                          desc.keyStructPath,
                                          desc.valueKind,
                                          desc.valueStructPath);
      } else if (isExperimentalCollectionTypeName(resolvedStruct, "vector", "Vector")) {
        desc.isVector = true;
        populateVectorElementFromStructDef(*structIt->second,
                                           structNames,
                                           importAliases,
                                           defMap,
                                           desc.elemKind,
                                           desc.elemStructPath);
      }
    } else if (isKeyValueStorageStructPath(resolvedStruct) ||
               isExperimentalCollectionTypeName(resolvedStruct, "map", "Map")) {
      desc.isKeyValue = true;
    }
  }
  return desc;
}

TypeDescriptor describeParamType(const Expr &param,
                                 const Definition &ownerDef,
                                 const MethodFamilyResolutionContext &context) {
  std::string typeName;
  std::vector<std::string> templateArgs;
  if (!extractFirstBindingTypeTransform(param, typeName, templateArgs)) {
    return {};
  }
  const std::string typeText =
      templateArgs.empty() ? typeName
                           : buildTemplatedTypeName(typeName, joinTemplateArgsText(templateArgs));
  return describeTypeString(typeText,
                            ownerDef.namespacePrefix,
                            &ownerDef,
                            context.structNames,
                            context.importAliases,
                            context.defMap);
}

TypeDescriptor describeExprType(const Expr &arg,
                                bool isReceiver,
                                const MethodFamilyResolutionContext &context) {
  TypeDescriptor desc;
  const Expr *inner = &arg;
  bool wrappedViaLocation = false;
  while (inner->kind() == Expr::Kind::Call && isSimpleCallName(*inner, "location") &&
         inner->args().size() == 1) {
    wrappedViaLocation = true;
    desc.isReference = true;
    desc.isReferenceOrPointer = true;
    inner = &inner->args().front();
  }

  if (isReceiver && context.methodCallExpr != nullptr) {
    const std::string semanticReceiverType =
        findSemanticProductMethodCallReceiverTypeText(context.semanticProgram,
                                                     *context.methodCallExpr);
    if (!semanticReceiverType.empty()) {
      desc = describeTypeString(semanticReceiverType,
                                "",
                                nullptr,
                                context.structNames,
                                context.importAliases,
                                context.defMap);
    }
    const CollectionPairTypeInfo pairInfo = resolveCollectionPairTypeInfo(
        arg, context.localsIn, {}, context.semanticProgram, context.semanticIndex);
    if (pairInfo.isKeyValueTarget) {
      desc.isKnown = true;
      desc.isKeyValue = true;
      if (desc.keyKind == LocalInfo::ValueKind::Unknown) {
        desc.keyKind = pairInfo.keyValueKeyKind;
      }
      if (desc.valueKind == LocalInfo::ValueKind::Unknown) {
        desc.valueKind = pairInfo.keyValueValueKind;
      }
      if (desc.structPath.empty() && !pairInfo.structTypeName.empty()) {
        desc.structPath = pairInfo.structTypeName;
      }
      if (pairInfo.isWrappedKeyValueTarget || wrappedViaLocation) {
        desc.isReferenceOrPointer = true;
      }
      if (!desc.structPath.empty() &&
          (desc.keyKind == LocalInfo::ValueKind::Unknown ||
           desc.valueKind == LocalInfo::ValueKind::Unknown)) {
        if (auto structIt = context.defMap.find(desc.structPath);
            structIt != context.defMap.end() && structIt->second != nullptr) {
          extractKeyValueTypesFromStructDef(*structIt->second,
                                            context.structNames,
                                            context.importAliases,
                                            context.defMap,
                                            desc.keyKind,
                                            desc.keyStructPath,
                                            desc.valueKind,
                                            desc.valueStructPath);
        }
      }
    }
    if (desc.isKnown) {
      if (wrappedViaLocation) {
        desc.isReference = true;
        desc.isReferenceOrPointer = true;
      }
      return desc;
    }
  }

  if (inner->kind() == Expr::Kind::Name) {
    if (auto localIt = context.localsIn.find(inner->name()); localIt != context.localsIn.end()) {
      const LocalInfo &info = localIt->second;
      if (!wrappedViaLocation) {
        desc.isReference = (info.kind == LocalInfo::Kind::Reference ||
                            info.referenceToArray || info.referenceToVector ||
                            info.referenceToBuffer);
        desc.isPointer = (info.kind == LocalInfo::Kind::Pointer ||
                          info.pointerToArray || info.pointerToVector ||
                          info.pointerToBuffer);
        desc.isReferenceOrPointer = desc.isReference || desc.isPointer;
      }
      if (hasKeyValueKinds(info) || isKeyValueStorageStructPath(info.structTypeName) ||
          isExperimentalCollectionTypeName(info.structTypeName, "map", "Map")) {
        desc.isKnown = true;
        desc.isKeyValue = true;
        desc.keyKind = info.keyValueKeyKind;
        desc.valueKind = info.keyValueValueKind;
        desc.structPath = info.structTypeName;
        if (!desc.structPath.empty() &&
            (desc.keyKind == LocalInfo::ValueKind::Unknown ||
             desc.valueKind == LocalInfo::ValueKind::Unknown)) {
          if (auto structIt = context.defMap.find(desc.structPath);
              structIt != context.defMap.end() && structIt->second != nullptr) {
            extractKeyValueTypesFromStructDef(*structIt->second,
                                              context.structNames,
                                              context.importAliases,
                                              context.defMap,
                                              desc.keyKind,
                                              desc.keyStructPath,
                                              desc.valueKind,
                                              desc.valueStructPath);
          }
        }
        return desc;
      }
      if (!info.structTypeName.empty()) {
        desc.isKnown = true;
        desc.structPath = info.structTypeName;
        if (info.kind == LocalInfo::Kind::Vector || info.referenceToVector ||
            info.pointerToVector) {
          desc.isVector = true;
          desc.elemKind = info.valueKind;
        }
        return desc;
      }
      if (info.kind == LocalInfo::Kind::Vector || info.referenceToVector ||
          info.pointerToVector) {
        desc.isKnown = true;
        desc.isVector = true;
        desc.elemKind = info.valueKind;
        return desc;
      }
      if (info.kind == LocalInfo::Kind::Array || info.referenceToArray ||
          info.pointerToArray) {
        desc.isKnown = true;
        desc.isArray = true;
        desc.elemKind = info.valueKind;
        return desc;
      }
      if (info.kind == LocalInfo::Kind::Buffer || info.referenceToBuffer ||
          info.pointerToBuffer) {
        desc.isKnown = true;
        desc.isBuffer = true;
        desc.elemKind = info.valueKind;
        desc.scalarKind = info.valueKind;
        return desc;
      }
      if (info.valueKind != LocalInfo::ValueKind::Unknown) {
        desc.isKnown = true;
        desc.scalarKind = info.valueKind;
        return desc;
      }
    }
  }

  const CollectionPairTypeInfo pairInfo = resolveCollectionPairTypeInfo(
      *inner, context.localsIn, {}, context.semanticProgram, context.semanticIndex);
  if (pairInfo.isKeyValueTarget) {
    desc.isKnown = true;
    desc.isKeyValue = true;
    desc.keyKind = pairInfo.keyValueKeyKind;
    desc.valueKind = pairInfo.keyValueValueKind;
    desc.structPath = pairInfo.structTypeName;
    if (!wrappedViaLocation && pairInfo.isWrappedKeyValueTarget) {
      desc.isReferenceOrPointer = true;
    }
    return desc;
  }

  if (inner->kind() == Expr::Kind::Call && context.resolveExprPath) {
    const std::string resolvedPath = context.resolveExprPath(*inner);
    if (!resolvedPath.empty()) {
      if (context.structNames.count(resolvedPath) > 0) {
        desc.isKnown = true;
        desc.structPath = resolvedPath;
        return desc;
      }
      if (auto defIt = context.defMap.find(resolvedPath);
          defIt != context.defMap.end() && defIt->second != nullptr) {
        for (const Transform &transform : defIt->second->transforms) {
          if (transform.name == "return" && transform.templateArgs.size() == 1) {
            TypeDescriptor retDesc = describeTypeString(transform.templateArgs.front(),
                                                        defIt->second->namespacePrefix,
                                                        nullptr,
                                                        context.structNames,
                                                        context.importAliases,
                                                        context.defMap);
            if (retDesc.isKnown) {
              if (wrappedViaLocation) {
                retDesc.isReference = true;
                retDesc.isReferenceOrPointer = true;
              }
              return retDesc;
            }
          }
        }
      }
    }
  }

  if (context.inferExprKind) {
    const LocalInfo::ValueKind inferredKind = context.inferExprKind(*inner, context.localsIn);
    if (inferredKind != LocalInfo::ValueKind::Unknown) {
      desc.isKnown = true;
      desc.scalarKind = inferredKind;
    }
  }
  return desc;
}

TypeMatchResult matchTypeDescriptors(const TypeDescriptor &argDesc,
                                     const TypeDescriptor &paramDesc,
                                     int &bonusOut) {
  bonusOut = 0;
  if (paramDesc.isTemplateParam || !paramDesc.isKnown || !argDesc.isKnown) {
    return TypeMatchResult::Unknown;
  }
  if (argDesc.isReferenceOrPointer == paramDesc.isReferenceOrPointer) {
    bonusOut += 1;
  }
  if (argDesc.isReference == paramDesc.isReference &&
      argDesc.isPointer == paramDesc.isPointer) {
    bonusOut += 1;
  }

  if (paramDesc.isKeyValue || argDesc.isKeyValue) {
    if (!paramDesc.isKeyValue || !argDesc.isKeyValue) {
      return TypeMatchResult::Mismatch;
    }
    if (!paramDesc.structPath.empty() && !argDesc.structPath.empty()) {
      if (paramDesc.structPath != argDesc.structPath) {
        return TypeMatchResult::Mismatch;
      }
      return TypeMatchResult::Match;
    }
    bool sawKeyOrValueMatch = false;
    if (paramDesc.keyKind != LocalInfo::ValueKind::Unknown &&
        argDesc.keyKind != LocalInfo::ValueKind::Unknown) {
      if (paramDesc.keyKind != argDesc.keyKind) {
        return TypeMatchResult::Mismatch;
      }
      sawKeyOrValueMatch = true;
    }
    if (!paramDesc.keyStructPath.empty() && !argDesc.keyStructPath.empty()) {
      if (paramDesc.keyStructPath != argDesc.keyStructPath) {
        return TypeMatchResult::Mismatch;
      }
      sawKeyOrValueMatch = true;
    }
    if (paramDesc.valueKind != LocalInfo::ValueKind::Unknown &&
        argDesc.valueKind != LocalInfo::ValueKind::Unknown) {
      if (paramDesc.valueKind != argDesc.valueKind) {
        return TypeMatchResult::Mismatch;
      }
      sawKeyOrValueMatch = true;
    }
    if (!paramDesc.valueStructPath.empty() && !argDesc.valueStructPath.empty()) {
      if (paramDesc.valueStructPath != argDesc.valueStructPath) {
        return TypeMatchResult::Mismatch;
      }
      sawKeyOrValueMatch = true;
    }
    return sawKeyOrValueMatch ? TypeMatchResult::Match : TypeMatchResult::Unknown;
  }

  if (paramDesc.isVector || argDesc.isVector || paramDesc.isArray || argDesc.isArray ||
      paramDesc.isBuffer || argDesc.isBuffer) {
    if (paramDesc.isVector != argDesc.isVector || paramDesc.isArray != argDesc.isArray ||
        paramDesc.isBuffer != argDesc.isBuffer) {
      return TypeMatchResult::Mismatch;
    }
    if (paramDesc.elemKind != LocalInfo::ValueKind::Unknown &&
        argDesc.elemKind != LocalInfo::ValueKind::Unknown) {
      return paramDesc.elemKind == argDesc.elemKind ? TypeMatchResult::Match
                                                    : TypeMatchResult::Mismatch;
    }
    if (!paramDesc.elemStructPath.empty() && !argDesc.elemStructPath.empty()) {
      return paramDesc.elemStructPath == argDesc.elemStructPath ? TypeMatchResult::Match
                                                                : TypeMatchResult::Mismatch;
    }
    return TypeMatchResult::Unknown;
  }

  if (!paramDesc.structPath.empty() || !argDesc.structPath.empty()) {
    if (paramDesc.structPath.empty() || argDesc.structPath.empty()) {
      return TypeMatchResult::Mismatch;
    }
    return paramDesc.structPath == argDesc.structPath ? TypeMatchResult::Match
                                                      : TypeMatchResult::Mismatch;
  }

  if (paramDesc.scalarKind != LocalInfo::ValueKind::Unknown &&
      argDesc.scalarKind != LocalInfo::ValueKind::Unknown) {
    return paramDesc.scalarKind == argDesc.scalarKind ? TypeMatchResult::Match
                                                      : TypeMatchResult::Mismatch;
  }
  return TypeMatchResult::Unknown;
}

bool extractOverloadSuffixArity(const std::string &candidatePath,
                                const std::string &basePath,
                                size_t &arityOut) {
  if (candidatePath.size() <= basePath.size()) {
    return false;
  }
  const size_t lastSlash = candidatePath.find_last_of('/');
  const size_t searchStart = lastSlash == std::string::npos ? 0 : lastSlash + 1;
  const size_t ovPos = candidatePath.find("__ov", searchStart);
  if (ovPos == std::string::npos) {
    return false;
  }
  const size_t digitStart = ovPos + 4;
  if (digitStart >= candidatePath.size() ||
      std::isdigit(static_cast<unsigned char>(candidatePath[digitStart])) == 0) {
    return false;
  }
  size_t value = 0;
  size_t pos = digitStart;
  while (pos < candidatePath.size() &&
         std::isdigit(static_cast<unsigned char>(candidatePath[pos])) != 0) {
    value = value * 10 + static_cast<size_t>(candidatePath[pos] - '0');
    ++pos;
  }
  arityOut = value;
  return true;
}

bool matchesOverloadPrefixExactly(const std::string &candidatePath,
                                  const std::string &overloadPrefix) {
  if (candidatePath.rfind(overloadPrefix, 0) != 0) {
    return false;
  }
  if (candidatePath.size() > overloadPrefix.size()) {
    const unsigned char next =
        static_cast<unsigned char>(candidatePath[overloadPrefix.size()]);
    if (std::isdigit(next) != 0 ||
        candidatePath.find('/', overloadPrefix.size()) != std::string::npos) {
      return false;
    }
  }
  return true;
}

std::string extractOwnerStructPath(const std::string &methodPath,
                                   const MethodFamilyResolutionContext &context) {
  const size_t slash = methodPath.find_last_of('/');
  if (slash == std::string::npos || slash == 0) {
    return "";
  }
  const std::string ownerPath = methodPath.substr(0, slash);
  if (context.structNames.count(ownerPath) > 0) {
    return ownerPath;
  }
  if (auto it = context.defMap.find(ownerPath);
      it != context.defMap.end() && it->second != nullptr &&
      isStructDefinition(*it->second)) {
    return ownerPath;
  }
  return "";
}

} // namespace

const Definition *resolveDefinitionFamilyByArityAndTypes(
    const std::string &path,
    size_t argCount,
    bool requireDeclaredArity,
    bool allowImplicitReceiver,
    const MethodFamilyResolutionContext &context,
    std::string &errorOut) {
  errorOut.clear();
  if (path.empty()) {
    return nullptr;
  }

  auto extractVariadicPackElementType = [](const Expr &param, std::string &elemTypeOut) -> bool {
    std::string typeName;
    std::vector<std::string> templateArgs;
    if (!extractFirstBindingTypeTransform(param, typeName, templateArgs)) {
      return false;
    }
    const std::string trimmedType = trimTemplateTypeText(typeName);
    if ((trimmedType != "args" && trimmedType != "/args") || templateArgs.size() != 1) {
      return false;
    }
    elemTypeOut = templateArgs.front();
    return true;
  };
  auto hasVariadicPackTail = [&](const Definition &def) -> bool {
    if (def.parameters.empty()) {
      return false;
    }
    std::string unusedElemType;
    return extractVariadicPackElementType(def.parameters.back(), unusedElemType);
  };
  auto matchCandidateArity = [&](const std::string &candidatePath,
                                 const Definition &def,
                                 bool &usesImplicitReceiverOut) -> bool {
    usesImplicitReceiverOut = false;
    if (!hasVariadicPackTail(def)) {
      if (def.parameters.size() == argCount) {
        return true;
      }
      if (allowImplicitReceiver && argCount > 0 && def.parameters.size() + 1 == argCount) {
        usesImplicitReceiverOut = (candidatePath.find('/') != std::string::npos);
        return true;
      }
      return !requireDeclaredArity && def.parameters.empty();
    }
    const size_t minParams = def.parameters.size() - 1;
    const std::string ownerStructPath = extractOwnerStructPath(candidatePath, context);
    bool hasExplicitSelfParam = false;
    if (!ownerStructPath.empty() && !def.parameters.empty()) {
      const TypeDescriptor firstParamDesc = describeParamType(def.parameters.front(), def, context);
      hasExplicitSelfParam =
          def.parameters.front().name() == "self" ||
          (!firstParamDesc.structPath.empty() && firstParamDesc.structPath == ownerStructPath);
    }
    if (allowImplicitReceiver && !ownerStructPath.empty() && !hasExplicitSelfParam) {
      if (argCount >= minParams + 1) {
        usesImplicitReceiverOut = true;
        return true;
      }
      return false;
    }
    return argCount >= minParams;
  };
  auto matchesArity = [&](const std::string &candidatePath, const Definition &def) -> bool {
    bool unusedImplicit = false;
    return matchCandidateArity(candidatePath, def, unusedImplicit);
  };

  if (auto exactIt = context.defMap.find(path);
      exactIt != context.defMap.end() && exactIt->second != nullptr &&
      exactIt->second->templateArgs.empty() && matchesArity(path, *exactIt->second)) {
    return exactIt->second;
  }

  const std::string overloadPrefix = path + "__ov" + std::to_string(argCount);
  const std::string implicitOverloadPrefix =
      (allowImplicitReceiver && argCount > 0)
          ? (path + "__ov" + std::to_string(argCount - 1))
          : std::string{};

  std::vector<std::pair<std::string, const Definition *>> candidates;
  for (const auto &[candidatePath, candidateDef] : context.defMap) {
    if (candidateDef == nullptr || candidatePath == path) {
      continue;
    }
    const bool matchesDirectOverload =
        matchesOverloadPrefixExactly(candidatePath, overloadPrefix) ||
        (!implicitOverloadPrefix.empty() &&
         matchesOverloadPrefixExactly(candidatePath, implicitOverloadPrefix));
    const bool matchesFamily =
        matchesDirectOverload || matchesGeneratedDefinitionFamilyPath(candidatePath, path);
    if (!matchesFamily) {
      continue;
    }
    size_t parsedOverloadArity = 0;
    if (extractOverloadSuffixArity(candidatePath, path, parsedOverloadArity)) {
      const bool isVariadic = hasVariadicPackTail(*candidateDef);
      const bool overloadArityMatches =
          parsedOverloadArity == argCount ||
          (allowImplicitReceiver && argCount > 0 && parsedOverloadArity + 1 == argCount) ||
          (isVariadic && parsedOverloadArity > 0 && argCount >= parsedOverloadArity - 1);
      if (!overloadArityMatches) {
        continue;
      }
    }
    if (!matchesArity(candidatePath, *candidateDef)) {
      continue;
    }
    candidates.emplace_back(candidatePath, candidateDef);
  }

  if (auto exactIt = context.defMap.find(path);
      exactIt != context.defMap.end() && exactIt->second != nullptr &&
      !exactIt->second->templateArgs.empty() && matchesArity(path, *exactIt->second)) {
    candidates.emplace_back(path, exactIt->second);
  }

  if (candidates.empty()) {
    return nullptr;
  }

  std::sort(candidates.begin(),
            candidates.end(),
            [](const auto &left, const auto &right) { return left.first < right.first; });

  std::vector<TypeDescriptor> argDescs;
  if (context.args.size() == argCount) {
    argDescs.reserve(argCount);
    for (size_t i = 0; i < argCount; ++i) {
      argDescs.push_back(describeExprType(context.args[i], i == 0, context));
    }
  }

  struct ScoredCandidate {
    const Definition *def = nullptr;
    int score = 0;
  };
  std::vector<ScoredCandidate> qualifying;
  for (const auto &[candidatePath, candidateDef] : candidates) {
    bool usesImplicitReceiver = false;
    (void)matchCandidateArity(candidatePath, *candidateDef, usesImplicitReceiver);
    const bool isVariadic = hasVariadicPackTail(*candidateDef);
    const size_t paramOffset = usesImplicitReceiver ? 1u : 0u;

    bool compatible = true;
    int score = candidateDef->templateArgs.empty() ? 1000 : 0;
    for (size_t i = 0; i < argDescs.size(); ++i) {
      TypeDescriptor paramDesc;
      if (usesImplicitReceiver && i == 0) {
        const std::string ownerStructPath = extractOwnerStructPath(candidatePath, context);
        if (!ownerStructPath.empty()) {
          paramDesc = describeTypeString(ownerStructPath,
                                         "",
                                         candidateDef,
                                         context.structNames,
                                         context.importAliases,
                                         context.defMap);
        }
      } else if (i >= paramOffset) {
        const size_t paramIndex = i - paramOffset;
        if (isVariadic && paramIndex >= candidateDef->parameters.size() - 1) {
          std::string elemType;
          if (extractVariadicPackElementType(candidateDef->parameters.back(), elemType)) {
            paramDesc = describeTypeString(elemType,
                                           candidateDef->namespacePrefix,
                                           candidateDef,
                                           context.structNames,
                                           context.importAliases,
                                           context.defMap);
          }
        } else if (paramIndex < candidateDef->parameters.size()) {
          paramDesc =
              describeParamType(candidateDef->parameters[paramIndex], *candidateDef, context);
        }
      }

      int wrapperBonus = 0;
      const TypeMatchResult match =
          matchTypeDescriptors(argDescs[i], paramDesc, wrapperBonus);
      if (match == TypeMatchResult::Mismatch) {
        compatible = false;
        break;
      }
      if (match == TypeMatchResult::Match) {
        score += 10 + wrapperBonus;
      }
    }
    if (compatible) {
      qualifying.push_back({candidateDef, score});
    }
  }

  if (qualifying.empty()) {
    return nullptr;
  }
  if (qualifying.size() == 1) {
    return qualifying.front().def;
  }

  int bestScore = qualifying.front().score;
  for (const auto &entry : qualifying) {
    if (entry.score > bestScore) {
      bestScore = entry.score;
    }
  }
  std::vector<const Definition *> bestDefs;
  for (const auto &entry : qualifying) {
    if (entry.score != bestScore) {
      continue;
    }
    if (std::find(bestDefs.begin(), bestDefs.end(), entry.def) == bestDefs.end()) {
      bestDefs.push_back(entry.def);
    }
  }

  if (bestDefs.size() == 1) {
    return bestDefs.front();
  }
  errorOut = "ambiguous method overload: " + path;
  return nullptr;
}

} // namespace primec::ir_lowerer
