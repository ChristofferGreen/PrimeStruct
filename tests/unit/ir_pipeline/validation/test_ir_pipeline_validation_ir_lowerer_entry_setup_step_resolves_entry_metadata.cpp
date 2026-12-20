#include "tests/support/HirForLowering.h"
#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer entry setup step resolves entry metadata") {
  primec::Program program;
  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  program.definitions.push_back(entryDef);

  primec::ir_lowerer::HirDefinitionPtr resolvedEntry = nullptr;
  uint64_t entryEffectMask = 0;
  uint64_t entryCapabilityMask = 0;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerEntrySetup(program,
                                               "/main",
                                               {"io_out"},
                                               {"io_err"},
                                               primec::IrValidationTarget::Native,
                                               resolvedEntry,
                                               entryEffectMask,
                                               entryCapabilityMask,
                                               error));
  CHECK(error.empty());
  REQUIRE(resolvedEntry != nullptr);
  CHECK(resolvedEntry->fullPath == "/main");
  CHECK(entryEffectMask == primec::EffectIoErr);
  CHECK(entryCapabilityMask == primec::EffectIoErr);
}

TEST_CASE("ir lowerer entry setup step rejects missing entry") {
  primec::Program program;
  primec::Definition helperDef;
  helperDef.fullPath = "/helper";
  program.definitions.push_back(helperDef);

  primec::ir_lowerer::HirDefinitionPtr resolvedEntry = nullptr;
  uint64_t entryEffectMask = 123;
  uint64_t entryCapabilityMask = 456;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerEntrySetup(program,
                                                     "/main",
                                                     {"io_out"},
                                                     {"io_err"},
                                                     primec::IrValidationTarget::Native,
                                                     resolvedEntry,
                                                     entryEffectMask,
                                                     entryCapabilityMask,
                                                     error));
  CHECK(error == "native backend requires entry definition /main");
  CHECK(resolvedEntry == nullptr);
  CHECK(entryEffectMask == 0);
  CHECK(entryCapabilityMask == 0);
}

TEST_CASE("ir lowerer entry setup step rejects published software numeric preflight facts") {
  primec::Program program;
  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  program.definitions.push_back(entryDef);

  primec::SemanticProgram semanticProgram;
  semanticProgram.entryPath = "/main";
  semanticProgram.publishedLowererPreflightFacts.firstSoftwareNumericTypeId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "decimal");

  primec::ir_lowerer::HirDefinitionPtr resolvedEntry = nullptr;
  uint64_t entryEffectMask = 0;
  uint64_t entryCapabilityMask = 0;
  std::string error;
  const HirCallTargetsScope hirScope29(semanticProgram);
  CHECK_FALSE(primec::ir_lowerer::runLowerEntrySetup(program,
                                                     "/main",
                                                     {"io_out"},
                                                     {"io_err"},
                                                     primec::IrValidationTarget::Native,
                                                     resolvedEntry,
                                                     entryEffectMask,
                                                     entryCapabilityMask,
                                                     error));
  CHECK(error == "native backend does not support software numeric types: decimal");
}

TEST_CASE("ir lowerer rejects missing semantic-product lowerer preflight software numeric ids") {
  primec::Program program;
  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  program.definitions.push_back(entryDef);

  primec::SemanticProgram semanticProgram;
  semanticProgram.entryPath = "/main";
  semanticProgram.publishedLowererPreflightFacts.hasSoftwareNumericType = true;

  primec::ir_lowerer::HirDefinitionPtr resolvedEntry = nullptr;
  uint64_t entryEffectMask = 0;
  uint64_t entryCapabilityMask = 0;
  std::string error;
  const HirCallTargetsScope hirScope30(semanticProgram);
  CHECK_FALSE(primec::ir_lowerer::runLowerEntrySetup(program,
                                                     "/main",
                                                     {"io_out"},
                                                     {"io_err"},
                                                     primec::IrValidationTarget::Native,
                                                     resolvedEntry,
                                                     entryEffectMask,
                                                     entryCapabilityMask,
                                                     error));
  CHECK(error == "missing semantic-product lowerer preflight software numeric type id");
}

