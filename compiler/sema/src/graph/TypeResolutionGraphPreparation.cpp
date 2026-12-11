#include "graph/TypeResolutionGraphPreparation.h"

#include "rewrites/SemanticsValidateConvertConstructors.h"
#include "rewrites/SemanticsValidateExperimentalGfxConstructors.h"
#include "rewrites/SemanticsValidateLambdaClosures.h"
#include "rewrites/SemanticsValidateFunctionValues.h"
#include "reflection/SemanticsValidateReflectionGeneratedHelpers.h"
#include "reflection/SemanticsValidateReflectionMetadata.h"
#include "rewrites/SemanticsValidateTypeAliases.h"
#include "primec/semantics/SemanticsValidateTransforms.h"

namespace primec::semantics {

bool monomorphizeTemplates(Program &program,
                           const std::string &entryPath,
                           std::string &error,
                           uint64_t *explicitTemplateArgFactHitCountOut,
                           uint64_t *implicitTemplateArgFactHitCountOut);

bool prepareProgramForTypeResolutionAnalysis(Program &program,
                                             const std::string &entryPath,
                                             const std::vector<std::string> &semanticTransforms,
                                             std::string &error,
                                             uint64_t *explicitTemplateArgFactHitCountOut,
                                             uint64_t *implicitTemplateArgFactHitCountOut) {
  if (explicitTemplateArgFactHitCountOut != nullptr) {
    *explicitTemplateArgFactHitCountOut = 0;
  }
  if (implicitTemplateArgFactHitCountOut != nullptr) {
    *implicitTemplateArgFactHitCountOut = 0;
  }
  if (!rewriteTypeAliases(program, error)) {
    return false;
  }
  if (!applySemanticTransforms(program, semanticTransforms, error)) {
    return false;
  }
  if (!rewriteExperimentalGfxConstructors(program, error)) {
    return false;
  }
  if (!rewriteReflectionGeneratedHelpers(program, error)) {
    return false;
  }
  if (!rewriteLambdaClosures(program, error)) {
    return false;
  }
  if (!monomorphizeTemplates(program,
                             entryPath,
                             error,
                             explicitTemplateArgFactHitCountOut,
                             implicitTemplateArgFactHitCountOut)) {
    return false;
  }
  if (!rewriteFunctionValues(program, error)) {
    return false;
  }
  if (!rewriteReflectionGeneratedHelpersForPackSpecializations(program, error)) {
    return false;
  }
  if (!rewriteReflectionMetadataQueries(program, error)) {
    return false;
  }
  if (!rewriteConvertConstructors(program, error)) {
    return false;
  }
  return true;
}

} // namespace primec::semantics
