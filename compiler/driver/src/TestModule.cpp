#include "TestModule.h"

#include "primec/ir/IrPreparation.h"
#include "primec/pipeline/CliDriver.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/LibraryLink.h"

#include <variant>

namespace primec {

bool compileTestModule(const Options &options,
                       const IrBackend &vmBackend,
                       const std::string &entryPath,
                       bool unoptimized,
                       const std::optional<std::string> &source,
                       IrModule &ir,
                       std::string &error) {
  Options testOptions = options;
  testOptions.runTests = false;
  testOptions.emitKind = "vm";
  testOptions.entryPath = entryPath;
  testOptions.dumpStage.clear();
  testOptions.dumpDefinition.clear();
  testOptions.skipSemanticProductForNonConsumingPath = false;
  if (source.has_value()) {
    testOptions.inMemorySource = source;
  }
  if (unoptimized) {
    // Optimization folds and inlines definitions away, and what is gone cannot be counted.
    testOptions.optimization.level = 0;
    testOptions.optimization.levelSpecified = true;
  }
  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  std::string pipelineError;
  CompilePipelineResult compiled = runCompilePipelineResult(testOptions, stage, pipelineError);
  if (const auto *failure = std::get_if<CompilePipelineFailureResult>(&compiled)) {
    error = describeCompilePipelineFailure(*failure).message;
    return false;
  }
  CompilePipelineOutput &output = std::get<CompilePipelineSuccessResult>(compiled).output;
  IrPreparationFailure preparationFailure;
  if (!prepareIrModule(output.program,
                       output.hasSemanticProgram ? &output.semanticProgram : nullptr,
                       testOptions,
                       vmBackend.validationTarget(testOptions),
                       ir,
                       preparationFailure,
                       &output.expandedSource,
                       nullptr,
                       &linkProgramLibraries,
                       output.hasHirModule ? &output.hirModule : nullptr)) {
    error = describeIrPreparationFailure(preparationFailure, vmBackend).message;
    return false;
  }
  return true;
}

} // namespace primec
