#include "primec/hir/HirCallTargets.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <string_view>

namespace primec {

MethodCallTargetsByNode indexMethodCallTargets(const SemanticProgram &semanticProgram) {
  MethodCallTargetsByNode out;
  for (const SemanticProgramMethodCallTarget *entry :
       semanticProgramMethodCallTargetView(semanticProgram)) {
    if (entry != nullptr && entry->semanticNodeId != 0) {
      out.emplace(entry->semanticNodeId, entry);
    }
  }
  return out;
}

HirResolvedCallTargets resolvePublishedCallTargets(const SemanticProgram &semanticProgram,
                                                   const MethodCallTargetsByNode &methodTargets,
                                                   SymbolInterner &symbols,
                                                   uint64_t semanticNodeId) {
  HirResolvedCallTargets out;
  if (semanticNodeId == 0) {
    return out;
  }
  const auto internPath = [&](std::optional<SymbolId> pathId) -> SymbolId {
    if (!pathId.has_value() || *pathId == InvalidSymbolId) {
      return InvalidSymbolId;
    }
    const std::string_view path = semanticProgramResolveCallTargetString(semanticProgram, *pathId);
    return path.empty() ? InvalidSymbolId : symbols.intern(path);
  };
  out.directPathId =
      internPath(semanticProgramLookupPublishedDirectCallTargetId(semanticProgram, semanticNodeId));
  out.directSurfaceId = semanticProgramLookupPublishedDirectCallTargetStdlibSurfaceId(
      semanticProgram, semanticNodeId);
  out.methodPathId =
      internPath(semanticProgramLookupPublishedMethodCallTargetId(semanticProgram, semanticNodeId));
  out.methodSurfaceId = semanticProgramLookupPublishedMethodCallTargetStdlibSurfaceId(
      semanticProgram, semanticNodeId);
  out.bridgeChoicePathId =
      internPath(semanticProgramLookupPublishedBridgePathChoiceId(semanticProgram, semanticNodeId));
  out.bridgeChoiceSurfaceId = semanticProgramLookupPublishedBridgePathChoiceStdlibSurfaceId(
      semanticProgram, semanticNodeId);
  if (const auto it = methodTargets.find(semanticNodeId);
      it != methodTargets.end() && it->second != nullptr) {
    const SemanticProgramMethodCallTarget &entry = *it->second;
    std::string_view receiverText;
    if (entry.receiverTypeTextId != InvalidSymbolId) {
      receiverText =
          semanticProgramResolveCallTargetString(semanticProgram, entry.receiverTypeTextId);
    }
    if (receiverText.empty()) {
      receiverText = entry.receiverTypeText;
    }
    if (!receiverText.empty()) {
      out.methodReceiverTypeTextId = symbols.intern(receiverText);
    }
  }
  return out;
}

void keepUnplacedCallTargets(HirModule &module,
                             const SemanticProgram &semanticProgram,
                             const MethodCallTargetsByNode &methodTargets,
                             const std::unordered_set<uint64_t> &placedNodeIds) {
  const auto &lookups = semanticProgram.publishedRoutingLookups;
  const auto keepUnplaced = [&](const auto &byExpr) {
    for (const auto &entry : byExpr) {
      const uint64_t nodeId = entry.first;
      if (nodeId == 0 || placedNodeIds.count(nodeId) > 0 ||
          module.unplacedCallTargets.count(nodeId) > 0) {
        continue;
      }
      HirResolvedCallTargets targets =
          resolvePublishedCallTargets(semanticProgram, methodTargets, module.symbols, nodeId);
      if (!targets.empty()) {
        module.unplacedCallTargets.emplace(nodeId, targets);
      }
    }
  };
  keepUnplaced(lookups.directCallTargetIdsByExpr);
  keepUnplaced(lookups.methodCallTargetIdsByExpr);
  keepUnplaced(lookups.bridgePathChoiceIdsByExpr);
  keepUnplaced(lookups.directCallStdlibSurfaceIdsByExpr);
  keepUnplaced(lookups.methodCallStdlibSurfaceIdsByExpr);
  keepUnplaced(lookups.bridgePathChoiceStdlibSurfaceIdsByExpr);
}

std::string bindingTypePositionKey(std::string_view name, int sourceLine, int sourceColumn) {
  std::string key(name);
  key += ':';
  key += std::to_string(sourceLine);
  key += ':';
  key += std::to_string(sourceColumn);
  return key;
}

void publishBindingTypes(HirModule &module, const SemanticProgram &semanticProgram) {
  const auto internText = [&](std::string_view text, SymbolId id) -> SymbolId {
    std::string_view resolved;
    if (id != InvalidSymbolId) {
      resolved = semanticProgramResolveCallTargetString(semanticProgram, id);
    }
    if (resolved.empty()) {
      resolved = text;
    }
    return resolved.empty() ? InvalidSymbolId : module.symbols.intern(resolved);
  };
  for (const SemanticProgramBindingFact &fact : semanticProgram.bindingFacts) {
    const SymbolId textId = internText(fact.bindingTypeText, fact.bindingTypeTextId);
    if (fact.semanticNodeId != 0) {
      HirPublishedBindingType &entry = module.publishedBindingTypes[fact.semanticNodeId];
      entry.hasBindingFact = true;
      entry.bindingTypeTextId = textId;
      entry.bindingNameId = fact.name.empty() ? InvalidSymbolId : module.symbols.intern(fact.name);
      entry.bindingSiteKindId =
          fact.siteKind.empty() ? InvalidSymbolId : module.symbols.intern(fact.siteKind);
      if (fact.resolvedPathId != InvalidSymbolId) {
        const std::string_view resolvedPath =
            semanticProgramResolveCallTargetString(semanticProgram, fact.resolvedPathId);
        entry.bindingResolvedPathId =
            resolvedPath.empty() ? InvalidSymbolId : module.symbols.intern(resolvedPath);
      }
    }
    if (fact.sourceLine > 0 && fact.sourceColumn > 0) {
      module.publishedBindingTypesByPosition.emplace(
          bindingTypePositionKey(fact.name, fact.sourceLine, fact.sourceColumn), textId);
    }
  }
  for (const SemanticProgramLocalAutoFact &fact : semanticProgram.localAutoFacts) {
    if (fact.semanticNodeId == 0) {
      continue;
    }
    HirPublishedBindingType &entry = module.publishedBindingTypes[fact.semanticNodeId];
    entry.hasLocalAutoFact = true;
    entry.localAutoTypeTextId = internText(fact.bindingTypeText, fact.bindingTypeTextId);
  }
}

namespace {

template <typename Key, typename Fact, typename Out>
void copyFactsByKey(const std::unordered_map<Key, std::size_t> &indices,
                    const std::vector<Fact> &facts,
                    Out &out) {
  out.reserve(indices.size());
  for (const auto &[key, index] : indices) {
    if (index < facts.size()) {
      out.insert_or_assign(key, facts[index]);
    }
  }
}

} // namespace

void publishProductTables(HirModule &module, const SemanticProgram &semanticProgram);

void publishFactCopies(HirModule &module, const SemanticProgram &semanticProgram) {
  const auto &lookups = semanticProgram.publishedRoutingLookups;
  HirPublishedFacts &out = module.publishedFacts;
  copyFactsByKey(lookups.queryFactIndicesByExpr, semanticProgram.queryFacts, out.queryFactsByExpr);
  out.queryFactList = semanticProgram.queryFacts;
  copyFactsByKey(lookups.tryFactIndicesByExpr, semanticProgram.tryFacts, out.tryFactsByExpr);
  copyFactsByKey(lookups.collectionSpecializationIndicesByExpr,
                 semanticProgram.collectionSpecializations,
                 out.collectionSpecializationsByExpr);
  copyFactsByKey(lookups.arrayExtentFactIndicesByExpr,
                 semanticProgram.arrayExtentFacts,
                 out.arrayExtentFactsByExpr);
  copyFactsByKey(lookups.onErrorFactIndicesByDefinitionId,
                 semanticProgram.onErrorFacts,
                 out.onErrorFactsByDefinitionId);
  copyFactsByKey(lookups.returnFactIndicesByDefinitionId,
                 semanticProgram.returnFacts,
                 out.returnFactsByDefinitionId);
  for (const auto &[pathId, index] : lookups.returnFactIndicesByDefinitionPathId) {
    if (index >= semanticProgram.returnFacts.size()) {
      continue;
    }
    const std::string_view path = semanticProgramResolveCallTargetString(semanticProgram, pathId);
    if (!path.empty()) {
      out.returnFactsByPath.insert_or_assign(std::string(path), semanticProgram.returnFacts[index]);
    }
  }
  for (const SemanticProgramCallableSummary *summary :
       semanticProgramCallableSummaryView(semanticProgram)) {
    if (summary != nullptr) {
      out.callableSummaryView.push_back(*summary);
    }
  }
  for (const auto &[pathId, index] : lookups.callableSummaryIndicesByPathId) {
    if (index >= semanticProgram.callableSummaries.size()) {
      continue;
    }
    const std::string_view path = semanticProgramResolveCallTargetString(semanticProgram, pathId);
    if (!path.empty()) {
      out.callableSummariesByPath.insert_or_assign(std::string(path),
                                                   semanticProgram.callableSummaries[index]);
    }
  }
  out.typeMetadata = semanticProgram.typeMetadata;
  for (std::size_t index = 0; index < out.typeMetadata.size(); ++index) {
    const SemanticProgramTypeMetadata &entry = out.typeMetadata[index];
    if (!entry.fullPath.empty()) {
      out.typeMetadataIndexByPath.emplace(entry.fullPath, index);
    }
    if (entry.category == "struct" || entry.category == "pod" || entry.category == "handle" ||
        entry.category == "gpu_lane") {
      out.structTypeMetadataIndices.push_back(index);
    }
  }
  publishProductTables(module, semanticProgram);
}

void publishProductTables(HirModule &module, const SemanticProgram &semanticProgram) {
  const auto &lookups = semanticProgram.publishedRoutingLookups;
  HirPublishedFacts &out = module.publishedFacts;
  out.strings = semanticProgram.callTargetStringTable;
  out.typeTable = semanticProgram.typeTable;
  out.definitions = semanticProgram.definitions;
  for (std::size_t index = 0; index < out.definitions.size(); ++index) {
    out.definitionIndexByPath.emplace(out.definitions[index].fullPath, index);
  }
  out.sumTypeMetadata = semanticProgram.sumTypeMetadata;
  for (std::size_t index = 0; index < out.sumTypeMetadata.size(); ++index) {
    out.sumTypeMetadataIndexByPath.emplace(out.sumTypeMetadata[index].fullPath, index);
  }
  out.sumVariantMetadata = semanticProgram.sumVariantMetadata;
  for (std::size_t index = 0; index < out.sumVariantMetadata.size(); ++index) {
    const SemanticProgramSumVariantMetadata &entry = out.sumVariantMetadata[index];
    out.sumVariantMetadataIndexByKey.emplace(entry.sumPath + "\n" + entry.variantName, index);
  }
  out.collectionSpecializationList = semanticProgram.collectionSpecializations;
  out.tryFactList = semanticProgram.tryFacts;
  out.bindingFactList = semanticProgram.bindingFacts;
  out.bindingFactIndexByExpr = lookups.bindingFactIndicesByExpr;
  copyFactsByKey(
      lookups.localAutoFactIndicesByExpr, semanticProgram.localAutoFacts, out.localAutoFactsByExpr);
  out.structFieldMetadata = semanticProgram.structFieldMetadata;
  out.queryFactIndicesBySourcePosition = lookups.queryFactIndicesBySourcePosition;
}

HirModule makeCallTargetsOnlyHirModule(const SemanticProgram &semanticProgram) {
  HirModule module;
  publishBindingTypes(module, semanticProgram);
  publishFactCopies(module, semanticProgram);
  keepUnplacedCallTargets(module, semanticProgram, indexMethodCallTargets(semanticProgram), {});
  if (!semanticProgram.entryPath.empty()) {
    module.entryPathId = module.symbols.intern(semanticProgram.entryPath);
  }
  std::unordered_map<std::string, std::string> importAliases;
  for (const auto &[nameId, targetId] :
       semanticProgram.publishedRoutingLookups.importAliasTargetPathIdsByNameId) {
    const std::string_view name = semanticProgramResolveCallTargetString(semanticProgram, nameId);
    const std::string_view target =
        semanticProgramResolveCallTargetString(semanticProgram, targetId);
    if (!name.empty() && !target.empty()) {
      importAliases.insert_or_assign(std::string(name), std::string(target));
    }
  }
  for (const std::string &importPath : semanticProgram.imports) {
    if (importPath.size() >= 2 && importPath.compare(importPath.size() - 2, 2, "/*") == 0) {
      continue;
    }
    const size_t slash = importPath.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= importPath.size()) {
      continue;
    }
    importAliases.try_emplace(importPath.substr(slash + 1), importPath);
  }
  for (const auto &[aliasName, targetPath] : importAliases) {
    module.importAliasTargets.insert_or_assign(module.symbols.intern(aliasName),
                                               module.symbols.intern(targetPath));
  }
  const auto &preflight = semanticProgram.publishedLowererPreflightFacts;
  module.hasSoftwareNumericType =
      preflight.hasSoftwareNumericType || preflight.firstSoftwareNumericTypeId != InvalidSymbolId;
  if (preflight.firstSoftwareNumericTypeId != InvalidSymbolId) {
    const std::string_view text = semanticProgramResolveCallTargetString(
        semanticProgram, preflight.firstSoftwareNumericTypeId);
    if (!text.empty()) {
      module.firstSoftwareNumericTypeId = module.symbols.intern(text);
    }
  }
  module.hasRuntimeReflectionPath = preflight.hasRuntimeReflectionPath ||
                                    preflight.firstRuntimeReflectionPathId != InvalidSymbolId ||
                                    preflight.firstRuntimeReflectionPathIsObjectTable;
  module.runtimeReflectionUsesObjectTable = preflight.firstRuntimeReflectionPathIsObjectTable;
  if (preflight.firstRuntimeReflectionPathId != InvalidSymbolId) {
    const std::string_view text = semanticProgramResolveCallTargetString(
        semanticProgram, preflight.firstRuntimeReflectionPathId);
    if (!text.empty()) {
      module.firstRuntimeReflectionPathId = module.symbols.intern(text);
    }
  }
  return module;
}

} // namespace primec
