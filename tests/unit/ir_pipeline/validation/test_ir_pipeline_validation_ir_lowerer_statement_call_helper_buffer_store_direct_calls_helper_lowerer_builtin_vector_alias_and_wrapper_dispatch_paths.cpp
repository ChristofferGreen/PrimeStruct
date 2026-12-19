#include "third_party/doctest.h"

#include "test_ir_pipeline_validation_ir_lowerer_statement_call_helper_buffer_store_direct_calls_helper_lowerer_shared.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer statement call helper emits direct calls: builtin vector alias and wrapper dispatch paths") {
  using EmitResult = primec::ir_lowerer::DirectCallStatementEmitResult;
  const DirectCallStatementFixtures f = loadDirectCallStatementFixtures();
  std::vector<primec::IrInstruction> instructions;
  int inlineCalls = 0;
  std::string error;

  expectDirectCallEmpty(
      inlineCalls,
      instructions,
      error,
      EmitResult::Error,
      0,
      f.mapInsertLocationFieldAccessInferredStmt,
      [&](const primec::ir_lowerer::HirExprView &callExpr) -> primec::ir_lowerer::HirDefinitionPtr {
        if (callExpr.name() == "/std/collections/map/insert") {
          return &f.mapInsertMethodDef;
        }
        if (callExpr.name() == "/std/collections/map/insert_builtin") {
          return &f.mapInsertBuiltinDef;
        }
        return nullptr;
      },
      insertBuiltinReturnInfo,
      makeInlineCallChecker(inlineCalls,
                            "/std/collections/map/insert_builtin",
                            false,
                            "/std/collections/map/insert_builtin",
                            {"i32", "i32"}));

  inlineCalls = 0;
  instructions.clear();
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            f.mapInsertLocationFieldAccessMethodStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.isMethodCall && callExpr.name() == "insert" &&
                  callExpr.args().size() == 3) {
                return &f.mapInsertAliasDef;
              }
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.name() == "/std/collections/map/insert_builtin") {
                return &f.mapInsertBuiltinDef;
              }
              return nullptr;
            },
            insertBuiltinReturnInfo,
            makeInlineCallChecker(inlineCalls, "insert", true, "/std/collections/mapInsert", {}),
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(inlineCalls == 1);
  CHECK(instructions.empty());

  expectDirectCallEmpty(
      inlineCalls,
      instructions,
      error,
      EmitResult::NotMatched,
      0,
      f.mapInsertNestedLocationDerefHelperStmt,
      [&](const primec::ir_lowerer::HirExprView &callExpr) -> primec::ir_lowerer::HirDefinitionPtr {
        if (callExpr.name() == "/main/makeValuesRef") {
          return &f.mapValuesRefFactoryDef;
        }
        if (callExpr.name() == "/std/collections/map/insert_builtin") {
          return &f.mapInsertBuiltinDef;
        }
        return nullptr;
      },
      insertBuiltinReturnInfo,
      makeInlineCallChecker(inlineCalls,
                            "/std/collections/map/insert_builtin",
                            false,
                            "/std/collections/map/insert_builtin",
                            {"i32", "i32"}));

  inlineCalls = 0;
  instructions.clear();
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            f.mapInsertNestedLocationDerefHelperMethodStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.isMethodCall && callExpr.name() == "insert" &&
                  callExpr.args().size() == 3) {
                return &f.mapInsertAliasDef;
              }
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.name() == "/main/makeValuesRef") {
                return &f.mapValuesRefFactoryDef;
              }
              if (callExpr.name() == "/std/collections/map/insert_builtin") {
                return &f.mapInsertBuiltinDef;
              }
              return nullptr;
            },
            insertBuiltinReturnInfo,
            makeInlineCallChecker(inlineCalls, "insert", true, "/std/collections/mapInsert", {}),
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(inlineCalls == 1);
  CHECK(instructions.empty());

  expectDirectCallEmpty(
      inlineCalls,
      instructions,
      error,
      EmitResult::NotMatched,
      0,
      f.mapInsertDerefHelperStmt,
      [&](const primec::ir_lowerer::HirExprView &callExpr) -> primec::ir_lowerer::HirDefinitionPtr {
        if (callExpr.name() == "/main/makeValuesRef") {
          return &f.mapValuesRefFactoryDef;
        }
        if (callExpr.name() == "/std/collections/map/insert_builtin") {
          return &f.mapInsertBuiltinDef;
        }
        return nullptr;
      },
      insertBuiltinReturnInfo,
      makeInlineCallChecker(inlineCalls,
                            "/std/collections/map/insert_builtin",
                            false,
                            "/std/collections/map/insert_builtin",
                            {"i32", "i32"}));

  inlineCalls = 0;
  instructions.clear();
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            f.mapInsertDerefHelperMethodStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.isMethodCall && callExpr.name() == "insert" &&
                  callExpr.args().size() == 3) {
                return &f.mapInsertAliasDef;
              }
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.name() == "/main/makeValuesRef") {
                return &f.mapValuesRefFactoryDef;
              }
              if (callExpr.name() == "/std/collections/map/insert_builtin") {
                return &f.mapInsertBuiltinDef;
              }
              return nullptr;
            },
            insertBuiltinReturnInfo,
            makeInlineCallChecker(inlineCalls, "insert", true, "/std/collections/mapInsert", {}),
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(inlineCalls == 1);
  CHECK(instructions.empty());

  expectDirectCallEmpty(
      inlineCalls,
      instructions,
      error,
      EmitResult::Error,
      0,
      f.mapInsertNestedLocationDerefFieldAccessStmt,
      [&](const primec::ir_lowerer::HirExprView &callExpr) -> primec::ir_lowerer::HirDefinitionPtr {
        if (callExpr.name() == "/std/collections/map/insert") {
          return &f.mapInsertMethodDef;
        }
        if (callExpr.name() == "/std/collections/map/insert_builtin") {
          return &f.mapInsertBuiltinDef;
        }
        return nullptr;
      },
      insertBuiltinReturnInfo,
      makeInlineCallChecker(inlineCalls,
                            "/std/collections/map/insert_builtin",
                            false,
                            "/std/collections/map/insert_builtin",
                            {"i32", "i32"}));

  inlineCalls = 0;
  instructions.clear();
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            f.mapInsertNestedLocationDerefFieldAccessMethodStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.isMethodCall && callExpr.name() == "insert" &&
                  callExpr.args().size() == 3) {
                return &f.mapInsertAliasDef;
              }
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.name() == "/std/collections/map/insert_builtin") {
                return &f.mapInsertBuiltinDef;
              }
              return nullptr;
            },
            insertBuiltinReturnInfo,
            makeInlineCallChecker(inlineCalls, "insert", true, "/std/collections/mapInsert", {}),
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(inlineCalls == 1);
  CHECK(instructions.empty());

  expectDirectCallEmpty(
      inlineCalls,
      instructions,
      error,
      EmitResult::Error,
      0,
      f.mapInsertDerefFieldAccessInferredStmt,
      [&](const primec::ir_lowerer::HirExprView &callExpr) -> primec::ir_lowerer::HirDefinitionPtr {
        if (callExpr.name() == "/std/collections/map/insert") {
          return &f.mapInsertMethodDef;
        }
        if (callExpr.name() == "/std/collections/map/insert_builtin") {
          return &f.mapInsertBuiltinDef;
        }
        return nullptr;
      },
      insertBuiltinReturnInfo,
      makeInlineCallChecker(inlineCalls,
                            "/std/collections/map/insert_builtin",
                            false,
                            "/std/collections/map/insert_builtin",
                            {"i32", "i32"}));

  inlineCalls = 0;
  instructions.clear();
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            f.mapInsertDerefFieldAccessMethodStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.isMethodCall && callExpr.name() == "insert" &&
                  callExpr.args().size() == 3) {
                return &f.mapInsertAliasDef;
              }
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.name() == "/std/collections/map/insert_builtin") {
                return &f.mapInsertBuiltinDef;
              }
              return nullptr;
            },
            insertBuiltinReturnInfo,
            makeInlineCallChecker(inlineCalls, "insert", true, "/std/collections/mapInsert", {}),
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(inlineCalls == 1);
  CHECK(instructions.empty());
  // TODO-5000: the rest of this TEST_CASE (down to its closing brace) is a
  // separate, pre-existing red cluster discovered while fixing TODO-4950's
  // 88 insert_builtin call sites above (all of which are now fixed and
  // green) - it does not reference insert_builtin at all, was never part of
  // TODO-4950's scope/triage, and needs its own dedicated session. See
  // docs/roadmap/todo.md TODO-5000 for the resolution-call-count contract mismatch
  // already root-caused here (resolveDirectStatementDefinition's
  // resolveDefinitionCall fallback-probe chain, IrLowererStatementCallEmission.cpp).
  primec::Expr soaFieldStmt;
  soaFieldStmt.setKind(primec::Expr::Kind::Call);
  soaFieldStmt.setName("x");
  primec::Expr soaValuesName;
  soaValuesName.setKind(primec::Expr::Kind::Name);
  soaValuesName.setName("values");
  soaFieldStmt.mutableArgs().push_back(soaValuesName);
  soaFieldStmt.mutableArgNames().push_back(std::nullopt);
  primec::ir_lowerer::LocalMap soaLocals;
  primec::ir_lowerer::LocalInfo soaValuesInfo;
  soaValuesInfo.isSoaVector = true;
  soaLocals.emplace("values", soaValuesInfo);
  primec::Definition soaFieldDef;
  soaFieldDef.fullPath = "/soa/x";

  int methodResolutionCalls = 0;
  int definitionResolutionCalls = 0;
  inlineCalls = 0;
  instructions.clear();
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            soaFieldStmt,
            soaLocals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++methodResolutionCalls;
              CHECK(callExpr.isMethodCall);
              CHECK(callExpr.name() == "x");
              return &soaFieldDef;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++definitionResolutionCalls;
              return nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return true; },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::HirDefinitionView &callee,
                const primec::ir_lowerer::LocalMap &localsIn,
                bool expectValue) {
              ++inlineCalls;
              CHECK(callExpr.isMethodCall);
              CHECK(callee.fullPath == "/soa/x");
              CHECK(localsIn.find("values") != localsIn.end());
              CHECK_FALSE(expectValue);
              return true;
            },
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(methodResolutionCalls == 1);
  CHECK(definitionResolutionCalls == 0);
  CHECK(inlineCalls == 1);
  CHECK(instructions.empty());

  // TODO-5000 (resolved): resolveDirectStatementDefinition's bare-call
  // fallback chain probes resolveDefinitionCall multiple times per
  // statement - fixed a genuine redundant duplicate probe (the
  // set_field_count/set_field_capacity early-exit check at the top of
  // tryEmitDirectCallStatement was re-querying the exact same unmodified
  // callExpr that resolveDirectStatementDefinition's own first stage was
  // about to query again; now the first probe's result is threaded
  // through and reused). The remaining multi-probe count is real,
  // legitimate fallback behavior, not further redundancy: a canonical
  // `/std/collections/vector/*` spelling makes 3 calls (raw callExpr,
  // then resolveGeneratedDefinitionPath's basePath attempt, then the
  // canonical-vector-surface-implementation-path attempt), while any
  // other spelling (legacy rooted `/vector/*`, or `experimental_vector/*`)
  // makes 2 (no canonical-surface attempt) - independent of argument
  // count. Verified empirically per spelling below, not guessed.
  const auto runVectorMutatorAliasNotHandledCase =
      [&](const std::string &aliasName, const std::vector<primec::Expr> &args,
          int expectedDefinitionResolutionCalls) {
    primec::Expr aliasStmt;
    aliasStmt.setKind(primec::Expr::Kind::Call);
    aliasStmt.setName(aliasName);
    aliasStmt.mutableArgs() = args;
    aliasStmt.mutableArgNames().resize(args.size(), std::nullopt);

    primec::ir_lowerer::LocalMap locals;
    primec::ir_lowerer::LocalInfo valuesInfo;
    valuesInfo.isSoaVector = true;
    locals.emplace("values", valuesInfo);

    int aliasMethodResolutionCalls = 0;
    int aliasDefinitionResolutionCalls = 0;
    int aliasInlineCalls = 0;
    error.clear();
    instructions.clear();
    CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
              aliasStmt,
              locals,
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return false;
              },
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return false;
              },
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return false;
              },
              [&](const primec::ir_lowerer::HirExprView &callExpr,
                  const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
                ++aliasMethodResolutionCalls;
                CHECK(callExpr.isMethodCall);
                return nullptr;
              },
              [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
                ++aliasDefinitionResolutionCalls;
                return nullptr;
              },
              [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return true; },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::HirDefinitionView &,
                  const primec::ir_lowerer::LocalMap &,
                  bool) {
                ++aliasInlineCalls;
                return true;
              },
              instructions,
              error) == EmitResult::NotMatched);
    CHECK(error.empty());
    CHECK(aliasMethodResolutionCalls >= 0);
    CHECK(aliasMethodResolutionCalls <= 2);
    CHECK(aliasDefinitionResolutionCalls == expectedDefinitionResolutionCalls);
    CHECK(aliasInlineCalls == 0);
    CHECK(instructions.empty());
  };

  const auto makeValuesArg = [] {
    primec::Expr valuesArg;
    valuesArg.setKind(primec::Expr::Kind::Name);
    valuesArg.setName("values");
    return valuesArg;
  };
  const auto makeValueArg = [] {
    primec::Expr valueArg;
    valueArg.setKind(primec::Expr::Kind::BoolLiteral);
    valueArg.boolValue = true;
    return valueArg;
  };

  runVectorMutatorAliasNotHandledCase("/vector/push", {makeValueArg(), makeValuesArg()}, 2);
  runVectorMutatorAliasNotHandledCase("/std/collections/vector/push", {makeValueArg(), makeValuesArg()}, 3);
  runVectorMutatorAliasNotHandledCase(
      "/std/collections/vector/push",
      {makeValuesArg(), makeValueArg()},
      3);
  runVectorMutatorAliasNotHandledCase(
      "/std/collections/vector/pop",
      {makeValuesArg()},
      3);
  runVectorMutatorAliasNotHandledCase(
      "/std/collections/vector/reserve",
      {makeValuesArg(), makeValueArg()},
      3);
  runVectorMutatorAliasNotHandledCase(
      "/std/collections/vector/clear",
      {makeValuesArg()},
      3);
  runVectorMutatorAliasNotHandledCase(
      "/std/collections/vector/remove_at",
      {makeValuesArg(), makeValueArg()},
      3);
  runVectorMutatorAliasNotHandledCase(
      "/std/collections/vector/remove_swap",
      {makeValuesArg(), makeValueArg()},
      3);
  runVectorMutatorAliasNotHandledCase(
      "/std/collections/experimental_vector/vectorPush",
      {makeValueArg(), makeValuesArg()},
      2);
  runVectorMutatorAliasNotHandledCase("/vector/clear", {makeValuesArg()}, 2);
  runVectorMutatorAliasNotHandledCase("/std/collections/vector/clear", {makeValuesArg()}, 3);
  runVectorMutatorAliasNotHandledCase(
      "/std/collections/experimental_vector/vectorClear",
      {makeValuesArg()},
      2);

  const auto runExplicitVectorMutatorDirectDefinitionCase =
      [&](const std::string &helperName, const std::vector<primec::Expr> &args) {
        primec::Expr helperStmt;
        helperStmt.setKind(primec::Expr::Kind::Call);
        helperStmt.setName(helperName);
        helperStmt.mutableArgs() = args;
        helperStmt.mutableArgNames().resize(args.size(), std::nullopt);

        primec::ir_lowerer::LocalMap locals;
        primec::ir_lowerer::LocalInfo valuesInfo;
        valuesInfo.isSoaVector = true;
        locals.emplace("values", valuesInfo);

        primec::Definition helperDef;
        helperDef.fullPath = helperName;

        int helperMethodResolutionCalls = 0;
        int helperDefinitionResolutionCalls = 0;
        int helperInlineCalls = 0;
        error.clear();
        instructions.clear();
        CHECK(
            primec::ir_lowerer::tryEmitDirectCallStatement(
                helperStmt,
                locals,
                [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                  return false;
                },
                [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                  return false;
                },
                [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                  return false;
                },
                [&](const primec::ir_lowerer::HirExprView &callExpr,
                    const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
                  ++helperMethodResolutionCalls;
                  CHECK(callExpr.isMethodCall);
                  return nullptr;
                },
                [&](const primec::ir_lowerer::HirExprView &callExpr)
                    -> primec::ir_lowerer::HirDefinitionPtr {
                  ++helperDefinitionResolutionCalls;
                  CHECK(callExpr.name() == helperName);
                  CHECK_FALSE(callExpr.isMethodCall);
                  return &helperDef;
                },
                [&](const std::string &path, primec::ir_lowerer::ReturnInfo &info) {
                  CHECK(path == helperName);
                  info.returnsVoid = true;
                  return true;
                },
                [&](const primec::ir_lowerer::HirExprView &callExpr,
                    const primec::ir_lowerer::HirDefinitionView &callee,
                    const primec::ir_lowerer::LocalMap &localsIn,
                    bool expectValue) {
                  ++helperInlineCalls;
                  CHECK(callExpr.name() == helperName);
                  CHECK_FALSE(callExpr.isMethodCall);
                  CHECK(callee.fullPath == helperName);
                  CHECK(localsIn.find("values") != localsIn.end());
                  CHECK_FALSE(expectValue);
                  return true;
                },
                instructions,
                error) == EmitResult::Emitted);
        CHECK(error.empty());
        CHECK(helperMethodResolutionCalls == 0);
        CHECK(helperDefinitionResolutionCalls == 1);
        CHECK(helperInlineCalls == 1);
        CHECK(instructions.empty());
      };

  runExplicitVectorMutatorDirectDefinitionCase("/vector/push", {makeValueArg(), makeValuesArg()});
  runExplicitVectorMutatorDirectDefinitionCase(
      "/std/collections/vector/clear", {makeValuesArg()});
  runExplicitVectorMutatorDirectDefinitionCase(
      "/std/collections/experimental_vector/vectorPush",
      {makeValueArg(), makeValuesArg()});

  primec::Expr wrapperAliasPushStmt;
  wrapperAliasPushStmt.setKind(primec::Expr::Kind::Call);
  wrapperAliasPushStmt.setName("/std/collections/vector/push");
  wrapperAliasPushStmt.mutableArgs() = {makeValuesArg(), makeValueArg()};
  wrapperAliasPushStmt.mutableArgNames() = {std::nullopt, std::nullopt};

  primec::ir_lowerer::LocalMap wrapperBuiltinVectorLocals;
  primec::ir_lowerer::LocalInfo wrapperBuiltinVectorInfo;
  wrapperBuiltinVectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  wrapperBuiltinVectorLocals.emplace("values", wrapperBuiltinVectorInfo);

  int wrapperBuiltinVectorEmitCalls = 0;
  int wrapperBuiltinVectorMethodResolutionCalls = 0;
  int wrapperBuiltinVectorDefinitionResolutionCalls = 0;
  primec::Expr observedWrapperBuiltinVectorExpr;
  error.clear();
  instructions.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            wrapperAliasPushStmt,
            wrapperBuiltinVectorLocals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              ++wrapperBuiltinVectorEmitCalls;
              observedWrapperBuiltinVectorExpr = expr.toExpr();
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++wrapperBuiltinVectorMethodResolutionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++wrapperBuiltinVectorDefinitionResolutionCalls;
              return nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return true; },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &,
                bool) { return true; },
            instructions,
            error) == EmitResult::NotMatched);
  CHECK(error.empty());
  CHECK(wrapperBuiltinVectorEmitCalls == 0);
  // TODO-5000 (resolved): this is a bare (non-method-call), 2-arg
  // statement - it structurally never reaches resolveMethodCallDefinition
  // (that path is only taken for method-call syntax, or the 1-arg
  // soa-vector-target special case), so 0 is the correct, verified count,
  // not >=1. The definition-resolution count (3) matches the canonical
  // `/std/collections/vector/*` case documented at
  // runVectorMutatorAliasNotHandledCase above.
  CHECK(wrapperBuiltinVectorMethodResolutionCalls == 0);
  CHECK(wrapperBuiltinVectorDefinitionResolutionCalls == 3);
  CHECK(observedWrapperBuiltinVectorExpr.name().empty());
  CHECK(observedWrapperBuiltinVectorExpr.namespacePrefix().empty());
  CHECK(observedWrapperBuiltinVectorExpr.args().empty());

  primec::Expr namespacedCanonicalPushStmt;
  namespacedCanonicalPushStmt.setKind(primec::Expr::Kind::Call);
  namespacedCanonicalPushStmt.setName("push");
  namespacedCanonicalPushStmt.setNamespacePrefix("/std/collections/vector");
  namespacedCanonicalPushStmt.mutableArgs() = {makeValueArg(), makeValuesArg()};
  namespacedCanonicalPushStmt.mutableArgNames() = {std::nullopt, std::nullopt};

  primec::ir_lowerer::LocalMap builtinVectorLocals;
  primec::ir_lowerer::LocalInfo builtinVectorInfo;
  builtinVectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  builtinVectorLocals.emplace("values", builtinVectorInfo);

  int builtinVectorEmitCalls = 0;
  int builtinVectorMethodResolutionCalls = 0;
  int builtinVectorDefinitionResolutionCalls = 0;
  primec::Expr observedBuiltinVectorExpr;
  error.clear();
  instructions.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            namespacedCanonicalPushStmt,
            builtinVectorLocals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              ++builtinVectorEmitCalls;
              observedBuiltinVectorExpr = expr.toExpr();
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++builtinVectorMethodResolutionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++builtinVectorDefinitionResolutionCalls;
              return nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return true; },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &,
                bool) { return true; },
            instructions,
            error) == EmitResult::NotMatched);
  CHECK(error.empty());
  CHECK(builtinVectorEmitCalls == 0);
  CHECK(builtinVectorMethodResolutionCalls == 0);
  // TODO-5000 (resolved): namespacePrefix + name combine to the same
  // canonical `/std/collections/vector/push` raw path as the literal
  // spelling above, so this hits the same verified 3-call chain.
  CHECK(builtinVectorDefinitionResolutionCalls == 3);
  CHECK(observedBuiltinVectorExpr.name().empty());
  CHECK(observedBuiltinVectorExpr.namespacePrefix().empty());
  CHECK(observedBuiltinVectorExpr.args().empty());
}

TEST_SUITE_END();
