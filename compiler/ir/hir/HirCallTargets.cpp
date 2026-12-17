#include "primec/hir/HirCallTargets.h"

#include <optional>
#include <string_view>

namespace primec {

HirResolvedCallTargets resolvePublishedCallTargets(const SemanticProgram &semanticProgram,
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
  return out;
}

void keepUnplacedCallTargets(HirModule &module,
                             const SemanticProgram &semanticProgram,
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
          resolvePublishedCallTargets(semanticProgram, module.symbols, nodeId);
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

HirModule makeCallTargetsOnlyHirModule(const SemanticProgram &semanticProgram) {
  HirModule module;
  keepUnplacedCallTargets(module, semanticProgram, {});
  return module;
}

} // namespace primec
