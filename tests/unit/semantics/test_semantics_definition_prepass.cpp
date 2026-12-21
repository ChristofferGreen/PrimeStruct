#include "third_party/doctest.h"

#include "primec/semantics/SemanticValidationPlan.h"
#include "primec/semantics/SemanticsBenchmark.h"
#include "primec/semantics/SemanticsDefinitionPartitioner.h"
#include "primec/semantics/SemanticsDefinitionPrepass.h"
#include "primec/frontend/SemanticProduct.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.definition_prepass");

namespace {

std::vector<std::string> declarationPaths(
    const primec::semantics::DefinitionPrepassSnapshot &snapshot) {
  std::vector<std::string> paths;
  paths.reserve(snapshot.declarationsInStableOrder.size());
  for (const auto &entry : snapshot.declarationsInStableOrder) {
    paths.emplace_back(entry.fullPath);
  }
  return paths;
}

std::vector<primec::SymbolId> declarationSymbols(
    const primec::semantics::DefinitionPrepassSnapshot &snapshot) {
  std::vector<primec::SymbolId> ids;
  ids.reserve(snapshot.declarationsInStableOrder.size());
  for (const auto &entry : snapshot.declarationsInStableOrder) {
    ids.push_back(entry.pathSymbolId);
  }
  return ids;
}

std::vector<std::string> diagnosticMessages(const primec::SemanticDiagnosticInfo &diagnostics) {
  std::vector<std::string> messages;
  messages.reserve(diagnostics.records.size());
  for (const auto &record : diagnostics.records) {
    messages.push_back(record.message);
  }
  return messages;
}

std::vector<std::string> manifestPassNames() {
  std::vector<std::string> names;
  const auto &manifest = primec::semantics::semanticValidationPassManifest();
  names.reserve(manifest.size());
  for (const auto &entry : manifest) {
    names.emplace_back(entry.name);
  }
  return names;
}

std::vector<primec::semantics::SemanticValidationPassId> manifestPassIds() {
  std::vector<primec::semantics::SemanticValidationPassId> ids;
  const auto &manifest = primec::semantics::semanticValidationPassManifest();
  ids.reserve(manifest.size());
  for (const auto &entry : manifest) {
    ids.push_back(entry.id);
  }
  return ids;
}

const primec::semantics::SemanticValidationPassManifestEntry *findManifestPass(
    std::string_view name) {
  const auto &manifest = primec::semantics::semanticValidationPassManifest();
  const auto it = std::find_if(
      manifest.begin(),
      manifest.end(),
      [name](const primec::semantics::SemanticValidationPassManifestEntry &entry) {
        return entry.name == name;
      });
  return it == manifest.end() ? nullptr : &*it;
}

} // namespace

