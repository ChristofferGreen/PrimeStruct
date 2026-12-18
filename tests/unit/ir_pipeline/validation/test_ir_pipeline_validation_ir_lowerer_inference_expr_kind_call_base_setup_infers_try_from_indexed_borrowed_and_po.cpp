#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer inference expr-kind call-base setup infers try from indexed borrowed and pointer Result args packs") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
      primec::validation_test_support::defaultCallBaseSetupInput(),
      state,
      error));
  CHECK(error.empty());
  REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));

  auto makeResultPackInfo = [](primec::ir_lowerer::LocalInfo::Kind elementKind) {
    primec::ir_lowerer::LocalInfo info;
    info.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
    info.isArgsPack = true;
    info.argsPackElementKind = elementKind;
    info.isResult = true;
    info.resultHasValue = true;
    info.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
    info.resultErrorType = "ParseError";
    return info;
  };
  auto makeNameExpr = [](const std::string &name) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    return expr;
  };
  auto makeLiteralExpr = [](int64_t value) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Literal);
    expr.intWidth = 32;
    expr.setLiteralValue(value);
    return expr;
  };
  auto makeTryDereferenceAtExpr = [&](const std::string &packName) {
    primec::Expr atExpr;
    atExpr.setKind(primec::Expr::Kind::Call);
    atExpr.setName("at");
    atExpr.mutableArgs() = {makeNameExpr(packName), makeLiteralExpr(0)};

    primec::Expr dereferenceExpr;
    dereferenceExpr.setKind(primec::Expr::Kind::Call);
    dereferenceExpr.setName("dereference");
    dereferenceExpr.mutableArgs() = {atExpr};

    primec::Expr tryExpr;
    tryExpr.setKind(primec::Expr::Kind::Call);
    tryExpr.setName("try");
    tryExpr.mutableArgs() = {dereferenceExpr};
    return tryExpr;
  };

  primec::ir_lowerer::LocalMap locals;
  locals.emplace("borrowedValues", makeResultPackInfo(primec::ir_lowerer::LocalInfo::Kind::Reference));
  locals.emplace("pointerValues", makeResultPackInfo(primec::ir_lowerer::LocalInfo::Kind::Pointer));

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(makeTryDereferenceAtExpr("borrowedValues"), locals, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::String);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(makeTryDereferenceAtExpr("pointerValues"), locals, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::String);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup uses semantic query facts for scalar call kinds") {
  primec::SemanticProgram semanticProgram;
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/Holder/check",
      .callName = "greater_than",
      .queryTypeText = "i64",
      .bindingTypeText = "i64",
      .receiverBindingTypeText = "",
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .sourceLine = 0,
      .sourceColumn = 0,
      .semanticNodeId = 501,
      .provenanceHandle = 0,
      .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/Holder/check"),
      .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "greater_than"),
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/Holder"),
      .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "bool"),
      .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "bool"),
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(501, 0);
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/Holder/check",
      .callName = "is_ready",
      .queryTypeText = "UnknownScalar",
      .bindingTypeText = "i64",
      .receiverBindingTypeText = "",
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .sourceLine = 0,
      .sourceColumn = 0,
      .semanticNodeId = 502,
      .provenanceHandle = 0,
      .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/Holder/check"),
      .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "is_ready"),
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/Holder"),
      .queryTypeTextId = primec::InvalidSymbolId,
      .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "bool"),
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(502, 1);
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.semanticProgram = &semanticProgram;
  state.semanticIndex = &semanticIndex;

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
      primec::validation_test_support::defaultCallBaseSetupInput(),
      state,
      error));
  CHECK(error.empty());
  REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));

  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.intWidth = 32;
  lhs.setLiteralValue(1);

  primec::Expr rhs = lhs;
  rhs.setLiteralValue(0);

  primec::Expr comparisonExpr;
  comparisonExpr.setKind(primec::Expr::Kind::Call);
  comparisonExpr.setName("greater_than");
  comparisonExpr.mutableArgs() = {lhs, rhs};
  comparisonExpr.semanticNodeId = 501;

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(comparisonExpr, primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Bool);

  primec::Expr readyExpr;
  readyExpr.setKind(primec::Expr::Kind::Call);
  readyExpr.setName("is_ready");
  readyExpr.semanticNodeId = 502;

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(readyExpr, primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup uses semantic File constructor facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto addQueryFact = [](primec::SemanticProgram &semanticProgram,
                         uint64_t semanticNodeId,
                         const std::string &queryTypeText) {
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .scopePath = "/main",
        .callName = "File",
        .queryTypeText = queryTypeText,
        .bindingTypeText = queryTypeText,
        .receiverBindingTypeText = "",
        .hasResultType = false,
        .resultTypeHasValue = false,
        .resultValueType = "",
        .resultErrorType = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "File"),
        .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/std/file/File"),
        .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
    });
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto makeFileCallExpr = [](uint64_t semanticNodeId) {
    primec::Expr pathExpr;
    pathExpr.setKind(primec::Expr::Kind::StringLiteral);
    pathExpr.setStringValue("tmp.txt");

    primec::Expr fileExpr;
    fileExpr.setKind(primec::Expr::Kind::Call);
    fileExpr.setName("File");
    fileExpr.mutableTemplateArgs() = {"Read"};
    fileExpr.mutableArgs() = {pathExpr};
    fileExpr.semanticNodeId = semanticNodeId;
    return fileExpr;
  };

  auto makeTryFileExpr = [&](uint64_t fileSemanticNodeId) {
    primec::Expr tryExpr;
    tryExpr.setKind(primec::Expr::Kind::Call);
    tryExpr.setName("try");
    tryExpr.mutableArgs() = {makeFileCallExpr(fileSemanticNodeId)};
    return tryExpr;
  };

  auto makeState = [](const primec::SemanticProgram *semanticProgram,
                      const primec::ir_lowerer::SemanticProductIndex *semanticIndex) {
    primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
    state.semanticProgram = semanticProgram;
    state.semanticIndex = semanticIndex;
    std::string error;
    CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
        {
            .inferStructExprPath =
                [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
                  return std::string();
                },
            .resolveStructFieldSlot =
                [](const std::string &,
                   const std::string &,
                   primec::ir_lowerer::StructSlotFieldInfo &) { return false; },
            .resolveUninitializedStorage =
                [](const primec::Expr &,
                   const primec::ir_lowerer::LocalMap &,
                   primec::ir_lowerer::UninitializedStorageAccessInfo &,
                   bool &resolved) {
                  resolved = false;
                  return true;
                },
        },
        state,
        error));
    CHECK(error.empty());
    REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));
    return state;
  };

  primec::SemanticProgram semanticProgram;
  addQueryFact(semanticProgram, 961, "/std/file/File<Read>");
  addQueryFact(semanticProgram, 962, "/main/Widget");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);
  auto state = makeState(&semanticProgram, &semanticIndex);

  ValueKind kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeFileCallExpr(961), primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Int64);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeFileCallExpr(962), primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryFileExpr(961), primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Int64);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryFileExpr(962), primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  auto syntaxState = makeState(nullptr, nullptr);
  kindOut = ValueKind::Unknown;
  CHECK(syntaxState.inferCallExprBaseKind(
      makeFileCallExpr(0), primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Int64);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup uses semantic try operand Result facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto addBindingFact = [](primec::SemanticProgram &semanticProgram,
                           uint64_t semanticNodeId,
                           const std::string &bindingTypeText) {
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
        .scopePath = "/main",
        .siteKind = "local",
        .name = "result",
        .bindingTypeText = bindingTypeText,
        .isMutable = false,
        .isEntryArgString = false,
        .isUnsafeReference = false,
        .referenceRoot = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .siteKindId = primec::semanticProgramInternCallTargetString(semanticProgram, "local"),
        .nameId = primec::semanticProgramInternCallTargetString(semanticProgram, "result"),
        .resolvedPathId = primec::InvalidSymbolId,
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
    });
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto addQueryResultFact = [](primec::SemanticProgram &semanticProgram,
                               uint64_t semanticNodeId,
                               const std::string &resultValueType,
                               const std::string &resultErrorType) {
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .scopePath = "/main",
        .callName = "lookup",
        .queryTypeText = "",
        .bindingTypeText = "",
        .receiverBindingTypeText = "",
        .hasResultType = true,
        .resultTypeHasValue = true,
        .resultValueType = resultValueType,
        .resultErrorType = resultErrorType,
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "lookup"),
        .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main/lookup"),
        .resultValueTypeId = primec::semanticProgramInternCallTargetString(semanticProgram, resultValueType),
        .resultErrorTypeId = primec::semanticProgramInternCallTargetString(semanticProgram, resultErrorType),
    });
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto addQueryTypeFact = [](primec::SemanticProgram &semanticProgram,
                             uint64_t semanticNodeId,
                             const std::string &queryTypeText) {
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .scopePath = "/main",
        .callName = "at",
        .queryTypeText = queryTypeText,
        .bindingTypeText = queryTypeText,
        .receiverBindingTypeText = "",
        .hasResultType = false,
        .resultTypeHasValue = false,
        .resultValueType = "",
        .resultErrorType = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "at"),
        .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main/at"),
        .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
    });
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto addLocalAutoFact = [](primec::SemanticProgram &semanticProgram,
                             uint64_t semanticNodeId,
                             const std::string &bindingTypeText) {
    const size_t index = semanticProgram.localAutoFacts.size();
    semanticProgram.localAutoFacts.push_back(primec::SemanticProgramLocalAutoFact{
        .scopePath = "/main",
        .bindingName = "status",
        .bindingTypeText = bindingTypeText,
        .initializerBindingTypeText = bindingTypeText,
        .initializerReceiverBindingTypeText = "",
        .initializerQueryTypeText = "",
        .initializerResultHasValue = false,
        .initializerResultValueType = "",
        .initializerResultErrorType = "",
        .initializerHasTry = false,
        .initializerTryOperandResolvedPath = "",
        .initializerTryOperandBindingTypeText = "",
        .initializerTryOperandReceiverBindingTypeText = "",
        .initializerTryOperandQueryTypeText = "",
        .initializerTryValueType = "",
        .initializerTryErrorType = "",
        .initializerTryContextReturnKind = "",
        .initializerTryOnErrorHandlerPath = "",
        .initializerTryOnErrorErrorType = "",
        .initializerTryOnErrorBoundArgCount = 0,
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .initializerDirectCallResolvedPath = "",
        .initializerDirectCallReturnKind = "",
        .initializerMethodCallResolvedPath = "",
        .initializerMethodCallReturnKind = "",
        .initializerStdlibSurfaceId = std::nullopt,
        .initializerDirectCallStdlibSurfaceId = std::nullopt,
        .initializerMethodCallStdlibSurfaceId = std::nullopt,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .bindingNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "status"),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
    });
    semanticProgram.publishedRoutingLookups.localAutoFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto makeNameExpr = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto makeCallExpr = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto makeLiteralExpr = [] {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Literal);
    expr.intWidth = 32;
    expr.setLiteralValue(0);
    return expr;
  };

  auto makeAtExpr = [&](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("at");
    expr.mutableArgs() = {makeNameExpr(name, 0), makeLiteralExpr()};
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto makeDereferenceExpr = [](primec::Expr target) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("dereference");
    expr.mutableArgs() = {std::move(target)};
    return expr;
  };

  auto makeTryExpr = [](primec::Expr operand) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("try");
    expr.mutableArgs() = {std::move(operand)};
    return expr;
  };

  auto makeState = [](const primec::SemanticProgram *semanticProgram,
                      const primec::ir_lowerer::SemanticProductIndex *semanticIndex) {
    primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
    state.semanticProgram = semanticProgram;
    state.semanticIndex = semanticIndex;
    std::string error;
    CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
        {
            .inferStructExprPath =
                [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
                  return std::string();
                },
            .resolveStructFieldSlot =
                [](const std::string &,
                   const std::string &,
                   primec::ir_lowerer::StructSlotFieldInfo &) { return false; },
            .resolveUninitializedStorage =
                [](const primec::Expr &,
                   const primec::ir_lowerer::LocalMap &,
                   primec::ir_lowerer::UninitializedStorageAccessInfo &,
                   bool &resolved) {
                  resolved = false;
                  return true;
                },
        },
        state,
        error));
    CHECK(error.empty());
    REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));
    return state;
  };

  primec::SemanticProgram semanticProgram;
  addBindingFact(semanticProgram, 971, "Result<string, FileError>");
  addQueryResultFact(semanticProgram, 972, "bool", "FileError");
  addQueryTypeFact(semanticProgram, 973, "i32");
  addLocalAutoFact(semanticProgram, 974, "Result<FileError>");
  addQueryResultFact(semanticProgram, 975, "bool", "FileError");
  addQueryTypeFact(semanticProgram, 976, "i32");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);
  auto state = makeState(&semanticProgram, &semanticIndex);

  primec::ir_lowerer::LocalInfo staleNamedResult;
  staleNamedResult.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleNamedResult.isResult = true;
  staleNamedResult.resultHasValue = true;
  staleNamedResult.resultValueKind = ValueKind::Int64;

  primec::ir_lowerer::LocalInfo staleResultPack;
  staleResultPack.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  staleResultPack.isArgsPack = true;
  staleResultPack.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  staleResultPack.isResult = true;
  staleResultPack.resultHasValue = true;
  staleResultPack.resultValueKind = ValueKind::String;

  primec::ir_lowerer::LocalMap staleLocals;
  staleLocals.emplace("result", staleNamedResult);
  staleLocals.emplace("status", staleNamedResult);
  staleLocals.emplace("results", staleResultPack);

  ValueKind kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeNameExpr("result", 971)), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::String);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeCallExpr("lookup", 972)), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::Bool);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeNameExpr("status", 974)), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::Int32);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeAtExpr("results", 973)), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeDereferenceExpr(makeAtExpr("results", 975))), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::Bool);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeDereferenceExpr(makeAtExpr("results", 976))), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  auto syntaxState = makeState(nullptr, nullptr);
  kindOut = ValueKind::Unknown;
  CHECK(syntaxState.inferCallExprBaseKind(
      makeTryExpr(makeNameExpr("result", 0)), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::Int64);

  kindOut = ValueKind::Unknown;
  CHECK(syntaxState.inferCallExprBaseKind(
      makeTryExpr(makeDereferenceExpr(makeAtExpr("results", 0))), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::String);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup uses semantic try file method receiver facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto addBindingFact = [](primec::SemanticProgram &semanticProgram,
                           uint64_t semanticNodeId,
                           const std::string &bindingName,
                           const std::string &bindingTypeText) {
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
        .scopePath = "/main",
        .siteKind = "local",
        .name = bindingName,
        .bindingTypeText = bindingTypeText,
        .isMutable = false,
        .isEntryArgString = false,
        .isUnsafeReference = false,
        .referenceRoot = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .siteKindId = primec::semanticProgramInternCallTargetString(semanticProgram, "local"),
        .nameId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingName),
        .resolvedPathId = primec::InvalidSymbolId,
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
    });
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto addQueryFact = [](primec::SemanticProgram &semanticProgram,
                         uint64_t semanticNodeId,
                         const std::string &queryTypeText) {
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .scopePath = "/main",
        .callName = "open_file",
        .queryTypeText = queryTypeText,
        .bindingTypeText = queryTypeText,
        .receiverBindingTypeText = "",
        .hasResultType = false,
        .resultTypeHasValue = false,
        .resultValueType = "",
        .resultErrorType = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "open_file"),
        .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main/open_file"),
        .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
    });
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto addLocalAutoFact = [](primec::SemanticProgram &semanticProgram,
                             uint64_t semanticNodeId,
                             const std::string &bindingName,
                             const std::string &bindingTypeText) {
    const size_t index = semanticProgram.localAutoFacts.size();
    semanticProgram.localAutoFacts.push_back(primec::SemanticProgramLocalAutoFact{
        .scopePath = "/main",
        .bindingName = bindingName,
        .bindingTypeText = bindingTypeText,
        .initializerBindingTypeText = bindingTypeText,
        .initializerReceiverBindingTypeText = "",
        .initializerQueryTypeText = "",
        .initializerResultHasValue = false,
        .initializerResultValueType = "",
        .initializerResultErrorType = "",
        .initializerHasTry = false,
        .initializerTryOperandResolvedPath = "",
        .initializerTryOperandBindingTypeText = "",
        .initializerTryOperandReceiverBindingTypeText = "",
        .initializerTryOperandQueryTypeText = "",
        .initializerTryValueType = "",
        .initializerTryErrorType = "",
        .initializerTryContextReturnKind = "",
        .initializerTryOnErrorHandlerPath = "",
        .initializerTryOnErrorErrorType = "",
        .initializerTryOnErrorBoundArgCount = 0,
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .initializerDirectCallResolvedPath = "",
        .initializerDirectCallReturnKind = "",
        .initializerMethodCallResolvedPath = "",
        .initializerMethodCallReturnKind = "",
        .initializerStdlibSurfaceId = std::nullopt,
        .initializerDirectCallStdlibSurfaceId = std::nullopt,
        .initializerMethodCallStdlibSurfaceId = std::nullopt,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .bindingNameId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingName),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
    });
    semanticProgram.publishedRoutingLookups.localAutoFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto makeNameExpr = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto makeCallExpr = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto makeFileMethodExpr = [](const std::string &methodName, primec::Expr receiver) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.isMethodCall = true;
    expr.setName(methodName);
    expr.mutableArgs() = {receiver};
    return expr;
  };

  auto makeTryExpr = [](primec::Expr operand) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("try");
    expr.mutableArgs() = {operand};
    return expr;
  };

  auto makeState = [](const primec::SemanticProgram *semanticProgram,
                      const primec::ir_lowerer::SemanticProductIndex *semanticIndex) {
    primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
    state.semanticProgram = semanticProgram;
    state.semanticIndex = semanticIndex;
    std::string error;
    CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
        {
            .inferStructExprPath =
                [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
                  return std::string();
                },
            .resolveStructFieldSlot =
                [](const std::string &,
                   const std::string &,
                   primec::ir_lowerer::StructSlotFieldInfo &) { return false; },
            .resolveUninitializedStorage =
                [](const primec::Expr &,
                   const primec::ir_lowerer::LocalMap &,
                   primec::ir_lowerer::UninitializedStorageAccessInfo &,
                   bool &resolved) {
                  resolved = false;
                  return true;
                },
        },
        state,
        error));
    CHECK(error.empty());
    REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));
    return state;
  };

  primec::SemanticProgram semanticProgram;
  addBindingFact(semanticProgram, 981, "file", "/std/file/File<Write>");
  addBindingFact(semanticProgram, 982, "file", "i32");
  addQueryFact(semanticProgram, 983, "/std/file/File<Read>");
  addLocalAutoFact(semanticProgram, 984, "autoFile", "/std/file/File<Write>");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);
  auto state = makeState(&semanticProgram, &semanticIndex);

  primec::ir_lowerer::LocalInfo staleFileHandle;
  staleFileHandle.isFileHandle = true;

  primec::ir_lowerer::LocalMap staleLocals;
  staleLocals.emplace("file", staleFileHandle);
  staleLocals.emplace("autoFile", staleFileHandle);

  ValueKind kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeFileMethodExpr("flush", makeNameExpr("file", 981))),
      staleLocals,
      kindOut));
  CHECK(kindOut == ValueKind::Int32);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeFileMethodExpr("read_byte", makeCallExpr("open_file", 983))),
      staleLocals,
      kindOut));
  CHECK(kindOut == ValueKind::Int32);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeFileMethodExpr("write_line", makeNameExpr("autoFile", 984))),
      staleLocals,
      kindOut));
  CHECK(kindOut == ValueKind::Int32);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeTryExpr(makeFileMethodExpr("close", makeNameExpr("file", 982))),
      staleLocals,
      kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  auto syntaxState = makeState(nullptr, nullptr);
  kindOut = ValueKind::Unknown;
  CHECK(syntaxState.inferCallExprBaseKind(
      makeTryExpr(makeFileMethodExpr("close", makeNameExpr("file", 0))),
      staleLocals,
      kindOut));
  CHECK(kindOut == ValueKind::Int32);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup uses semantic field receiver facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto addBindingFact = [](primec::SemanticProgram &semanticProgram,
                           uint64_t semanticNodeId,
                           const std::string &bindingName,
                           const std::string &bindingTypeText) {
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
        .scopePath = "/main",
        .siteKind = "local",
        .name = bindingName,
        .bindingTypeText = bindingTypeText,
        .isMutable = false,
        .isEntryArgString = false,
        .isUnsafeReference = false,
        .referenceRoot = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .siteKindId = primec::semanticProgramInternCallTargetString(semanticProgram, "local"),
        .nameId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingName),
        .resolvedPathId = primec::InvalidSymbolId,
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
    });
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto addQueryFact = [](primec::SemanticProgram &semanticProgram,
                         uint64_t semanticNodeId,
                         const std::string &queryTypeText) {
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .scopePath = "/main",
        .callName = "make_point",
        .queryTypeText = queryTypeText,
        .bindingTypeText = queryTypeText,
        .receiverBindingTypeText = "",
        .hasResultType = false,
        .resultTypeHasValue = false,
        .resultValueType = "",
        .resultErrorType = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "make_point"),
        .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main/make_point"),
        .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
    });
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto addLocalAutoFact = [](primec::SemanticProgram &semanticProgram,
                             uint64_t semanticNodeId,
                             const std::string &bindingName,
                             const std::string &bindingTypeText) {
    const size_t index = semanticProgram.localAutoFacts.size();
    semanticProgram.localAutoFacts.push_back(primec::SemanticProgramLocalAutoFact{
        .scopePath = "/main",
        .bindingName = bindingName,
        .bindingTypeText = bindingTypeText,
        .initializerBindingTypeText = bindingTypeText,
        .initializerReceiverBindingTypeText = "",
        .initializerQueryTypeText = "",
        .initializerResultHasValue = false,
        .initializerResultValueType = "",
        .initializerResultErrorType = "",
        .initializerHasTry = false,
        .initializerTryOperandResolvedPath = "",
        .initializerTryOperandBindingTypeText = "",
        .initializerTryOperandReceiverBindingTypeText = "",
        .initializerTryOperandQueryTypeText = "",
        .initializerTryValueType = "",
        .initializerTryErrorType = "",
        .initializerTryContextReturnKind = "",
        .initializerTryOnErrorHandlerPath = "",
        .initializerTryOnErrorErrorType = "",
        .initializerTryOnErrorBoundArgCount = 0,
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .initializerDirectCallResolvedPath = "",
        .initializerDirectCallReturnKind = "",
        .initializerMethodCallResolvedPath = "",
        .initializerMethodCallReturnKind = "",
        .initializerStdlibSurfaceId = std::nullopt,
        .initializerDirectCallStdlibSurfaceId = std::nullopt,
        .initializerMethodCallStdlibSurfaceId = std::nullopt,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .bindingNameId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingName),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
    });
    semanticProgram.publishedRoutingLookups.localAutoFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto makeNameExpr = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto makeCallExpr = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto addFieldQueryFact = [](primec::SemanticProgram &semanticProgram,
                              const std::string &fieldName,
                              const std::string &queryTypeText,
                              const std::string &receiverBindingTypeText,
                              int sourceLine,
                              int sourceColumn) {
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .scopePath = "/main",
        .callName = fieldName,
        .queryTypeText = queryTypeText,
        .bindingTypeText = queryTypeText,
        .receiverBindingTypeText = receiverBindingTypeText,
        .hasResultType = false,
        .resultTypeHasValue = false,
        .resultValueType = "",
        .resultErrorType = "",
        .sourceLine = sourceLine,
        .sourceColumn = sourceColumn,
        .semanticNodeId = 0,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, fieldName),
        .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main/" + fieldName),
        .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
        .receiverBindingTypeTextId =
            primec::semanticProgramInternCallTargetString(semanticProgram, receiverBindingTypeText),
    });
  };

  auto makeFieldExpr = [](const std::string &fieldName, primec::Expr receiver) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.isFieldAccess = true;
    expr.setName(fieldName);
    expr.mutableArgs() = {receiver};
    return expr;
  };

  auto makeState = [](const primec::SemanticProgram *semanticProgram,
                      const primec::ir_lowerer::SemanticProductIndex *semanticIndex) {
    primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
    state.semanticProgram = semanticProgram;
    state.semanticIndex = semanticIndex;
    std::string error;
    CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
        {
            .inferStructExprPath =
                [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
                  return std::string("/stale/Point");
                },
            .resolveStructFieldSlot =
                [](const std::string &structPath,
                   const std::string &fieldName,
                   primec::ir_lowerer::StructSlotFieldInfo &fieldOut) {
                  if (fieldName != "x") {
                    return false;
                  }
                  if (structPath == "/main/Point") {
                    fieldOut.name = "x";
                    fieldOut.slotOffset = 0;
                    fieldOut.slotCount = 1;
                    fieldOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
                    return true;
                  }
                  if (structPath == "/stale/Point") {
                    fieldOut.name = "x";
                    fieldOut.slotOffset = 0;
                    fieldOut.slotCount = 1;
                    fieldOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
                    return true;
                  }
                  return false;
                },
            .resolveUninitializedStorage =
                [](const primec::Expr &,
                   const primec::ir_lowerer::LocalMap &,
                   primec::ir_lowerer::UninitializedStorageAccessInfo &,
                   bool &resolved) {
                  resolved = false;
                  return true;
                },
        },
        state,
        error));
    CHECK(error.empty());
    REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));
    return state;
  };

  primec::SemanticProgram semanticProgram;
  addBindingFact(semanticProgram, 991, "point", "/main/Point");
  addQueryFact(semanticProgram, 992, "/main/Point");
  addLocalAutoFact(semanticProgram, 993, "autoPoint", "main/Point");
  addBindingFact(semanticProgram, 994, "point", "i32");
  addFieldQueryFact(semanticProgram, "x", "i32", "ImageError", 42, 7);
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);
  auto state = makeState(&semanticProgram, &semanticIndex);

  ValueKind kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeFieldExpr("x", makeNameExpr("point", 991)),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Bool);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeFieldExpr("x", makeCallExpr("make_point", 992)),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Bool);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeFieldExpr("x", makeNameExpr("autoPoint", 993)),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Bool);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeFieldExpr("x", makeNameExpr("point", 994)),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  primec::Expr sourcedField = makeFieldExpr("x", makeNameExpr("point", 0));
  sourcedField.sourceLine = 42;
  sourcedField.sourceColumn = 7;
  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      sourcedField,
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Int32);

  auto syntaxState = makeState(nullptr, nullptr);
  kindOut = ValueKind::Unknown;
  CHECK(syntaxState.inferCallExprBaseKind(
      makeFieldExpr("x", makeNameExpr("point", 0)),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Int64);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup uses semantic take and borrow query facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto addQueryFact = [](primec::SemanticProgram &semanticProgram,
                         uint64_t semanticNodeId,
                         const std::string &callName,
                         const std::string &queryTypeText) {
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .scopePath = "/main",
        .callName = callName,
        .queryTypeText = queryTypeText,
        .bindingTypeText = queryTypeText,
        .receiverBindingTypeText = "",
        .hasResultType = false,
        .resultTypeHasValue = false,
        .resultValueType = "",
        .resultErrorType = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, callName),
        .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main/" + callName),
        .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
    });
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto makeStorageExpr = [] {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName("storage");
    return expr;
  };

  auto makeStorageCallExpr = [&](const std::string &callName,
                                 uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName(callName);
    expr.mutableArgs() = {makeStorageExpr()};
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto makeState = [](const primec::SemanticProgram *semanticProgram,
                      const primec::ir_lowerer::SemanticProductIndex *semanticIndex) {
    primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
    state.semanticProgram = semanticProgram;
    state.semanticIndex = semanticIndex;
    std::string error;
    CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
        {
            .inferStructExprPath =
                [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
                  return std::string();
                },
            .resolveStructFieldSlot =
                [](const std::string &,
                   const std::string &,
                   primec::ir_lowerer::StructSlotFieldInfo &) { return false; },
            .resolveUninitializedStorage =
                [](const primec::Expr &,
                   const primec::ir_lowerer::LocalMap &,
                   primec::ir_lowerer::UninitializedStorageAccessInfo &access,
                   bool &resolved) {
                  resolved = true;
                  access.typeInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
                  access.typeInfo.valueKind =
                      primec::ir_lowerer::LocalInfo::ValueKind::Int64;
                  return true;
                },
        },
        state,
        error));
    CHECK(error.empty());
    REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));
    return state;
  };

  primec::SemanticProgram semanticProgram;
  addQueryFact(semanticProgram, 995, "take", "bool");
  addQueryFact(semanticProgram, 996, "borrow", "f32");
  addQueryFact(semanticProgram, 997, "take", "/main/Widget");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);
  auto state = makeState(&semanticProgram, &semanticIndex);

  ValueKind kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeStorageCallExpr("take", 995),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Bool);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeStorageCallExpr("borrow", 996),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Float32);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeStorageCallExpr("take", 997),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeStorageCallExpr("borrow", 998),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  auto syntaxState = makeState(nullptr, nullptr);
  kindOut = ValueKind::Unknown;
  CHECK(syntaxState.inferCallExprBaseKind(
      makeStorageCallExpr("take", 0),
      primec::ir_lowerer::LocalMap{},
      kindOut));
  CHECK(kindOut == ValueKind::Int64);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup uses semantic Result.ok payload facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::SemanticProgram semanticProgram;
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "lookup",
      .queryTypeText = "bool",
      .bindingTypeText = "bool",
      .receiverBindingTypeText = "",
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .sourceLine = 0,
      .sourceColumn = 0,
      .semanticNodeId = 801,
      .provenanceHandle = 0,
      .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
      .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "lookup"),
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main/lookup"),
      .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "bool"),
      .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "bool"),
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(801, 0);
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "local",
      .name = "payload",
      .bindingTypeText = "",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 0,
      .sourceColumn = 0,
      .semanticNodeId = 803,
      .resolvedPathId = primec::InvalidSymbolId,
      .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "bool"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(803, 0);
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.semanticProgram = &semanticProgram;
  state.semanticIndex = &semanticIndex;

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
      primec::validation_test_support::defaultCallBaseSetupInput(),
      state,
      error));
  CHECK(error.empty());
  REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));

  bool fallbackCalled = false;
  state.inferExprKind = [&](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
    fallbackCalled = true;
    return ValueKind::Int64;
  };

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr payloadExpr;
  payloadExpr.setKind(primec::Expr::Kind::Call);
  payloadExpr.setName("lookup");
  payloadExpr.semanticNodeId = 801;

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultType, payloadExpr};
  okExpr.semanticNodeId = 802;

  ValueKind kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(okExpr, primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Bool);
  CHECK_FALSE(fallbackCalled);

  primec::Expr payloadName;
  payloadName.setKind(primec::Expr::Kind::Name);
  payloadName.setName("payload");
  payloadName.semanticNodeId = 803;

  primec::Expr okNameExpr = okExpr;
  okNameExpr.mutableArgs() = {resultType, payloadName};
  okNameExpr.semanticNodeId = 804;

  primec::ir_lowerer::LocalInfo stalePayload;
  stalePayload.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  stalePayload.valueKind = ValueKind::Int64;
  const primec::ir_lowerer::LocalMap locals{{"payload", stalePayload}};

  fallbackCalled = false;
  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(okNameExpr, locals, kindOut));
  CHECK(kindOut == ValueKind::Bool);
  CHECK_FALSE(fallbackCalled);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup does not infer missing Result method facts from fallback") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::SemanticProgram semanticProgram;
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.semanticProgram = &semanticProgram;
  state.semanticIndex = &semanticIndex;

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
      primec::validation_test_support::defaultCallBaseSetupInput(),
      state,
      error));
  CHECK(error.empty());
  REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));

  bool fallbackCalled = false;
  state.inferExprKind = [&](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
    fallbackCalled = true;
    return ValueKind::Int64;
  };

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr payloadExpr;
  payloadExpr.setKind(primec::Expr::Kind::Call);
  payloadExpr.setName("lookup");
  payloadExpr.semanticNodeId = 811;

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultType, payloadExpr};
  okExpr.semanticNodeId = 812;

  ValueKind kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(okExpr, primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  primec::Expr errorExpr = okExpr;
  errorExpr.setName("error");
  errorExpr.mutableArgs() = {resultType};
  errorExpr.semanticNodeId = 813;

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(errorExpr, primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  primec::Expr whyExpr = errorExpr;
  whyExpr.setName("why");
  whyExpr.semanticNodeId = 814;

  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(whyExpr, primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Unknown);
  CHECK_FALSE(fallbackCalled);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup keeps syntax Result method fallback") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
      primec::validation_test_support::defaultCallBaseSetupInput(),
      state,
      error));
  CHECK(error.empty());
  REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr payloadExpr;
  payloadExpr.setKind(primec::Expr::Kind::Literal);
  payloadExpr.intWidth = 32;
  payloadExpr.setLiteralValue(1);

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultType, payloadExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut =
      primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(okExpr, primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr errorExpr = okExpr;
  errorExpr.setName("error");
  errorExpr.mutableArgs() = {resultType};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(errorExpr, primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Bool);

  primec::Expr whyExpr = errorExpr;
  whyExpr.setName("why");

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(whyExpr, primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::String);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup uses semantic FileError receiver facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto addBindingFact = [](primec::SemanticProgram &semanticProgram,
                           uint64_t semanticNodeId,
                           const std::string &bindingTypeText) {
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
        .scopePath = "/main",
        .siteKind = "local",
        .name = "err",
        .bindingTypeText = bindingTypeText,
        .isMutable = false,
        .isEntryArgString = false,
        .isUnsafeReference = false,
        .referenceRoot = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .siteKindId = primec::semanticProgramInternCallTargetString(semanticProgram, "local"),
        .nameId = primec::semanticProgramInternCallTargetString(semanticProgram, "err"),
        .resolvedPathId = primec::InvalidSymbolId,
        .bindingTypeTextId =
            primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
        .referenceRootId = primec::InvalidSymbolId,
    });
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto makeWhyExpr = [](uint64_t receiverSemanticNodeId) {
    primec::Expr receiver;
    receiver.setKind(primec::Expr::Kind::Name);
    receiver.setName("err");
    receiver.semanticNodeId = receiverSemanticNodeId;

    primec::Expr whyExpr;
    whyExpr.setKind(primec::Expr::Kind::Call);
    whyExpr.isMethodCall = true;
    whyExpr.setName("why");
    whyExpr.mutableArgs() = {receiver};
    return whyExpr;
  };

  auto makeState = [](const primec::SemanticProgram *semanticProgram,
                      const primec::ir_lowerer::SemanticProductIndex *semanticIndex) {
    primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
    state.semanticProgram = semanticProgram;
    state.semanticIndex = semanticIndex;
    std::string error;
    CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
        {
            .inferStructExprPath =
                [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
                  return std::string();
                },
            .resolveStructFieldSlot =
                [](const std::string &,
                   const std::string &,
                   primec::ir_lowerer::StructSlotFieldInfo &) { return false; },
            .resolveUninitializedStorage =
                [](const primec::Expr &,
                   const primec::ir_lowerer::LocalMap &,
                   primec::ir_lowerer::UninitializedStorageAccessInfo &,
                   bool &resolved) {
                  resolved = false;
                  return true;
                },
        },
        state,
        error));
    CHECK(error.empty());
    REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));
    return state;
  };

  primec::SemanticProgram semanticProgram;
  addBindingFact(semanticProgram, 901, "/std/file/FileError");
  addBindingFact(semanticProgram, 902, "i32");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);
  auto state = makeState(&semanticProgram, &semanticIndex);

  ValueKind kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeWhyExpr(901), primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::String);

  primec::ir_lowerer::LocalInfo staleLocal;
  staleLocal.isFileError = true;
  primec::ir_lowerer::LocalMap staleLocals;
  staleLocals.emplace("err", staleLocal);
  kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(makeWhyExpr(902), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::Unknown);

  auto syntaxState = makeState(nullptr, nullptr);
  kindOut = ValueKind::Unknown;
  CHECK(syntaxState.inferCallExprBaseKind(makeWhyExpr(0), staleLocals, kindOut));
  CHECK(kindOut == ValueKind::String);
}

