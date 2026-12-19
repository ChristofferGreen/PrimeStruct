#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer call helpers dispatch inline calls with locals") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo marker;
  marker.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  marker.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("ctx", marker);

  primec::Definition callee;
  callee.fullPath = "/pkg/helper";

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.setName("helper");
  methodCall.isMethodCall = true;

  std::string error;
  int emitCalls = 0;
  CHECK(
      primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
          methodCall,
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
          [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &localMap)
              -> primec::ir_lowerer::HirDefinitionPtr {
            CHECK(localMap.count("ctx") == 1);
            return &callee;
          },
          [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
            CHECK(false);
            return nullptr;
          },
          [&](const primec::ir_lowerer::HirExprView &,
              const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
              const primec::ir_lowerer::LocalMap &localMap) {
            ++emitCalls;
            CHECK(localMap.count("ctx") == 1);
            CHECK(resolvedCallee.fullPath == "/pkg/helper");
            return true;
          },
          error) == Result::Emitted);
  CHECK(emitCalls == 1);

  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::Error);

  primec::Expr methodCountCall;
  methodCountCall.setKind(primec::Expr::Kind::Call);
  methodCountCall.setName("count");
  methodCountCall.isMethodCall = true;
  primec::Expr methodCountReceiver;
  methodCountReceiver.setKind(primec::Expr::Kind::Name);
  methodCountReceiver.setName("ctx");
  methodCountCall.mutableArgs().push_back(methodCountReceiver);
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodCountCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) { return false; },
            error) == Result::NotHandled);
  CHECK(error == "stale");

  primec::ir_lowerer::LocalInfo soaCountInfo;
  soaCountInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  soaCountInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  soaCountInfo.isSoaVector = true;
  locals.emplace("soa_values", soaCountInfo);
  methodCountCall.mutableArgs().front().setName("soa_values");
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodCountCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::NotHandled);
  CHECK(error.empty());

  int soaEmitCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodCountCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &callee; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
                const primec::ir_lowerer::LocalMap &) {
              ++soaEmitCalls;
              CHECK(resolvedCallee.fullPath == "/pkg/helper");
              return true;
            },
            error) == Result::Emitted);
  CHECK(soaEmitCalls == 1);
  CHECK(error.empty());

  primec::Expr methodGetCall;
  methodGetCall.setKind(primec::Expr::Kind::Call);
  methodGetCall.setName("get");
  methodGetCall.isMethodCall = true;
  methodGetCall.mutableArgs().push_back(methodCountReceiver);
  primec::Expr indexArg;
  indexArg.setKind(primec::Expr::Kind::Literal);
  indexArg.intWidth = 32;
  indexArg.setLiteralValue(0);
  methodGetCall.mutableArgs().push_back(indexArg);
  methodGetCall.mutableArgs().front().setName("soa_values");
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodGetCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::Error);
  CHECK_FALSE(error.empty());

  int soaGetEmitCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodGetCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &callee; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
                const primec::ir_lowerer::LocalMap &) {
              ++soaGetEmitCalls;
              CHECK(resolvedCallee.fullPath == "/pkg/helper");
              return true;
            },
            error) == Result::Emitted);
  CHECK(soaGetEmitCalls == 1);
  CHECK(error.empty());

  primec::Expr methodRefCall = methodGetCall;
  methodRefCall.setName("ref");
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodRefCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::Error);
  CHECK_FALSE(error.empty());

  int soaRefEmitCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodRefCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &callee; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
                const primec::ir_lowerer::LocalMap &) {
              ++soaRefEmitCalls;
              CHECK(resolvedCallee.fullPath == "/pkg/helper");
              return true;
            },
            error) == Result::Emitted);
  CHECK(soaRefEmitCalls == 1);
  CHECK(error.empty());

  primec::Expr callRefExpr;
  callRefExpr.setKind(primec::Expr::Kind::Call);
  callRefExpr.setName("ref");
  callRefExpr.mutableArgs().push_back(methodCountReceiver);
  callRefExpr.mutableArgs().push_back(indexArg);
  callRefExpr.mutableArgs().front().setName("soa_values");
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            callRefExpr,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");

  int soaRefCallEmitCalls = 0;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            callRefExpr,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &callee; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
                const primec::ir_lowerer::LocalMap &) {
              ++soaRefCallEmitCalls;
              CHECK(resolvedCallee.fullPath == "/pkg/helper");
              return true;
            },
            error) == Result::Emitted);
  CHECK(soaRefCallEmitCalls == 1);
  CHECK(error.empty());

  primec::Expr callFieldExpr;
  callFieldExpr.setKind(primec::Expr::Kind::Call);
  callFieldExpr.setName("x");
  callFieldExpr.mutableArgs().push_back(methodCountReceiver);
  callFieldExpr.mutableArgs().front().setName("soa_values");
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            callFieldExpr,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");

  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            callFieldExpr,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &callee; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::NotHandled);
  CHECK(error.empty());

  primec::Expr directCall;
  directCall.setKind(primec::Expr::Kind::Call);
  directCall.setName("helper");
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            directCall,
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
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) { return true; },
            error) == Result::Emitted);

  primec::ir_lowerer::LocalInfo mapInfo;
  mapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  mapInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("items", mapInfo);

  primec::Expr mapReceiver;
  mapReceiver.setKind(primec::Expr::Kind::Name);
  mapReceiver.setName("items");

  primec::Expr mapMethodContainsCall;
  mapMethodContainsCall.setKind(primec::Expr::Kind::Call);
  mapMethodContainsCall.setName("contains");
  mapMethodContainsCall.isMethodCall = true;
  mapMethodContainsCall.mutableArgs() = {mapReceiver, indexArg};

  primec::Definition mapContainsCallee;
  mapContainsCallee.fullPath = "/std/collections/map/contains";

  int mapContainsResolveMethodCalls = 0;
  int mapContainsEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            mapMethodContainsCall,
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
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++mapContainsResolveMethodCalls;
              return &mapContainsCallee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++mapContainsEmitCalls;
              return true;
            },
            error) == Result::Emitted);
  CHECK(mapContainsResolveMethodCalls == 1);
  CHECK(error == "stale");
  CHECK(mapContainsEmitCalls == 1);

  primec::Expr mapMethodInsertCall;
  mapMethodInsertCall.setKind(primec::Expr::Kind::Call);
  mapMethodInsertCall.setName("insert");
  mapMethodInsertCall.isMethodCall = true;
  mapMethodInsertCall.mutableArgs() = {mapReceiver, indexArg, indexArg};

  primec::Definition mapInsertRefCallee;
  mapInsertRefCallee.fullPath = "/std/collections/experimental_map/mapInsertRef";

  int mapInsertResolveMethodCalls = 0;
  int mapInsertEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            mapMethodInsertCall,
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
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++mapInsertResolveMethodCalls;
              return &mapInsertRefCallee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++mapInsertEmitCalls;
              return true;
            },
            error) == Result::Emitted);
  CHECK(mapInsertResolveMethodCalls == 1);
  CHECK(mapInsertEmitCalls == 1);
  CHECK(error == "stale");

  primec::Expr explicitVectorCountCall;
  explicitVectorCountCall.setKind(primec::Expr::Kind::Call);
  explicitVectorCountCall.setName("/vector/count");
  primec::Expr explicitVectorCountArg;
  explicitVectorCountArg.setKind(primec::Expr::Kind::Name);
  explicitVectorCountArg.setName("ctx");
  explicitVectorCountCall.mutableArgs().push_back(explicitVectorCountArg);
  int explicitVectorCountLocalResolveMethodCalls = 0;
  int explicitVectorCountLocalResolveDefinitionCalls = 0;
  int explicitVectorCountLocalEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            explicitVectorCountCall,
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
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++explicitVectorCountLocalResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++explicitVectorCountLocalResolveDefinitionCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++explicitVectorCountLocalEmitCalls;
              return true;
            },
            error) == Result::Emitted);
  CHECK(error == "stale");
  CHECK(explicitVectorCountLocalResolveMethodCalls == 0);
  CHECK(explicitVectorCountLocalResolveDefinitionCalls == 3);
  CHECK(explicitVectorCountLocalEmitCalls == 1);

  primec::ir_lowerer::LocalInfo vectorInfo;
  vectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  locals.emplace("values", vectorInfo);
  primec::Expr vectorReceiver;
  vectorReceiver.setKind(primec::Expr::Kind::Name);
  vectorReceiver.setName("values");
  primec::Definition vectorCountCallee;
  vectorCountCallee.fullPath = "/vector/count";
  primec::Expr vectorCountMethodCall;
  vectorCountMethodCall.setKind(primec::Expr::Kind::Call);
  vectorCountMethodCall.setName("count");
  vectorCountMethodCall.isMethodCall = true;
  vectorCountMethodCall.mutableArgs().push_back(vectorReceiver);
  int vectorCountMethodResolveCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            vectorCountMethodCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++vectorCountMethodResolveCalls;
              return &vectorCountCallee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::NotHandled);
  CHECK(vectorCountMethodResolveCalls == 0);
  CHECK(error == "stale");

  primec::Definition vectorCapacityCallee;
  vectorCapacityCallee.fullPath = "/vector/capacity";
  primec::Expr vectorCapacityMethodCall = vectorCountMethodCall;
  vectorCapacityMethodCall.setName("capacity");
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            vectorCapacityMethodCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &vectorCapacityCallee; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::NotHandled);
  CHECK(error == "stale");

  primec::Expr canonicalPushCall;
  canonicalPushCall.setKind(primec::Expr::Kind::Call);
  canonicalPushCall.setName("/std/collections/vector/push");
  canonicalPushCall.mutableArgs() = {explicitVectorCountArg, indexArg};
  int canonicalPushLocalResolveMethodCalls = 0;
  int canonicalPushLocalResolveDefinitionCalls = 0;
  int canonicalPushLocalEmitCalls = 0;
  error = "stale";
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            canonicalPushCall,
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
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalPushLocalResolveMethodCalls;
              return &callee;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++canonicalPushLocalResolveDefinitionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++canonicalPushLocalEmitCalls;
              return true;
            },
            error) == Result::Emitted);
  CHECK(canonicalPushLocalResolveMethodCalls == 1);
  CHECK(canonicalPushLocalResolveDefinitionCalls == 1);
  CHECK(canonicalPushLocalEmitCalls == 1);

  primec::Expr plainCall;
  plainCall.setKind(primec::Expr::Kind::Call);
  plainCall.setName("plain");
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            plainCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(false);
              return false;
            },
            error) == Result::NotHandled);
}