TEST_CASE("semantic validation pass manifest pins ordered pipeline phases") {
  using PassId = primec::semantics::SemanticValidationPassId;
  const std::vector<std::string> expectedNames = {
      "type-aliases",
      "proof-constructs",
      "range-for-loops",
      "semantic-transform-rules",
      "experimental-gfx-constructors",
      "reflection-generated-helpers",
      "lambda-closures",
      "builtin-soa-conversion-methods",
      "builtin-soa-to-aos-calls",
      "builtin-soa-helper-return-metadata",
      "builtin-soa-access-calls",
      "builtin-soa-count-calls",
      "builtin-soa-mutator-calls",
      "experimental-soa-inline-borrow-methods",
      "experimental-soa-same-path-helper-methods",
      "experimental-soa-to-aos-methods",
      "experimental-soa-field-view-indexes",
      "experimental-soa-field-view-helpers",
      "experimental-soa-field-view-carrier-indexes",
      "experimental-soa-field-view-assign-targets",
      "borrowed-experimental-map-methods",
      "experimental-map-value-methods",
      "builtin-map-insert-methods",
      "compile-time-branch-pruning",
      "template-monomorphization",
      "function-values",
      "compile-time-specialized-branch-pruning",
      "reflection-metadata-queries",
      "convert-constructors",
      "validator-passes",
      "purity-assertions",
      "proof-erasure",
      "omitted-struct-initializers",
      "vector-element-places",
      "semantic-node-id-assignment",
      "semantic-product-publication",
  };
  CHECK(manifestPassNames() == expectedNames);
  CHECK(manifestPassIds() == std::vector<PassId>{
                                 PassId::TypeAliases,
                                 PassId::ProofConstructs,
                                 PassId::RangeForLoops,
                                 PassId::SemanticTransformRules,
                                 PassId::ExperimentalGfxConstructors,
                                 PassId::ReflectionGeneratedHelpers,
                                 PassId::LambdaClosures,
                                 PassId::BuiltinSoaConversionMethods,
                                 PassId::BuiltinSoaToAosCalls,
                                 PassId::BuiltinSoaHelperReturnMetadata,
                                 PassId::BuiltinSoaAccessCalls,
                                 PassId::BuiltinSoaCountCalls,
                                 PassId::BuiltinSoaMutatorCalls,
                                 PassId::ExperimentalSoaInlineBorrowMethods,
                                 PassId::ExperimentalSoaSamePathHelperMethods,
                                 PassId::ExperimentalSoaToAosMethods,
                                 PassId::ExperimentalSoaFieldViewIndexes,
                                 PassId::ExperimentalSoaFieldViewHelpers,
                                 PassId::ExperimentalSoaFieldViewCarrierIndexes,
                                 PassId::ExperimentalSoaFieldViewAssignTargets,
                                 PassId::BorrowedExperimentalMapMethods,
                                 PassId::ExperimentalMapValueMethods,
                                 PassId::BuiltinMapInsertMethods,
                                 PassId::CompileTimeBranchPruning,
                                 PassId::TemplateMonomorphization,
                                 PassId::FunctionValues,
                                 PassId::CompileTimeSpecializedBranchPruning,
                                 PassId::ReflectionMetadataQueries,
                                 PassId::ConvertConstructors,
                                 PassId::ValidatorPasses,
                                 PassId::PurityAssertions,
                                 PassId::ProofErasure,
                                 PassId::OmittedStructInitializers,
                                 PassId::VectorElementPlaces,
                                 PassId::SemanticNodeIdAssignment,
                                 PassId::SemanticProductPublication,
                             });

  const auto *first = findManifestPass("semantic-transform-rules");
  REQUIRE(first != nullptr);
  CHECK(first->id == PassId::SemanticTransformRules);
  CHECK(first->inputOwnership ==
        primec::semantics::SemanticValidationPassOwnership::AstSyntax);
  CHECK(first->outputOwnership ==
        primec::semantics::SemanticValidationPassOwnership::SemanticCanonicalAst);
  CHECK(first->action ==
        primec::semantics::SemanticValidationPassAction::MutatesAst);
}

TEST_CASE("semantic validation pass manifest classifies compatibility and facts") {
  const auto *compat = findManifestPass("experimental-map-value-methods");
  REQUIRE(compat != nullptr);
  CHECK(compat->kind ==
        primec::semantics::SemanticValidationPassKind::CompatibilityRewrite);
  CHECK(compat->compatibilityRewrite);
  CHECK(compat->action ==
        primec::semantics::SemanticValidationPassAction::MutatesAst);

  const auto *metadata = findManifestPass("builtin-soa-helper-return-metadata");
  REQUIRE(metadata != nullptr);
  CHECK_FALSE(metadata->compatibilityRewrite);
  CHECK(metadata->action ==
        primec::semantics::SemanticValidationPassAction::ValidatesOnly);

  const auto *validator = findManifestPass("validator-passes");
  REQUIRE(validator != nullptr);
  CHECK(validator->id ==
        primec::semantics::SemanticValidationPassId::ValidatorPasses);
  CHECK(validator->kind ==
        primec::semantics::SemanticValidationPassKind::Validation);
  CHECK(validator->outputOwnership ==
        primec::semantics::SemanticValidationPassOwnership::SemanticProductFacts);
  CHECK(validator->action ==
        primec::semantics::SemanticValidationPassAction::PublishesFacts);

  const auto *publication = findManifestPass("semantic-product-publication");
  REQUIRE(publication != nullptr);
  CHECK(publication->id ==
        primec::semantics::SemanticValidationPassId::SemanticProductPublication);
  CHECK(publication->kind ==
        primec::semantics::SemanticValidationPassKind::Publication);
  CHECK(publication->outputOwnership ==
        primec::semantics::SemanticValidationPassOwnership::SemanticProductFacts);
}

