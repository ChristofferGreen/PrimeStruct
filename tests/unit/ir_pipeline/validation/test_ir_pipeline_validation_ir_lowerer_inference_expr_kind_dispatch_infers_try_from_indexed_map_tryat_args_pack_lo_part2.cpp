#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer inference expr-kind dispatch uses semantic File call facts") {
  using Kind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto intern = [](primec::SemanticProgram &semanticProgram, const std::string &text) {
    return primec::semanticProgramInternCallTargetString(semanticProgram, text);
  };

  auto addQueryFact = [&](primec::SemanticProgram &semanticProgram,
                          uint64_t semanticNodeId,
                          const std::string &queryTypeText) {
    primec::SemanticProgramQueryFact fact;
    fact.scopePath = "/main";
    fact.callName = "File";
    fact.queryTypeText = queryTypeText;
    fact.bindingTypeText = queryTypeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.callNameId = intern(semanticProgram, "File");
    fact.resolvedPathId = intern(semanticProgram, "/std/file/File");
    fact.queryTypeTextId = intern(semanticProgram, queryTypeText);
    fact.bindingTypeTextId = intern(semanticProgram, queryTypeText);
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId,
        index);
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

  auto makeTryExpr = [](primec::Expr operand) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("try");
    expr.mutableArgs() = {std::move(operand)};
    return expr;
  };

  auto installDispatchSetup = [](primec::ir_lowerer::LowerInferenceSetupBootstrapState &state,
                                 std::unordered_map<std::string,
                                                    primec::ir_lowerer::HirDefinitionPtr> &defMap,
                                 std::string &inferenceError) {
    state.inferLiteralOrNameExprKind = [](const primec::ir_lowerer::HirExprView &,
                                          const primec::ir_lowerer::LocalMap &,
                                          Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.inferCallExprBaseKind = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &,
                                     Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.inferCallExprDirectReturnKind = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             Kind &kindOut) {
      kindOut = Kind::Unknown;
      return primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved;
    };
    state.inferCallExprCountAccessGpuFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                                       const primec::ir_lowerer::LocalMap &,
                                                       Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.inferCallExprOperatorFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                                 const primec::ir_lowerer::LocalMap &,
                                                 Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.inferCallExprControlFlowFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                                    const primec::ir_lowerer::LocalMap &,
                                                    std::string &,
                                                    Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.inferCallExprPointerFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                                const primec::ir_lowerer::LocalMap &,
                                                Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.resolveMethodCallDefinition =
        [](const primec::ir_lowerer::HirExprView &,
           const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
      return nullptr;
    };
    std::string setupError;
    CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
        primec::validation_test_support::defaultDispatchSetupInput(defMap, inferenceError),
        state,
        setupError));
    CHECK(setupError.empty());
    REQUIRE(static_cast<bool>(state.inferExprKind));
  };

  primec::SemanticProgram semanticProgram;
  addQueryFact(semanticProgram, 7601, "/std/file/File<Read>");
  addQueryFact(semanticProgram, 7602, "i32");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::string inferenceError;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  installDispatchSetup(state, defMap, inferenceError);

  CHECK(state.inferExprKind(makeTryExpr(makeFileCallExpr(7601)),
                            primec::ir_lowerer::LocalMap{}) == Kind::Int64);
  CHECK(state.inferExprKind(makeTryExpr(makeFileCallExpr(7602)),
                            primec::ir_lowerer::LocalMap{}) == Kind::Unknown);
  CHECK(inferenceError.empty());

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> syntaxDefMap;
  std::string syntaxInferenceError;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState syntaxState;
  installDispatchSetup(syntaxState, syntaxDefMap, syntaxInferenceError);
  CHECK(syntaxState.inferExprKind(makeTryExpr(makeFileCallExpr(0)),
                                  primec::ir_lowerer::LocalMap{}) == Kind::Int64);
  CHECK(syntaxInferenceError.empty());
}