TEST_CASE("ir lowerer call helpers leave direct experimental map helpers unadapted") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::ir_lowerer::LocalMap locals;

  LocalInfo mapInfo;
  mapInfo.kind = LocalInfo::Kind::Value;
  mapInfo.keyValueKeyKind = LocalInfo::ValueKind::String;
  mapInfo.keyValueValueKind = LocalInfo::ValueKind::Int32;
  mapInfo.structTypeName = "/std/collections/experimental_map/Map__td48f7c0fb764e3c0";
  locals.emplace("values", mapInfo);

  LocalInfo keyInfo;
  keyInfo.kind = LocalInfo::Kind::Value;
  keyInfo.valueKind = LocalInfo::ValueKind::String;
  locals.emplace("key", keyInfo);

  primec::Definition callee;
  callee.fullPath = "/std/collections/experimental_map/mapAt__td48f7c0fb764e3c0";

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyName;
  keyName.setKind(primec::Expr::Kind::Name);
  keyName.setName("key");

  primec::Expr directCall;
  directCall.setKind(primec::Expr::Kind::Call);
  directCall.setName(callee.fullPath);
  directCall.mutableArgs() = {valuesName, keyName};

  std::string error = "stale";
  int resolveDefinitionCalls = 0;
  int emitCalls = 0;
  CHECK(
      primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
          directCall,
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
          [&](const primec::ir_lowerer::HirExprView &,
              const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
            CHECK(false);
            return nullptr;
          },
          [&](const primec::ir_lowerer::HirExprView &expr) -> primec::ir_lowerer::HirDefinitionPtr {
            ++resolveDefinitionCalls;
            CHECK(expr.name() == "/std/collections/experimental_map/mapAt__td48f7c0fb764e3c0");
            return nullptr;
          },
          [&](const primec::ir_lowerer::HirExprView &,
              const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
              const primec::ir_lowerer::LocalMap &) {
            ++emitCalls;
            CHECK(resolvedCallee.fullPath ==
                  "/std/collections/experimental_map/mapAt__td48f7c0fb764e3c0");
            return true;
          },
          error) == Result::NotHandled);
  CHECK(resolveDefinitionCalls == 3);
  CHECK(emitCalls == 0);
  CHECK(error == "stale");
}