TEST_CASE("semantic validation pass manifest exposes public handoff boundaries") {
  const auto &manifest = primec::semantics::semanticValidationPassManifest();
  REQUIRE_FALSE(manifest.empty());

  std::vector<primec::semantics::SemanticValidationPassId> seenExecutableIds;
  std::vector<std::string> factPublishingPasses;
  for (const auto &pass : manifest) {
    CHECK(std::find(seenExecutableIds.begin(),
                    seenExecutableIds.end(),
                    pass.id) == seenExecutableIds.end());
    seenExecutableIds.push_back(pass.id);
    if (pass.action ==
        primec::semantics::SemanticValidationPassAction::PublishesFacts) {
      factPublishingPasses.emplace_back(pass.name);
      CHECK(pass.outputOwnership ==
            primec::semantics::SemanticValidationPassOwnership::SemanticProductFacts);
      CHECK_FALSE(pass.compatibilityRewrite);
    }
  }

  CHECK(factPublishingPasses ==
        std::vector<std::string>{"validator-passes",
                                 "semantic-product-publication"});

  const auto *validator = findManifestPass("validator-passes");
  const auto *publication = findManifestPass("semantic-product-publication");
  REQUIRE(validator != nullptr);
  REQUIRE(publication != nullptr);
  CHECK(validator->kind ==
        primec::semantics::SemanticValidationPassKind::Validation);
  CHECK(publication->kind ==
        primec::semantics::SemanticValidationPassKind::Publication);
  CHECK(&manifest.back() == publication);
}

TEST_CASE("definition prepass indexes declarations and records duplicates deterministically") {
  const std::string source = R"(
[return<void>]
alpha() {
}

[return<void>]
beta() {
}

[return<void>]
alpha() {
}
)";

  const primec::Program program = parseProgram(source);
  const primec::semantics::DefinitionPrepassSnapshot snapshot =
      primec::semantics::buildDefinitionPrepassSnapshot(program);

  REQUIRE(snapshot.declarationsInStableOrder.size() == 3);
  CHECK(declarationPaths(snapshot) ==
        std::vector<std::string>{"/alpha", "/beta", "/alpha"});
  CHECK(declarationSymbols(snapshot) ==
        std::vector<primec::SymbolId>{1, 2, 1});
  CHECK(snapshot.pathSymbols.resolve(1) == "/alpha");
  CHECK(snapshot.pathSymbols.resolve(2) == "/beta");

  REQUIRE(snapshot.firstDeclarationIndexByPath.size() == 2);
  const auto alphaIt =
      snapshot.firstDeclarationIndexByPath.find(std::string_view("/alpha"));
  REQUIRE(alphaIt != snapshot.firstDeclarationIndexByPath.end());
  CHECK(alphaIt->second == 0);
  const auto betaIt =
      snapshot.firstDeclarationIndexByPath.find(std::string_view("/beta"));
  REQUIRE(betaIt != snapshot.firstDeclarationIndexByPath.end());
  CHECK(betaIt->second == 1);

  REQUIRE(snapshot.duplicateDeclarationPaths.size() == 1);
  CHECK(snapshot.duplicateDeclarationPaths[0] == "/alpha");
}

