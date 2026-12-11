#pragma once

#include "primec/semantics/Semantics.h"

#include "product/SemanticPublicationSurface.h"
#include "pipeline/SemanticsValidationBenchmarkOrchestration.h"

#include <string>

namespace primec::semantics {

void publishSemanticProgramAfterValidation(
    const Program &program,
    const std::string &entryPath,
    SemanticPublicationSurface publicationSurface,
    const SemanticProductBuildConfig *buildConfig,
    const SemanticValidationBenchmarkRuntime &benchmarkRuntime,
    SemanticProgram &semanticProgramOut);

} // namespace primec::semantics