TEST_CASE("ir lowerer call helpers inline canonical map count and lookup helpers for map locals") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::ir_lowerer::LocalMap locals;

  LocalInfo mapInfo;
  mapInfo.kind = LocalInfo::Kind::Value;
  mapInfo.keyValueKeyKind = LocalInfo::ValueKind::Int32;
  mapInfo.keyValueValueKind = LocalInfo::ValueKind::Int64;
  locals.emplace("values", mapInfo);

  LocalInfo keyInfo;
  keyInfo.kind = LocalInfo::Kind::Value;
  keyInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("key", keyInfo);

  primec::Definition canonicalCount;
  canonicalCount.fullPath = "/std/collections/map/count";

  primec::Definition canonicalContains;
  canonicalContains.fullPath = "/std/collections/map/contains";

  primec::Definition canonicalTryAt;
  canonicalTryAt.fullPath = "/std/collections/map/tryAt";

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyName;
  keyName.setKind(primec::Expr::Kind::Name);
  keyName.setName("key");

  auto expectBuiltinFallback = [&](const primec::Expr &callExpr,
                                   const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
                                   Result expectedResult,
                                   int expectedEmitCalls) {
    std::string error = "stale";
    int emitCalls = 0;
    CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
              callExpr,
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
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
                CHECK(false);
                return nullptr;
              },
              [&](const primec::ir_lowerer::HirExprView &expr)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                CHECK(expr.name() == callExpr.name());
                CHECK(expr.namespacePrefix() == callExpr.namespacePrefix());
                CHECK_FALSE(expr.isMethodCall);
                return primec::ir_lowerer::HirDefinitionPtr(resolvedCallee);
              },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::HirDefinitionView &,
                  const primec::ir_lowerer::LocalMap &) {
                ++emitCalls;
                return true;
              },
              error) == expectedResult);
    CHECK(error == "stale");
    CHECK(emitCalls == expectedEmitCalls);
  };

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setNamespacePrefix("/std/collections/map");
  countCall.setName("count");
  countCall.mutableArgs() = {valuesName};
  expectBuiltinFallback(countCall, canonicalCount, Result::Emitted, 1);

  primec::Expr containsCall;
  containsCall.setKind(primec::Expr::Kind::Call);
  containsCall.setNamespacePrefix("/std/collections/map");
  containsCall.setName("contains");
  containsCall.mutableArgs() = {valuesName, keyName};
  expectBuiltinFallback(containsCall, canonicalContains, Result::Emitted, 1);

  primec::Expr tryAtCall;
  tryAtCall.setKind(primec::Expr::Kind::Call);
  tryAtCall.setNamespacePrefix("/std/collections/map");
  tryAtCall.setName("tryAt");
  tryAtCall.mutableArgs() = {valuesName, keyName};
  expectBuiltinFallback(tryAtCall, canonicalTryAt, Result::Emitted, 1);
}