TEST_CASE("ir lowerer rejects stale semantic-product lowerer preflight software numeric ids") {
  primec::Program program;
  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  program.definitions.push_back(entryDef);

  primec::SemanticProgram semanticProgram;
  semanticProgram.entryPath = "/main";
  semanticProgram.publishedLowererPreflightFacts.hasSoftwareNumericType = true;
  semanticProgram.publishedLowererPreflightFacts.firstSoftwareNumericTypeId =
      static_cast<primec::SymbolId>(semanticProgram.callTargetStringTable.size() + 1u);

  primec::ir_lowerer::HirDefinitionPtr resolvedEntry = nullptr;
  uint64_t entryEffectMask = 0;
  uint64_t entryCapabilityMask = 0;
  std::string error;
  const HirCallTargetsScope hirScope31(semanticProgram);
  CHECK_FALSE(primec::ir_lowerer::runLowerEntrySetup(program,
                                                     "/main",
                                                     {"io_out"},
                                                     {"io_err"},
                                                     primec::IrValidationTarget::Native,
                                                     resolvedEntry,
                                                     entryEffectMask,
                                                     entryCapabilityMask,
                                                     error));
  // The HIR copy carries the type by text, so an id the product cannot resolve reads as missing.
  CHECK(error == "missing semantic-product lowerer preflight software numeric type id");
}

TEST_CASE("ir lowerer entry setup step rejects published runtime reflection preflight facts") {
  primec::Program program;
  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  program.definitions.push_back(entryDef);

  primec::SemanticProgram semanticProgram;
  semanticProgram.entryPath = "/main";
  semanticProgram.publishedLowererPreflightFacts.firstRuntimeReflectionPathId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "/meta/type_name");

  primec::ir_lowerer::HirDefinitionPtr resolvedEntry = nullptr;
  uint64_t entryEffectMask = 0;
  uint64_t entryCapabilityMask = 0;
  std::string error;
  const HirCallTargetsScope hirScope32(semanticProgram);
  CHECK_FALSE(primec::ir_lowerer::runLowerEntrySetup(program,
                                                     "/main",
                                                     {"io_out"},
                                                     {"io_err"},
                                                     primec::IrValidationTarget::Native,
                                                     resolvedEntry,
                                                     entryEffectMask,
                                                     entryCapabilityMask,
                                                     error));
  CHECK(error ==
        "native backend requires compile-time reflection query elimination before IR emission: /meta/type_name");
}

TEST_CASE("ir lowerer entry setup step rejects missing routing completeness") {
  primec::Program program;
  primec::Definition entryDef;
  entryDef.fullPath = "/main";

  primec::Expr directCallExpr;
  directCallExpr.setKind(primec::Expr::Kind::Call);
  directCallExpr.setName("callee");
  directCallExpr.semanticNodeId = 41;
  entryDef.statements.push_back(directCallExpr);

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr methodCallExpr;
  methodCallExpr.setKind(primec::Expr::Kind::Call);
  methodCallExpr.setName("count");
  methodCallExpr.isMethodCall = true;
  methodCallExpr.semanticNodeId = 42;
  methodCallExpr.mutableArgs().push_back(receiverExpr);
  entryDef.statements.push_back(methodCallExpr);

  primec::Expr bridgeCallExpr;
  bridgeCallExpr.setKind(primec::Expr::Kind::Call);
  bridgeCallExpr.setName("/std/collections/map/contains");
  bridgeCallExpr.semanticNodeId = 43;
  entryDef.statements.push_back(bridgeCallExpr);

  program.definitions.push_back(entryDef);

  primec::SemanticProgram semanticProgram;
  semanticProgram.entryPath = "/main";
  primec::SemanticProgramCallableSummary entrySummary;
  entrySummary.fullPathId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "/main");
  semanticProgram.callableSummaries.push_back(entrySummary);

  // The routing completeness of the product is checked before the program is lowered (not by the entry setup).
  const primec::HirModule hir = primec::makeCallTargetsOnlyHirModule(semanticProgram);
  std::string error;
  CHECK_FALSE(
      primec::validateSemanticProductForLowering(program, semanticProgram, hir, "/main", error));
  CHECK(error == "internal compiler error (please report it): missing semantic-product method-call "
                 "target: /main -> count");
}

