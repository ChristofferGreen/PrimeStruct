#include "inference/IrLowererHirReturnFacts.h"

#include <string>
#include <vector>

#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirScope.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"

namespace primec::ir_lowerer {

namespace {

using ValueKind = LocalInfo::ValueKind;

bool isStructPath(const HirModule &module, const std::string &typeText) {
  return !typeText.empty() && typeText.front() == '/' &&
         module.findStruct(module.lookupDef(typeText)) != nullptr;
}

// A struct whose non-static fields are all of one scalar kind other than `string`, with no templated field, is laid out as
// an array of that kind.
bool structArrayElementKind(const HirModule &module,
                            const std::string &structPath,
                            ValueKind &kindOut) {
  const HirStruct *structDef = module.findStruct(module.lookupDef(structPath));
  if (structDef == nullptr) {
    return false;
  }
  for (const char *helper : {"/Create", "/Destroy", "/Copy", "/Move"}) {
    if (module.lookupDef(structPath + helper) != InvalidDefId) {
      return false;
    }
  }
  ValueKind elementKind = ValueKind::Unknown;
  size_t fieldCount = 0;
  for (const HirStructField &field : structDef->fields) {
    if (field.isStatic) {
      continue;
    }
    const std::string fieldType(module.types.canonicalText(field.typeId));
    if (fieldType.find('<') != std::string::npos) {
      return false;
    }
    const ValueKind kind = valueKindFromTypeName(fieldType);
    if (kind == ValueKind::Unknown || kind == ValueKind::String) {
      return false;
    }
    if (elementKind != ValueKind::Unknown && elementKind != kind) {
      return false;
    }
    elementKind = kind;
    ++fieldCount;
  }
  if (fieldCount == 0 || elementKind == ValueKind::Unknown) {
    return false;
  }
  kindOut = elementKind;
  return true;
}

bool isFileHandleType(const std::string &typeText) {
  std::string base;
  std::string arg;
  if (!splitTemplateTypeName(typeText, base, arg)) {
    return false;
  }
  const size_t slash = base.rfind('/');
  return (slash == std::string::npos ? base : base.substr(slash + 1)) == "File";
}

// An `array`, `vector`, `map` or `soa` return, or a reference or pointer to one; false for any other text.
bool collectionReturnFacts(const HirModule &module,
                           std::string typeText,
                           HirReturnFacts &factsOut) {
  while (true) {
    std::string base;
    std::string arg;
    if (!splitTemplateTypeName(typeText, base, arg)) {
      return false;
    }
    base = normalizeDeclaredCollectionTypeBase(base);
    std::vector<std::string> args;
    if (base == "array") {
      factsOut.returnsArray = true;
      const std::string elementType = trimTemplateTypeText(arg);
      factsOut.kind = valueKindFromTypeName(elementType);
      if (factsOut.kind == ValueKind::Unknown && isStructPath(module, elementType)) {
        factsOut.kind = ValueKind::Int32;
      }
      return true;
    }
    if (base == "vector") {
      if (!splitTemplateArgs(arg, args) || args.size() != 1) {
        return true;
      }
      factsOut.returnsArray = true;
      const std::string elementType = trimTemplateTypeText(args.front());
      factsOut.kind = valueKindFromTypeName(elementType);
      if (factsOut.kind == ValueKind::Unknown) {
        std::string elementBase;
        std::string elementArg;
        if (isStructPath(module, elementType) ||
            (splitTemplateTypeName(elementType, elementBase, elementArg) &&
             normalizeDeclaredCollectionTypeBase(elementBase) == "vector")) {
          factsOut.kind = ValueKind::Int32;
        }
      }
      return true;
    }
    if (base == "map") {
      if (!splitTemplateArgs(arg, args) || args.size() != 2) {
        return true;
      }
      factsOut.returnsArray = true;
      factsOut.kind = valueKindFromTypeName(trimTemplateTypeText(args.back()));
      return true;
    }
    if (base == "soa") {
      if (!splitTemplateArgs(arg, args) || args.size() != 1) {
        return true;
      }
      factsOut.returnsArray = true;
      const std::string elementType = trimTemplateTypeText(args.front());
      factsOut.kind = valueKindFromTypeName(elementType);
      if (factsOut.kind == ValueKind::Unknown && isStructPath(module, elementType)) {
        factsOut.kind = ValueKind::Int32;
      }
      return true;
    }
    if (base == "Reference" || base == "Pointer") {
      if (!splitTemplateArgs(arg, args) || args.size() != 1) {
        return false;
      }
      const std::string innerType = trimTemplateTypeText(args.front());
      std::string innerBase;
      std::string innerArg;
      if (splitTemplateTypeName(innerType, innerBase, innerArg)) {
        innerBase = normalizeDeclaredCollectionTypeBase(innerBase);
        if (innerBase == "array" || innerBase == "vector" || innerBase == "map" ||
            innerBase == "soa") {
          typeText = innerType;
          continue;
        }
      }
      factsOut.kind = ValueKind::Int64;
      return true;
    }
    return false;
  }
}

} // namespace

std::optional<HirReturnFacts> returnFactsOfHirType(const HirModule &module, TypeId returnTypeId) {
  if (returnTypeId == InvalidTypeId) {
    return std::nullopt;
  }
  return returnFactsOfHirTypeText(module, std::string(module.types.canonicalText(returnTypeId)));
}

std::optional<HirReturnFacts> returnFactsOfHirTypeText(const HirModule &module,
                                                       const std::string &typeText) {
  HirReturnFacts facts;
  if (typeText.empty()) {
    return std::nullopt;
  }
  if (typeText == "void" || typeText == "never") {
    facts.returnsVoid = true;
    return facts;
  }
  if (collectionReturnFacts(module, typeText, facts)) {
    return facts;
  }
  if (isFileHandleType(typeText)) {
    facts.kind = ValueKind::Int64;
    return facts;
  }
  if (isStructPath(module, typeText)) {
    ValueKind elementKind = ValueKind::Unknown;
    if (structArrayElementKind(module, typeText, elementKind)) {
      facts.returnsArray = true;
      facts.kind = elementKind;
    } else {
      facts.kind = ValueKind::Int64;
    }
    return facts;
  }
  facts.kind = valueKindFromTypeName(typeText);
  return facts;
}

std::optional<HirReturnFacts> returnFactsOfHirFunction(const HirModule &module,
                                                       const HirFunction &function) {
  if (function.hasResultType && function.returnTypeId != InvalidTypeId) {
    HirReturnFacts facts;
    facts.kind = function.resultTypeHasValue ? ValueKind::Int64 : ValueKind::Int32;
    return facts;
  }
  return returnFactsOfHirType(module, function.returnTypeId);
}

const HirFunction *calleeOfHirCall(const HirIndex &index, uint64_t semanticNodeId) {
  const HirExpr *expr = index.findExpr(semanticNodeId);
  if (expr == nullptr) {
    return nullptr;
  }
  const auto *call = std::get_if<HirCallExpr>(&expr->payload);
  if (call == nullptr || call->isMethodCall) {
    return nullptr;
  }
  return index.module().findFunction(call->calleeDefId);
}

HirCallReturnKind
returnKindOfHirCall(const HirIndex &index, uint64_t semanticNodeId, bool requireArrayReturn) {
  const HirExpr *expr = index.findExpr(semanticNodeId);
  if (expr == nullptr) {
    return {};
  }
  std::optional<HirReturnFacts> facts;
  if (const auto *call = std::get_if<HirCallExpr>(&expr->payload)) {
    const HirFunction *callee =
        call->isMethodCall ? nullptr : index.module().findFunction(call->calleeDefId);
    if (callee == nullptr) {
      return {};
    }
    facts = returnFactsOfHirFunction(index.module(), *callee);
  } else if (const auto *construct = std::get_if<HirConstructExpr>(&expr->payload)) {
    // A struct written in call syntax: the call of its definition returns the struct.
    if (index.module().findStruct(construct->structDefId) == nullptr) {
      return {};
    }
    facts = returnFactsOfHirType(index.module(), expr->typeId);
  } else {
    return {};
  }
  if (!facts || facts->returnsVoid || facts->returnsArray != requireArrayReturn) {
    return {HirCallReturnKindOutcome::MatchedButUnsupported, ValueKind::Unknown};
  }
  return {HirCallReturnKindOutcome::Resolved, facts->kind};
}

namespace {

HirCallReturnKind outcomeOfFacts(const std::optional<HirReturnFacts> &facts,
                                 bool requireArrayReturn) {
  if (!facts || facts->returnsVoid || facts->returnsArray != requireArrayReturn) {
    return {HirCallReturnKindOutcome::MatchedButUnsupported, ValueKind::Unknown};
  }
  return {HirCallReturnKindOutcome::Resolved, facts->kind};
}

} // namespace

HirCallReturnKind
returnKindOfHirPath(const HirIndex &index, const std::string &path, bool requireArrayReturn) {
  const HirModule &module = index.module();
  if (path.empty()) {
    return {};
  }
  const DefId id = module.lookupDef(path);
  if (const HirFunction *function = module.findFunction(id)) {
    return outcomeOfFacts(returnFactsOfHirFunction(module, *function), requireArrayReturn);
  }
  if (module.findStruct(id) != nullptr) {
    return outcomeOfFacts(returnFactsOfHirTypeText(module, path), requireArrayReturn);
  }
  for (const HirFunction &function : module.functions) {
    const std::string_view functionPath = module.resolveSymbol(function.fullPathId);
    if (functionPath.size() > path.size() + 2 && functionPath.compare(0, path.size(), path) == 0 &&
        functionPath.compare(path.size(), 2, "__") == 0) {
      return outcomeOfFacts(returnFactsOfHirFunction(module, function), requireArrayReturn);
    }
  }
  return {};
}

bool resolveDefinitionCallReturnKindFromHir(const Expr &callExpr,
                                            const std::string &resolvedPath,
                                            bool requireArrayReturn,
                                            LocalInfo::ValueKind &kindOut,
                                            bool *definitionMatchedOut) {
  kindOut = ValueKind::Unknown;
  if (definitionMatchedOut != nullptr) {
    *definitionMatchedOut = false;
  }
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || callExpr.kind() != Expr::Kind::Call || callExpr.isMethodCall) {
    return false;
  }
  HirCallReturnKind answer;
  if (callExpr.semanticNodeId != 0) {
    answer = returnKindOfHirCall(*index, callExpr.semanticNodeId, requireArrayReturn);
  }
  if (answer.outcome == HirCallReturnKindOutcome::NotResolved) {
    answer = returnKindOfHirPath(*index, resolvedPath, requireArrayReturn);
  }
  if (answer.outcome == HirCallReturnKindOutcome::NotResolved) {
    return false;
  }
  if (definitionMatchedOut != nullptr) {
    *definitionMatchedOut = true;
  }
  if (answer.outcome == HirCallReturnKindOutcome::MatchedButUnsupported) {
    return false;
  }
  kindOut = answer.kind;
  return true;
}

} // namespace primec::ir_lowerer