TEST_CASE("ir lowerer call helpers emit unsupported native call diagnostics for stdlib-only helpers") {
  using Result = primec::ir_lowerer::UnsupportedNativeCallResult;

  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  std::string error;

  callExpr.setName("count");
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &) { return false; },
            error) == Result::Error);
  CHECK(error == "count requires array, vector, map, or string target (target=<none>)");

  primec::Expr scalarReceiver;
  scalarReceiver.setKind(primec::Expr::Kind::Literal);
  scalarReceiver.intWidth = 32;
  scalarReceiver.setLiteralValue(3);
  callExpr.setName("/count");
  callExpr.mutableArgs() = {scalarReceiver};
  error.clear();
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &) { return false; },
            error) == Result::NotHandled);
  CHECK(error.empty());
  callExpr.mutableArgs().clear();

  callExpr.setName("capacity");
  error.clear();
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &) { return false; },
            error) == Result::Error);
  CHECK(error == "capacity requires vector target");

  callExpr.setName("/vector/count");
  error.clear();
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &) { return false; },
            error) == Result::NotHandled);
  CHECK(error.empty());

  callExpr.setName("/std/collections/vector/capacity");
  error.clear();
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &) { return false; },
            error) == Result::NotHandled);
  CHECK(error.empty());

  primec::Expr helperReturnExpr;
  helperReturnExpr.setKind(primec::Expr::Kind::Call);
  helperReturnExpr.setName("wrapVector");
  callExpr.mutableArgs() = {helperReturnExpr};
  error.clear();
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &) { return false; },
            error) == Result::NotHandled);
  CHECK(error.empty());
  callExpr.mutableArgs().clear();

  callExpr.setName("remove_at");
  error.clear();
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &) { return false; },
            error) == Result::NotHandled);
  CHECK(error.empty());

  callExpr.setName("/std/collections/vector/remove_swap");
  error.clear();
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &) { return false; },
            error) == Result::NotHandled);
  CHECK(error.empty());

  callExpr.setName("print");
  error.clear();
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &builtinName) {
              builtinName = "print";
              return true;
            },
            error) == Result::Error);
  CHECK(error == "print is only supported as a statement in the native backend");

  callExpr.setName("plain");
  error.clear();
  CHECK(primec::ir_lowerer::emitUnsupportedNativeCallDiagnostic(
            callExpr,
            [](const primec::ir_lowerer::HirExprView &, std::string &) { return false; },
            error) == Result::NotHandled);
}