TEST_CASE("ir lowerer imports structs setup step builds maps and layouts") {
  primec::Program program;

  primec::Definition structDef;
  structDef.fullPath = "/Vec2";
  primec::Transform structTransform;
  structTransform.name = "struct";
  structDef.transforms.push_back(structTransform);

  primec::Expr xField = primec::validation_test_support::makeBindingNameExpr("x");
  primec::Transform xType;
  xType.name = "i32";
  xField.mutableTransforms().push_back(xType);
  structDef.statements.push_back(xField);

  primec::Expr yField = primec::validation_test_support::makeBindingNameExpr("y");
  primec::Transform yType;
  yType.name = "i32";
  yField.mutableTransforms().push_back(yType);
  structDef.statements.push_back(yField);
  program.definitions.push_back(structDef);

  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  program.definitions.push_back(entryDef);

  primec::IrModule module;
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_set<std::string> structNames;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_map<std::string, std::vector<primec::ir_lowerer::LayoutFieldBinding>> structFieldInfoByName;
  std::string error;

  CHECK(primec::ir_lowerer::runLowerImportsStructsSetup(
      program, module, defMap, structNames, importAliases, structFieldInfoByName, error));
  CHECK(error.empty());
  CHECK(defMap.find("/Vec2") != defMap.end());
  CHECK(defMap.find("/main") != defMap.end());
  CHECK(structNames.count("/Vec2") == 1);
  CHECK(importAliases.empty());
  CHECK(structFieldInfoByName.count("/Vec2") == 1);
  CHECK(structFieldInfoByName.at("/Vec2").size() == 2);
  CHECK(module.structLayouts.size() == 1);
  CHECK(module.structLayouts.front().name == "/Vec2");
}

TEST_CASE("ir lowerer imports structs setup step rejects unknown field envelopes") {
  primec::Program program;
  primec::Definition structDef;
  structDef.fullPath = "/Broken";
  primec::Transform structTransform;
  structTransform.name = "struct";
  structDef.transforms.push_back(structTransform);

  primec::Expr badField = primec::validation_test_support::makeBindingNameExpr("value");
  primec::Transform badType;
  badType.name = "UnknownEnvelope";
  badField.mutableTransforms().push_back(badType);
  structDef.statements.push_back(badField);

  program.definitions.push_back(structDef);

  primec::IrModule module;
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_set<std::string> structNames;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_map<std::string, std::vector<primec::ir_lowerer::LayoutFieldBinding>> structFieldInfoByName;
  std::string error;

  CHECK_FALSE(primec::ir_lowerer::runLowerImportsStructsSetup(
      program, module, defMap, structNames, importAliases, structFieldInfoByName, error));
  CHECK_FALSE(error.empty());
}

TEST_CASE("ir lowerer locals setup step resolves orchestration adapters") {
  primec::Program program;
  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  program.definitions.push_back(entryDef);

  primec::IrModule module;
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_set<std::string> structNames;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_map<std::string, std::vector<primec::ir_lowerer::LayoutFieldBinding>> structFieldInfoByName;
  std::string error;

  REQUIRE(primec::ir_lowerer::runLowerImportsStructsSetup(
      program, module, defMap, structNames, importAliases, structFieldInfoByName, error));
  REQUIRE(error.empty());

  primec::IrFunction function;
  function.name = "/main";
  std::vector<std::string> stringTable;
  primec::ir_lowerer::SetupLocalsOrchestration setupLocalsOrchestration;
  CHECK(primec::ir_lowerer::runLowerLocalsSetup(stringTable,
                                                function,
                                                program,
                                                program.definitions.front(),
                                                "/main",
                                                defMap,
                                                importAliases,
                                                structNames,
                                                structFieldInfoByName,
                                                setupLocalsOrchestration,
                                                error));
  CHECK(error.empty());
  CHECK(setupLocalsOrchestration.entryReturnConfig.returnsVoid);
  CHECK(static_cast<bool>(
      setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup.stringLiteralHelpers.internString));
  CHECK(static_cast<bool>(setupLocalsOrchestration.entryCountAccessSetup.classifiers.isEntryArgsName));
  CHECK(static_cast<bool>(setupLocalsOrchestration.entryCallOnErrorSetup.callResolutionAdapters.resolveExprPath));
  CHECK(static_cast<bool>(setupLocalsOrchestration.setupMathResolvers.getMathBuiltinName));
  CHECK(static_cast<bool>(setupLocalsOrchestration.bindingTypeAdapters.bindingKind));
  CHECK(static_cast<bool>(setupLocalsOrchestration.setupTypeAndStructTypeAdapters.combineNumericKinds));
  CHECK(static_cast<bool>(setupLocalsOrchestration.applyStructValueInfo));
}

