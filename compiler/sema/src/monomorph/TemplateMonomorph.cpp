#include <cstdio>
#include "helpers/SemanticsHelpers.h"
#include "monomorph/TemplateMonomorphContext.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorPaths.h"
#include "monomorph/TemplateMonomorphCoreUtilities.h"
#include "monomorph/TemplateMonomorphSetupUtilities.h"
#include "monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTypeHelpers.h"
#include "monomorph/TemplateMonomorphSourceDefinitionSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnRewrites.h"
#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphMethodTargets.h"
#include "monomorph/TemplateMonomorphBindingCallInference.h"
#include "monomorph/TemplateMonomorphBindingBlockInference.h"
#include "monomorph/TemplateMonomorphTypeResolution.h"
#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionArgumentRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTargetValueRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionValueRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReceiverResolution.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnSetup.h"
#include "monomorph/TemplateMonomorphDefinitionBindingSetup.h"
#include "monomorph/TemplateMonomorphDefinitionReturnOrchestration.h"
#include "monomorph/collections/TemplateMonomorphDefinitionExperimentalCollectionRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExecutionRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphDefinitionRewrites.h"
#include "monomorph/TemplateMonomorphTemplateSpecialization.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"
#include "monomorph/rewrites/TemplateMonomorphExpressionRewrite.h"
#include "monomorph/TemplateMonomorphFinalOrchestration.h"
#include "primec/support/CollectionSpellingClassifier.h"
#include "product/RequirementPredicateFacts.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/ast/Ast.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "graph/SemanticsGraphHelpers.h"
#include "helpers/SemanticsValidationHelpers.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdint>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace primec::semantics {

bool monomorphizeTemplates(Program &program,
                           const std::string &entryPath,
                           std::string &error,
                           uint64_t *explicitTemplateArgFactHitCountOut,
                           uint64_t *implicitTemplateArgFactHitCountOut,
                           int *errorLineOut,
                           int *errorColumnOut) {
  Context ctx = makeTemplateMonomorphContext(program);
  const auto fail = [&]() {
    if (errorLineOut != nullptr && errorColumnOut != nullptr) {
      *errorLineOut = ctx.errorSourceLine;
      *errorColumnOut = ctx.errorSourceColumn;
    }
    return false;
  };

  if (!applyImplicitAutoTemplates(program, ctx, error)) {
    return fail();
  }

  std::unordered_set<std::string> templateRoots;
  if (!initializeTemplateMonomorphSourceDefinitions(ctx, entryPath, templateRoots, error)) {
    return fail();
  }

  buildImportAliases(ctx);

  if (!rewriteMonomorphizedDefinitions(ctx, templateRoots, error)) {
    return fail();
  }
  if (!rewriteMonomorphizedExecutions(ctx, error)) {
    return fail();
  }

  program.definitions = std::move(ctx.outputDefs);
  program.executions = std::move(ctx.outputExecs);
  program.templateDefinitionPaths = std::move(ctx.droppedTemplatePaths);
  std::sort(program.templateDefinitionPaths.begin(), program.templateDefinitionPaths.end());
  if (explicitTemplateArgFactHitCountOut != nullptr) {
    *explicitTemplateArgFactHitCountOut = ctx.explicitTemplateArgInferenceFactHitsForTesting;
  }
  if (implicitTemplateArgFactHitCountOut != nullptr) {
    *implicitTemplateArgFactHitCountOut = ctx.implicitTemplateArgInferenceFactHitsForTesting;
  }
  return true;
}

bool monomorphizeTemplates(Program &program,
                           const std::string &entryPath,
                           std::string &error,
                           uint64_t *explicitTemplateArgFactHitCountOut,
                           uint64_t *implicitTemplateArgFactHitCountOut) {
  return monomorphizeTemplates(program,
                               entryPath,
                               error,
                               explicitTemplateArgFactHitCountOut,
                               implicitTemplateArgFactHitCountOut,
                               nullptr,
                               nullptr);
}

// The line and column of the error, when the failed rewrite knows them (0 otherwise).
bool monomorphizeTemplates(Program &program,
                           const std::string &entryPath,
                           std::string &error,
                           int &errorLineOut,
                           int &errorColumnOut) {
  errorLineOut = 0;
  errorColumnOut = 0;
  return monomorphizeTemplates(
      program, entryPath, error, nullptr, nullptr, &errorLineOut, &errorColumnOut);
}

bool monomorphizeTemplates(Program &program, const std::string &entryPath, std::string &error) {
  return monomorphizeTemplates(program, entryPath, error, nullptr, nullptr, nullptr, nullptr);
}