TEST_CASE("ir lowerer inline dispatch emits experimental vector element constructor aliases") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Expr aliasCtor;
  aliasCtor.setKind(primec::Expr::Kind::Call);
  aliasCtor.setNamespacePrefix("/std/collections/experimental_vector");
  aliasCtor.setName("i32");

  primec::Definition vectorCtor;
  vectorCtor.fullPath = "/std/collections/experimental_vector/vector";

  std::string error = "stale";
  int resolveDefinitionCalls = 0;
  int emitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            aliasCtor,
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
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              ++resolveDefinitionCalls;
              if (callExpr.name() == "i32") {
                CHECK(callExpr.namespacePrefix() == "/std/collections/experimental_vector");
                CHECK(callExpr.templateArgs().empty());
                return nullptr;
              }
              CHECK(callExpr.name() == "/std/collections/experimental_vector/vector");
              CHECK(callExpr.namespacePrefix().empty());
              REQUIRE(callExpr.templateArgs().size() == 1);
              CHECK(callExpr.templateArgs().front() == "i32");
              return &vectorCtor;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr,
                const primec::ir_lowerer::HirDefinitionView &resolvedCallee,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              CHECK(callExpr.name() == "/std/collections/experimental_vector/vector");
              CHECK(callExpr.namespacePrefix().empty());
              REQUIRE(callExpr.templateArgs().size() == 1);
              CHECK(callExpr.templateArgs().front() == "i32");
              CHECK(resolvedCallee.fullPath ==
                    "/std/collections/experimental_vector/vector");
              return true;
            },
            error) == Result::Emitted);
  CHECK(resolveDefinitionCalls == 2);
  CHECK(emitCalls == 1);
  CHECK(error == "stale");
}

TEST_CASE("ir lowerer inline dispatch defers experimental vector count methods") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo experimentalVectorInfo{};
  experimentalVectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  experimentalVectorInfo.valueKind =
      primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  experimentalVectorInfo.structTypeName =
      "/std/collections/vector/Vector__t25a78a513414c3bf";
  locals.emplace("values", experimentalVectorInfo);

  primec::Expr receiver;
  receiver.setKind(primec::Expr::Kind::Name);
  receiver.setName("values");

  primec::Expr methodCountCall;
  methodCountCall.setKind(primec::Expr::Kind::Call);
  methodCountCall.setName("count");
  methodCountCall.isMethodCall = true;
  methodCountCall.mutableArgs() = {receiver};

  primec::Definition vectorCount;
  vectorCount.fullPath = "/vector/count";

  std::string error = "stale";
  int emitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodCountCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &vectorCount; },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(emitCalls == 0);
  CHECK(error == "stale");
}

