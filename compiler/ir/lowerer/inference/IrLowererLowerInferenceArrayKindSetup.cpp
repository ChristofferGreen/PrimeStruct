#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "inference/IrLowererLowerInferenceSetup.h"

#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHirBindingTypes.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

#include <vector>

#include "inference/IrLowererHirReturnFacts.h"

namespace primec::ir_lowerer {

namespace {

LocalInfo::ValueKind semanticElementKindFromCollectionTypeText(
    const std::string &typeText,
    bool bufferOnly) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText)) {
    return LocalInfo::ValueKind::Unknown;
  }
  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  std::vector<std::string> args;
  if ((base == "Reference" || base == "Pointer") &&
      splitTemplateArgs(argText, args) && args.size() == 1) {
    return semanticElementKindFromCollectionTypeText(args.front(), bufferOnly);
  }
  if (base == "Buffer") {
    return valueKindFromTypeName(trimTemplateTypeText(argText));
  }
  if (bufferOnly) {
    return LocalInfo::ValueKind::Unknown;
  }
  if (base == "array" || base == "vector" || base == "soa") {
    return valueKindFromTypeName(trimTemplateTypeText(argText));
  }
  if (base == "map" && splitTemplateArgs(argText, args) && args.size() == 2) {
    return valueKindFromTypeName(trimTemplateTypeText(args.back()));
  }
  return LocalInfo::ValueKind::Unknown;
}

LocalInfo::ValueKind semanticElementKindFromCollectionFact(
    const SemanticProgramCollectionSpecialization &fact,
    bool bufferOnly) {
  const std::string family = normalizeCollectionBindingTypeName(
      resolveHirTypeText(fact.collectionFamily, fact.collectionFamilyId));
  if (family == "Buffer") {
    return valueKindFromTypeName(resolveHirTypeText(fact.elementTypeText, fact.elementTypeTextId));
  }
  if (bufferOnly) {
    return LocalInfo::ValueKind::Unknown;
  }
  if (family == "array" || family == "vector" || family == "soa") {
    return valueKindFromTypeName(resolveHirTypeText(fact.elementTypeText, fact.elementTypeTextId));
  }
  if (family == "map") {
    return valueKindFromTypeName(resolveHirTypeText(fact.valueTypeText, fact.valueTypeTextId));
  }
  return LocalInfo::ValueKind::Unknown;
}

bool inferSemanticElementKindForName(const HirExprView &expr,
                                     bool bufferOnly,
                                     LocalInfo::ValueKind &kindOut) {
  kindOut = LocalInfo::ValueKind::Unknown;
  if (expr.kind() != HirExprKind::Name || !hasHirPublishedFacts() || !hasHirPublishedFacts() ||
      expr.semanticNodeId == 0) {
    return false;
  }
  if (const SemanticProgramCollectionSpecialization *collectionFact =
          findHirCollectionSpecialization(expr);
      collectionFact != nullptr) {
    kindOut = semanticElementKindFromCollectionFact(*collectionFact, bufferOnly);
    return true;
  }
  if (std::string factTypeText; findHirBindingFactTypeText(expr, factTypeText) ||
                                findHirLocalAutoTypeText(expr, factTypeText)) {
    kindOut = semanticElementKindFromCollectionTypeText(factTypeText, bufferOnly);
    return true;
  }
  if (const SemanticProgramQueryFact *queryFact = findHirQueryFact(expr); queryFact != nullptr) {
    std::string typeText = resolveHirTypeText(queryFact->queryTypeText, queryFact->queryTypeTextId);
    if (typeText.empty()) {
      typeText = resolveHirTypeText(queryFact->bindingTypeText, queryFact->bindingTypeTextId);
    }
    kindOut = semanticElementKindFromCollectionTypeText(typeText, bufferOnly);
    return true;
  }
  return false;
}

} // namespace