TEST_CASE("semantic validation rejects invalid type-pack metadata") {
  primec::Program program = parseProgram(R"(
[return<i32>]
id<T>([T] value) {
  return(value)
}

[return<i32>]
main() {
  return(0i32)
}
)");
  REQUIRE(program.definitions.size() == 2);
  program.definitions[0].templateArgs = {"Ts", "T"};
  program.definitions[0].templateArgIsPack = {true, false};

  primec::Semantics semantics;
  std::string error;
  CHECK_FALSE(semantics.validate(program, "/main", error, {}, {}));
  CHECK(error.find("type pack parameter must be last") != std::string::npos);
}

TEST_CASE("semantic product formatting distinguishes type-pack parameters") {
  primec::SemanticProgram semanticProgram;
  primec::SemanticProgramDefinition definition;
  definition.fullPath = "/Tuple";
  definition.name = "Tuple";
  definition.templateParameters = {"T", "Ts"};
  definition.templateParameterIsPack = {false, true};
  definition.templatePackBindings.push_back({"Ts", {"i32", "bool"}});
  semanticProgram.definitions.push_back(std::move(definition));

  const std::string formatted = primec::formatSemanticProgram(semanticProgram);
  CHECK(formatted.find("template_params=[\"T\", \"Ts...\"]") !=
        std::string::npos);
  CHECK(formatted.find("template_pack_bindings=[Ts=[\"i32\", \"bool\"]]") !=
        std::string::npos);
}

TEST_CASE("definition prepass is read-only over the program and repeat-run stable") {
  const std::string source = R"(
[return<i32> effects(none)]
sum([i32] left, [i32] right) {
  return(add_i32(left, right))
}

[return<i32>]
main() {
  return(sum(1i32, 2i32))
}
)";

  primec::Program program = parseProgram(source);
  const std::vector<std::string> baselinePaths = {
      program.definitions[0].fullPath,
      program.definitions[1].fullPath,
  };
  const std::size_t baselineDefinitionCount = program.definitions.size();

  const primec::semantics::DefinitionPrepassSnapshot firstSnapshot =
      primec::semantics::buildDefinitionPrepassSnapshot(program);
  const primec::semantics::DefinitionPrepassSnapshot secondSnapshot =
      primec::semantics::buildDefinitionPrepassSnapshot(program);

  REQUIRE(program.definitions.size() == baselineDefinitionCount);
  REQUIRE(program.definitions.size() == baselinePaths.size());
  CHECK(program.definitions[0].fullPath == baselinePaths[0]);
  CHECK(program.definitions[1].fullPath == baselinePaths[1]);

  CHECK(declarationPaths(firstSnapshot) == declarationPaths(secondSnapshot));
  CHECK(declarationSymbols(firstSnapshot) == declarationSymbols(secondSnapshot));
  CHECK(firstSnapshot.duplicateDeclarationPaths ==
        secondSnapshot.duplicateDeclarationPaths);
  CHECK(firstSnapshot.firstDeclarationIndexByPath.size() ==
        secondSnapshot.firstDeclarationIndexByPath.size());
}

TEST_CASE("definition validation diagnostics keep source-order parity via prepass iteration") {
  const std::string source = R"(
[return<void>]
alpha() {
  unknown_alpha()
}

[return<void>]
beta() {
  unknown_beta()
}
)";

  std::string firstError;
  primec::SemanticDiagnosticInfo firstDiagnostics;
  const bool firstOk =
      validateProgramCollectingDiagnostics(source, "/alpha", firstError, firstDiagnostics);
  CHECK_FALSE(firstOk);
  CHECK_FALSE(firstError.empty());

  std::string secondError;
  primec::SemanticDiagnosticInfo secondDiagnostics;
  const bool secondOk =
      validateProgramCollectingDiagnostics(source, "/alpha", secondError, secondDiagnostics);
  CHECK_FALSE(secondOk);
  CHECK_FALSE(secondError.empty());

  const std::vector<std::string> firstMessages = diagnosticMessages(firstDiagnostics);
  const std::vector<std::string> secondMessages = diagnosticMessages(secondDiagnostics);
  REQUIRE(firstMessages.size() >= 2);
  REQUIRE(secondMessages.size() >= 2);
  CHECK(firstMessages == secondMessages);
  CHECK(firstMessages[0].find("unknown call target: unknown_alpha") != std::string::npos);
  CHECK(firstMessages[1].find("unknown call target: unknown_beta") != std::string::npos);
}

