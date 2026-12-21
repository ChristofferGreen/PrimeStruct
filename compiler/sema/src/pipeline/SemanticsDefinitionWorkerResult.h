#pragma once

#include "primec/semantics/EffectInference.h"
#include "product/SemanticPublicationSurface.h"
#include "ownership/SemanticsVectorElementPlaces.h"
#include "rewrites/SemanticsProofSites.h"
#include "primec/semantics/Semantics.h"
#include "primec/frontend/SymbolInterner.h"

#include <cstdint>
#include <set>
#include <string>

namespace primec::semantics {

struct SemanticDefinitionWorkerCounters {
  uint64_t callsVisited = 0;
  uint64_t peakLocalMapSize = 0;
};

struct SemanticDefinitionWorkerResultBundle {
  uint32_t partitionKey = 0;
  bool ok = false;
  std::string error;
  SemanticDiagnosticInfo diagnostics;
  SemanticDefinitionWorkerCounters counters;
  SemanticPublicationSurface publicationFacts;
  WorkerSymbolInternerSnapshot publicationStringSnapshot;
  VectorElementPlaceSites vectorElementPlaceSites;
  ProofSites proofSites;
  std::set<std::string> operatorRewriteDemand;
  EffectDemandGraph effectDemands;
};

} // namespace primec::semantics
