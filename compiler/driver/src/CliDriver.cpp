#include "primec/pipeline/CliDriver.h"
#include "primec/ir/ssa/SsaToPsir.h"

#include "primec/ir/IrModulePrinter.h"
#include "primec/pipeline/DefinitionDump.h"
#include "primec/pipeline/DiagnosticSnippets.h"
#include "primec/pipeline/LibraryLink.h"
#include "primec/support/Diagnostics.h"

#include <algorithm>
#include <ostream>

namespace primec {
namespace {

DiagnosticSpan normalizeSpanFile(DiagnosticSpan span, const std::string &inputPath) {
  if (span.file.empty()) {
    span.file = inputPath;
  }
  return span;
}

std::vector<DiagnosticRelatedSpan> normalizeRelatedSpanFiles(std::vector<DiagnosticRelatedSpan> relatedSpans,
                                                             const std::string &inputPath) {
  for (auto &related : relatedSpans) {
    related.span = normalizeSpanFile(std::move(related.span), inputPath);
  }
  return relatedSpans;
}

} // namespace

std::string transformAvailability(const TransformInfo &info) {
  std::string availability;
  if (info.availableInPrimec) {
    availability = "primec";
  }
  if (info.availableInPrimevm) {
    if (!availability.empty()) {
      availability += ",";
    }
    availability += "primevm";
  }
  if (availability.empty()) {
    return "none";
  }
  return availability;
}

void printTransformList(std::ostream &out) {
  out << "name\tphase\taliases\tavailability\n";
  for (const auto &transform : listTransforms()) {
    out << transform.name << '\t' << transformPhaseName(transform.phase) << '\t' << transform.aliases << '\t'
        << transformAvailability(transform) << '\n';
  }
}

int emitCliFailure(std::ostream &err, const Options &options, const CliFailure &failure) {
  std::vector<DiagnosticRecord> diagnostics;
  if (failure.diagnosticInfo.has_value() && !failure.diagnosticInfo->records.empty()) {
    diagnostics.reserve(failure.diagnosticInfo->records.size());
    for (const auto &recordInfo : failure.diagnosticInfo->records) {
      std::string diagnosticMessage = recordInfo.message.empty() ? failure.message : recordInfo.message;
      const DiagnosticSpan *primarySpan = nullptr;
      DiagnosticSpan normalizedPrimarySpan;
      if (recordInfo.hasPrimarySpan) {
        normalizedPrimarySpan = normalizeSpanFile(recordInfo.primarySpan, options.inputPath);
        primarySpan = &normalizedPrimarySpan;
      }
      diagnostics.push_back(makeDiagnosticRecord(
          failure.code,
          diagnosticMessage,
          options.inputPath,
          failure.notes,
          primarySpan,
          normalizeRelatedSpanFiles(recordInfo.relatedSpans, options.inputPath)));
    }
  } else {
    std::string diagnosticMessage = failure.message;
    DiagnosticSpan primarySpanStorage;
    const DiagnosticSpan *primarySpan = nullptr;
    std::vector<DiagnosticRelatedSpan> relatedSpans;
    if (failure.diagnosticInfo.has_value()) {
      if (!failure.diagnosticInfo->message.empty()) {
        diagnosticMessage = failure.diagnosticInfo->message;
      }
      if (failure.diagnosticInfo->hasPrimarySpan) {
        primarySpanStorage = normalizeSpanFile(failure.diagnosticInfo->primarySpan, options.inputPath);
        primarySpan = &primarySpanStorage;
      }
      relatedSpans = normalizeRelatedSpanFiles(failure.diagnosticInfo->relatedSpans, options.inputPath);
    }
    diagnostics.push_back(
        makeDiagnosticRecord(failure.code, diagnosticMessage, options.inputPath, failure.notes, primarySpan, relatedSpans));
  }

  if (options.emitDiagnostics) {
    err << encodeDiagnosticsJson(diagnostics) << "\n";
    return failure.exitCode;
  }

  const bool hasLocation = std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto &record) {
    return record.primarySpan.line > 0 && record.primarySpan.column > 0;
  });
  if (hasLocation) {
    const std::string *sourceText = failure.sourceText.has_value() ? &*failure.sourceText : nullptr;
    // A span in an imported file is a line of that file: its snippet comes from that file's text.
    err << formatDiagnosticsTextWithSources(
        diagnostics, failure.plainPrefix, [&](const DiagnosticSpan &span) -> const std::string * {
          if (span.file != options.inputPath) {
            const auto unit = failure.unitTexts.find(span.file);
            if (unit != failure.unitTexts.end()) {
              return &unit->second;
            }
          }
          return sourceText;
        });
    return failure.exitCode;
  }

  err << failure.plainPrefix << failure.message << "\n";
  return failure.exitCode;
}