TEST_CASE("semantic validation plan captures prepass inputs deterministically") {
  primec::Program program;
  program.sourceImports = {"/std/collections/*"};
  program.imports = {"/std/math/*", "/std/collections/*"};

  primec::Definition helper;
  helper.fullPath = "/helper";
  program.definitions.push_back(helper);

  primec::Definition main;
  main.fullPath = "/main";
  program.definitions.push_back(main);

  primec::Execution exec;
  exec.fullPath = "/run";
  program.executions.push_back(exec);

  const primec::semantics::SemanticValidationPlan plan =
      primec::semantics::buildSemanticValidationPlan(program, "/main");

  CHECK(declarationPaths(plan.definitionPrepass) ==
        std::vector<std::string>{"/helper", "/main"});
  CHECK(plan.entry.fullPath == "/main");
  CHECK(plan.entry.declared);
  CHECK(plan.entry.stableOrderOffset == 1);
  CHECK(plan.entry.stableIndex == 1);

  CHECK(plan.imports.hasSourceImports);
  CHECK(plan.imports.sourceImportPaths ==
        std::vector<std::string>{"/std/collections/*"});
  CHECK(plan.imports.programImportPaths ==
        std::vector<std::string>{"/std/math/*", "/std/collections/*"});
  CHECK(plan.imports.directImportPaths ==
        std::vector<std::string>{"/std/collections/*"});
  CHECK(plan.imports.transitiveImportPaths ==
        std::vector<std::string>{"/std/math/*"});

  CHECK(plan.builtinCapabilityTables.effectsTransformName == "effects");
  CHECK(plan.builtinCapabilityTables.capabilitiesTransformName == "capabilities");
  CHECK(plan.builtinCapabilityTables.allowIdentifierNamedEffects);
  CHECK(plan.graphLocalAutoInputs.entryPath == "/main");
  CHECK(plan.graphLocalAutoInputs.definitionCount == 2);
  CHECK(plan.graphLocalAutoInputs.executionCount == 1);
  REQUIRE(plan.executionSlice.executionsInStableOrder.size() == 1);
  CHECK(plan.executionSlice.executionsInStableOrder[0].fullPath == "/run");
  CHECK(plan.executionSlice.executionsInStableOrder[0].stableIndex == 0);
}

TEST_CASE("semantic validation plan partitions definition workers by public prepass") {
  const std::string source = R"(
[return<void>]
alpha() {}

[return<void>]
beta() {}

[return<void>]
gamma() {}

[return<void>]
delta() {}

[return<void>]
epsilon() {}
)";

  const primec::Program program = parseProgram(source);
  const primec::semantics::SemanticValidationPlan plan =
      primec::semantics::buildSemanticValidationPlan(program, "/alpha");
  const std::vector<primec::semantics::DefinitionPartitionChunk> partitions =
      primec::semantics::partitionDefinitionsDeterministic(plan.definitionPrepass, 2);

  REQUIRE(partitions.size() == 2);
  CHECK(partitions[0].partitionKey == 0);
  CHECK(partitions[0].stableOrderOffset == 0);
  CHECK(partitions[0].stableOrderCount == 3);
  CHECK(partitions[1].partitionKey == 1);
  CHECK(partitions[1].stableOrderOffset == 3);
  CHECK(partitions[1].stableOrderCount == 2);

  std::vector<std::string> partitionedPaths;
  for (const auto &chunk : partitions) {
    for (std::size_t offset = 0; offset < chunk.stableOrderCount; ++offset) {
      const auto &declaration =
          plan.definitionPrepass.declarationsInStableOrder[chunk.stableOrderOffset + offset];
      partitionedPaths.emplace_back(declaration.fullPath);
      CHECK(program.definitions[declaration.stableIndex].fullPath == declaration.fullPath);
    }
  }

  CHECK(partitionedPaths ==
        std::vector<std::string>{"/alpha", "/beta", "/gamma", "/delta", "/epsilon"});
}