bool collectExplicitTemplateArgResolutionFactsForTesting(
    Program program,
    const std::string &entryPath,
    std::string &error,
    std::vector<ExplicitTemplateArgResolutionFactForTesting> &out) {
  out.clear();
  Context ctx = makeTemplateMonomorphContext(program);
  ctx.collectExplicitTemplateArgFactsForTesting = true;

  if (!applyImplicitAutoTemplates(program, ctx, error)) {
    return false;
  }

  std::unordered_set<std::string> templateRoots;
  if (!initializeTemplateMonomorphSourceDefinitions(ctx, entryPath, templateRoots, error)) {
    return false;
  }

  buildImportAliases(ctx);

  if (!rewriteMonomorphizedDefinitions(ctx, templateRoots, error)) {
    return false;
  }
  if (!rewriteMonomorphizedExecutions(ctx, error)) {
    return false;
  }

  out = std::move(ctx.explicitTemplateArgFactsForTesting);
  return true;
}

bool collectImplicitTemplateArgResolutionFactsForTesting(
    Program program,
    const std::string &entryPath,
    std::string &error,
    std::vector<ImplicitTemplateArgResolutionFactForTesting> &out) {
  out.clear();
  Context ctx = makeTemplateMonomorphContext(program);
  ctx.collectImplicitTemplateArgFactsForTesting = true;

  if (!applyImplicitAutoTemplates(program, ctx, error)) {
    return false;
  }

  std::unordered_set<std::string> templateRoots;
  if (!initializeTemplateMonomorphSourceDefinitions(ctx, entryPath, templateRoots, error)) {
    return false;
  }

  buildImportAliases(ctx);

  if (!rewriteMonomorphizedDefinitions(ctx, templateRoots, error)) {
    return false;
  }
  if (!rewriteMonomorphizedExecutions(ctx, error)) {
    return false;
  }

  out = std::move(ctx.implicitTemplateArgFactsForTesting);
  return true;
}

bool collectExplicitTemplateArgFactConsumptionMetricsForTesting(
    Program program,
    const std::string &entryPath,
    std::string &error,
    ExplicitTemplateArgFactConsumptionMetricsForTesting &out) {
  out = {};
  Context ctx = makeTemplateMonomorphContext(program);

  if (!applyImplicitAutoTemplates(program, ctx, error)) {
    return false;
  }

  std::unordered_set<std::string> templateRoots;
  if (!initializeTemplateMonomorphSourceDefinitions(ctx, entryPath, templateRoots, error)) {
    return false;
  }

  buildImportAliases(ctx);

  if (!rewriteMonomorphizedDefinitions(ctx, templateRoots, error)) {
    return false;
  }
  if (!rewriteMonomorphizedExecutions(ctx, error)) {
    return false;
  }

  out.hitCount = ctx.explicitTemplateArgInferenceFactHitsForTesting;
  return true;
}

bool collectImplicitTemplateArgFactConsumptionMetricsForTesting(
    Program program,
    const std::string &entryPath,
    std::string &error,
    ImplicitTemplateArgFactConsumptionMetricsForTesting &out) {
  out = {};
  Context ctx = makeTemplateMonomorphContext(program);

  if (!applyImplicitAutoTemplates(program, ctx, error)) {
    return false;
  }

  std::unordered_set<std::string> templateRoots;
  if (!initializeTemplateMonomorphSourceDefinitions(ctx, entryPath, templateRoots, error)) {
    return false;
  }

  buildImportAliases(ctx);

  if (!rewriteMonomorphizedDefinitions(ctx, templateRoots, error)) {
    return false;
  }
  if (!rewriteMonomorphizedExecutions(ctx, error)) {
    return false;
  }

  out.hitCount = ctx.implicitTemplateArgInferenceFactHitsForTesting;
  return true;
}

void classifyTemplatedFallbackQueryTypeTextForTesting(
    const std::string &queryTypeText,
    TemplatedFallbackQueryStateEnvelopeSnapshotForTesting &out) {
  TemplatedFallbackQueryStateAdapterData adapter;
  adapter.queryTypeText = queryTypeText;
  populateTemplatedFallbackQueryStateAdapterFromQueryTypeText(queryTypeText, adapter);
  out.hasResultType = adapter.hasResultType;
  out.resultTypeHasValue = adapter.resultTypeHasValue;
  out.resultValueType = std::move(adapter.resultValueType);
  out.resultErrorType = std::move(adapter.resultErrorType);
  out.mismatchDiagnostic = std::move(adapter.mismatchDiagnostic);
}

} // namespace primec::semantics
