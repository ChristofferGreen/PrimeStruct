#pragma once

#include "product/SemanticPublicationSurface.h"
#include "primec/semantics/SemanticsDefinitionPrepass.h"

namespace primec::semantics {

void appendSemanticPublicationStringOrigins(
    SymbolInterner &interner,
    const Program &program,
    const DefinitionPrepassSnapshot &definitionPrepassSnapshot,
    const std::vector<CollectedCallableSummaryEntry> &callableSummaries,
    const std::vector<OnErrorSnapshotEntry> &onErrorFacts);

} // namespace primec::semantics
