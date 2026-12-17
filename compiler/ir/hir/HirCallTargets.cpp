#include "primec/hir/HirCallTargets.h"

#include <optional>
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

HirModule makeCallTargetsOnlyHirModule(const SemanticProgram &semanticProgram) {
  HirModule module;
  publishBindingTypes(module, semanticProgram);
  keepUnplacedCallTargets(module, semanticProgram, indexMethodCallTargets(semanticProgram), {});
  return module;
}

} // namespace primec
