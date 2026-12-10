#include "primec/frontend/CompileTimeEvaluation.h"
#include "primec/frontend/CompileTimeCallable.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/runtime/VmKernelBoundary.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "third_party/doctest.h"

TEST_SUITE_BEGIN("primestruct.compile_time.facade");

namespace {

primec::CompileTimeEvaluationProvenance sampleProvenance() {
  primec::CompileTimeEvaluationProvenance provenance;
  provenance.definitionPath = "/example/use";
  provenance.predicatePath = "/std/meta/has_trait";
  provenance.sourcePath = "example.prime";
  provenance.line = 12;
  provenance.column = 5;
  return provenance;
}

primec::SemanticProgramRequirementPredicateFact makeRequirementFact(
    std::string definitionPath,
    std::string predicateName,
    std::string sourceText,
    std::string outcome,
    std::string diagnostic) {
  primec::SemanticProgramRequirementPredicateFact fact;
  fact.definitionPath = std::move(definitionPath);
  fact.predicateKind = "predicate_call";
  fact.predicateName = std::move(predicateName);
  fact.sourceText = std::move(sourceText);
  fact.evaluationOutcome = std::move(outcome);
  fact.evaluationDiagnostic = std::move(diagnostic);
  fact.sourceLine = 17;
  fact.sourceColumn = 9;
  fact.semanticNodeId = 77;
  fact.provenanceHandle = 88;
  return fact;
}

primec::SemanticProgramRequirementPredicateOperand makeOperand(
    std::string kind,
    std::string text) {
  primec::SemanticProgramRequirementPredicateOperand operand;
  operand.kind = std::move(kind);
  operand.text = std::move(text);
  operand.stableHandle = operand.kind + ":" + operand.text;
  operand.sourceLine = 17;
  operand.sourceColumn = 9;
  return operand;
}

void internRequirementFact(primec::SemanticProgram &program,
                           primec::SemanticProgramRequirementPredicateFact &fact) {
  fact.definitionPathId =
      primec::semanticProgramInternCallTargetString(program, fact.definitionPath);
  fact.predicateKindId =
      primec::semanticProgramInternCallTargetString(program, fact.predicateKind);
  fact.predicateNameId =
      primec::semanticProgramInternCallTargetString(program, fact.predicateName);
  fact.relationOperatorId =
      primec::semanticProgramInternCallTargetString(program, fact.relationOperator);
  fact.sourceTextId =
      primec::semanticProgramInternCallTargetString(program, fact.sourceText);
  fact.compileTimeEffectIds.clear();
  fact.compileTimeEffectIds.reserve(fact.compileTimeEffects.size());
  for (const auto &effect : fact.compileTimeEffects) {
    fact.compileTimeEffectIds.push_back(
        primec::semanticProgramInternCallTargetString(program, effect));
  }
  fact.evaluationOutcomeId =
      primec::semanticProgramInternCallTargetString(program, fact.evaluationOutcome);
  fact.evaluationDiagnosticId =
      primec::semanticProgramInternCallTargetString(program, fact.evaluationDiagnostic);
  for (auto &operand : fact.operands) {
    operand.kindId =
        primec::semanticProgramInternCallTargetString(program, operand.kind);
    operand.textId =
        primec::semanticProgramInternCallTargetString(program, operand.text);
    operand.stableHandleId =
        primec::semanticProgramInternCallTargetString(program, operand.stableHandle);
  }
}

void addRequirementFact(primec::SemanticProgram &program,
                        primec::SemanticProgramRequirementPredicateFact fact) {
  internRequirementFact(program, fact);
  program.requirementPredicateFacts.push_back(std::move(fact));
}

void addCompileTimeEffect(primec::SemanticProgram &program,
                          primec::SemanticProgramRequirementPredicateFact &fact,
                          std::string effect) {
  fact.compileTimeEffects.push_back(effect);
  fact.compileTimeEffectIds.push_back(
      primec::semanticProgramInternCallTargetString(program, effect));
}

std::filesystem::path repoRootPath() {
  const std::filesystem::path cwd = std::filesystem::current_path();
  if (std::filesystem::exists(cwd / "compiler" / "syntax" / "src" / "frontend" /
                              "CompileTimeEvaluation.cpp")) {
    return cwd;
  }
  return cwd.parent_path();
}

std::string readSourceFile(const std::filesystem::path &path) {
  std::ifstream file(path);
  CHECK(file.is_open());
  if (!file.is_open()) {
    return {};
  }
  return std::string((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());
}

primec::SemanticProgram makeRequirementProgram() {
  primec::SemanticProgram program;
  addRequirementFact(program, makeRequirementFact(
      "/generic/same",
      "/std/meta/type_equals",
      "/std/meta/type_equals<i32, i32>()",
      "satisfied",
      "types are equal: i32"));
  addRequirementFact(program, makeRequirementFact(
      "/generic/add",
      "/std/meta/has_trait",
      "/std/meta/has_trait<i32, Additive>()",
      "satisfied",
      "type supports Additive: i32"));
  addRequirementFact(program, makeRequirementFact(
      "/generic/field",
      "/std/meta/has_field",
      "/std/meta/has_field</Record, secret>()",
      "unsatisfied",
      "no visible field named secret on /Record"));
  addRequirementFact(program, makeRequirementFact(
      "/generic/bad",
      "/std/meta/unknown_predicate",
      "/std/meta/unknown_predicate<i32>()",
      "invalid_evaluation",
      "unknown requirement predicate: /std/meta/unknown_predicate"));
  return program;
}

primec::SemanticProgram makeBudgetProgram() {
  primec::SemanticProgram program;
  primec::SemanticProgramRequirementPredicateFact fact = makeRequirementFact(
      "/generic/user",
      "/project/is_small",
      "/project/is_small<N>()",
      "satisfied",
      "user predicate returned true");
  fact.operands.push_back(
      makeOperand("literal_compile_time_argument", "12345"));
  addRequirementFact(program, std::move(fact));
  return program;
}

primec::SemanticProgram makeCacheProgram() {
  primec::SemanticProgram program = makeBudgetProgram();
  program.sourceImports = {"/project/b", "/project/a"};
  program.imports = {"/std/meta"};
  addCompileTimeEffect(program,
                       program.requirementPredicateFacts.front(),
                       "file_read");
  return program;
}

primec::SemanticProgram makePredicateConformanceProgram() {
  primec::SemanticProgram program;

  auto addFact = [&](primec::SemanticProgramRequirementPredicateFact fact,
                     std::vector<primec::SemanticProgramRequirementPredicateOperand>
                         operands = {}) {
    fact.operands = std::move(operands);
    addRequirementFact(program, std::move(fact));
  };

  addFact(makeRequirementFact("/generic/value_true",
                              "/std/meta/value_greater",
                              "/std/meta/value_greater<4, 0>()",
                              "satisfied",
                              "value predicate satisfied: 4 > 0"),
          {makeOperand("literal_compile_time_argument", "4"),
           makeOperand("literal_compile_time_argument", "0")});
  addFact(makeRequirementFact("/generic/value_false",
                              "/std/meta/value_less",
                              "/std/meta/value_less<5, 4>()",
                              "unsatisfied",
                              "value predicate failed: 5 < 4"),
          {makeOperand("literal_compile_time_argument", "5"),
           makeOperand("literal_compile_time_argument", "4")});
  addFact(makeRequirementFact(
              "/generic/value_invalid",
              "/std/meta/value_greater",
              "/std/meta/value_greater<value, 0>()",
              "invalid_evaluation",
              "non-constant value operand for requirement predicate "
              "/std/meta/value_greater: value"),
          {makeOperand("compile_time_symbol", "value"),
           makeOperand("literal_compile_time_argument", "0")});
  addFact(makeRequirementFact("/generic/user_true",
                              "/project/is_small",
                              "/project/is_small<N>()",
                              "satisfied",
                              "user predicate returned true"),
          {makeOperand("literal_compile_time_argument", "4")});
  addFact(makeRequirementFact("/generic/user_false",
                              "/project/is_supported",
                              "/project/is_supported()",
                              "unsatisfied",
                              "user predicate returned false"));
  addFact(makeRequirementFact(
      "/generic/user_invalid",
      "/project/runtime_body",
      "/project/runtime_body()",
      "invalid_evaluation",
      "unsupported pure user requirement predicate body: /project/runtime_body"));

  return program;
}

class AllowOneEffectHost final : public primec::CompileTimeHost {
public:
  bool allowEffect(std::string_view effectName,
                   primec::CompileTimeEffectPhase phase,
                   std::string_view definitionPath = {}) const override {
    (void)definitionPath;
    return phase == primec::CompileTimeEffectPhase::SemanticRequirement &&
           effectName == "meta_lookup";
  }

  std::optional<std::string>
  describeSemanticFact(std::string_view factName) const override {
    if (factName == "trait:Additive") {
      return std::string("trait Additive is available");
    }
    return std::nullopt;
  }
};

class FingerprintedSemanticHost final : public primec::CompileTimeHost {
public:
  FingerprintedSemanticHost(primec::SemanticProgram program,
                            std::string fingerprint)
      : program_(std::move(program)),
        delegate_(program_),
        fingerprint_(std::move(fingerprint)) {}

  bool allowEffect(std::string_view effectName,
                   primec::CompileTimeEffectPhase phase,
                   std::string_view definitionPath = {}) const override {
    return delegate_.allowEffect(effectName, phase, definitionPath);
  }

  std::optional<std::string>
  hostServiceFingerprint(std::string_view serviceName) const override {
    if (serviceName == "file_read") {
      return fingerprint_;
    }
    return std::nullopt;
  }

  const primec::SemanticProgramRequirementPredicateFact *
  findRequirementPredicateFact(std::string_view definitionPath,
                               std::string_view predicateName,
                               std::string_view sourceText = {}) const override {
    return delegate_.findRequirementPredicateFact(definitionPath,
                                                  predicateName,
                                                  sourceText);
  }

  const primec::SemanticProgram *semanticProgram() const override {
    return &program_;
  }

private:
  primec::SemanticProgram program_;
  primec::SemanticProgramCompileTimeHost delegate_;
  std::string fingerprint_;
};

} // namespace

TEST_CASE("compile-time evaluation facade names every result and fault") {
  CHECK(primec::compileTimeEvaluationResultKindName(
            primec::CompileTimeEvaluationResultKind::Success) == "success");
  CHECK(primec::compileTimeEvaluationResultKindName(
            primec::CompileTimeEvaluationResultKind::UnsatisfiedPredicate) ==
        "unsatisfied_predicate");
  CHECK(primec::compileTimeEvaluationResultKindName(
            primec::CompileTimeEvaluationResultKind::InvalidEvaluation) ==
        "invalid_evaluation");
  CHECK(primec::compileTimeEvaluationResultKindName(
            primec::CompileTimeEvaluationResultKind::DeniedEffect) ==
        "denied_effect");
  CHECK(primec::compileTimeEvaluationResultKindName(
            primec::CompileTimeEvaluationResultKind::BudgetExhausted) ==
        "budget_exhausted");
  CHECK(primec::compileTimeEvaluationResultKindName(
            primec::CompileTimeEvaluationResultKind::
                CacheCorruptOrVersionMismatch) ==
        "cache_corrupt_or_version_mismatch");
  CHECK(primec::compileTimeEvaluationResultKindName(
            primec::CompileTimeEvaluationResultKind::InternalCompilerError) ==
        "internal_compiler_error");

  CHECK(primec::compileTimeEvaluationFaultKindName(
            primec::CompileTimeEvaluationFaultKind::None) == "none");
  CHECK(primec::compileTimeEvaluationFaultKindName(
            primec::CompileTimeEvaluationFaultKind::UnsatisfiedPredicate) ==
        "unsatisfied_predicate");
  CHECK(primec::compileTimeEvaluationFaultKindName(
            primec::CompileTimeEvaluationFaultKind::InvalidEvaluation) ==
        "invalid_evaluation");
  CHECK(primec::compileTimeEvaluationFaultKindName(
            primec::CompileTimeEvaluationFaultKind::DeniedEffect) ==
        "denied_effect");
  CHECK(primec::compileTimeEvaluationFaultKindName(
            primec::CompileTimeEvaluationFaultKind::BudgetExhausted) ==
        "budget_exhausted");
  CHECK(primec::compileTimeEvaluationFaultKindName(
            primec::CompileTimeEvaluationFaultKind::
                CacheCorruptOrVersionMismatch) ==
        "cache_corrupt_or_version_mismatch");
  CHECK(primec::compileTimeEvaluationFaultKindName(
            primec::CompileTimeEvaluationFaultKind::InternalCompilerError) ==
        "internal_compiler_error");
}

TEST_CASE("compile-time evaluation facade formats provenance and results") {
  primec::DenyAllCompileTimeHost host;
  const primec::CompileTimeEvaluationFacade facade(host);

  const auto unsatisfied =
      facade.unsatisfiedPredicate(sampleProvenance(), "trait not available");
  CHECK(unsatisfied.kind ==
        primec::CompileTimeEvaluationResultKind::UnsatisfiedPredicate);
  CHECK(primec::isCompileTimeEvaluationFault(unsatisfied.kind));

  const std::string formatted =
      primec::formatCompileTimeEvaluationResult(unsatisfied);
  CHECK(formatted.find("compile-time evaluation unsatisfied_predicate") !=
        std::string::npos);
  CHECK(formatted.find("fault=unsatisfied_predicate") != std::string::npos);
  CHECK(formatted.find("phase semantic_requirement_evaluation") !=
        std::string::npos);
  CHECK(formatted.find("definition /example/use") != std::string::npos);
  CHECK(formatted.find("predicate /std/meta/has_trait") != std::string::npos);
  CHECK(formatted.find("source example.prime:12:5") != std::string::npos);
  CHECK(formatted.find("trait not available") != std::string::npos);
}

TEST_CASE("compile-time evaluation facade gates effects through the CT host") {
  primec::DenyAllCompileTimeHost denyHost;
  primec::CompileTimeEvaluationFacade deniedFacade(denyHost);
  const auto denied =
      deniedFacade.requireEffect("file_read", sampleProvenance());
  CHECK(denied.kind == primec::CompileTimeEvaluationResultKind::DeniedEffect);
  CHECK(primec::formatCompileTimeEvaluationResult(denied).find(
            "denied compile-time effect: file_read") != std::string::npos);

  AllowOneEffectHost allowHost;
  primec::CompileTimeEvaluationFacade allowedFacade(
      allowHost,
      primec::CompileTimeEvaluationBudget{.maxSteps = 5,
                                          .maxFrames = 2,
                                          .maxUserPredicateCalls = 1});
  const auto allowed =
      allowedFacade.requireEffect("meta_lookup", sampleProvenance());
  CHECK(allowed.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK_FALSE(primec::isCompileTimeEvaluationFault(allowed.kind));
  CHECK(allowed.boolValue);
  CHECK(allowedFacade.budget().maxSteps == 5);
  CHECK(allowHost.describeSemanticFact("trait:Additive") ==
        std::optional<std::string>("trait Additive is available"));
}

TEST_CASE("compiler-hosted CT facade evaluates published facts without backend artifacts") {
  primec::SemanticProgramRequirementPredicateFact fact = makeRequirementFact(
      "/generic/direct",
      "/project/host_predicate",
      "/project/host_predicate<T, 4>()",
      "satisfied",
      "published semantic fact evaluated by compiler-hosted CT facade");
  fact.operands.push_back(makeOperand("type_fact", "i32"));
  fact.operands.push_back(makeOperand("literal_compile_time_argument", "4"));

  primec::DenyAllCompileTimeHost host;
  const primec::CompileTimeEvaluationFacade facade(host);
  static_assert(
      !primec::CompileTimeEvaluationFacade::finalBackendIrAvailable());
  static_assert(!primec::CompileTimeEvaluationFacade::launchesRuntimeVm());

  primec::CompileTimeEvaluationRequest request;
  request.requirementPredicate = &fact;
  const auto result = facade.evaluateRequirementPredicate(request);
  CHECK(result.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(result.boolValue);
  CHECK(result.message.find("compiler-hosted CT facade") !=
        std::string::npos);
  CHECK(result.provenance.definitionPath == "/generic/direct");
  CHECK(result.provenance.predicatePath == "/project/host_predicate");

  primec::CompileTimeCallablePrepareRequest prepareRequest;
  prepareRequest.requirementPredicate = &fact;
  const auto prepared = primec::prepareCompileTimeCallable(host, prepareRequest);
  REQUIRE(prepared.prepared());
  CHECK_FALSE(primec::CompileTimePreparedCallable::requiresFinalBackendIr());
  CHECK_FALSE(primec::CompileTimePreparedCallable::launchesRuntimeVm());
  CHECK(prepared.callable.definitionPath == "/generic/direct");
  REQUIRE(prepared.callable.operands.size() == 2);
  CHECK(prepared.callable.operands[0].kind == "type_fact");
  CHECK(prepared.callable.operands[1].kind ==
        "literal_compile_time_argument");
}

TEST_CASE("compile-time value predicates use shared VM kernel numeric API") {
  primec::SemanticProgram program;
  auto trueFact = makeRequirementFact(
      "/generic/kernel_true",
      "/std/meta/value_greater",
      "/std/meta/value_greater<4, 0>()",
      "unsatisfied",
      "stale published outcome should not bypass kernel");
  trueFact.operands.push_back(
      makeOperand("literal_compile_time_argument", "4"));
  trueFact.operands.push_back(
      makeOperand("literal_compile_time_argument", "0"));
  addRequirementFact(program, std::move(trueFact));

  auto falseFact = makeRequirementFact(
      "/generic/kernel_false",
      "/std/meta/value_less_equal",
      "/std/meta/value_less_equal<7, 3>()",
      "satisfied",
      "stale published outcome should not bypass kernel");
  falseFact.operands.push_back(
      makeOperand("literal_compile_time_argument", "7"));
  falseFact.operands.push_back(
      makeOperand("literal_compile_time_argument", "3"));
  addRequirementFact(program, std::move(falseFact));

  const primec::SemanticProgramCompileTimeHost host(program);
  const primec::CompileTimeEvaluationFacade facade(host);

  primec::CompileTimeEvaluationRequest trueRequest;
  trueRequest.definitionPath = "/generic/kernel_true";
  trueRequest.predicateName = "/std/meta/value_greater";
  const auto trueResult = facade.evaluateRequirementPredicate(trueRequest);
  CHECK(trueResult.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(trueResult.boolValue);
  CHECK(trueResult.message == "value predicate satisfied: 4 > 0");

  primec::CompileTimeEvaluationRequest falseRequest;
  falseRequest.definitionPath = "/generic/kernel_false";
  falseRequest.predicateName = "/std/meta/value_less_equal";
  const auto falseResult = facade.evaluateRequirementPredicate(falseRequest);
  CHECK(falseResult.kind ==
        primec::CompileTimeEvaluationResultKind::UnsatisfiedPredicate);
  CHECK_FALSE(falseResult.boolValue);
  CHECK(falseResult.message == "value predicate failed: 7 <= 3");

  primec::IrInstruction inst;
  inst.op = primec::IrOpcode::CmpGtU64;
  std::vector<std::uint64_t> stack = {4, 0};
  std::string error;
  CHECK(primec::vm_kernel::executePureNumericOpcode(inst, stack, error) ==
        primec::vm_kernel::PureOpcodeResult::Continue);
  REQUIRE(stack.size() == 1);
  CHECK(stack.back() == 1);
  CHECK(error.empty());
}

TEST_CASE("compile-time VM facade stays source locked to compiler-host boundary") {
  const std::filesystem::path repoRoot = repoRootPath();
  const std::vector<std::filesystem::path> boundarySources = {
      repoRoot / "compiler" / "syntax" / "include" / "primec" / "frontend" /
          "CompileTimeEvaluation.h",
      repoRoot / "compiler" / "syntax" / "include" / "primec" / "frontend" /
          "CompileTimeCallable.h",
      repoRoot / "compiler" / "syntax" / "src" / "frontend" / "CompileTimeEvaluation.cpp",
      repoRoot / "compiler" / "syntax" / "src" / "frontend" / "CompileTimeCallable.cpp",
  };
  const std::vector<std::string_view> forbiddenFinalArtifacts = {
      "primevm_main",
      "primec/runtime/Vm.h",
      "IrPreparation",
      "IrToCpp",
      "NativeEmitter",
      "WasmEmitter",
      "GlslEmitter",
      "prepareIrModule",
      "emitCpp",
      "emitNative",
      "executeVm(",
      "executeVmKernel(",
  };

  for (const auto &sourcePath : boundarySources) {
    REQUIRE(std::filesystem::exists(sourcePath));
    const std::string source = readSourceFile(sourcePath);
    CAPTURE(sourcePath.string());
    CHECK(source.find("CompileTimeHost") != std::string::npos);
    for (const std::string_view forbidden : forbiddenFinalArtifacts) {
      CHECK(source.find(forbidden) == std::string::npos);
    }
  }

  const std::string compileTimeSource =
      readSourceFile(repoRoot / "compiler" / "syntax" / "src" / "frontend" /
                     "CompileTimeEvaluation.cpp") +
      readSourceFile(repoRoot / "compiler" / "syntax" / "src" / "frontend" /
                     "CompileTimeEvaluationFileLocal.h");
  const std::string kernelBoundaryHeader = readSourceFile(
      repoRoot / "runtime" / "vm" / "include" / "primec" / "runtime" / "VmKernelBoundary.h");
  CHECK(compileTimeSource.find("#include \"primec/runtime/VmKernelBoundary.h\"") !=
        std::string::npos);
  CHECK(compileTimeSource.find("executePureNumericOpcode(") !=
        std::string::npos);
  CHECK(kernelBoundaryHeader.find("executePureNumericOpcode(") !=
        std::string::npos);
  CHECK(kernelBoundaryHeader.find("primec/runtime/Vm.h") == std::string::npos);

  const std::string supportCmake =
      readSourceFile(repoRoot / "compiler" / "support" / "CMakeLists.txt");
  const std::string frontendCmake =
      readSourceFile(repoRoot / "compiler" / "syntax" / "CMakeLists.txt");
  const std::string unitTargetsCmake = readSourceFile(repoRoot / "tests" / "UnitTargets.cmake");
  CHECK(supportCmake.find("runtime/vm/src/VmKernelBoundary.cpp") != std::string::npos);
  CHECK(frontendCmake.find("CompileTimeEvaluation.cpp") != std::string::npos);
  CHECK(frontendCmake.find("CompileTimeCallable.cpp") != std::string::npos);
  CHECK(unitTargetsCmake.find("target_link_libraries(PrimeStruct_compile_time_tests "
                              "PRIVATE primec_frontend_lib)") != std::string::npos);
  CHECK(unitTargetsCmake.find("target_link_libraries(PrimeStruct_compile_time_tests "
                              "PRIVATE primec_runtime_lib)") == std::string::npos);
  CHECK(unitTargetsCmake.find("target_link_libraries(PrimeStruct_compile_time_tests "
                              "PRIVATE primec_backend_emitters_lib)") == std::string::npos);
}

TEST_CASE("semantic CT host gates effects on phase-qualified metadata") {
  primec::SemanticProgram program;
  addRequirementFact(program, makeRequirementFact(
      "/generic/runtime",
      "/project/effectful",
      "/project/effectful()",
      "satisfied",
      "runtime effect metadata only"));

  auto compileTimeFact = makeRequirementFact("/generic/compiletime",
                                             "/project/effectful",
                                             "/project/effectful()",
                                             "satisfied",
                                             "compile-time effect allowed");
  compileTimeFact.compileTimeEffects.push_back("file_read");
  addRequirementFact(program, std::move(compileTimeFact));

  const primec::SemanticProgramCompileTimeHost host(program);
  const primec::CompileTimeEvaluationFacade facade(host);

  auto provenance = sampleProvenance();
  provenance.definitionPath = "/generic/runtime";
  const auto runtimeOnly = facade.requireEffect("file_read", provenance);
  CHECK(runtimeOnly.kind ==
        primec::CompileTimeEvaluationResultKind::DeniedEffect);

  provenance.definitionPath = "/generic/missing";
  const auto wrongDefinition = facade.requireEffect("file_read", provenance);
  CHECK(wrongDefinition.kind ==
        primec::CompileTimeEvaluationResultKind::DeniedEffect);

  provenance.definitionPath = "/generic/compiletime";
  const auto allowed = facade.requireEffect("file_read", provenance);
  CHECK(allowed.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(allowed.boolValue);
}

TEST_CASE("compile-time evaluation facade reports stable non-success categories") {
  primec::DenyAllCompileTimeHost host;
  const primec::CompileTimeEvaluationFacade facade(host);

  CHECK(facade.invalidEvaluation(sampleProvenance(), "unsupported runtime value").kind ==
        primec::CompileTimeEvaluationResultKind::InvalidEvaluation);
  CHECK(facade.budgetExhausted(sampleProvenance(), "step budget exhausted").kind ==
        primec::CompileTimeEvaluationResultKind::BudgetExhausted);
  CHECK(facade.internalCompilerError(sampleProvenance(), "missing semantic product").kind ==
        primec::CompileTimeEvaluationResultKind::InternalCompilerError);
}

TEST_CASE("compile-time evaluation facade wraps published requirement facts") {
  primec::SemanticProgramRequirementPredicateFact fact;
  fact.definitionPath = "/example/use";
  fact.predicateKind = "predicate_call";
  fact.predicateName = "/std/meta/has_trait";
  fact.sourceText = "require(meta.has_trait<T>(Additive))";
  fact.evaluationOutcome = "unsatisfied";
  fact.evaluationDiagnostic = "trait Additive is absent";
  fact.sourceLine = 7;
  fact.sourceColumn = 3;
  fact.semanticNodeId = 42;
  fact.provenanceHandle = 99;

  primec::DenyAllCompileTimeHost host;
  primec::CompileTimeEvaluationFacade facade(host);
  CHECK_FALSE(primec::CompileTimeEvaluationFacade::finalBackendIrAvailable());
  CHECK_FALSE(primec::CompileTimeEvaluationFacade::launchesRuntimeVm());

  primec::CompileTimeEvaluationRequest request;
  request.requirementPredicate = &fact;
  const auto result = facade.evaluateRequirementPredicate(request);
  CHECK(result.kind ==
        primec::CompileTimeEvaluationResultKind::UnsatisfiedPredicate);
  CHECK(result.provenance.semanticNodeId == 42);
  CHECK(result.provenance.provenanceHandle == 99);

  const std::string formatted =
      primec::formatCompileTimeEvaluationResult(result);
  CHECK(formatted.find("source_text \"require(meta.has_trait<T>(Additive))\"") !=
        std::string::npos);
  CHECK(formatted.find("semantic_node_id 42") != std::string::npos);
  CHECK(formatted.find("provenance_handle 99") != std::string::npos);
  CHECK(formatted.find("trait Additive is absent") != std::string::npos);
}

TEST_CASE("compile-time evaluation rejects stale or missing requirementPredicateFacts") {
  auto publishFirstFact = [](primec::SemanticProgram &program) {
    primec::SemanticProgramModuleResolvedArtifacts artifacts;
    artifacts.identity.moduleKey = "/generic/user";
    artifacts.requirementPredicateFactIndices.push_back(0);
    program.moduleResolvedArtifacts.push_back(std::move(artifacts));
  };

  primec::SemanticProgram missingProgram = makeBudgetProgram();
  missingProgram.moduleResolvedArtifacts.emplace_back();
  const primec::SemanticProgramCompileTimeHost missingHost(missingProgram);
  const primec::CompileTimeEvaluationFacade missingFacade(missingHost);
  primec::CompileTimeEvaluationRequest missingRequest;
  missingRequest.definitionPath = "/generic/user";
  missingRequest.predicateName = "/project/is_small";
  missingRequest.sourceText = "/project/is_small<N>()";
  const auto missing = missingFacade.evaluateRequirementPredicate(missingRequest);
  CHECK(missing.kind ==
        primec::CompileTimeEvaluationResultKind::InternalCompilerError);
  CHECK(missing.message.find(
            "missing semantic-product requirementPredicateFacts fact") !=
        std::string::npos);
  CHECK(missing.message.find("predicate /project/is_small") !=
        std::string::npos);
  CHECK(missing.message.rfind("internal compiler error (please report it): ", 0) == 0);

  primec::SemanticProgram staleCallableProgram = makeBudgetProgram();
  publishFirstFact(staleCallableProgram);
  const primec::SemanticProgramCompileTimeHost staleCallableHost(
      staleCallableProgram);
  const primec::CompileTimeEvaluationFacade staleCallableFacade(
      staleCallableHost);
  primec::CompileTimeEvaluationRequest staleCallableRequest;
  staleCallableRequest.requirementPredicate =
      &staleCallableProgram.requirementPredicateFacts.front();
  staleCallableRequest.definitionPath = "/generic/other";
  staleCallableRequest.predicateName = "/project/is_small";
  staleCallableRequest.sourceText = "/project/is_small<N>()";
  const auto staleCallable =
      staleCallableFacade.evaluateRequirementPredicate(staleCallableRequest);
  CHECK(staleCallable.kind ==
        primec::CompileTimeEvaluationResultKind::InternalCompilerError);
  CHECK(staleCallable.message.find(
            "stale semantic-product requirementPredicateFacts callable "
            "identity") != std::string::npos);

  primec::SemanticProgram staleArgumentProgram = makeBudgetProgram();
  publishFirstFact(staleArgumentProgram);
  const primec::SemanticProgramCompileTimeHost staleArgumentHost(
      staleArgumentProgram);
  const primec::CompileTimeEvaluationFacade staleArgumentFacade(
      staleArgumentHost);
  primec::CompileTimeEvaluationRequest staleArgumentRequest;
  staleArgumentRequest.requirementPredicate =
      &staleArgumentProgram.requirementPredicateFacts.front();
  staleArgumentRequest.definitionPath = "/generic/user";
  staleArgumentRequest.predicateName = "/project/is_small";
  staleArgumentRequest.sourceText = "/project/is_small<Other>()";
  const auto staleArgument =
      staleArgumentFacade.evaluateRequirementPredicate(staleArgumentRequest);
  CHECK(staleArgument.kind ==
        primec::CompileTimeEvaluationResultKind::InternalCompilerError);
  CHECK(staleArgument.message.find(
            "stale semantic-product requirementPredicateFacts argument "
            "identity") != std::string::npos);

  primec::SemanticProgram incompleteProgram = makeBudgetProgram();
  publishFirstFact(incompleteProgram);
  incompleteProgram.requirementPredicateFacts.front().predicateNameId =
      primec::InvalidSymbolId;
  const primec::SemanticProgramCompileTimeHost incompleteHost(
      incompleteProgram);
  const primec::CompileTimeEvaluationFacade incompleteFacade(incompleteHost);
  primec::CompileTimeEvaluationRequest incompleteRequest;
  incompleteRequest.requirementPredicate =
      &incompleteProgram.requirementPredicateFacts.front();
  incompleteRequest.definitionPath = "/generic/user";
  incompleteRequest.predicateName = "/project/is_small";
  incompleteRequest.sourceText = "/project/is_small<N>()";
  const auto incomplete =
      incompleteFacade.evaluateRequirementPredicate(incompleteRequest);
  CHECK(incomplete.kind ==
        primec::CompileTimeEvaluationResultKind::InternalCompilerError);
  CHECK(incomplete.message.find(
            "missing semantic-product requirementPredicateFacts predicateName "
            "id") != std::string::npos);
  CHECK(incomplete.message.rfind("internal compiler error (please report it): ", 0) == 0);
}

TEST_CASE("compile-time evaluation facade enforces deterministic budgets") {
  const primec::SemanticProgram program = makeBudgetProgram();
  const primec::SemanticProgramCompileTimeHost host(program);
  const primec::CompileTimeEvaluationFacade facade(host);

  auto makeRequest = [] {
    primec::CompileTimeEvaluationRequest request;
    request.definitionPath = "/generic/user";
    request.predicateName = "/project/is_small";
    return request;
  };

  CHECK(facade.evaluateRequirementPredicate(makeRequest()).kind ==
        primec::CompileTimeEvaluationResultKind::Success);

  auto stepRequest = makeRequest();
  stepRequest.budget.maxSteps = 1;
  const auto stepResult = facade.evaluateRequirementPredicate(stepRequest);
  CHECK(stepResult.kind ==
        primec::CompileTimeEvaluationResultKind::BudgetExhausted);
  CHECK(stepResult.message.find("evaluator step budget exceeded") !=
        std::string::npos);

  auto userRequest = makeRequest();
  userRequest.budget.maxUserPredicateCalls = 0;
  const auto userResult = facade.evaluateRequirementPredicate(userRequest);
  CHECK(userResult.kind ==
        primec::CompileTimeEvaluationResultKind::BudgetExhausted);
  CHECK(userResult.message.find("user predicate call budget exceeded") !=
        std::string::npos);

  auto valueRequest = makeRequest();
  valueRequest.budget.maxValueBytes = 4;
  const auto valueResult = facade.evaluateRequirementPredicate(valueRequest);
  CHECK(valueResult.kind ==
        primec::CompileTimeEvaluationResultKind::BudgetExhausted);
  CHECK(valueResult.message.find("value storage budget exceeded") !=
        std::string::npos);

  auto storageRequest = makeRequest();
  storageRequest.budget.maxStorageBytes = 4;
  const auto storageResult =
      facade.evaluateRequirementPredicate(storageRequest);
  CHECK(storageResult.kind ==
        primec::CompileTimeEvaluationResultKind::BudgetExhausted);
  CHECK(storageResult.message.find("storage byte budget exceeded") !=
        std::string::npos);

  auto hostRequest = makeRequest();
  hostRequest.budget.maxHostBytes = 4;
  const auto hostResult = facade.evaluateRequirementPredicate(hostRequest);
  CHECK(hostResult.kind ==
        primec::CompileTimeEvaluationResultKind::BudgetExhausted);
  CHECK(hostResult.message.find("host byte budget exceeded") !=
        std::string::npos);

  auto diagnosticRequest = makeRequest();
  diagnosticRequest.budget.maxDiagnosticBytes = 4;
  const auto diagnosticResult =
      facade.evaluateRequirementPredicate(diagnosticRequest);
  CHECK(diagnosticResult.kind ==
        primec::CompileTimeEvaluationResultKind::BudgetExhausted);
  CHECK(diagnosticResult.message.find("diagnostic payload budget exceeded") !=
        std::string::npos);

  auto provenanceRequest = makeRequest();
  provenanceRequest.budget.maxProvenanceBytes = 4;
  const auto provenanceResult =
      facade.evaluateRequirementPredicate(provenanceRequest);
  CHECK(provenanceResult.kind ==
        primec::CompileTimeEvaluationResultKind::BudgetExhausted);
  CHECK(provenanceResult.message.find("provenance payload budget exceeded") !=
        std::string::npos);
}

TEST_CASE("compile-time budget exhaustion diagnostics include provenance") {
  const primec::SemanticProgram program = makeBudgetProgram();
  const primec::SemanticProgramCompileTimeHost host(program);
  const primec::CompileTimeEvaluationFacade facade(host);

  primec::CompileTimeEvaluationRequest request;
  request.definitionPath = "/generic/user";
  request.predicateName = "/project/is_small";
  request.budget.maxSteps = 1;

  const auto result = facade.evaluateRequirementPredicate(request);
  REQUIRE(result.kind ==
          primec::CompileTimeEvaluationResultKind::BudgetExhausted);
  CHECK(result.fault == primec::CompileTimeEvaluationFaultKind::BudgetExhausted);
  CHECK(result.message.find("evaluator step budget exceeded") !=
        std::string::npos);

  const std::string formatted =
      primec::formatCompileTimeEvaluationResult(result);
  CHECK(formatted.find("compile-time evaluation budget_exhausted") !=
        std::string::npos);
  CHECK(formatted.find("predicate /project/is_small") != std::string::npos);
  CHECK(formatted.find("source_text \"/project/is_small<N>()\"") !=
        std::string::npos);
  CHECK(formatted.find("semantic_node_id 77") != std::string::npos);
  CHECK(formatted.find("provenance_handle 88") != std::string::npos);
}

TEST_CASE("compile-time evaluation facade reuses deterministic cache results") {
  const primec::SemanticProgram program = makeBudgetProgram();
  const primec::SemanticProgramCompileTimeHost host(program);
  primec::CompileTimeEvaluationCache cache;
  const primec::CompileTimeEvaluationFacade facade(host, {}, &cache);

  auto makeRequest = [] {
    primec::CompileTimeEvaluationRequest request;
    request.definitionPath = "/generic/user";
    request.predicateName = "/project/is_small";
    return request;
  };

  const auto first = facade.evaluateRequirementPredicate(makeRequest());
  CHECK(first.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(cache.missCount == 1);
  CHECK(cache.storeCount == 1);
  CHECK(cache.hitCount == 0);

  const auto second = facade.evaluateRequirementPredicate(makeRequest());
  CHECK(second.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(second.message == first.message);
  CHECK(cache.missCount == 1);
  CHECK(cache.storeCount == 1);
  CHECK(cache.hitCount == 1);

  auto uncachedRequest = makeRequest();
  uncachedRequest.enableCacheReuse = false;
  const auto uncached = facade.evaluateRequirementPredicate(uncachedRequest);
  CHECK(uncached.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(uncached.message == first.message);
  CHECK(cache.missCount == 1);
  CHECK(cache.storeCount == 1);
  CHECK(cache.hitCount == 1);
}

TEST_CASE("compile-time evaluation cache keys include invalidation material") {
  const primec::CompileTimeEvaluationBudget budget;
  const primec::SemanticProgram baseProgram = makeCacheProgram();
  const FingerprintedSemanticHost baseHost(baseProgram, "host-a");
  const auto baseKey = primec::buildCompileTimeEvaluationCacheKey(
      baseHost,
      baseHost.semanticProgram(),
      baseHost.semanticProgram()->requirementPredicateFacts.front(),
      budget,
      "policy-a");
  CHECK(baseKey.material.find("activeCompileTimeEffect=9:file_read") !=
        std::string::npos);
  CHECK(baseKey.material.find("hostServiceFingerprint.file_read=6:host-a") !=
        std::string::npos);
  CHECK(baseKey.material.find("budget.maxSteps=5:10000") !=
        std::string::npos);

  primec::SemanticProgram reorderedImports = baseProgram;
  reorderedImports.sourceImports = {"/project/a", "/project/b"};
  const FingerprintedSemanticHost reorderedHost(reorderedImports, "host-a");
  const auto reorderedKey = primec::buildCompileTimeEvaluationCacheKey(
      reorderedHost,
      reorderedHost.semanticProgram(),
      reorderedHost.semanticProgram()->requirementPredicateFacts.front(),
      budget,
      "policy-a");
  CHECK(reorderedKey.digest == baseKey.digest);

  primec::SemanticProgram changedArgument = baseProgram;
  changedArgument.requirementPredicateFacts.front().operands.front().text =
      "67890";
  changedArgument.requirementPredicateFacts.front()
      .operands.front()
      .stableHandle = "literal_compile_time_argument:67890";
  internRequirementFact(changedArgument,
                        changedArgument.requirementPredicateFacts.front());
  const FingerprintedSemanticHost changedArgumentHost(changedArgument,
                                                     "host-a");
  CHECK(primec::buildCompileTimeEvaluationCacheKey(
            changedArgumentHost,
            changedArgumentHost.semanticProgram(),
            changedArgumentHost.semanticProgram()
                ->requirementPredicateFacts.front(),
            budget,
            "policy-a")
            .digest != baseKey.digest);

  primec::SemanticProgram changedImports = baseProgram;
  changedImports.imports.push_back("/project/extra");
  const FingerprintedSemanticHost changedImportsHost(changedImports, "host-a");
  CHECK(primec::buildCompileTimeEvaluationCacheKey(
            changedImportsHost,
            changedImportsHost.semanticProgram(),
            changedImportsHost.semanticProgram()
                ->requirementPredicateFacts.front(),
            budget,
            "policy-a")
            .digest != baseKey.digest);

  primec::SemanticProgram changedFact = baseProgram;
  changedFact.requirementPredicateFacts.front().evaluationDiagnostic =
      "changed diagnostic";
  internRequirementFact(changedFact, changedFact.requirementPredicateFacts.front());
  const FingerprintedSemanticHost changedFactHost(changedFact, "host-a");
  CHECK(primec::buildCompileTimeEvaluationCacheKey(
            changedFactHost,
            changedFactHost.semanticProgram(),
            changedFactHost.semanticProgram()->requirementPredicateFacts.front(),
            budget,
            "policy-a")
            .digest != baseKey.digest);

  primec::SemanticProgram changedEffects = baseProgram;
  addCompileTimeEffect(changedEffects,
                       changedEffects.requirementPredicateFacts.front(),
                       "net_read");
  const FingerprintedSemanticHost changedEffectsHost(changedEffects, "host-a");
  CHECK(primec::buildCompileTimeEvaluationCacheKey(
            changedEffectsHost,
            changedEffectsHost.semanticProgram(),
            changedEffectsHost.semanticProgram()
                ->requirementPredicateFacts.front(),
            budget,
            "policy-a")
            .digest != baseKey.digest);

  const FingerprintedSemanticHost changedFingerprintHost(baseProgram, "host-b");
  CHECK(primec::buildCompileTimeEvaluationCacheKey(
            changedFingerprintHost,
            changedFingerprintHost.semanticProgram(),
            changedFingerprintHost.semanticProgram()
                ->requirementPredicateFacts.front(),
            budget,
            "policy-a")
            .digest != baseKey.digest);

  auto changedBudget = budget;
  changedBudget.maxSteps = 9999;
  CHECK(primec::buildCompileTimeEvaluationCacheKey(
            baseHost,
            baseHost.semanticProgram(),
            baseHost.semanticProgram()->requirementPredicateFacts.front(),
            changedBudget,
            "policy-a")
            .digest != baseKey.digest);

  CHECK(primec::buildCompileTimeEvaluationCacheKey(
            baseHost,
            baseHost.semanticProgram(),
            baseHost.semanticProgram()->requirementPredicateFacts.front(),
            budget,
            "policy-b")
            .digest != baseKey.digest);

  primec::SemanticProgram changedVersion = baseProgram;
  changedVersion.contractVersion = primec::SemanticProductContractVersionCurrent + 1;
  const FingerprintedSemanticHost changedVersionHost(changedVersion, "host-a");
  CHECK(primec::buildCompileTimeEvaluationCacheKey(
            changedVersionHost,
            changedVersionHost.semanticProgram(),
            changedVersionHost.semanticProgram()
                ->requirementPredicateFacts.front(),
            budget,
            "policy-a")
            .digest != baseKey.digest);
}

TEST_CASE("compile-time evaluation cache rejects corrupt entries") {
  const primec::SemanticProgram program = makeBudgetProgram();
  const primec::SemanticProgramCompileTimeHost host(program);
  primec::CompileTimeEvaluationCache cache;

  const primec::CompileTimeEvaluationBudget budget;
  const auto key = primec::buildCompileTimeEvaluationCacheKey(
      host,
      &program,
      program.requirementPredicateFacts.front(),
      budget,
      {});
  primec::CompileTimeEvaluationCacheEntry entry;
  entry.key = key;
  entry.key.material = "corrupt";
  entry.semanticProductContractVersion = program.contractVersion;
  entry.evaluatorPolicyVersion = "primestruct-ct-evaluator-v1";
  cache.entries[key.digest] = std::move(entry);

  const primec::CompileTimeEvaluationFacade facade(host, {}, &cache);
  primec::CompileTimeEvaluationRequest request;
  request.definitionPath = "/generic/user";
  request.predicateName = "/project/is_small";
  const auto result = facade.evaluateRequirementPredicate(request);
  CHECK(result.kind ==
        primec::CompileTimeEvaluationResultKind::CacheCorruptOrVersionMismatch);
  CHECK(result.fault ==
        primec::CompileTimeEvaluationFaultKind::CacheCorruptOrVersionMismatch);
  CHECK(result.message.find("cache corrupt or version mismatch") !=
        std::string::npos);
  CHECK(cache.corruptOrVersionMismatchCount == 1);
  CHECK(cache.hitCount == 0);
}

TEST_CASE("semantic CT host answers canonical builtin meta predicate facts") {
  const primec::SemanticProgram program = makeRequirementProgram();
  const primec::SemanticProgramCompileTimeHost host(program);
  const primec::CompileTimeEvaluationFacade facade(host);

  CHECK(host.describeSemanticFact("requirement_predicate_count") ==
        std::optional<std::string>("4"));
  CHECK(host.describeSemanticFact(
            "requirement_predicate:/std/meta/has_trait") ==
        std::optional<std::string>("1"));

  primec::CompileTimeEvaluationRequest typeRequest;
  typeRequest.definitionPath = "/generic/same";
  typeRequest.predicateName = "/std/meta/type_equals";
  typeRequest.sourceText = "/std/meta/type_equals<i32, i32>()";
  const auto typeResult = facade.evaluateRequirementPredicate(typeRequest);
  CHECK(typeResult.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(typeResult.boolValue);
  CHECK(typeResult.provenance.predicatePath == "/std/meta/type_equals");
  CHECK(typeResult.message == "types are equal: i32");

  primec::CompileTimeEvaluationRequest traitRequest;
  traitRequest.definitionPath = "/generic/add";
  traitRequest.predicateName = "/std/meta/has_trait";
  const auto traitResult = facade.evaluateRequirementPredicate(traitRequest);
  CHECK(traitResult.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(traitResult.message.find("Additive") != std::string::npos);
}

TEST_CASE("compile-time evaluation facade distinguishes predicate conformance outcomes") {
  const primec::SemanticProgram program = makePredicateConformanceProgram();
  const primec::SemanticProgramCompileTimeHost host(program);
  const primec::CompileTimeEvaluationFacade facade(host);

  auto evaluate = [&](std::string definitionPath, std::string predicateName) {
    primec::CompileTimeEvaluationRequest request;
    request.definitionPath = std::move(definitionPath);
    request.predicateName = std::move(predicateName);
    return facade.evaluateRequirementPredicate(request);
  };

  const auto builtinTrue =
      evaluate("/generic/value_true", "/std/meta/value_greater");
  CHECK(builtinTrue.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(builtinTrue.fault == primec::CompileTimeEvaluationFaultKind::None);
  CHECK(builtinTrue.boolValue);
  CHECK(builtinTrue.message == "value predicate satisfied: 4 > 0");

  const auto builtinFalse =
      evaluate("/generic/value_false", "/std/meta/value_less");
  CHECK(builtinFalse.kind ==
        primec::CompileTimeEvaluationResultKind::UnsatisfiedPredicate);
  CHECK(builtinFalse.fault ==
        primec::CompileTimeEvaluationFaultKind::UnsatisfiedPredicate);
  CHECK_FALSE(builtinFalse.boolValue);
  CHECK(builtinFalse.message == "value predicate failed: 5 < 4");
  CHECK(primec::formatCompileTimeEvaluationResult(builtinFalse)
            .find("compile-time evaluation unsatisfied_predicate") !=
        std::string::npos);

  const auto builtinInvalid =
      evaluate("/generic/value_invalid", "/std/meta/value_greater");
  CHECK(builtinInvalid.kind ==
        primec::CompileTimeEvaluationResultKind::InvalidEvaluation);
  CHECK(builtinInvalid.fault ==
        primec::CompileTimeEvaluationFaultKind::InvalidEvaluation);
  CHECK_FALSE(builtinInvalid.boolValue);
  CHECK(builtinInvalid.message.find("non-constant value operand") !=
        std::string::npos);

  const auto userTrue = evaluate("/generic/user_true", "/project/is_small");
  CHECK(userTrue.kind == primec::CompileTimeEvaluationResultKind::Success);
  CHECK(userTrue.boolValue);
  CHECK(userTrue.message == "user predicate returned true");

  const auto userFalse =
      evaluate("/generic/user_false", "/project/is_supported");
  CHECK(userFalse.kind ==
        primec::CompileTimeEvaluationResultKind::UnsatisfiedPredicate);
  CHECK(userFalse.fault ==
        primec::CompileTimeEvaluationFaultKind::UnsatisfiedPredicate);
  CHECK_FALSE(userFalse.boolValue);
  CHECK(userFalse.message == "user predicate returned false");

  const auto userInvalid =
      evaluate("/generic/user_invalid", "/project/runtime_body");
  CHECK(userInvalid.kind ==
        primec::CompileTimeEvaluationResultKind::InvalidEvaluation);
  CHECK(userInvalid.fault ==
        primec::CompileTimeEvaluationFaultKind::InvalidEvaluation);
  CHECK_FALSE(userInvalid.boolValue);
  CHECK(userInvalid.message.find("unsupported pure user requirement predicate "
                                 "body") != std::string::npos);
  CHECK(primec::formatCompileTimeEvaluationResult(userInvalid)
            .find("predicate /project/runtime_body") != std::string::npos);
}

TEST_CASE("semantic CT host preserves visibility and invalid meta diagnostics") {
  const primec::SemanticProgram program = makeRequirementProgram();
  const primec::SemanticProgramCompileTimeHost host(program);
  const primec::CompileTimeEvaluationFacade facade(host);

  primec::CompileTimeEvaluationRequest fieldRequest;
  fieldRequest.definitionPath = "/generic/field";
  fieldRequest.predicateName = "/std/meta/has_field";
  const auto fieldResult = facade.evaluateRequirementPredicate(fieldRequest);
  CHECK(fieldResult.kind ==
        primec::CompileTimeEvaluationResultKind::UnsatisfiedPredicate);
  CHECK_FALSE(fieldResult.boolValue);
  CHECK(fieldResult.message.find("no visible field named secret") !=
        std::string::npos);

  primec::CompileTimeEvaluationRequest invalidRequest;
  invalidRequest.definitionPath = "/generic/bad";
  invalidRequest.predicateName = "/std/meta/unknown_predicate";
  const auto invalidResult = facade.evaluateRequirementPredicate(invalidRequest);
  CHECK(invalidResult.kind ==
        primec::CompileTimeEvaluationResultKind::InvalidEvaluation);
  CHECK(invalidResult.message.find("unknown requirement predicate") !=
        std::string::npos);

  primec::CompileTimeEvaluationRequest missingRequest;
  missingRequest.definitionPath = "/generic/missing";
  missingRequest.predicateName = "/std/meta/type_equals";
  missingRequest.provenance = sampleProvenance();
  const auto missingResult = facade.evaluateRequirementPredicate(missingRequest);
  CHECK(missingResult.kind ==
        primec::CompileTimeEvaluationResultKind::InternalCompilerError);
  CHECK(missingResult.message.find(
            "requires a published predicate fact for /std/meta/type_equals") !=
        std::string::npos);
}

TEST_SUITE_END();