TEST_CASE("ir lowerer locals setup step rejects unsupported string array return") {
  primec::Program program;
  primec::Definition entryDef;
  entryDef.fullPath = "/main";
  primec::Transform returnTransform;
  returnTransform.name = "return";
  returnTransform.templateArgs.push_back("array<string>");
  entryDef.transforms.push_back(returnTransform);
  program.definitions.push_back(entryDef);

  primec::IrModule module;
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_set<std::string> structNames;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_map<std::string, std::vector<primec::ir_lowerer::LayoutFieldBinding>> structFieldInfoByName;
  std::string error;

  REQUIRE(primec::ir_lowerer::runLowerImportsStructsSetup(
      program, module, defMap, structNames, importAliases, structFieldInfoByName, error));
  REQUIRE(error.empty());

  primec::IrFunction function;
  function.name = "/main";
  std::vector<std::string> stringTable;
  primec::ir_lowerer::SetupLocalsOrchestration setupLocalsOrchestration;
  CHECK_FALSE(primec::ir_lowerer::runLowerLocalsSetup(stringTable,
                                                      function,
                                                      program,
                                                      program.definitions.front(),
                                                      "/main",
                                                      defMap,
                                                      importAliases,
                                                      structNames,
                                                      structFieldInfoByName,
                                                      setupLocalsOrchestration,
                                                      error));
  CHECK(error == "native backend does not support string array return types on /main");
  CHECK_FALSE(setupLocalsOrchestration.entryReturnConfig.hasReturnTransform);
}

TEST_CASE("ir lowerer inference setup bootstrap wires callbacks") {
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_set<std::string> structNames;

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceSetupBootstrap(
      {
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
      },
      state,
      error));
  CHECK(error.empty());
  CHECK(state.returnInfoCache.empty());
  CHECK(state.returnInferenceStack.empty());
  CHECK_FALSE(static_cast<bool>(state.getReturnInfo));
  CHECK(static_cast<bool>(state.resolveMethodCallDefinition));
  CHECK(static_cast<bool>(state.inferPointerTargetKind));

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("ptr", pointerInfo);

  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Name);
  pointerExpr.setName("ptr");
  CHECK(state.inferPointerTargetKind(pointerExpr, locals) == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer inference setup uses semantic pointer facts before stale locals") {
  using Kind = primec::ir_lowerer::LocalInfo::ValueKind;

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_set<std::string> structNames;

  primec::SemanticProgram semanticProgram;
  auto intern = [](primec::SemanticProgram &program, const std::string &text) {
    return primec::semanticProgramInternCallTargetString(program, text);
  };
  auto addBindingFact = [&](uint64_t semanticNodeId,
                            const std::string &name,
                            const std::string &typeText) {
    primec::SemanticProgramBindingFact fact;
    fact.scopePath = "/main";
    fact.siteKind = "local";
    fact.name = name;
    fact.bindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.siteKindId = intern(semanticProgram, "local");
    fact.nameId = intern(semanticProgram, name);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  auto addLocalAutoFact = [&](uint64_t semanticNodeId,
                              const std::string &name,
                              const std::string &typeText) {
    primec::SemanticProgramLocalAutoFact fact;
    fact.scopePath = "/main";
    fact.bindingName = name;
    fact.bindingTypeText = typeText;
    fact.initializerBindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.bindingNameId = intern(semanticProgram, name);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.localAutoFacts.size();
    semanticProgram.localAutoFacts.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.localAutoFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  auto addQueryFact = [&](uint64_t semanticNodeId,
                          const std::string &name,
                          const std::string &typeText) {
    primec::SemanticProgramQueryFact fact;
    fact.scopePath = "/main";
    fact.callName = name;
    fact.queryTypeText = typeText;
    fact.bindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.callNameId = intern(semanticProgram, name);
    fact.resolvedPathId = intern(semanticProgram, "/main/" + name);
    fact.queryTypeTextId = intern(semanticProgram, typeText);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };

  addBindingFact(801, "ptr", "Pointer<i64>");
  addLocalAutoFact(802, "ref", "Reference<bool>");
  addQueryFact(803, "queryPtr", "Pointer<f64>");
  addBindingFact(804, "notPtr", "i32");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  const HirCallTargetsScope hirScope34(semanticProgram);
  REQUIRE(primec::ir_lowerer::runLowerInferenceSetupBootstrap(
      {
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
      },
      state,
      error));
  REQUIRE(error.empty());

  auto makeName = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };
  auto makeLocal = [](primec::ir_lowerer::LocalInfo::Kind kind, Kind valueKind) {
    primec::ir_lowerer::LocalInfo info;
    info.kind = kind;
    info.valueKind = valueKind;
    return info;
  };

  primec::ir_lowerer::LocalMap staleLocals;
  staleLocals.emplace("ptr", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Pointer, Kind::String));
  staleLocals.emplace("ref", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Reference, Kind::Int32));
  staleLocals.emplace("queryPtr", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Pointer, Kind::Int32));
  staleLocals.emplace("notPtr", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Pointer, Kind::String));

  CHECK(state.inferPointerTargetKind(makeName("ptr", 801), staleLocals) == Kind::Int64);
  CHECK(state.inferPointerTargetKind(makeName("ref", 802), staleLocals) == Kind::Bool);
  CHECK(state.inferPointerTargetKind(makeName("queryPtr", 803), staleLocals) == Kind::Float64);
  CHECK(state.inferPointerTargetKind(makeName("notPtr", 804), staleLocals) == Kind::Unknown);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState syntaxState;
  std::string syntaxError;
  REQUIRE(primec::ir_lowerer::runLowerInferenceSetupBootstrap(
      {
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
      },
      syntaxState,
      syntaxError));
  REQUIRE(syntaxError.empty());
  CHECK(syntaxState.inferPointerTargetKind(makeName("ptr", 0), staleLocals) == Kind::String);
}