namespace {

// The text a diagnostic's snippet is cut from: the user's expanded source when available (its
// positions are preserved directly via token `Span`s), else the filtered fallback text.
const std::string &diagnosticSnippetSource(const ExpandedSource &expandedSource,
                                           const std::string &filteredSource) {
  return !expandedSource.text.empty() ? expandedSource.text : filteredSource;
}

CliFailure describeCompilePipelineFailureDetails(const CompilePipelineFailure &pipelineFailure,
                                                 bool hasSemanticProgram,
                                                 const ExpandedSource &expandedSource,
                                                 const std::string &filteredSource) {
  CliFailure failure;
  const std::string &snippetSource = diagnosticSnippetSource(expandedSource, filteredSource);
  // A program with imports cuts each snippet from the text of the file the span names.
  SourceUnitTexts unitTexts = sourceUnitTexts(expandedSource, snippetSource);
  const std::string &primaryText =
      unitTexts.primary.has_value() ? *unitTexts.primary : snippetSource;

  failure.message = pipelineFailure.message;
  switch (pipelineFailure.stage) {
  case CompilePipelineErrorStage::Import:
    failure.code = DiagnosticCode::ImportError;
    failure.plainPrefix = "Import error: ";
    failure.notes = {"stage: import"};
    failure.diagnosticInfo = pipelineFailure.diagnosticInfo;
    break;
  case CompilePipelineErrorStage::Transform:
    failure.code = DiagnosticCode::TransformError;
    failure.plainPrefix = "Transform error: ";
    failure.notes = {"stage: transform"};
    break;
  case CompilePipelineErrorStage::Parse:
    failure.code = DiagnosticCode::ParseError;
    failure.plainPrefix = "Parse error: ";
    failure.notes = {"stage: parse"};
    failure.diagnosticInfo = pipelineFailure.diagnosticInfo;
    failure.sourceText = primaryText;
    failure.unitTexts = unitTexts.byFile;
    break;
  case CompilePipelineErrorStage::UnsupportedDumpStage:
    failure.code = DiagnosticCode::UnsupportedDumpStage;
    failure.plainPrefix = "Unsupported dump stage: ";
    failure.notes = {"stage: dump-stage"};
    break;
  case CompilePipelineErrorStage::DumpDefinition:
    failure.code = DiagnosticCode::ArgumentError;
    failure.plainPrefix = "Dump definition error: ";
    failure.notes = {"stage: dump-definition"};
    break;
  case CompilePipelineErrorStage::Semantic:
    failure.code = DiagnosticCode::SemanticError;
    failure.plainPrefix = "Semantic error: ";
    failure.notes = {"stage: semantic"};
    if (hasSemanticProgram) {
      failure.notes.push_back("semantic-product: available");
    }
    failure.diagnosticInfo = pipelineFailure.diagnosticInfo;
    failure.sourceText = primaryText;
    failure.unitTexts = unitTexts.byFile;
    break;
  case CompilePipelineErrorStage::None:
  default:
    failure.code = DiagnosticCode::EmitError;
    failure.plainPrefix = "Compile pipeline error: ";
    failure.notes = {"stage: compile-pipeline"};
    break;
  }
  return failure;
}

} // namespace

CliFailure describeCompilePipelineFailure(const CompilePipelineOutput &output) {
  if (!output.hasFailure) {
    CliFailure failure;
    failure.code = DiagnosticCode::EmitError;
    failure.plainPrefix = "Compile pipeline error: ";
    failure.notes = {"stage: compile-pipeline"};
    return failure;
  }

  return describeCompilePipelineFailureDetails(
      output.failure, output.hasSemanticProgram, output.expandedSource, output.filteredSource);
}