TEST_CASE("ir lowerer inline dispatch defers experimental vector capacity methods") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo experimentalVectorInfo{};
  experimentalVectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  experimentalVectorInfo.valueKind =
      primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  experimentalVectorInfo.structTypeName =
      "/std/collections/vector/Vector__t25a78a513414c3bf";
  locals.emplace("values", experimentalVectorInfo);

  primec::Expr receiver;
  receiver.setKind(primec::Expr::Kind::Name);
  receiver.setName("values");

  primec::Expr methodCapacityCall;
  methodCapacityCall.setKind(primec::Expr::Kind::Call);
  methodCapacityCall.setName("capacity");
  methodCapacityCall.isMethodCall = true;
  methodCapacityCall.mutableArgs() = {receiver};

  primec::Definition vectorCapacity;
  vectorCapacity.fullPath = "/vector/capacity";

  std::string error = "stale";
  int emitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodCapacityCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &vectorCapacity; },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(emitCalls == 0);
  CHECK(error == "stale");
}

TEST_CASE("ir lowerer inline dispatch defers vector-returning temporary count methods") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Definition wrapVector;
  wrapVector.fullPath = "/wrapVector";
  wrapVector.transforms.push_back(
      primec::Transform{.name = "return", .templateArgs = {"vector<i32>"}});

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("wrapVector");

  primec::Expr methodCountCall;
  methodCountCall.setKind(primec::Expr::Kind::Call);
  methodCountCall.setName("count");
  methodCountCall.isMethodCall = true;
  methodCountCall.mutableArgs() = {receiverCall};

  primec::Definition vectorCount;
  vectorCount.fullPath = "/vector/count";

  std::string error = "stale";
  int emitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodCountCall,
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
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &vectorCount; },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(callExpr.name() == "wrapVector");
              return &wrapVector;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(emitCalls == 0);
  CHECK(error == "stale");
}

TEST_CASE("ir lowerer inline dispatch defers vector-returning temporary capacity methods") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Definition wrapVector;
  wrapVector.fullPath = "/wrapVector";
  wrapVector.transforms.push_back(
      primec::Transform{.name = "return", .templateArgs = {"vector<i32>"}});

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("wrapVector");

  primec::Expr methodCapacityCall;
  methodCapacityCall.setKind(primec::Expr::Kind::Call);
  methodCapacityCall.setName("capacity");
  methodCapacityCall.isMethodCall = true;
  methodCapacityCall.mutableArgs() = {receiverCall};

  primec::Definition vectorCapacity;
  vectorCapacity.fullPath = "/vector/capacity";

  std::string error = "stale";
  int emitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            methodCapacityCall,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &vectorCapacity; },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(callExpr.name() == "wrapVector");
              return &wrapVector;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(emitCalls == 0);
  CHECK(error == "stale");
}

TEST_CASE("ir lowerer inline dispatch defers vector-returning temporary count calls") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Definition wrapVector;
  wrapVector.fullPath = "/wrapVector";
  wrapVector.transforms.push_back(
      primec::Transform{.name = "return", .templateArgs = {"vector<i32>"}});

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("wrapVector");

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setName("/std/collections/vector/count");
  countCall.mutableArgs() = {receiverCall};

  primec::Definition vectorCount;
  vectorCount.fullPath = "/std/collections/vector/count";

  std::string error = "stale";
  int emitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            countCall,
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
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.name() == "wrapVector") {
                return &wrapVector;
              }
              return &vectorCount;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(emitCalls == 0);
  CHECK(error == "stale");
}

TEST_CASE("ir lowerer inline dispatch defers vector-returning temporary capacity calls") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Definition wrapVector;
  wrapVector.fullPath = "/wrapVector";
  wrapVector.transforms.push_back(
      primec::Transform{.name = "return", .templateArgs = {"vector<i32>"}});

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("wrapVector");

  primec::Expr capacityCall;
  capacityCall.setKind(primec::Expr::Kind::Call);
  capacityCall.setName("/std/collections/vector/capacity");
  capacityCall.mutableArgs() = {receiverCall};

  primec::Definition vectorCapacity;
  vectorCapacity.fullPath = "/std/collections/vector/capacity";

  std::string error = "stale";
  int emitCalls = 0;
  CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            capacityCall,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              CHECK(false);
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &callExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              if (callExpr.name() == "wrapVector") {
                return &wrapVector;
              }
              return &vectorCapacity;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              ++emitCalls;
              return true;
            },
            error) == Result::NotHandled);
  CHECK(emitCalls == 0);
  CHECK(error == "stale");
}

