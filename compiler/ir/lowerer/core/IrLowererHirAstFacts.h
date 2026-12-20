#pragma once

#include "core/IrLowererHirExprView.h"
#include "primec/hir/Hir.h"
#include "primec/hir/HirIndex.h"
#include "core/IrLowererHirScope.h"


#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace primec::ir_lowerer {

// What the AST says about a node that the typed HIR nodes do not keep (`HirAstNode`, `HirAstCallable`): read from the
// HIR in scope, by the `semanticNodeId` of the node. Null when no HIR is in scope or the node has no id. Unlike the
// published product facts these never stop answering inside a `withoutHirProduct` region: they are the AST.
inline const HirAstNode *hirAstNode(uint64_t semanticNodeId) {
  const HirIndex *index = currentHirIndex();
  return index == nullptr || semanticNodeId == 0 ? nullptr
                                                 : index->module().astNode(semanticNodeId);
}

inline const HirAstCallable *hirAstCallable(uint64_t semanticNodeId) {
  const HirIndex *index = currentHirIndex();
  return index == nullptr || semanticNodeId == 0 ? nullptr
                                                 : index->module().astCallable(semanticNodeId);
}

// The text a symbol id of those facts names (empty for `InvalidSymbolId` and with no HIR in scope).
inline std::string_view hirAstText(SymbolId id) {
  const HirIndex *index = currentHirIndex();
  return index == nullptr ? std::string_view{} : index->module().resolveSymbol(id);
}

// The transform of `transforms` named `name`, null when none is.
inline const HirAstTransform *hirAstFindTransform(const std::vector<HirAstTransform> &transforms,
                                                  std::string_view name) {
  for (const HirAstTransform &transform : transforms) {
    if (hirAstText(transform.nameId) == name) {
      return &transform;
    }
  }
  return nullptr;
}

// Every definition and then every execution of the program in program order (`HirModule::astCallables`); null when no
// HIR is in scope.
inline const std::vector<HirAstCallable> *hirAstCallables() {
  const HirIndex *index = currentHirIndex();
  return index == nullptr ? nullptr : &index->module().astCallables;
}

// The stored text of a symbol id, by reference (the empty string with no HIR in scope).
inline const std::string &hirAstTextRef(SymbolId id) {
  static const std::string Empty;
  const HirIndex *index = currentHirIndex();
  return index == nullptr ? Empty : index->module().symbolText(id);
}

inline std::string hirAstString(SymbolId id) {
  return std::string(hirAstText(id));
}

inline bool hirAstHasTransform(const HirAstCallable &callable, std::string_view name) {
  return hirAstFindTransform(callable.transforms, name) != nullptr;
}

// The definition carries the `imported` marker of a declaration in a library interface (`isImportedDefinition`).
inline bool hirAstIsImported(const HirAstCallable &callable) {
  return hirAstHasTransform(callable, "imported");
}

// The transforms as `Transform`s, for the helpers that read them in that form.
inline std::vector<HirBuiltTransform>
hirAstTransforms(const std::vector<HirAstTransform> &transforms) {
  std::vector<HirBuiltTransform> out;
  out.reserve(transforms.size());
  for (const HirAstTransform &fact : transforms) {
    HirBuiltTransform transform;
    transform.name = hirAstString(fact.nameId);
    for (const SymbolId id : fact.templateArgIds) {
      transform.templateArgs.push_back(hirAstString(id));
    }
    for (const SymbolId id : fact.argumentIds) {
      transform.arguments.push_back(hirAstString(id));
    }
    out.push_back(std::move(transform));
  }
  return out;
}

} // namespace primec::ir_lowerer