bool runLowerInferenceArrayKindSetup(const LowerInferenceArrayKindSetupInput &input,
                                     LowerInferenceSetupBootstrapState &stateInOut,
                                     std::string &errorOut) {
  if (input.defMap == nullptr) {
    errorOut = "native backend missing inference array-kind setup dependency: defMap";
    return false;
  }
  if (!input.resolveExprPath) {
    errorOut = "native backend missing inference array-kind setup dependency: resolveExprPath";
    return false;
  }
  if (!input.resolveStructArrayInfoFromPath) {
    errorOut = "native backend missing inference array-kind setup dependency: resolveStructArrayInfoFromPath";
    return false;
  }
  if (!input.isArrayCountCall) {
    errorOut = "native backend missing inference array-kind setup dependency: isArrayCountCall";
    return false;
  }
  if (!input.isStringCountCall) {
    errorOut = "native backend missing inference array-kind setup dependency: isStringCountCall";
    return false;
  }
  if (!stateInOut.resolveMethodCallDefinition) {
    errorOut = "native backend missing inference array-kind setup state: resolveMethodCallDefinition";
    return false;
  }

  const auto *defMap = input.defMap;
  const auto resolveExprPath = input.resolveExprPath;
  const auto resolveStructArrayInfoFromPath = input.resolveStructArrayInfoFromPath;
  const auto isArrayCountCall = input.isArrayCountCall;
  const auto isStringCountCall = input.isStringCountCall;
  auto isZeroFieldStructDef = [](const HirDefinitionView &def) -> bool {
    if (!isStructDefinition(def)) {
      return false;
    }
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding) {
        return false;
      }
      bool isStaticField = false;
      for (const auto &transform : stmt.transforms()) {
        if (transform.name == "static") {
          isStaticField = true;
          break;
        }
      }
      if (!isStaticField) {
        return false;
      }
    }
    return true;
  };

  stateInOut.inferBufferElementKind =
      [&stateInOut](const HirExprView &expr, const LocalMap &localsIn) -> LocalInfo::ValueKind {
    LocalInfo::ValueKind semanticKind = LocalInfo::ValueKind::Unknown;
    if (inferSemanticElementKindForName(expr, true, semanticKind)) {
      return semanticKind;
    }
    return inferBufferElementValueKind(
        expr, localsIn, [&](const HirExprView &candidate, const LocalMap &candidateLocals) {
          return stateInOut.inferArrayElementKind(candidate, candidateLocals);
        });
  };

  stateInOut.inferArrayElementKind =
      [defMap,
       resolveExprPath,
       resolveStructArrayInfoFromPath,
       isArrayCountCall,
       isStringCountCall,
       isZeroFieldStructDef,
       &stateInOut](const HirExprView &expr, const LocalMap &localsIn) -> LocalInfo::ValueKind {
    LocalInfo::ValueKind semanticKind = LocalInfo::ValueKind::Unknown;
    if (inferSemanticElementKindForName(expr, false, semanticKind)) {
      return semanticKind;
    }
    return inferArrayElementValueKind(
        expr,
        localsIn,
        [&](const HirExprView &candidate, const LocalMap &candidateLocals) {
          return stateInOut.inferBufferElementKind(candidate, candidateLocals);
        },
        [&](const HirExprView &candidate) { return resolveExprPath(candidate); },
        [&](const std::string &structPath, LocalInfo::ValueKind &kindOut) {
          StructArrayTypeInfo structInfo;
          if (resolveStructArrayInfoFromPath(structPath, structInfo)) {
            kindOut = structInfo.elementKind;
            return true;
          }
          auto defIt = defMap->find(structPath);
          if (defIt != defMap->end() && defIt->second != nullptr && isZeroFieldStructDef(*defIt->second)) {
            kindOut = LocalInfo::ValueKind::Int32;
            return true;
          }
          return false;
        },
        [&](const HirExprView &candidate, const LocalMap &, LocalInfo::ValueKind &kindOut) {
          return resolveDefinitionCallReturnKindFromHir(
              candidate, resolveExprPath(candidate), true, kindOut);
        },
        [&](const HirExprView &candidate, const LocalMap &, LocalInfo::ValueKind &kindOut) {
          return resolveCallReturnKindFromHir(candidate, true, kindOut);
        },
        [&](const HirExprView &candidate, const LocalMap &, LocalInfo::ValueKind &kindOut) {
          return resolveCallReturnKindFromHir(candidate, true, kindOut);
        });
  };
  return true;
}

} // namespace primec::ir_lowerer
