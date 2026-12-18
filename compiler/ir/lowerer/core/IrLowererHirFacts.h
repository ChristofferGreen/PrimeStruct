#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "core/IrLowererHirScope.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// Facts the semantic product published, read from the copies the HIR in scope holds (`HirModule::publishedFacts`). Every
// lookup answers null (or empty) when no HIR is in scope or the product published no such fact. The facts keep the
// product's spelling and string-table ids.
inline const HirPublishedFacts *currentHirPublishedFacts() {
  const HirIndex *index = currentHirIndex();
  return index == nullptr ? nullptr : &index->module().publishedFacts;
}

template <typename Fact>
const Fact *findHirFactByKey(const std::unordered_map<uint64_t, Fact> &facts, uint64_t key) {
  if (key == 0) {
    return nullptr;
  }
  const auto it = facts.find(key);
  return it == facts.end() ? nullptr : &it->second;
}

inline const SemanticProgramQueryFact *findHirQueryFact(const Expr &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? nullptr
                          : findHirFactByKey(facts->queryFactsByExpr, expr.semanticNodeId);
}

inline const SemanticProgramTryFact *findHirTryFact(const Expr &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? nullptr : findHirFactByKey(facts->tryFactsByExpr, expr.semanticNodeId);
}

inline const SemanticProgramCollectionSpecialization *
findHirCollectionSpecialization(const Expr &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr
             ? nullptr
             : findHirFactByKey(facts->collectionSpecializationsByExpr, expr.semanticNodeId);
}

inline const SemanticProgramArrayExtentFact *findHirArrayExtentFact(const Expr &expr) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr ? nullptr
                          : findHirFactByKey(facts->arrayExtentFactsByExpr, expr.semanticNodeId);
}

inline const SemanticProgramOnErrorFact *findHirOnErrorFact(const Definition &definition) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr
             ? nullptr
             : findHirFactByKey(facts->onErrorFactsByDefinitionId, definition.semanticNodeId);
}

inline const SemanticProgramOnErrorFact *findHirOnErrorFactById(uint64_t definitionSemanticNodeId) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr
             ? nullptr
             : findHirFactByKey(facts->onErrorFactsByDefinitionId, definitionSemanticNodeId);
}

inline const SemanticProgramReturnFact *findHirReturnFact(const Definition &definition) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts == nullptr
             ? nullptr
             : findHirFactByKey(facts->returnFactsByDefinitionId, definition.semanticNodeId);
}

inline const SemanticProgramReturnFact *findHirReturnFactByPath(std::string_view definitionPath) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || definitionPath.empty()) {
    return nullptr;
  }
  const auto it = facts->returnFactsByPath.find(std::string(definitionPath));
  return it == facts->returnFactsByPath.end() ? nullptr : &it->second;
}

inline const SemanticProgramCallableSummary *findHirCallableSummary(const std::string &fullPath) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || fullPath.empty()) {
    return nullptr;
  }
  const auto it = facts->callableSummariesByPath.find(fullPath);
  return it == facts->callableSummariesByPath.end() ? nullptr : &it->second;
}

// The callable summaries in the product's module order.
inline std::vector<const SemanticProgramCallableSummary *> hirCallableSummaryView() {
  std::vector<const SemanticProgramCallableSummary *> view;
  if (const HirPublishedFacts *facts = currentHirPublishedFacts(); facts != nullptr) {
    view.reserve(facts->callableSummaryView.size());
    for (const SemanticProgramCallableSummary &summary : facts->callableSummaryView) {
      view.push_back(&summary);
    }
  }
  return view;
}

inline const SemanticProgramTypeMetadata *findHirTypeMetadata(std::string_view fullPath) {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  if (facts == nullptr || fullPath.empty()) {
    return nullptr;
  }
  const auto it = facts->typeMetadataIndexByPath.find(std::string(fullPath));
  return it == facts->typeMetadataIndexByPath.end() ? nullptr : &facts->typeMetadata[it->second];
}

// The struct, pod, handle and gpu_lane type metadata in publication order.
inline std::vector<const SemanticProgramTypeMetadata *> hirStructTypeMetadataView() {
  std::vector<const SemanticProgramTypeMetadata *> view;
  if (const HirPublishedFacts *facts = currentHirPublishedFacts(); facts != nullptr) {
    view.reserve(facts->structTypeMetadataIndices.size());
    for (const std::size_t index : facts->structTypeMetadataIndices) {
      view.push_back(&facts->typeMetadata[index]);
    }
  }
  return view;
}

} // namespace primec::ir_lowerer