TEST_CASE("ir lowerer inference expr-kind dispatch uses semantic Result method facts") {
  using Kind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto intern = [](primec::SemanticProgram &semanticProgram, const std::string &text) {
    return primec::semanticProgramInternCallTargetString(semanticProgram, text);
  };

  auto addPayloadBindingFact = [&](primec::SemanticProgram &semanticProgram,
                                   uint64_t semanticNodeId,
                                   const std::string &name,
                                   const std::string &bindingTypeText) {
    primec::SemanticProgramBindingFact fact;
    fact.scopePath = "/main";
    fact.siteKind = "local";
    fact.name = name;
    fact.bindingTypeText = bindingTypeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.siteKindId = intern(semanticProgram, "local");
    fact.nameId = intern(semanticProgram, name);
    fact.bindingTypeTextId = intern(semanticProgram, bindingTypeText);
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
        semanticNodeId,
        index);
  };

  auto addPayloadQueryFact = [&](primec::SemanticProgram &semanticProgram,
                                 uint64_t semanticNodeId,
                                 const std::string &callName,
                                 const std::string &queryTypeText) {
    primec::SemanticProgramQueryFact fact;
    fact.scopePath = "/main";
    fact.callName = callName;
    fact.queryTypeText = queryTypeText;
    fact.bindingTypeText = queryTypeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.callNameId = intern(semanticProgram, callName);
    fact.resolvedPathId = intern(semanticProgram, "/main/" + callName);
    fact.queryTypeTextId = intern(semanticProgram, queryTypeText);
    fact.bindingTypeTextId = intern(semanticProgram, queryTypeText);
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(std::move(fact));
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId,
        index);
  };

  auto installDispatchSetup = [](primec::ir_lowerer::LowerInferenceSetupBootstrapState &state,
                                 std::unordered_map<std::string,
                                                    primec::ir_lowerer::HirDefinitionPtr> &defMap,
                                 std::string &inferenceError) {
    state.inferLiteralOrNameExprKind = [](const primec::ir_lowerer::HirExprView &expr,
                                          const primec::ir_lowerer::LocalMap &locals,
                                          Kind &kindOut) {
      kindOut = Kind::Unknown;
      if (expr.kind() != primec::Expr::Kind::Name) {
        return false;
      }
      auto it = locals.find(expr.name());
      if (it == locals.end() || it->second.kind != primec::ir_lowerer::LocalInfo::Kind::Value) {
        return false;
      }
      kindOut = it->second.valueKind;
      return true;
    };
    state.inferCallExprBaseKind = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &,
                                     Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.inferCallExprDirectReturnKind = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             Kind &kindOut) {
      kindOut = Kind::Unknown;
      return primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved;
    };
    state.inferCallExprCountAccessGpuFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                                       const primec::ir_lowerer::LocalMap &,
                                                       Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.inferCallExprOperatorFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                                 const primec::ir_lowerer::LocalMap &,
                                                 Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.inferCallExprControlFlowFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                                    const primec::ir_lowerer::LocalMap &,
                                                    std::string &,
                                                    Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.inferCallExprPointerFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                                const primec::ir_lowerer::LocalMap &,
                                                Kind &kindOut) {
      kindOut = Kind::Unknown;
      return false;
    };
    state.resolveMethodCallDefinition =
        [](const primec::ir_lowerer::HirExprView &,
           const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
      return nullptr;
    };
    std::string setupError;
    CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
        primec::validation_test_support::defaultDispatchSetupInput(defMap, inferenceError),
        state,
        setupError));
    CHECK(setupError.empty());
    REQUIRE(static_cast<bool>(state.inferExprKind));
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

  auto makeResultMethodExpr = [&](const std::string &methodName,
                                  std::vector<primec::Expr> args,
                                  uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName(methodName);
    expr.isMethodCall = true;
    expr.semanticNodeId = semanticNodeId;
    expr.mutableArgs() = {makeNameExpr("Result", 0)};
    for (auto &arg : args) {
      expr.mutableArgs().push_back(std::move(arg));
    }
    return expr;
  };

  auto makeTryExpr = [](primec::Expr operand) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("try");
    expr.mutableArgs() = {std::move(operand)};
    return expr;
  };

  primec::SemanticProgram semanticProgram;
  addPayloadQueryFact(semanticProgram, 7601, "lookup", "bool");
  addPayloadBindingFact(semanticProgram, 7602, "payload", "bool");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::LocalInfo stalePayload;
  stalePayload.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  stalePayload.valueKind = Kind::Int64;
  const primec::ir_lowerer::LocalMap staleLocals{{"payload", stalePayload}};

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::string inferenceError;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  installDispatchSetup(state, defMap, inferenceError);

  CHECK(state.inferExprKind(
            makeResultMethodExpr("ok", {makeCallExpr("lookup", 7601)}, 7603),
            staleLocals) == Kind::Bool);
  CHECK(state.inferExprKind(
            makeResultMethodExpr("ok", {makeNameExpr("payload", 7602)}, 7604),
            staleLocals) == Kind::Bool);
  CHECK(state.inferExprKind(
            makeTryExpr(makeResultMethodExpr("ok", {makeCallExpr("lookup", 7601)}, 7605)),
            staleLocals) == Kind::Bool);
  CHECK(state.inferExprKind(makeResultMethodExpr("error", {}, 7606), staleLocals) ==
        Kind::Unknown);
  CHECK(state.inferExprKind(makeResultMethodExpr("why", {}, 7607), staleLocals) ==
        Kind::Unknown);
  CHECK(inferenceError.empty());

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> syntaxDefMap;
  std::string syntaxInferenceError;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState syntaxState;
  installDispatchSetup(syntaxState, syntaxDefMap, syntaxInferenceError);
  CHECK(syntaxState.inferExprKind(
            makeResultMethodExpr("ok", {makeNameExpr("payload", 0)}, 0),
            staleLocals) == Kind::Int64);
  CHECK(syntaxState.inferExprKind(makeResultMethodExpr("error", {}, 0), staleLocals) ==
        Kind::Bool);
  CHECK(syntaxState.inferExprKind(makeResultMethodExpr("why", {}, 0), staleLocals) ==
        Kind::String);
  CHECK(syntaxInferenceError.empty());
}