TEST_CASE("ir lowerer inline dispatch defers vector-returning temporary access calls") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Definition wrapVector;
  wrapVector.fullPath = "/wrapVector";
  wrapVector.transforms.push_back(
      primec::Transform{.name = "return", .templateArgs = {"vector<i32>"}});

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("wrapVector");

  primec::Expr indexArg;
  indexArg.setKind(primec::Expr::Kind::Literal);
  indexArg.intWidth = 32;
  indexArg.setLiteralValue(0);

  auto expectDeferred = [&](const std::string &callName,
                            const std::string &calleePath) {
    primec::Expr accessCall;
    accessCall.setKind(primec::Expr::Kind::Call);
    accessCall.setName(callName);
    accessCall.mutableArgs() = {receiverCall, indexArg};

    primec::Definition accessCallee;
    accessCallee.fullPath = calleePath;

    std::string error = "stale";
    int emitCalls = 0;
    CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
              accessCall,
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
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
                CHECK(false);
                return nullptr;
              },
              [&](const primec::ir_lowerer::HirExprView &callExpr)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                if (callExpr.name() == "wrapVector") {
                  return &wrapVector;
                }
                return &accessCallee;
              },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::HirDefinitionView &,
                  const primec::ir_lowerer::LocalMap &) {
                ++emitCalls;
                return true;
              },
              error) == Result::NotHandled);
    CHECK(emitCalls == 0);
    CHECK(error == "stale");
  };

  expectDeferred("/std/collections/vector/at", "/std/collections/vector/at");
  expectDeferred("/std/collections/vector/at_unsafe",
                 "/std/collections/vector/at_unsafe");
}

TEST_CASE("ir lowerer inline dispatch defers vector-returning temporary access methods") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Definition wrapVector;
  wrapVector.fullPath = "/wrapVector";
  wrapVector.transforms.push_back(
      primec::Transform{.name = "return", .templateArgs = {"vector<i32>"}});

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("wrapVector");

  primec::Expr indexArg;
  indexArg.setKind(primec::Expr::Kind::Literal);
  indexArg.intWidth = 32;
  indexArg.setLiteralValue(0);

  auto expectDeferred = [&](const std::string &methodName,
                            const std::string &calleePath) {
    primec::Expr methodCall;
    methodCall.setKind(primec::Expr::Kind::Call);
    methodCall.setName(methodName);
    methodCall.isMethodCall = true;
    methodCall.mutableArgs() = {receiverCall, indexArg};

    primec::Definition accessCallee;
    accessCallee.fullPath = calleePath;

    std::string error = "stale";
    int emitCalls = 0;
    CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
              methodCall,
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
              [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                  -> primec::ir_lowerer::HirDefinitionPtr { return &accessCallee; },
              [&](const primec::ir_lowerer::HirExprView &callExpr)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                CHECK(callExpr.name() == "wrapVector");
                return &wrapVector;
              },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::HirDefinitionView &,
                  const primec::ir_lowerer::LocalMap &) {
                ++emitCalls;
                return true;
              },
              error) == Result::NotHandled);
    CHECK(emitCalls == 0);
    CHECK(error == "stale");
  };

  expectDeferred("at", "/std/collections/vector/at");
  expectDeferred("at_unsafe", "/std/collections/vector/at_unsafe");
}