CliFailure describeCompilePipelineFailure(const CompilePipelineFailureResult &output) {
  return describeCompilePipelineFailureDetails(
      output.failure, output.hasSemanticProgram, output.expandedSource, output.filteredSource);
}

std::vector<std::string> makeIrBackendNotes(const IrBackendDiagnostics &diagnostics,
                                            std::string_view stage) {
  std::vector<std::string> notes;
  notes.reserve(stage.empty() ? 1 : 2);
  notes.push_back("backend: " + std::string(diagnostics.backendTag));
  if (!stage.empty()) {
    notes.push_back("stage: " + std::string(stage));
  }
  return notes;
}

CliFailure describeIrPreparationFailure(const IrPreparationFailure &failure, const IrBackend &backend, int exitCode) {
  CliFailure cliFailure;
  cliFailure.exitCode = exitCode;
  cliFailure.message = failure.message;

  const IrBackendDiagnostics &diagnostics = backend.diagnostics();
  switch (failure.stage) {
    case IrPreparationFailureStage::Validation:
      cliFailure.code = diagnostics.validationDiagnosticCode;
      cliFailure.plainPrefix = diagnostics.validationErrorPrefix;
      cliFailure.notes = makeIrBackendNotes(diagnostics, "ir-validate");
      break;
    case IrPreparationFailureStage::Inlining:
      cliFailure.code = diagnostics.inliningDiagnosticCode;
      cliFailure.plainPrefix = diagnostics.inliningErrorPrefix;
      cliFailure.notes = makeIrBackendNotes(diagnostics, "ir-inline");
      break;
    case IrPreparationFailureStage::Optimization:
      cliFailure.code = diagnostics.validationDiagnosticCode;
      cliFailure.plainPrefix = "IR optimization error: ";
      cliFailure.notes = makeIrBackendNotes(diagnostics, "ir-optimize");
      break;
    case IrPreparationFailureStage::Lowering:
    case IrPreparationFailureStage::None:
    default:
      cliFailure.code = diagnostics.loweringDiagnosticCode;
      cliFailure.plainPrefix = diagnostics.loweringErrorPrefix;
      cliFailure.notes = makeIrBackendNotes(diagnostics);
      backend.normalizeLoweringError(cliFailure.message);
      cliFailure.diagnosticInfo = failure.diagnosticInfo;
      // emitCliFailure's structured-diagnostics (--emit-diagnostics) path
      // prefers diagnosticInfo's own message text over cliFailure.message
      // when present, so the backend-name normalization above must be
      // applied there too, or the plain-stderr and JSON outputs disagree.
      if (cliFailure.diagnosticInfo.has_value()) {
        backend.normalizeLoweringError(cliFailure.diagnosticInfo->message);
        for (DiagnosticSinkRecord &record : cliFailure.diagnosticInfo->records) {
          backend.normalizeLoweringError(record.message);
        }
      }
      return cliFailure;
  }

  cliFailure.diagnosticInfo = failure.diagnosticInfo;

  return cliFailure;
}

