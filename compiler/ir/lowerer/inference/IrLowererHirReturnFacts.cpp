#include "inference/IrLowererHirReturnFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <string>
#include <string_view>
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

bool resolveDefinitionCallReturnKindFromHir(const HirExprView &callExpr,
                                            const std::string &resolvedPath,
                                            bool requireArrayReturn,
                                            LocalInfo::ValueKind &kindOut,
                                            bool *definitionMatchedOut) {
  kindOut = ValueKind::Unknown;
  if (definitionMatchedOut != nullptr) {
    *definitionMatchedOut = false;
  }
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || callExpr.kind() != HirExprKind::Call || callExpr.isMethodCall) {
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

namespace {

// The collection helpers whose builtin form yields one element, a count, a flag or a value of the collection.
bool isCollectionBuiltinName(std::string_view name) {
  const size_t slash = name.rfind('/');
  if (slash != std::string_view::npos) {
    name.remove_prefix(slash + 1);
  }
  for (const char *candidate : {"at",
                                "at_unsafe",
                                "count",
                                "capacity",
                                "contains",
                                "tryAt",
                                "get",
                                "ref",
                                "push",
                                "pop",
                                "reserve",
                                "clear",
                                "remove_at",
                                "remove_swap"}) {
    if (name == candidate) {
      return true;
    }
  }
  return false;
}

// The scalar kind of a value of the type `typeText`, looking through one reference or pointer; Unknown for a struct.
ValueKind scalarKindOfHirTypeText(const std::string &typeText) {
  std::string base;
  std::string arg;
  if (splitTemplateTypeName(typeText, base, arg) && (base == "Reference" || base == "Pointer")) {
    return valueKindFromTypeName(trimTemplateTypeText(arg));
  }
  return valueKindFromTypeName(typeText);
}

} // namespace

HirCallReturnKind returnKindOfHirCallExpr(const HirIndex &index,
                                          uint64_t semanticNodeId,
                                          bool requireArrayReturn,
                                          bool methodCall) {
  const HirExpr *expr = index.findExpr(semanticNodeId);
  if (expr == nullptr) {
    return {};
  }
  if (const auto *call = std::get_if<HirCallExpr>(&expr->payload)) {
    // A call of a definition is answered by the definition stage; only a method call is read here.
    if (!methodCall || !call->isMethodCall) {
      return {};
    }
    const HirFunction *callee = index.module().findFunction(call->calleeDefId);
    if (callee == nullptr) {
      return {};
    }
    return outcomeOfFacts(returnFactsOfHirFunction(index.module(), *callee), requireArrayReturn);
  }
  if (const auto *builtin = std::get_if<HirBuiltinCallExpr>(&expr->payload)) {
    // A builtin yields one value of the type of the call, never an array in the position of a scalar.
    if (requireArrayReturn || builtin->isMethodCall != methodCall ||
        !isCollectionBuiltinName(index.module().resolveSymbol(builtin->builtinNameId)) ||
        expr->typeId == InvalidTypeId) {
      return {};
    }
    const ValueKind kind =
        scalarKindOfHirTypeText(std::string(index.module().types.canonicalText(expr->typeId)));
    if (kind == ValueKind::Unknown) {
      return {};
    }
    return {HirCallReturnKindOutcome::Resolved, kind};
  }
  return {};
}

bool resolveCallReturnKindFromHir(const HirExprView &callExpr,
                                  bool requireArrayReturn,
                                  LocalInfo::ValueKind &kindOut,
                                  bool *matchedOut) {
  kindOut = ValueKind::Unknown;
  if (matchedOut != nullptr) {
    *matchedOut = false;
  }
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || callExpr.kind() != HirExprKind::Call || callExpr.semanticNodeId == 0) {
    return false;
  }
  const HirCallReturnKind answer = returnKindOfHirCallExpr(
      *index, callExpr.semanticNodeId, requireArrayReturn, callExpr.isMethodCall);
  if (answer.outcome == HirCallReturnKindOutcome::NotResolved) {
    return false;
  }
  if (matchedOut != nullptr) {
    *matchedOut = true;
  }
  if (answer.outcome == HirCallReturnKindOutcome::MatchedButUnsupported) {
    return false;
  }
  kindOut = answer.kind;
  return true;
}

bool resolveResultValueKindFromHir(const HirExprView &callExpr, LocalInfo::ValueKind &kindOut) {
  kindOut = ValueKind::Unknown;
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || callExpr.semanticNodeId == 0) {
    return false;
  }
  const HirExpr *expr = index->findExpr(callExpr.semanticNodeId);
  if (expr == nullptr || expr->typeId == InvalidTypeId) {
    return false;
  }
  const std::string typeText(index->module().types.canonicalText(expr->typeId));
  std::string base;
  std::string argList;
  std::vector<std::string> args;
  if (!splitTemplateTypeName(typeText, base, argList) || !splitTemplateArgs(argList, args) ||
      args.size() != 2) {
    return false;
  }
  const std::string::size_type slash = base.rfind('/');
  if ((slash == std::string::npos ? base : base.substr(slash + 1)) != "Result") {
    return false;
  }
  kindOut = valueKindFromTypeName(trimTemplateTypeText(args.front()));
  return kindOut != ValueKind::Unknown;
}

HirDefinitionPtr
resolveCallDefinitionFromHir(const HirExprView &callExpr,
                             const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                             const ExprStringFn &resolveExprPath) {
  if (callExpr.kind() != HirExprKind::Call || callExpr.isBinding) {
    return nullptr;
  }
  if (!callExpr.isMethodCall) {
    const auto defIt = defMap.find(resolveExprPath(callExpr));
    return defIt != defMap.end() ? defIt->second : nullptr;
  }
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || callExpr.hirNodeId() == 0) {
    return nullptr;
  }
  const HirExpr *expr = index->findExpr(callExpr.hirNodeId());
  const auto *call = expr != nullptr ? std::get_if<HirCallExpr>(&expr->payload) : nullptr;
  if (call == nullptr) {
    return nullptr;
  }
  const HirFunction *callee = index->module().findFunction(call->calleeDefId);
  if (callee == nullptr) {
    return nullptr;
  }
  const std::string calleePath(index->module().resolveSymbol(callee->fullPathId));
  const auto defIt = defMap.find(calleePath);
  return defIt != defMap.end() ? defIt->second : nullptr;
}

bool callsProgramFunctionInHir(const HirExprView &callExpr) {
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || callExpr.kind() != HirExprKind::Call || callExpr.hirNodeId() == 0) {
    return false;
  }
  const HirExpr *expr = index->findExpr(callExpr.hirNodeId());
  const auto *call = expr != nullptr ? std::get_if<HirCallExpr>(&expr->payload) : nullptr;
  if (call == nullptr || call->isMethodCall) {
    return false;
  }
  const HirFunction *callee = index->module().findFunction(call->calleeDefId);
  if (callee == nullptr) {
    return false;
  }
  return index->module().resolveSymbol(callee->fullPathId).rfind("/std/", 0) != 0;
}

} // namespace primec::ir_lowerer