TEST_CASE("ir lowerer inference setup bootstrap validates dependencies") {
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_set<std::string> structNames;

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceSetupBootstrap(
      {
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath = {},
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
      },
      state,
      error));
  CHECK(error == "native backend missing inference setup bootstrap dependency: resolveExprPath");
  CHECK_FALSE(static_cast<bool>(state.resolveMethodCallDefinition));
}

TEST_CASE("ir lowerer inference setup orchestrates callbacks") {
  primec::Program program;
  const primec::ir_lowerer::HirProgramView programView(program);
  program.definitions.emplace_back();
  primec::Definition &callee = program.definitions.back();
  callee.fullPath = "/callee";
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/callee", &callee},
  };
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_set<std::string> structNames;

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceSetup(
      {
          .program = &programView,
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
          .resolveStructArrayInfoFromPath =
              [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
          .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string(); },
          .resolveStructFieldSlot = [](const std::string &,
                                       const std::string &,
                                       primec::ir_lowerer::StructSlotFieldInfo &) { return false; },
          .resolveUninitializedStorage =
              [](const primec::ir_lowerer::HirExprView &,
                 const primec::ir_lowerer::LocalMap &,
                 primec::ir_lowerer::UninitializedStorageAccessInfo &,
                 bool &resolved) {
                resolved = false;
                return true;
              },
          .hasMathImport = false,
          .combineNumericKinds =
              [](primec::ir_lowerer::LocalInfo::ValueKind,
                 primec::ir_lowerer::LocalInfo::ValueKind) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .getMathConstantName = [](const std::string &, std::string &) { return false; },
          .resolveStructTypeName =
              [](const std::string &, const std::string &, std::string &) { return false; },
          .isBindingMutable = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .bindingKind =
              [](const primec::ir_lowerer::HirExprView &) {
                return primec::ir_lowerer::LocalInfo::Kind::Value;
              },
          .bindingValueKind =
              [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .isFileErrorBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .setReferenceArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                      primec::ir_lowerer::LocalInfo &) {},
          .applyStructArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .applyStructValueInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .lowerMatchToIf =
              [](const primec::ir_lowerer::HirExprView &expr,
                 primec::Expr &expandedExpr,
                 std::string &) {
                expandedExpr = expr.toExpr();
                return true;
              },
      },
      state,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(state.getReturnInfo));
  CHECK(static_cast<bool>(state.inferExprKind));
  CHECK(static_cast<bool>(state.inferArrayElementKind));
  CHECK(static_cast<bool>(state.resolveMethodCallDefinition));

  primec::ir_lowerer::ReturnInfo returnInfo;
  CHECK(state.getReturnInfo("/callee", returnInfo));
  CHECK(returnInfo.returnsVoid);

  primec::Expr literalExpr;
  literalExpr.setKind(primec::Expr::Kind::Literal);
  CHECK(state.inferExprKind(literalExpr, primec::ir_lowerer::LocalMap{}) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer inference setup validates dependencies") {
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_set<std::string> structNames;

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceSetup(
      {
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath = {},
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
          .resolveStructArrayInfoFromPath =
              [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
          .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string(); },
          .resolveStructFieldSlot = [](const std::string &,
                                       const std::string &,
                                       primec::ir_lowerer::StructSlotFieldInfo &) { return false; },
          .resolveUninitializedStorage =
              [](const primec::ir_lowerer::HirExprView &,
                 const primec::ir_lowerer::LocalMap &,
                 primec::ir_lowerer::UninitializedStorageAccessInfo &,
                 bool &resolved) {
                resolved = false;
                return true;
              },
          .hasMathImport = false,
          .combineNumericKinds =
              [](primec::ir_lowerer::LocalInfo::ValueKind,
                 primec::ir_lowerer::LocalInfo::ValueKind) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .getMathConstantName = [](const std::string &, std::string &) { return false; },
          .resolveStructTypeName =
              [](const std::string &, const std::string &, std::string &) { return false; },
          .isBindingMutable = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .bindingKind =
              [](const primec::ir_lowerer::HirExprView &) {
                return primec::ir_lowerer::LocalInfo::Kind::Value;
              },
          .bindingValueKind =
              [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .isFileErrorBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .setReferenceArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                      primec::ir_lowerer::LocalInfo &) {},
          .applyStructArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .applyStructValueInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .lowerMatchToIf =
              [](const primec::ir_lowerer::HirExprView &expr,
                 primec::Expr &expandedExpr,
                 std::string &) {
                expandedExpr = expr.toExpr();
                return true;
              },
      },
      state,
      error));
  CHECK(error == "native backend missing inference setup bootstrap dependency: resolveExprPath");
  CHECK_FALSE(static_cast<bool>(state.getReturnInfo));
}