TEST_CASE("post-validation ast mutations keep semantic publication consistent") {
  const std::string source = R"(
[struct]
Holder() {
  [type] FieldT { i32 }
  [FieldT] seed{3i32}

  [return<i32> effects(none)]
  bump([i32] delta{4i32}) {
    return(plus(this.seed, delta))
  }
}

[return<i32> effects(none)]
add_scaled([i32] base, [i32] scale{2i32}, [i32] offset{1i32}) {
  return(plus(multiply(base, scale), offset))
}

[return<i32> effects(none)]
main() {
  [type] LocalT { i32 }
  [Holder] omitted
  [LocalT] viaDefault{add_scaled(omitted.bump())}
  return(viaDefault)
}
)";

  primec::Program program = parseProgram(source);
  primec::Semantics semantics;
  std::string error;
  const std::vector<std::string> defaults = {"io_out", "io_err"};
  primec::SemanticProgram semanticProgram;
  INFO(error);
  REQUIRE(semantics.validate(
      program, "/main", error, defaults, defaults, {}, nullptr, false, &semanticProgram));
  CHECK(error.empty());

  const auto mainIt =
      std::find_if(program.definitions.begin(),
                   program.definitions.end(),
                   [](const primec::Definition &def) { return def.fullPath == "/main"; });
  REQUIRE(mainIt != program.definitions.end());
  CHECK(std::none_of(
      mainIt->statements.begin(), mainIt->statements.end(), [](const primec::Expr &stmt) {
        return stmt.isBinding && stmt.name() == "LocalT";
      }));
  const auto omittedStmtIt = std::find_if(
      mainIt->statements.begin(), mainIt->statements.end(), [](const primec::Expr &stmt) {
        return stmt.isBinding && stmt.name() == "omitted";
      });
  REQUIRE(omittedStmtIt != mainIt->statements.end());
  REQUIRE(omittedStmtIt->args().size() == 1);
  CHECK(omittedStmtIt->args().front().kind() == primec::Expr::Kind::Call);
  CHECK(omittedStmtIt->args().front().name() == "/Holder");
  CHECK(omittedStmtIt->args().front().semanticNodeId != 0);

  auto resolveText = [&](primec::SymbolId id, const std::string &fallback) {
    if (id == primec::InvalidSymbolId) {
      return fallback;
    }
    return std::string(primec::semanticProgramResolveCallTargetString(semanticProgram, id));
  };

  CHECK(std::none_of(semanticProgram.bindingFacts.begin(),
                     semanticProgram.bindingFacts.end(),
                     [&](const primec::SemanticProgramBindingFact &fact) {
                       const std::string name = resolveText(fact.nameId, fact.name);
                       return name == "LocalT" || name == "FieldT";
                     }));
  const bool sawViaDefault =
      std::any_of(semanticProgram.bindingFacts.begin(),
                  semanticProgram.bindingFacts.end(),
                  [&](const primec::SemanticProgramBindingFact &fact) {
                    return resolveText(fact.scopePathId, fact.scopePath) == "/main" &&
                           resolveText(fact.siteKindId, fact.siteKind) == "local" &&
                           resolveText(fact.nameId, fact.name) == "viaDefault" &&
                           fact.semanticNodeId != 0;
                  });
  CHECK(sawViaDefault);
  const bool sawAddScaledDefaultParam =
      std::any_of(semanticProgram.bindingFacts.begin(),
                  semanticProgram.bindingFacts.end(),
                  [&](const primec::SemanticProgramBindingFact &fact) {
                    return resolveText(fact.scopePathId, fact.scopePath) == "/add_scaled" &&
                           resolveText(fact.siteKindId, fact.siteKind) == "parameter" &&
                           resolveText(fact.nameId, fact.name) == "scale" &&
                           resolveText(fact.bindingTypeTextId, fact.bindingTypeText) == "i32" &&
                           fact.semanticNodeId != 0;
                  });
  CHECK(sawAddScaledDefaultParam);
}