CliFailure describeIrPreparationFailure(const IrPreparationFailure &failure,
                                        const IrBackendDiagnostics &diagnostics,
                                        IrLoweringErrorNormalizer normalizeLoweringError,
                                        int exitCode) {
  CliFailure cliFailure;
  cliFailure.exitCode = exitCode;
  cliFailure.message = failure.message;

  switch (failure.stage) {
    case IrPreparationFailureStage::Validation:
      cliFailure.code = diagnostics.validationDiagnosticCode;
      cliFailure.plainPrefix = diagnostics.validationErrorPrefix;
      cliFailure.notes = makeIrBackendNotes(diagnostics, "ir-validate");
      break;
    case IrPreparationFailureStage::Inlining:
      cliFailure.code = diagnostics.inliningDiagnosticCode;
      cliFailure.plainPrefix = diagnostics.inliningErrorPrefix;
      cliFailure.notes = makeIrBackendNotes(diagnostics, "ir-inline");
      break;
    case IrPreparationFailureStage::Optimization:
      cliFailure.code = diagnostics.validationDiagnosticCode;
      cliFailure.plainPrefix = "IR optimization error: ";
      cliFailure.notes = makeIrBackendNotes(diagnostics, "ir-optimize");
      break;
    case IrPreparationFailureStage::Lowering:
    case IrPreparationFailureStage::None:
    default:
      cliFailure.code = diagnostics.loweringDiagnosticCode;
      cliFailure.plainPrefix = diagnostics.loweringErrorPrefix;
      cliFailure.notes = makeIrBackendNotes(diagnostics);
      cliFailure.diagnosticInfo = failure.diagnosticInfo;
      if (normalizeLoweringError != nullptr) {
        normalizeLoweringError(cliFailure.message);
        // See the sibling overload above: --emit-diagnostics prefers
        // diagnosticInfo's own message text, so normalize it too.
        if (cliFailure.diagnosticInfo.has_value()) {
          normalizeLoweringError(cliFailure.diagnosticInfo->message);
          for (DiagnosticSinkRecord &record : cliFailure.diagnosticInfo->records) {
            normalizeLoweringError(record.message);
          }
        }
      }
      return cliFailure;
  }

  cliFailure.diagnosticInfo = failure.diagnosticInfo;

  return cliFailure;
}

bool isIrModuleDumpStage(const Options &options) {
  return options.dumpStage == "ir-lowered" || options.dumpStage == "ir_lowered" ||
         options.dumpStage == "ir-optimized" || options.dumpStage == "ir_optimized" ||
         options.dumpStage == "inline-report" || options.dumpStage == "inline_report";
}

int runIrModuleDump(std::ostream &out,
                    std::ostream &err,
                    Program &program,
                    const SemanticProgram *semanticProgram,
                    const ExpandedSource *expandedSource,
                    const Options &options,
                    IrValidationTarget target,
                    const HirModule *hirModule) {
  Options prepareOptions = options;
  const bool optimized = options.dumpStage == "ir-optimized" || options.dumpStage == "ir_optimized";
  if (!optimized) {
    // The lowered listing and the inline report are what lowering produced: no optimization phase.
    prepareOptions.optimization = OptimizationOptions{};
  }
  IrModule ir;
  IrPreparationFailure failure;
  // The optimized listing is the typed SSA form the optimizer ran on, converted back to PSIR (as the serialized module
  // is), when the optimizer ran on one.
  std::optional<SsaModule> ssa;
  if (!prepareIrModule(program,
                       semanticProgram,
                       prepareOptions,
                       target,
                       ir,
                       failure,
                       expandedSource,
                       nullptr,
                       &linkProgramLibraries,
                       hirModule,
                       optimized ? &ssa : nullptr)) {
    // The listing is backend-neutral, so describe failures with generic IR
    // prefixes rather than a backend's own.
    IrBackendDiagnostics diagnostics;
    diagnostics.loweringErrorPrefix = "IR lowering error: ";
    diagnostics.validationErrorPrefix = "IR validation error: ";
    diagnostics.inliningErrorPrefix = "IR inlining error: ";
    diagnostics.backendTag = "ir";
    return emitCliFailure(err, options, describeIrPreparationFailure(failure, diagnostics));
  }
  if (ssa.has_value()) {
    IrModule converted;
    std::string convertError;
    if (convertSsaToPsir(*ssa, converted, convertError)) {
      ir = std::move(converted);
    }
  }
  const bool inlineReport =
      options.dumpStage == "inline-report" || options.dumpStage == "inline_report";
  if (!options.dumpDefinition.empty()) {
    DefinitionSelection selection;
    std::string selectError;
    std::string text;
    if (!selectDumpDefinitions(
            program, options.dumpDefinition, options.dumpInstance, selection, selectError) ||
        !formatSelectedFunctions(ir, selection, options.dumpDefinition, text, selectError)) {
      CliFailure failure;
      failure.code = DiagnosticCode::ArgumentError;
      failure.plainPrefix = "Dump definition error: ";
      failure.message = selectError;
      failure.notes = {"stage: dump-definition"};
      return emitCliFailure(err, options, failure);
    }
    out << text;
    return 0;
  }
  out << (inlineReport ? formatInlineReport(ir) : formatIrModule(ir));
  return 0;
}

} // namespace primec