TEST_CASE("ir lowerer inference array-kind setup wires callbacks") {
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_set<std::string> structNames;

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  REQUIRE(primec::ir_lowerer::runLowerInferenceSetupBootstrap(
      {
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
      },
      state,
      error));
  REQUIRE(error.empty());

  CHECK(primec::ir_lowerer::runLowerInferenceArrayKindSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .resolveStructArrayInfoFromPath =
              [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      state,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(state.inferBufferElementKind));
  CHECK(static_cast<bool>(state.inferArrayElementKind));

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo bufferInfo;
  bufferInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Buffer;
  bufferInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
  locals.emplace("buf", bufferInfo);
  primec::Expr bufferExpr;
  bufferExpr.setKind(primec::Expr::Kind::Name);
  bufferExpr.setName("buf");
  CHECK(state.inferBufferElementKind(bufferExpr, locals) == primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::ir_lowerer::LocalInfo arrayInfo;
  arrayInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  arrayInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("arr", arrayInfo);
  primec::Expr arrayExpr;
  arrayExpr.setKind(primec::Expr::Kind::Name);
  arrayExpr.setName("arr");
  CHECK(state.inferArrayElementKind(arrayExpr, locals) == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer inference array-kind setup uses semantic collection facts before stale locals") {
  using Kind = primec::ir_lowerer::LocalInfo::ValueKind;

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_set<std::string> structNames;

  primec::SemanticProgram semanticProgram;
  auto intern = [](primec::SemanticProgram &program, const std::string &text) {
    return primec::semanticProgramInternCallTargetString(program, text);
  };
  auto addCollectionFact = [&](uint64_t semanticNodeId,
                               const std::string &name,
                               const std::string &family,
                               const std::string &elementType) {
    primec::SemanticProgramCollectionSpecialization fact;
    fact.scopePath = "/main";
    fact.siteKind = "local";
    fact.name = name;
    fact.collectionFamily = family;
    fact.elementTypeText = elementType;
    fact.bindingTypeText = family + "<" + elementType + ">";
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.siteKindId = intern(semanticProgram, "local");
    fact.nameId = intern(semanticProgram, name);
    fact.collectionFamilyId = intern(semanticProgram, family);
    fact.elementTypeTextId = intern(semanticProgram, elementType);
    fact.bindingTypeTextId = intern(semanticProgram, fact.bindingTypeText);
    const size_t index = semanticProgram.collectionSpecializations.size();
    semanticProgram.collectionSpecializations.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.collectionSpecializationIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  auto addBindingFact = [&](uint64_t semanticNodeId,
                            const std::string &name,
                            const std::string &typeText) {
    primec::SemanticProgramBindingFact fact;
    fact.scopePath = "/main";
    fact.siteKind = "local";
    fact.name = name;
    fact.bindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.siteKindId = intern(semanticProgram, "local");
    fact.nameId = intern(semanticProgram, name);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  auto addLocalAutoFact = [&](uint64_t semanticNodeId,
                              const std::string &name,
                              const std::string &typeText) {
    primec::SemanticProgramLocalAutoFact fact;
    fact.scopePath = "/main";
    fact.bindingName = name;
    fact.bindingTypeText = typeText;
    fact.initializerBindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.bindingNameId = intern(semanticProgram, name);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.localAutoFacts.size();
    semanticProgram.localAutoFacts.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.localAutoFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  auto addQueryFact = [&](uint64_t semanticNodeId,
                          const std::string &name,
                          const std::string &typeText) {
    primec::SemanticProgramQueryFact fact;
    fact.scopePath = "/main";
    fact.callName = name;
    fact.queryTypeText = typeText;
    fact.bindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.callNameId = intern(semanticProgram, name);
    fact.resolvedPathId = intern(semanticProgram, "/main/" + name);
    fact.queryTypeTextId = intern(semanticProgram, typeText);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };

  addCollectionFact(901, "values", "vector", "i64");
  addBindingFact(902, "lookup", "map<i32, bool>");
  addLocalAutoFact(903, "autoValues", "vector<i32>");
  addQueryFact(904, "uploaded", "Buffer<f64>");
  addBindingFact(905, "notCollection", "i32");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  const HirCallTargetsScope hirScope35(semanticProgram);
  REQUIRE(primec::ir_lowerer::runLowerInferenceSetupBootstrap(
      {
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
      },
      state,
      error));
  REQUIRE(error.empty());

  CHECK(primec::ir_lowerer::runLowerInferenceArrayKindSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .resolveStructArrayInfoFromPath =
              [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      state,
      error));
  CHECK(error.empty());

  auto makeName = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };
  auto makeLocal = [](primec::ir_lowerer::LocalInfo::Kind kind, Kind valueKind) {
    primec::ir_lowerer::LocalInfo info;
    info.kind = kind;
    info.valueKind = valueKind;
    return info;
  };

  primec::ir_lowerer::LocalMap staleLocals;
  staleLocals.emplace("values", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Vector, Kind::String));
  staleLocals.emplace("lookup", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Value, Kind::String));
  staleLocals.emplace("autoValues", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Vector, Kind::String));
  staleLocals.emplace("uploaded", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Buffer, Kind::Int32));
  staleLocals.emplace("notCollection", makeLocal(primec::ir_lowerer::LocalInfo::Kind::Array, Kind::String));

  CHECK(state.inferArrayElementKind(makeName("values", 901), staleLocals) == Kind::Int64);
  CHECK(state.inferArrayElementKind(makeName("lookup", 902), staleLocals) == Kind::Bool);
  CHECK(state.inferArrayElementKind(makeName("autoValues", 903), staleLocals) == Kind::Int32);
  CHECK(state.inferBufferElementKind(makeName("uploaded", 904), staleLocals) == Kind::Float64);
  CHECK(state.inferArrayElementKind(makeName("notCollection", 905), staleLocals) == Kind::Unknown);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState syntaxState;
  std::string syntaxError;
  REQUIRE(primec::ir_lowerer::runLowerInferenceSetupBootstrap(
      {
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
      },
      syntaxState,
      syntaxError));
  REQUIRE(syntaxError.empty());
  CHECK(primec::ir_lowerer::runLowerInferenceArrayKindSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .resolveStructArrayInfoFromPath =
              [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      syntaxState,
      syntaxError));
  CHECK(syntaxError.empty());
  CHECK(syntaxState.inferArrayElementKind(makeName("values", 0), staleLocals) == Kind::String);
  CHECK(syntaxState.inferBufferElementKind(makeName("uploaded", 0), staleLocals) == Kind::Int32);
}

TEST_CASE("ir lowerer inference array-kind setup validates dependencies") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;

  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceArrayKindSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .resolveStructArrayInfoFromPath = {},
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      state,
      error));
  CHECK(error == "native backend missing inference array-kind setup dependency: resolveStructArrayInfoFromPath");
}