TEST_CASE("post-validation ast mutations publish identical semantic products across workers") {
  const std::string source = R"(
import /std/collections/*

[struct]
Holder() {
  [type] FieldT { i32 }
  [FieldT] seed{3i32}

  [return<i32> effects(none)]
  bump([i32] delta{4i32}) {
    return(plus(this.seed, delta))
  }
}

[return<i32> effects(none)]
helper([i32] a{2i32}, [i32] b{5i32}) {
  return(plus(a, b))
}

[effects(heap_alloc), return<int>]
main() {
  [type] LocalT { i32 }
  [Holder] omitted
  [vector<i32> mut] values{vector<i32>(1i32, 2i32)}
  [i32] index{0i32}
  assign(values[index], plus(omitted.bump(), helper()))
  return(values[0i32])
}
)";

  const std::filesystem::path sourcePath = makeTempSemanticSourcePath();
  {
    std::ofstream file(sourcePath);
    REQUIRE(file);
    file << source;
  }

  const std::vector<std::string> defaults = {"io_out", "io_err"};
  const std::vector<uint32_t> workerCounts = {1u, 2u};
  std::vector<std::string> formattedProducts(workerCounts.size());
  for (std::size_t i = 0; i < workerCounts.size(); ++i) {
    CAPTURE(workerCounts[i]);
    primec::Options options;
    options.inputPath = sourcePath.string();
    options.entryPath = "/main";
    options.emitKind = "vm";
    options.defaultEffects = defaults;
    options.entryDefaultEffects = defaults;
    options.benchmarkSemanticDefinitionValidationWorkerCount = workerCounts[i];
    primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);

    primec::CompilePipelineOutput output;
    primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
    std::string error;
    INFO(error);
    REQUIRE(primec::runCompilePipeline(options, output, errorStage, error, nullptr));
    CHECK(error.empty());
    REQUIRE(output.hasSemanticProgram);

    std::istringstream lines(primec::formatSemanticProgram(output.semanticProgram));
    std::vector<std::string> normalizedLines;
    for (std::string line; std::getline(lines, line);) {
      std::size_t nameEnd = line.find_first_not_of(' ');
      while (nameEnd != std::string::npos && nameEnd < line.size() &&
             (line[nameEnd] == '_' || (line[nameEnd] >= 'a' && line[nameEnd] <= 'z'))) {
        ++nameEnd;
      }
      const std::size_t indexEnd =
          nameEnd == std::string::npos ? std::string::npos : line.find(']', nameEnd);
      if (indexEnd != std::string::npos && nameEnd < line.size() && line[nameEnd] == '[' &&
          line.find_first_not_of("0123456789", nameEnd + 1) == indexEnd) {
        line.erase(nameEnd, indexEnd + 1 - nameEnd);
      }
      normalizedLines.push_back(std::move(line));
    }
    std::sort(normalizedLines.begin(), normalizedLines.end());
    CHECK(!normalizedLines.empty());
    for (const std::string &line : normalizedLines) {
      formattedProducts[i] += line + "\n";
    }
  }
  std::error_code removeError;
  std::filesystem::remove(sourcePath, removeError);
  CHECK(formattedProducts[1] == formattedProducts[0]);
}

TEST_SUITE_END();