TEST_CASE("ir lowerer inference expr-kind call-base setup reads a field of a struct typed by its "
          "bare name") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  // `view` is typed `StringView`, a bare name that no struct layout is keyed by; `count` is typed `i32`.
  primec::SemanticProgram semanticProgram;
  uint64_t nextNodeId = 1;
  auto addBindingFact = [&](const std::string &bindingName, const std::string &bindingTypeText) {
    const uint64_t semanticNodeId = nextNodeId++;
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
        .scopePath = "/main",
        .siteKind = "local",
        .name = bindingName,
        .bindingTypeText = bindingTypeText,
        .isMutable = false,
        .isEntryArgString = false,
        .isUnsafeReference = false,
        .referenceRoot = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .siteKindId = primec::semanticProgramInternCallTargetString(semanticProgram, "local"),
        .nameId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingName),
        .resolvedPathId = primec::InvalidSymbolId,
        .bindingTypeTextId =
            primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
    });
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
    return semanticNodeId;
  };
  const uint64_t viewNode = addBindingFact("view", "StringView");
  const uint64_t countNode = addBindingFact("count", "i32");
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.semanticProgram = &semanticProgram;
  state.semanticIndex = &semanticIndex;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallBaseSetup(
      {
          .inferStructExprPath =
              [](const primec::Expr &, const primec::ir_lowerer::LocalMap &) {
                return std::string("/std/text/view/StringView");
              },
          .resolveStructFieldSlot =
              [](const std::string &structPath,
                 const std::string &fieldName,
                 primec::ir_lowerer::StructSlotFieldInfo &fieldOut) {
                if (structPath != "/std/text/view/StringView" || fieldName != "data") {
                  return false;
                }
                fieldOut.name = "data";
                fieldOut.slotOffset = 1;
                fieldOut.slotCount = 1;
                fieldOut.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
                return true;
              },
          .resolveUninitializedStorage =
              [](const primec::Expr &,
                 const primec::ir_lowerer::LocalMap &,
                 primec::ir_lowerer::UninitializedStorageAccessInfo &,
                 bool &resolved) {
                resolved = false;
                return true;
              },
      },
      state,
      error));
  CHECK(error.empty());
  REQUIRE(static_cast<bool>(state.inferCallExprBaseKind));

  auto makeFieldOf = [](const std::string &receiverName, uint64_t receiverNode) {
    primec::Expr receiver;
    receiver.setKind(primec::Expr::Kind::Name);
    receiver.setName(receiverName);
    receiver.semanticNodeId = receiverNode;
    primec::Expr field;
    field.setKind(primec::Expr::Kind::Call);
    field.isFieldAccess = true;
    field.setName("data");
    field.mutableArgs() = {receiver};
    return field;
  };

  // A pointer field of a struct typed by its bare name is one 64-bit slot, as it is for any other struct.
  ValueKind kindOut = ValueKind::Unknown;
  CHECK(state.inferCallExprBaseKind(
      makeFieldOf("view", viewNode), primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Int64);

  // A scalar has no fields: the receiver expression's struct path is not consulted.
  kindOut = ValueKind::Int64;
  CHECK(state.inferCallExprBaseKind(
      makeFieldOf("count", countNode), primec::ir_lowerer::LocalMap{}, kindOut));
  CHECK(kindOut == ValueKind::Unknown);
}

TEST_SUITE_END();
