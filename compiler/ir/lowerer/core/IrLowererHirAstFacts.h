#pragma once

#include "primec/hir/Hir.h"
#include "primec/hir/HirIndex.h"
#include "core/IrLowererHirScope.h"

#include <cstdint>
#include <string_view>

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

} // namespace primec::ir_lowerer