TEST_CASE("ir lowerer inference expr-kind base setup wires callback") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindBaseSetup(
      {
          .getMathConstantName = [](const std::string &name, std::string &out) {
            if (name == "PI") {
              out = "PI";
              return true;
            }
            return false;
          },
      },
      state,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(state.inferLiteralOrNameExprKind));

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo refArrayInfo;
  refArrayInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  refArrayInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  refArrayInfo.referenceToArray = true;
  locals.emplace("refArray", refArrayInfo);

  primec::Expr piNameExpr;
  piNameExpr.setKind(primec::Expr::Kind::Name);
  piNameExpr.setName("PI");
  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferLiteralOrNameExprKind(piNameExpr, locals, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::Expr refArrayNameExpr;
  refArrayNameExpr.setKind(primec::Expr::Kind::Name);
  refArrayNameExpr.setName("refArray");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferLiteralOrNameExprKind(refArrayNameExpr, locals, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr literalExpr;
  literalExpr.setKind(primec::Expr::Kind::Literal);
  literalExpr.isUnsigned = true;
  literalExpr.intWidth = 64;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferLiteralOrNameExprKind(literalExpr, locals, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
}

TEST_CASE("ir lowerer inference expr-kind base setup validates dependencies") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceExprKindBaseSetup(
      {
          .getMathConstantName = {},
      },
      state,
      error));
  CHECK(error == "native backend missing inference expr-kind base setup dependency: getMathConstantName");
}

