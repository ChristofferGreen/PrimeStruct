#include "product/SemanticPublicationBuilders.h"

#include "product/RequirementPredicateFacts.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <utility>
#include "product/SemanticPublicationBuildersInternal.h"

namespace primec {
namespace semantics {
using namespace publicationBuilders;


SemanticProgram buildSemanticProgramFromPublicationSurface(
    const Program &program,
    const std::string &entryPath,
    SemanticPublicationSurface publicationSurface,
    const SemanticProductBuildConfig *buildConfig) {
  SemanticPublicationBuilderState state(program, entryPath, buildConfig);
  initializeSemanticProgramPublicationShell(state);
  preseedSemanticProgramCallTargetStrings(state, publicationSurface);
  publishRoutingLookupIndexes(state);
  publishLowererPreflightFacts(state);
  publishRequirementPredicateFacts(state, publicationSurface);
  publishSemanticRoutingFamilies(state, publicationSurface);
  publishSemanticMetadataFamilies(state, publicationSurface);
  publishSemanticScopedFactFamilies(state, publicationSurface);
  for (const ProofAnnotation &annotation : program.proofAnnotations) {
    SemanticProgramProofAnnotation fact;
    fact.kind = annotation.kind;
    fact.definitionPath = annotation.definitionPath;
    fact.text = annotation.text;
    fact.reason = annotation.reason;
    fact.sourceLine = annotation.sourceLine;
    fact.sourceColumn = annotation.sourceColumn;
    state.semanticProgram.proofAnnotations.push_back(std::move(fact));
  }
  finalizeSemanticModuleArtifacts(state);
  freezeSemanticProgramPublishedStorage(state.semanticProgram);
  return std::move(state.semanticProgram);
}

} // namespace semantics
} // namespace primec