TEST_CASE("ir lowerer inference expr-kind dispatch setup validates dependencies") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string inferenceError;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .error = &inferenceError,
      },
      state,
      error));
  CHECK(error == "native backend missing inference expr-kind dispatch setup dependency: defMap");
}

TEST_CASE("ir lowerer return/calls setup wires emitFileErrorWhy callback") {
  primec::IrFunction function;
  function.name = "/main";
  primec::ir_lowerer::LowerReturnCallsEmitFileErrorWhyFn emitFileErrorWhy;
  int32_t internedCount = 0;
  std::string error;

  CHECK(primec::ir_lowerer::runLowerReturnCallsSetup(
      {
          .function = &function,
          .internString = [&](const std::string &) {
            return internedCount++;
          },
      },
      emitFileErrorWhy,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(emitFileErrorWhy));

  const size_t before = function.instructions.size();
  CHECK(emitFileErrorWhy(7));
  CHECK(function.instructions.size() > before);
}

TEST_CASE("ir lowerer return/calls setup validates dependencies") {
  primec::IrFunction function;
  primec::ir_lowerer::LowerReturnCallsEmitFileErrorWhyFn emitFileErrorWhy;
  std::string error;

  CHECK_FALSE(primec::ir_lowerer::runLowerReturnCallsSetup(
      {
          .function = nullptr,
          .internString = [&](const std::string &) { return 0; },
      },
      emitFileErrorWhy,
      error));
  CHECK(error == "native backend missing return/calls setup dependency: function");
  CHECK_FALSE(static_cast<bool>(emitFileErrorWhy));

  CHECK_FALSE(primec::ir_lowerer::runLowerReturnCallsSetup(
      {
          .function = &function,
          .internString = {},
      },
      emitFileErrorWhy,
      error));
  CHECK(error == "native backend missing return/calls setup dependency: internString");
  CHECK_FALSE(static_cast<bool>(emitFileErrorWhy));
}

TEST_CASE("ir lowerer statements/calls step emits assign-or-expr fallback") {
  primec::Expr stmt;
  stmt.setKind(primec::Expr::Kind::Name);
  stmt.setName("value");

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valueInfo;
  valueInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  valueInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  valueInfo.index = 7;
  locals.emplace("value", valueInfo);

  int emitExprCalls = 0;
  int allocTempCalls = 0;
  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerStatementsCallsStep(
      {
          .inferExprKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
              },
          .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string(); },
          .emitExpr =
              [&](const primec::ir_lowerer::HirExprView &expr,
                  const primec::ir_lowerer::LocalMap &localsIn) {
                ++emitExprCalls;
                auto it = localsIn.find(expr.name());
                if (it == localsIn.end()) {
                  return false;
                }
                instructions.push_back({primec::IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index)});
                return true;
              },
          .allocTempLocal = [&]() { return allocTempCalls++; },
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
          .findDefinitionByPath =
              [](const std::string &) {
                return static_cast<primec::ir_lowerer::HirDefinitionPtr>(nullptr);
              },
          .resolveDestroyHelperForStruct =
              [](const std::string &) {
                return static_cast<primec::ir_lowerer::HirDefinitionPtr>(nullptr);
              },
          .resolveMoveHelperForStruct =
              [](const std::string &) {
                return static_cast<primec::ir_lowerer::HirDefinitionPtr>(nullptr);
              },
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveStructSlotLayout = {},
          .resolveMethodCallDefinition =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return static_cast<primec::ir_lowerer::HirDefinitionPtr>(nullptr);
              },
          .resolveDefinitionCall =
              [](const primec::ir_lowerer::HirExprView &) {
                return static_cast<primec::ir_lowerer::HirDefinitionPtr>(nullptr);
              },
          .getReturnInfo = [](const std::string &,
                              primec::ir_lowerer::ReturnInfo &) { return false; },
          .emitInlineDefinitionCall = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::HirDefinitionView &,
                                         const primec::ir_lowerer::LocalMap &,
                                         bool) { return false; },
          .emitArrayIndexOutOfBounds = []() {},
          .emitVectorCapacityExceeded = []() {},
          .emitVectorPopOnEmpty = []() {},
          .emitVectorIndexOutOfBounds = []() {},
          .emitVectorReserveNegative = []() {},
          .emitVectorReserveExceeded = []() {},
          .instructions = &instructions,
      },
      stmt,
      locals,
      error));
  CHECK(error.empty());
  CHECK(emitExprCalls == 1);
  CHECK(allocTempCalls == 0);
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].op == primec::IrOpcode::Pop);
}

TEST_SUITE_END();