TEST_CASE("ir lowerer inference expr-kind call-base setup wires callback") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
      {
          .inferStructExprPath =
              [](const primec::ir_lowerer::HirExprView &expr,
                 const primec::ir_lowerer::LocalMap &) {
                return expr.name() == "receiver" ? std::string("/Struct") : std::string();
              },
          .resolveStructFieldSlot =
              [](const std::string &structPath,
                 const std::string &fieldName,
                 primec::ir_lowerer::StructSlotFieldInfo &out) {
                if (structPath == "/Struct" && fieldName == "value") {
                  out.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float32;
                  out.structPath.clear();
                  return true;
                }
                return false;
              },
          .resolveUninitializedStorage =
              [](const primec::ir_lowerer::HirExprView &storageExpr,
                 const primec::ir_lowerer::LocalMap &,
                 primec::ir_lowerer::UninitializedStorageAccessInfo &out,
                 bool &resolved) {
                resolved = (storageExpr.kind() == primec::Expr::Kind::Name &&
                            storageExpr.name() == "slot");
                if (resolved) {
                  out.typeInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
                  out.typeInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
                  out.typeInfo.structPath.clear();
                }
                return true;
              },
      },
      state,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(state.inferCallExprBaseKind));

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo fileHandle;
  fileHandle.isFileHandle = true;
  locals.emplace("fh", fileHandle);

  primec::Expr fieldReceiver;
  fieldReceiver.setKind(primec::Expr::Kind::Name);
  fieldReceiver.setName("receiver");
  primec::Expr fieldAccess;
  fieldAccess.setKind(primec::Expr::Kind::Call);
  fieldAccess.isFieldAccess = true;
  fieldAccess.setName("value");
  fieldAccess.mutableArgs().push_back(fieldReceiver);
  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(fieldAccess, locals, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float32);

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Name);
  storageExpr.setName("slot");
  primec::Expr takeExpr;
  takeExpr.setKind(primec::Expr::Kind::Call);
  takeExpr.setName("take");
  takeExpr.mutableArgs().push_back(storageExpr);
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(takeExpr, locals, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr fileCall;
  fileCall.setKind(primec::Expr::Kind::Call);
  fileCall.setName("File");
  fileCall.setNamespacePrefix("/std/file");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(fileCall, locals, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_SUITE_END();