TEST_CASE("ir lowerer inline dispatch emits vector-returning temporary mutators") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Definition wrapVector;
  wrapVector.fullPath = "/wrapVector";
  wrapVector.transforms.push_back(
      primec::Transform{.name = "return", .templateArgs = {"vector<i32>"}});

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("wrapVector");

  primec::Expr valueArg;
  valueArg.setKind(primec::Expr::Kind::Literal);
  valueArg.intWidth = 32;
  valueArg.setLiteralValue(4);

  auto expectEmitted = [&](const std::string &callName,
                           std::vector<primec::Expr> args) {
    primec::Expr mutatorCall;
    mutatorCall.setKind(primec::Expr::Kind::Call);
    mutatorCall.setName(callName);
    mutatorCall.mutableArgs() = std::move(args);

    primec::Definition mutatorCallee;
    mutatorCallee.fullPath = callName;

    std::string error = "stale";
    int emitCalls = 0;
    CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
              mutatorCall,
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
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
                CHECK(false);
                return nullptr;
              },
              [&](const primec::ir_lowerer::HirExprView &callExpr)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                if (callExpr.name() == "wrapVector") {
                  return &wrapVector;
                }
                return &mutatorCallee;
              },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::HirDefinitionView &,
                  const primec::ir_lowerer::LocalMap &) {
                ++emitCalls;
                return true;
              },
              error) == Result::NotHandled);
    CHECK(emitCalls == 0);
    CHECK(error == "stale");
  };

  expectEmitted("/std/collections/vector/push", {receiverCall, valueArg});
  expectEmitted("/std/collections/vector/pop", {receiverCall});
  expectEmitted("/std/collections/vector/reserve", {receiverCall, valueArg});
  expectEmitted("/std/collections/vector/clear", {receiverCall});
  expectEmitted("/std/collections/vector/remove_at", {receiverCall, valueArg});
  expectEmitted("/std/collections/vector/remove_swap", {receiverCall, valueArg});
  expectEmitted("/std/collections/vector/push", {receiverCall, valueArg});
  expectEmitted("/std/collections/vector/clear", {receiverCall});
}

TEST_CASE("ir lowerer inline dispatch defers vector-returning temporary mutator methods") {
  using Result = primec::ir_lowerer::InlineCallDispatchResult;

  primec::Definition wrapVector;
  wrapVector.fullPath = "/wrapVector";
  wrapVector.transforms.push_back(
      primec::Transform{.name = "return", .templateArgs = {"vector<i32>"}});

  primec::Expr receiverCall;
  receiverCall.setKind(primec::Expr::Kind::Call);
  receiverCall.setName("wrapVector");

  primec::Expr valueArg;
  valueArg.setKind(primec::Expr::Kind::Literal);
  valueArg.intWidth = 32;
  valueArg.setLiteralValue(4);

  auto expectDispatch = [&](const std::string &methodName,
                            std::vector<primec::Expr> args,
                            Result expectedResult,
                            int expectedEmitCalls) {
    primec::Expr mutatorCall;
    mutatorCall.setKind(primec::Expr::Kind::Call);
    mutatorCall.setName(methodName);
    mutatorCall.isMethodCall = true;
    mutatorCall.mutableArgs() = std::move(args);

    primec::Definition mutatorCallee;
    mutatorCallee.fullPath = "/std/collections/vector/" + methodName;

    std::string error = "stale";
    int emitCalls = 0;
    CHECK(primec::ir_lowerer::tryEmitInlineCallDispatchWithLocals(
              mutatorCall,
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
              [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                  -> primec::ir_lowerer::HirDefinitionPtr { return &mutatorCallee; },
              [&](const primec::ir_lowerer::HirExprView &callExpr)
                  -> primec::ir_lowerer::HirDefinitionPtr {
                CHECK(callExpr.name() == "wrapVector");
                return &wrapVector;
              },
              [&](const primec::ir_lowerer::HirExprView &,
                  const primec::ir_lowerer::HirDefinitionView &,
                  const primec::ir_lowerer::LocalMap &) {
                ++emitCalls;
                return true;
              },
              error) == expectedResult);
    CHECK(emitCalls == expectedEmitCalls);
    CHECK(error == "stale");
  };

  expectDispatch("push", {receiverCall, valueArg}, Result::NotHandled, 0);
  expectDispatch("pop", {receiverCall}, Result::NotHandled, 0);
  expectDispatch("reserve", {receiverCall, valueArg}, Result::NotHandled, 0);
  expectDispatch("clear", {receiverCall}, Result::NotHandled, 0);
  expectDispatch("remove_at", {receiverCall, valueArg}, Result::NotHandled, 0);
  expectDispatch("remove_swap", {receiverCall, valueArg}, Result::NotHandled, 0);
  expectDispatch("/std/collections/vector/push", {receiverCall, valueArg},
                 Result::NotHandled, 0);
  expectDispatch("/std/collections/vector/push", {receiverCall, valueArg},
                 Result::NotHandled, 0);
}

TEST_SUITE_END();
