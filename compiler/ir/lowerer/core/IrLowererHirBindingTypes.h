#pragma once

#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirExprView.h"
#include <string>

#include "core/IrLowererHirScope.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/hir/HirCallTargets.h"

namespace primec::ir_lowerer {

// The type text of a binding, read from the HIR in scope.
//
// Spelling contract: the text is the one the semantic product published for the node (`String`, `i32`, `Pointer<T>`), kept
// in the module by `publishBindingTypes`. It is NOT `HirModule::typeText(typeId)`, which spells the same type canonically
// (`/std/text/String`, root-prefixed paths); consumers that parse type text (`valueKindFromTypeName`, struct-path
// resolution) are written against the published spelling, so a lookup here never changes it.
//
// Each lookup answers true when the node carries that kind of fact, with `textOut` empty when the fact has no text, and
// false when it carries none or no HIR is in scope.
inline const HirPublishedBindingType *findHirPublishedBindingType(const HirExprView &expr) {
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || expr.semanticNodeId == 0) {
    return nullptr;
  }
  const auto &byNode = index->module().publishedBindingTypes;
  const auto it = byNode.find(expr.semanticNodeId);
  return it == byNode.end() ? nullptr : &it->second;
}

inline std::string hirBindingTypeText(const HirIndex &index, SymbolId id) {
  return id == InvalidSymbolId
             ? std::string()
             : trimTemplateTypeText(std::string(index.module().resolveSymbol(id)));
}

// A binding fact of the node (a declaration or a use of a name).
inline bool findHirBindingFactTypeText(const HirExprView &expr, std::string &textOut) {
  textOut.clear();
  const HirPublishedBindingType *entry = findHirPublishedBindingType(expr);
  if (entry == nullptr || !entry->hasBindingFact) {
    return false;
  }
  textOut = hirBindingTypeText(*currentHirIndex(), entry->bindingTypeTextId);
  return true;
}

// Whether the node carries a binding fact / a local-auto fact, whatever its text.
inline bool hasHirBindingFact(const HirExprView &expr) {
  const HirPublishedBindingType *entry = findHirPublishedBindingType(expr);
  return entry != nullptr && entry->hasBindingFact;
}

inline bool hasHirLocalAutoFact(const HirExprView &expr) {
  const HirPublishedBindingType *entry = findHirPublishedBindingType(expr);
  return entry != nullptr && entry->hasLocalAutoFact;
}

// A binding fact of the node with its name, site kind and type text.
inline bool findHirBindingFactSite(const HirExprView &expr,
                                   std::string &nameOut,
                                   std::string &siteKindOut,
                                   std::string &textOut) {
  nameOut.clear();
  siteKindOut.clear();
  if (!findHirBindingFactTypeText(expr, textOut)) {
    return false;
  }
  const HirPublishedBindingType *entry = findHirPublishedBindingType(expr);
  const HirIndex &index = *currentHirIndex();
  if (entry->bindingNameId != InvalidSymbolId) {
    nameOut = std::string(index.module().resolveSymbol(entry->bindingNameId));
  }
  if (entry->bindingSiteKindId != InvalidSymbolId) {
    siteKindOut = std::string(index.module().resolveSymbol(entry->bindingSiteKindId));
  }
  return true;
}

// The resolved path the product recorded on the binding fact of the node, empty when it has none.
inline bool findHirBindingFactResolvedPath(const HirExprView &expr, std::string &pathOut) {
  pathOut.clear();
  const HirPublishedBindingType *entry = findHirPublishedBindingType(expr);
  if (entry == nullptr || !entry->hasBindingFact) {
    return false;
  }
  if (entry->bindingResolvedPathId != InvalidSymbolId) {
    pathOut = std::string(currentHirIndex()->module().resolveSymbol(entry->bindingResolvedPathId));
  }
  return true;
}

// A local-auto fact of the node (a declaration without a spelled type).
inline bool findHirLocalAutoTypeText(const HirExprView &expr, std::string &textOut) {
  textOut.clear();
  const HirPublishedBindingType *entry = findHirPublishedBindingType(expr);
  if (entry == nullptr || !entry->hasLocalAutoFact) {
    return false;
  }
  textOut = hirBindingTypeText(*currentHirIndex(), entry->localAutoTypeTextId);
  return true;
}

// A binding fact of the node, else the first binding fact with the node's name, line and column (for a node the product
// keyed by position because it has no id).
inline bool findHirBindingFactTypeTextOrAtPosition(const HirExprView &expr, std::string &textOut) {
  if (expr.semanticNodeId != 0 && findHirBindingFactTypeText(expr, textOut)) {
    return true;
  }
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || expr.sourceLine <= 0 || expr.sourceColumn <= 0) {
    return false;
  }
  const auto &byPosition = index->module().publishedBindingTypesByPosition;
  const auto it =
      byPosition.find(bindingTypePositionKey(expr.name(), expr.sourceLine, expr.sourceColumn));
  if (it == byPosition.end()) {
    return false;
  }
  textOut = hirBindingTypeText(*index, it->second);
  return true;
}

} // namespace primec::ir_lowerer
